/* Application logic (U11). See app.h. */
#include "app.h"

#include <stddef.h>
#include <string.h>

#include "control_table.h"

_Static_assert(STARLIGHT_JOG_ACCEL_BAND_COUNT <= JOG_ACCEL_BANDS_MAX,
               "profiles.toml has more jog bands than jog_accel holds");
_Static_assert(STARLIGHT_JOG_SMOOTHING_COUNTS <= JOG_ACCEL_SMOOTHING_MAX,
               "profiles.toml smoothing window larger than jog_accel holds");
/* Same range as tools/profiles/generate.py TOUCH_MULTIPLIER_MAX. */
_Static_assert(STARLIGHT_JOG_TOUCH_MULTIPLIER >= 1 && STARLIGHT_JOG_TOUCH_MULTIPLIER <= 16,
               "jog touch multiplier out of range");
_Static_assert(STARLIGHT_MIDI_CHANNEL >= 1 && STARLIGHT_MIDI_CHANNEL <= 16,
               "MIDI channel out of range");
_Static_assert(STARLIGHT_LIGHT_HUE_RANK >= 1 && STARLIGHT_LIGHT_HUE_RANK <= POT_FILTER_RANK_COUNT,
               "light hue rank out of range");
_Static_assert(STARLIGHT_LIGHT_LEVEL_RANK >= 1 &&
                   STARLIGHT_LIGHT_LEVEL_RANK <= POT_FILTER_RANK_COUNT,
               "light level rank out of range");
_Static_assert(STARLIGHT_BUTTON_DEBOUNCE_MS <= 255, "debounce polls do not fit light_boot");

void app_queue_config(midi_queue_config_t *out)
{
    memset(out, 0, sizeof *out);
    for (unsigned w = 0; w < MIDI_QUEUE_JOG_COUNT; w++) {
        out->jog[w].channel = STARLIGHT_MIDI_CHANNEL;
    }
    for (unsigned i = 0; i < STARLIGHT_CONTROL_ROW_COUNT; i++) {
        const starlight_control_row_t *r = &starlight_control_rows[i];
        if (r->kind == STARLIGHT_KIND_JOG && r->source_index < MIDI_QUEUE_JOG_COUNT) {
            out->jog[r->source_index].cc = r->number;
        }
    }
    out->pending_cap = STARLIGHT_JOG_PENDING_CAP;
    out->per_tick_budget = STARLIGHT_JOG_PER_TICK_BUDGET;
    out->stall_limit_ticks = MIDI_QUEUE_STALL_LIMIT_TICKS_DEFAULT;
}

void app_light_config(light_boot_config_t *out)
{
    memset(out, 0, sizeof *out);
    out->hue_rank = STARLIGHT_LIGHT_HUE_RANK - 1;
    out->level_rank = STARLIGHT_LIGHT_LEVEL_RANK - 1;
    out->polls = STARLIGHT_BUTTON_DEBOUNCE_MS;
    out->hysteresis = STARLIGHT_POT_HYSTERESIS_COUNTS;
    out->rail_clamp_x10 = STARLIGHT_POT_RAIL_CLAMP_PERCENT_X10;
}

bool app_init(app_t *app, midi_queue_t *queue)
{
    bool ok = true;
    memset(app, 0, sizeof *app);
    app->queue = queue;
    app->channel = STARLIGHT_MIDI_CHANNEL;
    memset(app->pot_cc, APP_UNASSIGNED, sizeof app->pot_cc);
    memset(app->button_note, APP_UNASSIGNED, sizeof app->button_note);

    uint16_t pot_mask = 0;
    uint32_t button_mask = 0;
    for (unsigned i = 0; i < STARLIGHT_CONTROL_ROW_COUNT; i++) {
        const starlight_control_row_t *r = &starlight_control_rows[i];
        switch (r->kind) {
        case STARLIGHT_KIND_JOG:
            if (r->source_index >= MIDI_QUEUE_JOG_COUNT) {
                ok = false;
            }
            break;
        case STARLIGHT_KIND_POT: {
            /* adc_rank_1 .. adc_rank_9 -> rank index 0 .. 8 */
            const unsigned rank = r->source_index;
            if (rank < 1u || rank > POT_FILTER_RANK_COUNT) {
                ok = false;
                break;
            }
            app->pot_cc[rank - 1] = r->number;
            pot_mask |= (uint16_t)(1u << (rank - 1));
            break;
        }
        case STARLIGHT_KIND_BUTTON: {
            const unsigned bit = r->source_index;
            if (bit >= DEBOUNCE_BITS) {
                ok = false;
                break;
            }
            app->button_note[bit] = r->number;
            button_mask |= 1u << bit;
            break;
        }
        default:
            ok = false;
            break;
        }
    }

    /* Jogs: rest rule and acceleration (KTD7). The bands are copied into
     * jog_accel's own type, which has the same fields. */
    for (unsigned b = 0; b < STARLIGHT_JOG_ACCEL_BAND_COUNT; b++) {
        app->jog_bands[b].multiplier = starlight_jog_accel_bands[b].multiplier;
        app->jog_bands[b].rising_us = starlight_jog_accel_bands[b].rising_us;
        app->jog_bands[b].falling_us = starlight_jog_accel_bands[b].falling_us;
    }
    const jog_filter_config_t fcfg = {
        .rest_timeout_us = (uint32_t)STARLIGHT_JOG_REST_TIMEOUT_MS * 1000u,
        .arming_count = STARLIGHT_JOG_ARMING_COUNT,
    };
    const jog_accel_config_t acfg = {
        .bands = app->jog_bands,
        .band_count = STARLIGHT_JOG_ACCEL_BAND_COUNT,
        .smoothing_counts = STARLIGHT_JOG_SMOOTHING_COUNTS,
        .touch_multiplier = STARLIGHT_JOG_TOUCH_MULTIPLIER,
    };
    for (unsigned w = 0; w < APP_JOG_COUNT; w++) {
        jog_filter_init(&app->jog_filter[w], &fcfg);
        jog_accel_init(&app->jog_accel[w], &acfg);
        app->jog_invert[w] = false;
    }

    /* Pots (KTD8). */
    const pot_filter_config_t pcfg = {
        .hysteresis = STARLIGHT_POT_HYSTERESIS_COUNTS,
        .rail_clamp_x10 = STARLIGHT_POT_RAIL_CLAMP_PERCENT_X10,
        .assigned_mask = pot_mask,
    };
    pot_filter_init(&app->pots, &pcfg);

    /* Buttons (KTD9): one poll per 1 ms tick, so the debounce time in ms is
     * the poll count. */
    const debounce_config_t dcfg = {
        .enable_mask = button_mask,
        .debounce_polls = STARLIGHT_BUTTON_DEBOUNCE_MS,
    };
    if (!debounce_init(&app->buttons, &dcfg)) {
        ok = false;
    }

    app->active = false;
    return ok;
}

void app_set_active(app_t *app, bool active)
{
    if (active == app->active) {
        return;
    }
    app->active = active;
    if (midi_queue_is_active(app->queue) != active) {
        midi_queue_set_active(app->queue, active);
    }
    pot_filter_set_active(&app->pots, active);
    debounce_set_active(&app->buttons, active);
    /* A wheel left Moving at suspend would send its next count at once after
     * resume; restart it from rest so the arming rule applies (R7). */
    for (unsigned w = 0; w < APP_JOG_COUNT; w++) {
        jog_filter_init(&app->jog_filter[w], &app->jog_filter[w].cfg);
        jog_accel_reset(&app->jog_accel[w]);
    }
}

jog_filter_t *app_jog_filter(app_t *app, unsigned wheel)
{
    return &app->jog_filter[wheel < APP_JOG_COUNT ? wheel : 0u];
}

jog_accel_t *app_jog_accel(app_t *app, unsigned wheel)
{
    return &app->jog_accel[wheel < APP_JOG_COUNT ? wheel : 0u];
}

void app_set_jog_touch(app_t *app, unsigned wheel, bool touched)
{
    if (wheel < APP_JOG_COUNT) {
        jog_accel_set_touch(&app->jog_accel[wheel], touched);
    }
}

void app_tick(app_t *app, const app_inputs_t *in)
{
    midi_queue_tick(app->queue);

    /* Buttons: debounce runs while inactive too, so the state is tracked and
     * the gate can suppress held buttons at activation (KTD9, KTD13). */
    debounce_event_t ev[DEBOUNCE_BITS];
    const unsigned n = debounce_update(&app->buttons, in->button_image, ev);
    for (unsigned i = 0; i < n; i++) {
        const uint8_t note = app->button_note[ev[i].bit];
        if (note == APP_UNASSIGNED) {
            continue;
        }
        (void)midi_queue_push_note(app->queue, app->channel, note, ev[i].pressed,
                                   ev[i].pressed ? APP_NOTE_ON_VELOCITY : APP_NOTE_OFF_VELOCITY);
    }

    /* Pots: only when a new block was published. */
    if (in->adc_block != NULL) {
        for (unsigned r = 0; r < POT_FILTER_RANK_COUNT; r++) {
            uint8_t value;
            if (pot_filter_update(&app->pots, r, in->adc_block[r], &value) &&
                app->pot_cc[r] != APP_UNASSIGNED) {
                (void)midi_queue_push_cc(app->queue, app->channel, app->pot_cc[r], value);
            }
        }
    }

    /* Jogs. Dropped while inactive: the queue can be open (host mounted)
     * while the app is not, as in night light boot mode. */
    if (!app->active) {
        return;
    }
    for (unsigned w = 0; w < APP_JOG_COUNT; w++) {
        const int32_t m = in->jog_messages[w];
        if (m != 0) {
            midi_queue_add_jog(app->queue, w, app->jog_invert[w] ? -m : m);
        }
    }
}

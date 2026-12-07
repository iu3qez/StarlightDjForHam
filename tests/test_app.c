/* Host tests for firmware/lib/app.c (U11, KTD7 step 5, KTD8, KTD9, KTD13).
 *
 * Real pure modules and the real generated control table. The MIDI sink is
 * the midi_queue drain callback, as usb_poll() uses it on the target. CC,
 * note and channel numbers are read back from the app_t tables, so a change
 * to profiles.toml does not break the tests.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "app.h"
#include "midi_capture.h"
#include "unity.h"

static midi_queue_t q;
static app_t app;
static capture_t cap;
static midi_queue_config_t qcfg;

/* Blocks and images used across the tests. */
static uint16_t block_mid[POT_FILTER_RANK_COUNT];

static app_inputs_t idle_inputs(void)
{
    app_inputs_t in;
    memset(&in, 0, sizeof in);
    return in;
}

/* One tick followed by one drain, as the target main loop does. Returns the
 * number of packets sent by that drain. */
static uint32_t step(const app_inputs_t *in)
{
    app_tick(&app, in);
    return midi_queue_drain(&q, capture_write, &cap);
}

static unsigned first_assigned_rank(void)
{
    for (unsigned i = 0; i < POT_FILTER_RANK_COUNT; i++) {
        if (app.pot_cc[i] != APP_UNASSIGNED) {
            return i;
        }
    }
    TEST_FAIL_MESSAGE("no pot row in the control table");
    return 0;
}

static unsigned first_assigned_bit(void)
{
    for (unsigned i = 0; i < DEBOUNCE_BITS; i++) {
        if (app.button_note[i] != APP_UNASSIGNED) {
            return i;
        }
    }
    TEST_FAIL_MESSAGE("no button row in the control table");
    return 0;
}

static uint8_t status(uint8_t cin)
{
    return (uint8_t)((cin << 4) | (app.channel - 1u));
}

static void assert_packet(uint32_t i, uint8_t cin, uint8_t number, uint8_t value)
{
    assert_packet4(&cap, i, cin, status(cin), number, value);
}

static void assert_jog(uint32_t i, unsigned wheel, uint8_t value)
{
    assert_packet(i, MIDI_QUEUE_CIN_CC, qcfg.jog[wheel].cc, value);
}

/* Holds `image` until the drain sends something, at most 40 ticks. Keeps jog
 * A's backlog at `jog_backlog` or more when it is nonzero. Returns the capture
 * index of the first packet of the tick that sent. */
static uint32_t hold_until_sent(uint32_t image, int32_t jog_backlog)
{
    for (unsigned t = 0; t < 40u; t++) {
        app_inputs_t in = idle_inputs();
        in.button_image = image;
        if (jog_backlog > 0) {
            in.jog_messages[MIDI_QUEUE_JOG_A] =
                jog_backlog - midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A);
        }
        const uint32_t before = cap.n;
        if (jog_backlog > 0) {
            /* The jog backlog always sends; look for the tick with a note. */
            step(&in);
            if (cap.pkt[before][0] != MIDI_QUEUE_CIN_CC) {
                return before;
            }
        } else if (step(&in) > 0u) {
            return before;
        }
    }
    TEST_FAIL_MESSAGE("nothing sent within 40 ticks");
    return 0;
}

/* Activates and takes the pot baseline and the debounce seed. */
static void activate_and_seed(void)
{
    app_set_active(&app, true);
    app_inputs_t in = idle_inputs();
    in.adc_block = block_mid;
    TEST_ASSERT_EQUAL_UINT32(0, step(&in));
}

void setUp(void)
{
    capture_init(&cap);
    for (unsigned i = 0; i < POT_FILTER_RANK_COUNT; i++) {
        block_mid[i] = 32768u;
    }
    app_queue_config(&qcfg);
    midi_queue_init(&q, &qcfg);
    TEST_ASSERT_TRUE(app_init(&app, &q));
}

void tearDown(void) {}

/* The configuration comes from the control table: jog CCs differ, the channel
 * is 1-16, the ADC rank 3 (PA5) stays unassigned (KTD8), jogs not inverted. */
static void test_configuration_from_control_table(void)
{
    TEST_ASSERT_NOT_EQUAL(qcfg.jog[0].cc, qcfg.jog[1].cc);
    TEST_ASSERT_TRUE(app.channel >= 1u && app.channel <= 16u);
    TEST_ASSERT_EQUAL_UINT8(app.channel, qcfg.jog[0].channel);
    TEST_ASSERT_EQUAL_UINT16(8, qcfg.per_tick_budget);
    TEST_ASSERT_EQUAL_INT32(512, qcfg.pending_cap);
    TEST_ASSERT_EQUAL_UINT16(100, qcfg.stall_limit_ticks);
    TEST_ASSERT_EQUAL_HEX8(APP_UNASSIGNED, app.pot_cc[2]);
    TEST_ASSERT_FALSE(app.jog_invert[0]);
    TEST_ASSERT_FALSE(app.jog_invert[1]);
    TEST_ASSERT_FALSE(midi_queue_is_active(&q));
}

/* Scripted jog A counts, an ADC block and button images give the expected
 * sequence: two jog steps, one pot CC, note on, note off. */
static void test_scripted_sequence(void)
{
    activate_and_seed();
    const unsigned rank = first_assigned_rank();
    const unsigned bit = first_assigned_bit();

    /* Jog A, two slow clockwise counts 10 ms apart, through the rest rule. */
    jog_filter_t *f = app_jog_filter(&app, MIDI_QUEUE_JOG_A);
    jog_accel_t *a = app_jog_accel(&app, MIDI_QUEUE_JOG_A);
    app_inputs_t in = idle_inputs();
    in.jog_messages[0] = jog_accel_process(a, f, +1, 1000u);
    TEST_ASSERT_EQUAL_UINT32(0, step(&in)); /* Arming holds the first count */
    in.jog_messages[0] = jog_accel_process(a, f, +1, 11000u);
    TEST_ASSERT_EQUAL_UINT32(2, step(&in));

    /* Pot move. */
    uint16_t block[POT_FILTER_RANK_COUNT];
    memcpy(block, block_mid, sizeof block);
    block[rank] = 40000u;
    in = idle_inputs();
    in.adc_block = block;
    TEST_ASSERT_EQUAL_UINT32(1, step(&in));

    (void)hold_until_sent(1u << bit, 0);
    (void)hold_until_sent(0u, 0);

    TEST_ASSERT_EQUAL_UINT32(5, cap.n);
    assert_jog(0, MIDI_QUEUE_JOG_A, MIDI_QUEUE_JOG_VALUE_CW);
    assert_jog(1, MIDI_QUEUE_JOG_A, MIDI_QUEUE_JOG_VALUE_CW);
    assert_packet(2, MIDI_QUEUE_CIN_CC, app.pot_cc[rank], 40000u >> 9);
    assert_packet(3, MIDI_QUEUE_CIN_NOTE_ON, app.button_note[bit], APP_NOTE_ON_VELOCITY);
    assert_packet(4, MIDI_QUEUE_CIN_NOTE_OFF, app.button_note[bit], APP_NOTE_OFF_VELOCITY);
}

/* A note queued while jog A has a backlog of 100 goes out in the next tick,
 * ahead of the jog messages, which then take their 8 per tick. */
static void test_note_ahead_of_jog_backlog(void)
{
    activate_and_seed();
    const unsigned bit = first_assigned_bit();

    const uint32_t i = hold_until_sent(1u << bit, 100);
    TEST_ASSERT_EQUAL_UINT32(i + 9u, cap.n);
    assert_packet(i, MIDI_QUEUE_CIN_NOTE_ON, app.button_note[bit], APP_NOTE_ON_VELOCITY);
    for (uint32_t k = 1; k <= 8u; k++) {
        assert_jog(i + k, MIDI_QUEUE_JOG_A, MIDI_QUEUE_JOG_VALUE_CW);
    }
}

/* Both jogs at the maximum rate share each tick: 8 messages each. */
static void test_both_jogs_share_budget(void)
{
    activate_and_seed();
    for (unsigned t = 0; t < 5u; t++) {
        app_inputs_t in = idle_inputs();
        in.jog_messages[MIDI_QUEUE_JOG_A] = 64;
        in.jog_messages[MIDI_QUEUE_JOG_B] = -64;
        const uint32_t before = cap.n;
        TEST_ASSERT_EQUAL_UINT32(16, step(&in));
        unsigned n_a = 0, n_b = 0;
        for (uint32_t k = before; k < cap.n; k++) {
            if (cap.pkt[k][2] == qcfg.jog[MIDI_QUEUE_JOG_A].cc) {
                assert_jog(k, MIDI_QUEUE_JOG_A, MIDI_QUEUE_JOG_VALUE_CW);
                n_a++;
            } else {
                assert_jog(k, MIDI_QUEUE_JOG_B, MIDI_QUEUE_JOG_VALUE_CCW);
                n_b++;
            }
        }
        TEST_ASSERT_EQUAL_UINT(8, n_a);
        TEST_ASSERT_EQUAL_UINT(8, n_b);
    }
}

/* A suspend with jog A pending +30 clears it; after resume only new movement
 * is sent. */
static void test_suspend_clears_jog_pending(void)
{
    activate_and_seed();
    app_inputs_t in = idle_inputs();
    in.jog_messages[MIDI_QUEUE_JOG_A] = 30;
    app_tick(&app, &in); /* no drain: the host is not polling */
    TEST_ASSERT_EQUAL_INT32(30, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));

    app_set_active(&app, false);
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    in.jog_messages[MIDI_QUEUE_JOG_A] = 5; /* turned while suspended */
    TEST_ASSERT_EQUAL_UINT32(0, step(&in));

    app_set_active(&app, true);
    TEST_ASSERT_EQUAL_UINT32(0, midi_queue_drain(&q, capture_write, &cap));
    in.jog_messages[MIDI_QUEUE_JOG_A] = 3;
    TEST_ASSERT_EQUAL_UINT32(3, step(&in));
    TEST_ASSERT_EQUAL_UINT32(3, cap.n);
}

/* A pot move gives one CC with the row number and the 7-bit value, and a pot
 * left alone gives nothing (R9, R10). The unassigned rank never sends. */
static void test_pot_move_one_cc(void)
{
    activate_and_seed();
    const unsigned rank = first_assigned_rank();
    uint16_t block[POT_FILTER_RANK_COUNT];
    memcpy(block, block_mid, sizeof block);
    block[rank] = 20000u;
    block[2] = 60000u; /* PA5, unassigned */

    app_inputs_t in = idle_inputs();
    in.adc_block = block;
    TEST_ASSERT_EQUAL_UINT32(1, step(&in));
    assert_packet(0, MIDI_QUEUE_CIN_CC, app.pot_cc[rank], 20000u >> 9);

    for (unsigned t = 0; t < 10u; t++) {
        TEST_ASSERT_EQUAL_UINT32(0, step(&in)); /* same block again */
        in.adc_block = NULL;
        TEST_ASSERT_EQUAL_UINT32(0, step(&in)); /* no new block */
        in.adc_block = block;
    }
}

/* A button press and release give note on and note off with the row number. */
static void test_button_note_on_off(void)
{
    activate_and_seed();
    const unsigned bit = first_assigned_bit();
    (void)hold_until_sent(1u << bit, 0);
    (void)hold_until_sent(0u, 0);
    TEST_ASSERT_EQUAL_UINT32(2, cap.n);
    assert_packet(0, MIDI_QUEUE_CIN_NOTE_ON, app.button_note[bit], APP_NOTE_ON_VELOCITY);
    assert_packet(1, MIDI_QUEUE_CIN_NOTE_OFF, app.button_note[bit], APP_NOTE_OFF_VELOCITY);
}

/* Inputs while inactive give nothing, and nothing is sent at activation or
 * while the same inputs are held after it. */
static void test_inactive_inputs_silent(void)
{
    const unsigned rank = first_assigned_rank();
    const unsigned bit = first_assigned_bit();
    uint16_t block[POT_FILTER_RANK_COUNT];
    memcpy(block, block_mid, sizeof block);

    for (unsigned t = 0; t < 30u; t++) {
        app_inputs_t in = idle_inputs();
        in.jog_messages[MIDI_QUEUE_JOG_A] = 4;
        in.jog_messages[MIDI_QUEUE_JOG_B] = -4;
        block[rank] = (uint16_t)(1000u + 2000u * t);
        in.adc_block = block;
        in.button_image = 1u << bit;
        TEST_ASSERT_EQUAL_UINT32(0, step(&in));
    }

    app_set_active(&app, true);
    TEST_ASSERT_EQUAL_UINT32(0, midi_queue_drain(&q, capture_write, &cap));
    for (unsigned t = 0; t < 30u; t++) {
        app_inputs_t in = idle_inputs();
        in.adc_block = block;
        in.button_image = 1u << bit;
        TEST_ASSERT_EQUAL_UINT32(0, step(&in));
    }
    TEST_ASSERT_EQUAL_UINT32(0, cap.n);
}

/* jog_invert swaps the sign: +3 sends three anticlockwise steps. */
static void test_jog_invert(void)
{
    activate_and_seed();
    app.jog_invert[MIDI_QUEUE_JOG_A] = true;
    app_inputs_t in = idle_inputs();
    in.jog_messages[MIDI_QUEUE_JOG_A] = 3;
    TEST_ASSERT_EQUAL_UINT32(3, step(&in));
    for (uint32_t k = 0; k < 3u; k++) {
        assert_jog(k, MIDI_QUEUE_JOG_A, MIDI_QUEUE_JOG_VALUE_CCW);
    }
}

/* Going inactive restarts the jog filters from rest, so a single count after
 * resume is held by the arming rule instead of being sent (R7). */
static void test_gate_restarts_jog_filter(void)
{
    activate_and_seed();
    jog_filter_t *f = app_jog_filter(&app, MIDI_QUEUE_JOG_A);
    jog_accel_t *a = app_jog_accel(&app, MIDI_QUEUE_JOG_A);
    (void)jog_accel_process(a, f, +1, 1000u);
    (void)jog_accel_process(a, f, +1, 2000u);
    TEST_ASSERT_EQUAL(JOG_FILTER_MOVING, jog_filter_state(f));

    app_set_active(&app, false);
    app_set_active(&app, true);
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(f));
    TEST_ASSERT_EQUAL_INT32(0, jog_accel_process(a, f, +1, 3000u));
}

/* The touch factor comes from the control table and is above 1; a touch on
 * jog A multiplies its messages by it, jog B untouched is unchanged. */
static void test_jog_touch_multiplies_one_wheel(void)
{
    activate_and_seed();
    const uint8_t factor = app.jog_accel[MIDI_QUEUE_JOG_A].cfg.touch_multiplier;
    TEST_ASSERT_TRUE(factor > 1u);
    TEST_ASSERT_EQUAL_UINT8(factor, app.jog_accel[MIDI_QUEUE_JOG_B].cfg.touch_multiplier);

    app_set_jog_touch(&app, MIDI_QUEUE_JOG_A, true);
    int32_t sum[APP_JOG_COUNT] = {0, 0};
    for (unsigned w = 0; w < APP_JOG_COUNT; w++) {
        jog_filter_t *f = app_jog_filter(&app, w);
        jog_accel_t *a = app_jog_accel(&app, w);
        for (uint32_t i = 1; i <= 10u; i++) {
            sum[w] += jog_accel_process(a, f, +1, i * 5000u);
        }
    }
    TEST_ASSERT_EQUAL_INT32(10 * (int32_t)factor, sum[MIDI_QUEUE_JOG_A]);
    TEST_ASSERT_EQUAL_INT32(10, sum[MIDI_QUEUE_JOG_B]);
}

/* A wheel index out of range changes no wheel. */
static void test_jog_touch_out_of_range_ignored(void)
{
    activate_and_seed();
    app_set_jog_touch(&app, APP_JOG_COUNT, true);
    TEST_ASSERT_FALSE(app.jog_accel[MIDI_QUEUE_JOG_A].touched);
    TEST_ASSERT_FALSE(app.jog_accel[MIDI_QUEUE_JOG_B].touched);
}

/* The night light pots come from the control table and carry no MIDI row. */
static void test_light_config_from_control_table(void)
{
    light_boot_config_t lcfg;
    app_light_config(&lcfg);
    TEST_ASSERT_TRUE(lcfg.hue_rank < POT_FILTER_RANK_COUNT);
    TEST_ASSERT_TRUE(lcfg.level_rank < POT_FILTER_RANK_COUNT);
    TEST_ASSERT_NOT_EQUAL(lcfg.hue_rank, lcfg.level_rank);
    TEST_ASSERT_EQUAL_UINT8(APP_UNASSIGNED, app.pot_cc[lcfg.hue_rank]);
    TEST_ASSERT_EQUAL_UINT8(APP_UNASSIGNED, app.pot_cc[lcfg.level_rank]);
    TEST_ASSERT_EQUAL_UINT8(app.buttons.cfg.debounce_polls, lcfg.polls);
    TEST_ASSERT_EQUAL_UINT16(app.pots.cfg.hysteresis, lcfg.hysteresis);
}

/* Boot mode as main.c runs it: the host has mounted the device, so the queue
 * is open, but app stays inactive. A button held through boot mode and the
 * switch to normal operation, pots and both jogs moved during boot mode, then
 * the button released: nothing is sent. */
static void test_boot_mode_sends_nothing(void)
{
    const unsigned rank = first_assigned_rank();
    const unsigned bit = first_assigned_bit();
    uint16_t block[POT_FILTER_RANK_COUNT];
    memcpy(block, block_mid, sizeof block);
    midi_queue_set_active(&q, true);

    for (unsigned t = 0; t < 60u; t++) {
        app_inputs_t in = idle_inputs();
        block[rank] = (uint16_t)(1000u + 1000u * t);
        in.adc_block = block;
        in.button_image = 1u << bit;
        in.jog_messages[MIDI_QUEUE_JOG_A] = 1;
        in.jog_messages[MIDI_QUEUE_JOG_B] = -1;
        TEST_ASSERT_EQUAL_UINT32(0, step(&in));
    }

    app_set_active(&app, true);
    for (unsigned t = 0; t < 60u; t++) {
        app_inputs_t in = idle_inputs();
        in.adc_block = block;
        in.button_image = (t < 30u) ? (1u << bit) : 0u;
        TEST_ASSERT_EQUAL_UINT32(0, step(&in));
    }
    TEST_ASSERT_EQUAL_UINT32(0, cap.n);
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_configuration_from_control_table);
    RUN_TEST(test_scripted_sequence);
    RUN_TEST(test_note_ahead_of_jog_backlog);
    RUN_TEST(test_both_jogs_share_budget);
    RUN_TEST(test_suspend_clears_jog_pending);
    RUN_TEST(test_pot_move_one_cc);
    RUN_TEST(test_button_note_on_off);
    RUN_TEST(test_inactive_inputs_silent);
    RUN_TEST(test_jog_invert);
    RUN_TEST(test_gate_restarts_jog_filter);
    RUN_TEST(test_jog_touch_multiplies_one_wheel);
    RUN_TEST(test_jog_touch_out_of_range_ignored);
    RUN_TEST(test_light_config_from_control_table);
    RUN_TEST(test_boot_mode_sends_nothing);
    return UNITY_END();
}

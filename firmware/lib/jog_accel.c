/* Jog acceleration by message count (U5, KD2, KTD7 step 3, R6). See jog_accel.h. */
#include "jog_accel.h"

void jog_accel_init(jog_accel_t *a, const jog_accel_config_t *cfg)
{
    a->cfg = *cfg;
    if (a->cfg.smoothing_counts == 0u) {
        a->cfg.smoothing_counts = 1u;
    } else if (a->cfg.smoothing_counts > JOG_ACCEL_SMOOTHING_MAX) {
        a->cfg.smoothing_counts = JOG_ACCEL_SMOOTHING_MAX;
    }
    if (a->cfg.band_count > JOG_ACCEL_BANDS_MAX) {
        a->cfg.band_count = JOG_ACCEL_BANDS_MAX;
    }
    if (a->cfg.touch_multiplier == 0u) {
        a->cfg.touch_multiplier = 1u;
    }
    a->touched = false;
    jog_accel_reset(a);
}

void jog_accel_reset(jog_accel_t *a)
{
    a->n_intervals = 0u;
    a->next = 0u;
    a->band = 0u;
    a->has_last = 0u;
    a->last_us = 0u;
}

void jog_accel_set_touch(jog_accel_t *a, bool touched)
{
    a->touched = touched;
}

static int32_t touch_factor(const jog_accel_t *a)
{
    return a->touched ? (int32_t)a->cfg.touch_multiplier : 1;
}

uint8_t jog_accel_multiplier(const jog_accel_t *a)
{
    if (a->cfg.band_count == 0u) {
        return 1u;
    }
    return a->cfg.bands[a->band].multiplier;
}

static uint32_t smoothed_us(const jog_accel_t *a)
{
    uint32_t sum = 0u;
    for (uint8_t i = 0; i < a->n_intervals; i++) {
        sum += a->interval_us[i];
    }
    return sum / a->n_intervals;
}

/* Move up while the average is below the next band's rising threshold, then
 * down while it is above the current band's falling threshold. */
static void select_band(jog_accel_t *a, uint32_t avg)
{
    const jog_accel_band_t *b = a->cfg.bands;
    while (a->band + 1u < a->cfg.band_count && b[a->band + 1u].rising_us >= 0 &&
           avg < (uint32_t)b[a->band + 1u].rising_us) {
        a->band++;
    }
    while (a->band > 0u && b[a->band].falling_us >= 0 && avg > (uint32_t)b[a->band].falling_us) {
        a->band--;
    }
}

int32_t jog_accel_apply(jog_accel_t *a, jog_release_t r, uint32_t t_us)
{
    if (r.counts == 0) {
        return 0;
    }
    if (r.start) {
        jog_accel_reset(a);
        a->last_us = t_us;
        a->has_last = 1u;
        return r.counts * touch_factor(a);
    }
    if (a->has_last != 0u) {
        uint32_t iv = t_us - a->last_us; /* wrap-safe (KTD14) */
        if (iv > JOG_ACCEL_INTERVAL_CLAMP_US) {
            iv = JOG_ACCEL_INTERVAL_CLAMP_US;
        }
        a->interval_us[a->next] = iv;
        a->next = (uint8_t)((a->next + 1u) % a->cfg.smoothing_counts);
        if (a->n_intervals < a->cfg.smoothing_counts) {
            a->n_intervals++;
        }
        if (a->cfg.band_count > 0u) {
            select_band(a, smoothed_us(a));
        }
    }
    a->last_us = t_us;
    a->has_last = 1u;
    return r.counts * (int32_t)jog_accel_multiplier(a) * touch_factor(a);
}

int32_t jog_accel_process(jog_accel_t *a, jog_filter_t *f, int8_t dir, uint32_t t_us)
{
    return jog_accel_apply(a, jog_filter_count(f, dir, t_us), t_us);
}

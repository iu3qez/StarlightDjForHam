/* Jog acceleration by message count (U5, KD2, KTD7 step 3, R6).
 *
 * Pure module (KTD3). The interval between released counts, averaged over the
 * last smoothing_counts intervals, selects a band. Each band above the first
 * has a rising threshold (enter the band when the average is below it) and a
 * longer falling threshold (leave the band when the average is above it), so
 * an average near one threshold does not flip the band on every count.
 *
 * A start release (jog_release_t.start, from Arming) clears the interval
 * history and selects band 0, so a new movement and a reversal both begin at
 * x1 (KTD7 step 4). The start release itself is emitted at x1.
 *
 * Single context: main loop only (KTD14).
 */
#ifndef JOG_ACCEL_H
#define JOG_ACCEL_H

#include <stdint.h>

#include "jog_filter.h"

/* Largest smoothing window the state can hold. */
#define JOG_ACCEL_SMOOTHING_MAX 8u
/* Largest number of bands. */
#define JOG_ACCEL_BANDS_MAX 8u
/* Intervals are clamped to this before averaging, so the sum cannot overflow. */
#define JOG_ACCEL_INTERVAL_CLAMP_US 1000000u

/* Same layout as starlight_jog_accel_band_t in the generated control_table.h.
 * Band 0 is the x1 band and has no thresholds (-1). Bands are ordered by
 * rising multiplier and falling thresholds. */
typedef struct {
    uint8_t multiplier;
    int32_t rising_us;
    int32_t falling_us;
} jog_accel_band_t;

typedef struct {
    const jog_accel_band_t *bands;
    uint8_t band_count;       /* 1..JOG_ACCEL_BANDS_MAX */
    uint8_t smoothing_counts; /* 1..JOG_ACCEL_SMOOTHING_MAX, 4 in profiles.toml */
} jog_accel_config_t;

typedef struct {
    jog_accel_config_t cfg;
    uint32_t interval_us[JOG_ACCEL_SMOOTHING_MAX];
    uint8_t n_intervals; /* valid entries, up to smoothing_counts */
    uint8_t next;        /* next slot to overwrite */
    uint8_t band;
    uint8_t has_last;    /* last_us is valid */
    uint32_t last_us;
} jog_accel_t;

void jog_accel_init(jog_accel_t *a, const jog_accel_config_t *cfg);

/* Clears the interval history and returns to band 0. */
void jog_accel_reset(jog_accel_t *a);

/* Turns one release from jog_filter into a signed message count:
 * counts x the multiplier of the band selected after this interval. */
int32_t jog_accel_apply(jog_accel_t *a, jog_release_t r, uint32_t t_us);

/* Current multiplier, for tests and diagnostics. */
uint8_t jog_accel_multiplier(const jog_accel_t *a);

/* One decoded count through the rest rule and the acceleration: returns the
 * signed number of one-step messages to add to the jog's pending count. */
int32_t jog_accel_process(jog_accel_t *a, jog_filter_t *f, int8_t dir, uint32_t t_us);

#endif /* JOG_ACCEL_H */

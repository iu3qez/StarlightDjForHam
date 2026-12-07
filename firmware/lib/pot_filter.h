/* Pot filter: 16-bit block averages in, 7-bit CC values out (U6, KTD8, R9-R11).
 *
 * Pure module (KTD3): no CMSIS include. The caller passes the hysteresis, the
 * rail clamp and the assigned ranks through pot_filter_config_t (KTD14), taken
 * from the generated control_table.h in app.c.
 *
 * Input: one raw value per ADC rank, the 32-scan sum of 12-bit conversions
 * shifted right by 1, so 0 to POT_FILTER_RAW_MAX (docs/hardware.md, "Analog
 * inputs"). Ranks are indexed 0-8 here; index 0 is stock rank 1 (PA7).
 *
 * Rules, per rank:
 *   - An unassigned rank never emits.
 *   - Nothing is emitted while inactive (not mounted). Going active, the first
 *     sample becomes the baseline and emits nothing (no value at mount, KTD8).
 *   - A value is sent only when |raw - raw at the last send| >= hysteresis.
 *     After the baseline, the first such move always sends. After that a move
 *     that leaves the 7-bit value unchanged sends nothing, and the reference
 *     raw value stays at the last send.
 *   - raw in the bottom rail band emits 0, raw in the top rail band emits 127
 *     (R11). Entering a rail band from a different sent value sends at once,
 *     without the hysteresis, so the end stop is always reached. Leaving it
 *     needs the hysteresis again, so noise at the band edge cannot dither.
 *   - Otherwise the 7-bit value is raw >> 9.
 *
 * Single context: main loop only.
 */
#ifndef POT_FILTER_H
#define POT_FILTER_H

#include <stdbool.h>
#include <stdint.h>

#define POT_FILTER_RANK_COUNT 9u

/* Full scale of the block average: 32 x 4095 >> 1. */
#define POT_FILTER_RAW_MAX 65520u

typedef struct {
    uint16_t hysteresis;      /* raw counts, 256 in profiles.toml */
    uint16_t rail_clamp_x10;  /* rail band in percent x 10 of POT_FILTER_RAW_MAX, 15 = 1.5 % */
    uint16_t assigned_mask;   /* bit i set: rank index i (stock rank i + 1) emits */
} pot_filter_config_t;

typedef struct {
    uint16_t last_raw;   /* raw at the last send, or the baseline */
    uint8_t last_value;  /* 7-bit value at the last send */
    bool has_baseline;   /* a sample was taken since going active */
    bool has_sent;       /* a value was sent since going active */
} pot_filter_rank_t;

typedef struct {
    pot_filter_config_t cfg;
    uint16_t clamp_low;   /* raw <= clamp_low emits 0 */
    uint16_t clamp_high;  /* raw >= clamp_high emits 127 */
    bool active;
    pot_filter_rank_t rank[POT_FILTER_RANK_COUNT];
} pot_filter_t;

/* Width of one rail band in raw counts: POT_FILTER_RAW_MAX x rail_clamp_x10 /
 * 1000. The bottom band is raw <= width, the top band is raw >= RAW_MAX - width.
 * 65520 x 15 / 1000 = 982, so the bands are raw <= 982 and raw >= 64538. Shared
 * with light.c, so the night light level pot has the same end stops. */
static inline uint16_t pot_filter_rail_band(uint16_t rail_clamp_x10)
{
    return (uint16_t)((uint32_t)POT_FILTER_RAW_MAX * rail_clamp_x10 / 1000u);
}

/* Starts inactive. */
void pot_filter_init(pot_filter_t *f, const pot_filter_config_t *cfg);

/* Mount gate, same meaning as midi_queue_set_active. Any transition clears
 * every rank, so going active takes a new baseline. */
void pot_filter_set_active(pot_filter_t *f, bool active);

/* Feeds one raw block average for rank index 0-8. Returns true and writes
 * *value (0-127) when a CC should be sent. */
bool pot_filter_update(pot_filter_t *f, unsigned rank, uint16_t raw, uint8_t *value);

/* The 7-bit value for raw, with the rail clamps. Exposed for the tests. */
uint8_t pot_filter_value(const pot_filter_t *f, uint16_t raw);

#endif /* POT_FILTER_H */

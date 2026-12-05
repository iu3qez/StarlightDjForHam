/* Jog rest rule: rest, arming and moving states per wheel (U5, KTD7 steps 2
 * and 4, R7, R8).
 *
 * Pure module (KTD3). Input: one decoded count at a time (+1 or -1) with its
 * TIM5 timestamp in microseconds, and a periodic tick with the current time.
 * Output: the signed number of counts released to the acceleration stage.
 *
 *   Rest    a count enters Arming with net = that count, nothing released.
 *   Arming  counts are held. When |net| reaches arming_count, all held counts
 *           are released at once (start = true) and the state is Moving. When
 *           net returns to 0 the state is Rest. Held counts never time out.
 *   Moving  a count in the current direction is released (start = false). A
 *           count in the opposite direction enters Arming with net = that
 *           count (KTD7 step 4); the acceleration stage resets on the next
 *           start. rest_timeout_us without a count returns to Rest, checked
 *           both by jog_filter_tick() and at the next count.
 *
 * Timestamps are compared with wrap-safe subtraction, so the TIM5 32-bit wrap
 * is harmless as long as consecutive events are less than 2^31 us apart.
 *
 * Single context: main loop only (KTD14).
 */
#ifndef JOG_FILTER_H
#define JOG_FILTER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t rest_timeout_us; /* 50 ms in profiles.toml: 50000 */
    uint8_t arming_count;     /* net counts that leave Arming: 2 */
} jog_filter_config_t;

typedef enum {
    JOG_FILTER_REST = 0,
    JOG_FILTER_ARMING,
    JOG_FILTER_MOVING,
} jog_filter_state_t;

/* Counts released by one input count. counts is 0, +/-1 or +/-arming_count.
 * start is true when the release leaves Arming: the acceleration stage then
 * restarts from x1. */
typedef struct {
    int32_t counts;
    bool start;
} jog_release_t;

typedef struct {
    jog_filter_config_t cfg;
    jog_filter_state_t state;
    int32_t net;     /* held net count while Arming */
    int8_t dir;      /* direction while Moving: +1 or -1 */
    uint32_t last_us; /* timestamp of the last released count while Moving */
} jog_filter_t;

void jog_filter_init(jog_filter_t *f, const jog_filter_config_t *cfg);

/* One decoded count. dir is +1 or -1; 0 is ignored. */
jog_release_t jog_filter_count(jog_filter_t *f, int8_t dir, uint32_t t_us);

/* Advances time without a count, so the rest timeout fires. now_us may be
 * slightly older than the last count timestamp (a count that arrived after
 * the caller read the clock); that is treated as zero elapsed time. */
void jog_filter_tick(jog_filter_t *f, uint32_t now_us);

jog_filter_state_t jog_filter_state(const jog_filter_t *f);

#endif /* JOG_FILTER_H */

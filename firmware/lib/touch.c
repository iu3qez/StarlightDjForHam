/* Jog touch decision. Rule and provenance in touch.h. */
#include "touch.h"

#include <string.h>

void touch_init(touch_wheel_t *w)
{
    memset(w, 0, sizeof *w);
}

/* count < tenths/10 x base, in integers. */
static bool below(uint16_t count, uint16_t base, uint32_t tenths)
{
    return 10u * (uint32_t)count < tenths * (uint32_t)base;
}

/* count > tenths/10 x base, in integers. */
static bool above(uint16_t count, uint16_t base, uint32_t tenths)
{
    return 10u * (uint32_t)count > tenths * (uint32_t)base;
}

bool touch_update(touch_wheel_t *w, uint16_t count)
{
    if (w->prev == 0u) {
        w->prev = count;
    }
    const uint16_t prev = w->prev;
    const uint16_t span = (uint16_t)(prev > count ? prev - count : count - prev);

    /* Floor for a stable window: the stock fixed floor before a baseline
     * exists; then the set level while untouched, so the baseline follows a
     * slow drift down, and the release level while touched, so it never
     * learns from a hand. */
    bool above_floor;
    if (w->base == 0u) {
        above_floor = count > TOUCH_STABLE_FLOOR;
    } else if (w->touched) {
        above_floor = above(count, w->base, TOUCH_RELEASE_TENTHS);
    } else {
        above_floor = !below(count, w->base, TOUCH_SET_TENTHS);
    }

    if (span < TOUCH_STABLE_SPAN && above_floor) {
        if (prev < count) {
            w->prev = count;
        }
        w->stable++;
        if (w->stable > TOUCH_STABLE_WINDOWS) {
            w->stable = 0u;
            w->base = w->prev;
        }
    } else {
        w->stable = 0u;
        w->prev = count;
    }

    if (w->base == 0u) {
        w->touched = false;
    } else if (below(count, w->base, TOUCH_SET_TENTHS)) {
        w->touched = true;
    } else if (above(count, w->base, TOUCH_RELEASE_TENTHS)) {
        w->touched = false;
    }
    return w->touched;
}

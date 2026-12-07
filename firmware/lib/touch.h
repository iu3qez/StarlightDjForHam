/* Jog touch decision. Measurement cycle from the stock firmware
 * (0x080041E8 in ~/starlight/flash_lo.bin), decision rule tuned on this
 * console. See docs/hardware.md, "Jog touch sensing".
 *
 * The caller counts rising edges on the touch input over a fixed window
 * (5.074 ms, as the stock firmware) and passes the count once per window.
 * A hand lowers the count. Two levels relative to the untouched baseline:
 *   count < TOUCH_SET_TENTHS/10 x base      sets the flag
 *   count > TOUCH_RELEASE_TENTHS/10 x base  clears it
 *   in between                              keeps it
 * Measured on this console: no hand 0.95-1.00 x base, hand 0.40-0.85 x base.
 *
 * Baseline, as the stock firmware: a window is stable when the count moved
 * less than TOUCH_STABLE_SPAN from the previous one and is above a floor;
 * after more than TOUCH_STABLE_WINDOWS stable windows the baseline takes the
 * highest stable count. The floor is TOUCH_STABLE_FLOOR before a baseline
 * exists, then the set level while untouched (the baseline follows a slow
 * drift down) and the release level while touched (it never learns a hand).
 * There is no touch before the first baseline (about 0.26 s after start).
 *
 * Hardware independent: no registers, built for the target and the host tests.
 */
#ifndef TOUCH_H
#define TOUCH_H

#include <stdbool.h>
#include <stdint.h>

#define TOUCH_SET_TENTHS     8u
#define TOUCH_RELEASE_TENTHS 9u
_Static_assert(TOUCH_SET_TENTHS < TOUCH_RELEASE_TENTHS, "set level below release level");

#define TOUCH_STABLE_SPAN    32u
#define TOUCH_STABLE_FLOOR   512u
#define TOUCH_STABLE_WINDOWS 50u

typedef struct {
    uint16_t prev;   /* last count, or the running maximum while stable */
    uint16_t base;   /* untouched baseline, 0 until the first stable run */
    uint8_t stable;  /* stable windows in a row */
    bool touched;
} touch_wheel_t;

void touch_init(touch_wheel_t *w);

/* One window's edge count. Returns the touch flag after the update. */
bool touch_update(touch_wheel_t *w, uint16_t count);

#endif /* TOUCH_H */

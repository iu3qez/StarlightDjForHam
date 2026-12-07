/* Jog touch window timing for the operating main loop.
 *
 * The stock measurement cycle (docs/hardware.md, "Jog touch sensing"): the
 * touch drive line PC14 goes high, rising edges on the two touch inputs are
 * counted for one window, PC14 goes low, the counts go through touch_update(),
 * and the next window opens. The firmware/touch test build does the same with
 * a busy-wait gap; the operating main loop cannot wait, so this module tells
 * it, from the current time, which step is due.
 *
 * The cycle starts in the gap, so the first window opens TOUCH_CYCLE_GAP_US
 * after touch_cycle_init(). One action per poll. Timestamps are TIM5
 * microseconds compared by unsigned subtraction, so a wrap of the 32-bit
 * counter needs no special case. A late poll lengthens the window or the gap;
 * the next step is timed from the late poll.
 *
 * Hardware independent: no registers, built for the target and the host tests.
 * Single context: main loop only.
 */
#ifndef TOUCH_CYCLE_H
#define TOUCH_CYCLE_H

#include <stdbool.h>
#include <stdint.h>

/* 10 x the 507.4 us TIM2 period of the stock firmware (TIM2_IRQHandler at
 * 0x0800474C in ~/starlight/flash_lo.bin). */
#define TOUCH_CYCLE_WINDOW_US 5074u
/* PC14 low between windows. The stock low time is its main-loop wake
 * latency, not a fixed value; 100 us is the value the firmware/touch build
 * ran with when the counts in docs/hardware.md were measured. */
#define TOUCH_CYCLE_GAP_US 100u

typedef enum {
    TOUCH_CYCLE_NONE,  /* nothing due */
    TOUCH_CYCLE_CLOSE, /* drive low, take the counts, run touch_update() */
    TOUCH_CYCLE_OPEN,  /* discard counts from the gap, drive high */
} touch_cycle_action_t;

typedef struct {
    bool open;         /* a window is running (drive high) */
    uint32_t since_us; /* time of the last open or close */
} touch_cycle_t;

void touch_cycle_init(touch_cycle_t *c, uint32_t now_us);

touch_cycle_action_t touch_cycle_poll(touch_cycle_t *c, uint32_t now_us);

#endif /* TOUCH_CYCLE_H */

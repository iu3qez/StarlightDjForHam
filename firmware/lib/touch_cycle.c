/* Jog touch window timing. See touch_cycle.h. */
#include "touch_cycle.h"

void touch_cycle_init(touch_cycle_t *c, uint32_t now_us)
{
    c->open = false;
    c->since_us = now_us;
}

touch_cycle_action_t touch_cycle_poll(touch_cycle_t *c, uint32_t now_us)
{
    const uint32_t elapsed = now_us - c->since_us; /* wrap-safe */
    const uint32_t due = c->open ? TOUCH_CYCLE_WINDOW_US : TOUCH_CYCLE_GAP_US;
    if (elapsed < due) {
        return TOUCH_CYCLE_NONE;
    }
    c->open = !c->open;
    c->since_us = now_us;
    return c->open ? TOUCH_CYCLE_OPEN : TOUCH_CYCLE_CLOSE;
}

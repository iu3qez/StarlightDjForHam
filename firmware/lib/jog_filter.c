/* Jog rest rule (U5, KTD7 steps 2 and 4, R7, R8). See jog_filter.h. */
#include "jog_filter.h"

void jog_filter_init(jog_filter_t *f, const jog_filter_config_t *cfg)
{
    f->cfg = *cfg;
    f->state = JOG_FILTER_REST;
    f->net = 0;
    f->dir = 0;
    f->last_us = 0u;
}

/* Wrap-safe elapsed time. A timestamp slightly in the future (negative
 * difference) counts as zero. */
static uint32_t elapsed_us(uint32_t now, uint32_t then)
{
    int32_t d = (int32_t)(now - then);
    return d > 0 ? (uint32_t)d : 0u;
}

static void timeout_check(jog_filter_t *f, uint32_t now_us)
{
    if (f->state == JOG_FILTER_MOVING && elapsed_us(now_us, f->last_us) >= f->cfg.rest_timeout_us) {
        f->state = JOG_FILTER_REST;
    }
}

jog_release_t jog_filter_count(jog_filter_t *f, int8_t dir, uint32_t t_us)
{
    jog_release_t out = {0, false};
    if (dir == 0) {
        return out;
    }
    dir = dir > 0 ? 1 : -1;
    timeout_check(f, t_us);

    switch (f->state) {
    case JOG_FILTER_MOVING:
        if (dir == f->dir) {
            f->last_us = t_us;
            out.counts = dir;
            return out;
        }
        /* Reversal: hold the opposite count and arm in the new direction. */
        f->state = JOG_FILTER_ARMING;
        f->net = dir;
        break;
    case JOG_FILTER_REST:
        f->state = JOG_FILTER_ARMING;
        f->net = dir;
        break;
    case JOG_FILTER_ARMING:
        f->net += dir;
        break;
    }

    /* Arming: the net count decides. */
    if (f->net == 0) {
        f->state = JOG_FILTER_REST;
    } else if (f->net >= (int32_t)f->cfg.arming_count || f->net <= -(int32_t)f->cfg.arming_count) {
        out.counts = f->net;
        out.start = true;
        f->dir = f->net > 0 ? 1 : -1;
        f->net = 0;
        f->last_us = t_us;
        f->state = JOG_FILTER_MOVING;
    }
    return out;
}

void jog_filter_tick(jog_filter_t *f, uint32_t now_us)
{
    timeout_check(f, now_us);
}

jog_filter_state_t jog_filter_state(const jog_filter_t *f)
{
    return f->state;
}

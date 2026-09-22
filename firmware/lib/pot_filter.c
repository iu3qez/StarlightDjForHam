/* Pot filter (U6, KTD8). Rules in pot_filter.h. */
#include "pot_filter.h"

#include <string.h>

/* 7-bit output from the 16-bit block average (KTD8). */
#define POT_FILTER_SHIFT 9u

void pot_filter_init(pot_filter_t *f, const pot_filter_config_t *cfg)
{
    memset(f, 0, sizeof *f);
    f->cfg = *cfg;
    /* 65520 x 15 / 1000 = 982: the bands are raw <= 982 and raw >= 64538. */
    const uint32_t band = (uint32_t)POT_FILTER_RAW_MAX * cfg->rail_clamp_x10 / 1000u;
    f->clamp_low = (uint16_t)band;
    f->clamp_high = (uint16_t)(POT_FILTER_RAW_MAX - band);
    f->active = false;
}

void pot_filter_set_active(pot_filter_t *f, bool active)
{
    memset(f->rank, 0, sizeof f->rank);
    f->active = active;
}

uint8_t pot_filter_value(const pot_filter_t *f, uint16_t raw)
{
    if (raw <= f->clamp_low) {
        return 0u;
    }
    if (raw >= f->clamp_high) {
        return 127u;
    }
    return (uint8_t)(raw >> POT_FILTER_SHIFT);
}

static bool in_rail_band(const pot_filter_t *f, uint16_t raw)
{
    return raw <= f->clamp_low || raw >= f->clamp_high;
}

bool pot_filter_update(pot_filter_t *f, unsigned rank, uint16_t raw, uint8_t *value)
{
    if (rank >= POT_FILTER_RANK_COUNT || (f->cfg.assigned_mask & (1u << rank)) == 0u ||
        !f->active) {
        return false;
    }

    pot_filter_rank_t *r = &f->rank[rank];
    if (!r->has_baseline) {
        r->has_baseline = true;
        r->last_raw = raw;
        return false;
    }

    const uint8_t v = pot_filter_value(f, raw);
    const uint16_t delta = (raw > r->last_raw) ? (uint16_t)(raw - r->last_raw)
                                                : (uint16_t)(r->last_raw - raw);
    bool send;
    if (!r->has_sent) {
        /* First send after mount: any move of at least the hysteresis. */
        send = delta >= f->cfg.hysteresis;
    } else if (v == r->last_value) {
        send = false;
    } else {
        /* Entering a rail band always sends, so 0 and 127 are reached. */
        send = delta >= f->cfg.hysteresis || in_rail_band(f, raw);
    }

    if (!send) {
        return false;
    }
    r->has_sent = true;
    r->last_raw = raw;
    r->last_value = v;
    *value = v;
    return true;
}

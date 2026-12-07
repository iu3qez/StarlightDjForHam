/* Night light colour. Rules in light.h. */
#include "light.h"

#include "pot_filter.h"

/* Raw at and above this is white: the top 8 % of the hue pot. */
#define WHITE_THRESHOLD \
    ((uint16_t)((uint32_t)POT_FILTER_RAW_MAX * (100u - LIGHT_WHITE_BAND_PERCENT) / 100u))

uint16_t light_hue_from_raw(uint16_t raw)
{
    if (raw >= WHITE_THRESHOLD) {
        return LIGHT_HUE_WHITE;
    }
    return (uint16_t)((uint32_t)raw * LIGHT_HUE_WHITE / WHITE_THRESHOLD);
}

uint8_t light_level_from_raw(uint16_t raw, uint16_t rail_clamp_x10)
{
    /* Same band arithmetic as pot_filter_init(). */
    const uint32_t band = (uint32_t)POT_FILTER_RAW_MAX * rail_clamp_x10 / 1000u;
    const uint32_t low = band;
    const uint32_t high = POT_FILTER_RAW_MAX - band;
    if (raw <= low) {
        return 0u;
    }
    if (raw >= high) {
        return LIGHT_LEVEL_MAX;
    }
    return (uint8_t)((raw - low) * LIGHT_LEVEL_MAX / (high - low));
}

/* Channel weights 0-255 for a hue on the colour wheel. */
static void hue_weights(uint16_t hue, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (hue >= LIGHT_HUE_WHITE) {
        *r = *g = *b = 255u;
        return;
    }
    const uint8_t up = (uint8_t)(hue % LIGHT_HUE_SEGMENT);
    const uint8_t down = (uint8_t)(255u - up);
    switch (hue / LIGHT_HUE_SEGMENT) {
    case 0: *r = 255u; *g = up;   *b = 0u;   break; /* red to yellow */
    case 1: *r = down; *g = 255u; *b = 0u;   break; /* yellow to green */
    case 2: *r = 0u;   *g = 255u; *b = up;   break; /* green to cyan */
    case 3: *r = 0u;   *g = down; *b = 255u; break; /* cyan to blue */
    case 4: *r = up;   *g = 0u;   *b = 255u; break; /* blue to magenta */
    default: *r = 255u; *g = 0u;  *b = down; break; /* magenta to red */
    }
}

light_rgb_t light_rgb(light_setting_t setting)
{
    light_rgb_t out = {0u, 0u, 0u};
    if (setting.level == 0u) {
        return out;
    }
    const uint32_t lvl = setting.level;
    uint32_t base = lvl * lvl * LIGHT_PWM_TOP / (LIGHT_LEVEL_MAX * LIGHT_LEVEL_MAX);
    if (base == 0u) {
        base = 1u;
    }
    uint8_t r, g, b;
    hue_weights(setting.hue, &r, &g, &b);
    out.red = (uint16_t)(base * r / 255u);
    out.green = (uint16_t)(base * g / 255u);
    out.blue = (uint16_t)(base * b / 255u);
    return out;
}

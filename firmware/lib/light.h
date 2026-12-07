/* Night light colour: pot raw values to hue and level, hue and level to PWM duty.
 *
 * Pure module: no CMSIS include. firmware/src/led_pwm.c writes the duties to
 * the timers; light_boot.c calls the pot mappings.
 *
 * Rules:
 *   - Hue is 0 to 1535 over six segments of 256 steps: red, yellow, green,
 *     cyan, blue, magenta, back towards red. LIGHT_HUE_WHITE (1536) means
 *     equal red, green and blue. Any hue above it is also white.
 *   - Level is 0 to 255. Level 0 is off: every duty is 0.
 *   - Duty at full channel weight is level^2 x 4095 / 255^2, and at least 1
 *     count when level > 0. The squared curve keeps more steps at the dim end.
 *     Each channel then scales that by its hue weight (0 to 255).
 *   - Hue pot: the lowest 92 % of raw travel sweeps hue 0 to 1535, the top 8 %
 *     is white.
 *   - Level pot: the same rail bands as pot_filter. Raw in the bottom band is
 *     level 0, raw in the top band is 255, linear in between.
 *   - The light has no time dependence: the same setting gives the same duties
 *     on every call.
 */
#ifndef LIGHT_H
#define LIGHT_H

#include <stdint.h>

#define LIGHT_HUE_SEGMENT 256u
#define LIGHT_HUE_WHITE   1536u /* 6 x 256: the first value past the colour wheel */
#define LIGHT_LEVEL_MAX   255u

/* Top of travel on the hue pot that selects white, in percent. */
#define LIGHT_WHITE_BAND_PERCENT 8u

/* Timer auto-reload: 12-bit PWM, duty 0 to 4095. */
#define LIGHT_PWM_TOP 4095u

/* Light with no stored setting: dim white, about 0.9 % duty. Tune by eye. */
#define LIGHT_DEFAULT_HUE   LIGHT_HUE_WHITE
#define LIGHT_DEFAULT_LEVEL 24u

typedef struct {
    uint16_t hue;  /* 0-1535 colour, LIGHT_HUE_WHITE for white */
    uint8_t level; /* 0 off, 255 full */
} light_setting_t;

typedef struct {
    uint16_t red;   /* 0 to LIGHT_PWM_TOP */
    uint16_t green;
    uint16_t blue;
} light_rgb_t;

/* Hue from a pot block average (0 to POT_FILTER_RAW_MAX). */
uint16_t light_hue_from_raw(uint16_t raw);

/* Level from a pot block average. rail_clamp_x10 is the pot_filter rail band
 * in percent x 10 (15 = 1.5 %). */
uint8_t light_level_from_raw(uint16_t raw, uint16_t rail_clamp_x10);

/* PWM duties for one zone. Both zones take the same values. */
light_rgb_t light_rgb(light_setting_t setting);

#endif /* LIGHT_H */

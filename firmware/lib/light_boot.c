/* Night light boot mode. Rules in light_boot.h. */
#include "light_boot.h"

#include <string.h>

#include "debounce.h"

#define BIT(n) (1u << (n))

void light_boot_init(light_boot_t *lb, light_setting_t setting, const light_boot_config_t *cfg)
{
    memset(lb, 0, sizeof *lb);
    lb->cfg = *cfg;
    lb->setting = setting;
    lb->state = LIGHT_BOOT_ENTRY;
    lb->entry_mask = DEBOUNCE_IMAGE_MASK & ~BIT(DEBOUNCE_BIT_PB1_DUP);
}

static bool bus_fault(uint32_t image)
{
    return (image & DEBOUNCE_EXPANDER_MASK) == DEBOUNCE_EXPANDER_MASK;
}

/* PB1 shows on both bit 18 and bit 22: keep bit 18 only. */
static uint32_t fold(uint32_t image)
{
    if ((image & BIT(DEBOUNCE_BIT_PB1_DUP)) != 0u) {
        image |= BIT(DEBOUNCE_BIT_PB1);
    }
    return image & DEBOUNCE_IMAGE_MASK & ~BIT(DEBOUNCE_BIT_PB1_DUP);
}

static void entry_poll(light_boot_t *lb, uint32_t image)
{
    uint32_t held = fold(image);
    if (bus_fault(image)) {
        held &= ~DEBOUNCE_EXPANDER_MASK;
    }
    lb->entry_mask &= held;
    lb->window++;
    if (lb->window >= lb->cfg.polls) {
        lb->state = (lb->entry_mask != 0u) ? LIGHT_BOOT_BOOT : LIGHT_BOOT_NORMAL;
    }
}

/* Returns true when the raw value should drive the setting. */
static bool pot_moved(light_boot_pot_t *p, uint16_t raw, uint16_t hysteresis)
{
    if (p->following) {
        return true;
    }
    if (!p->has_first) {
        p->has_first = true;
        p->first_raw = raw;
        return false;
    }
    const uint16_t delta = (raw > p->first_raw) ? (uint16_t)(raw - p->first_raw)
                                                 : (uint16_t)(p->first_raw - raw);
    p->following = delta >= hysteresis;
    return p->following;
}

static void boot_pots(light_boot_t *lb, const uint16_t *adc_block)
{
    const uint16_t hue_raw = adc_block[lb->cfg.hue_rank];
    const uint16_t level_raw = adc_block[lb->cfg.level_rank];
    if (pot_moved(&lb->hue_pot, hue_raw, lb->cfg.hysteresis)) {
        lb->setting.hue = light_hue_from_raw(hue_raw);
    }
    if (pot_moved(&lb->level_pot, level_raw, lb->cfg.hysteresis)) {
        lb->setting.level = light_level_from_raw(level_raw, lb->cfg.rail_clamp_x10);
    }
}

/* Returns true on the poll that leaves BOOT. */
static bool boot_poll(light_boot_t *lb, uint32_t image)
{
    if (bus_fault(image)) {
        return false;
    }
    const bool any_pressed = (fold(image) & lb->entry_mask) != 0u;

    if (!lb->armed) {
        lb->released = any_pressed ? 0u : (uint8_t)(lb->released + 1u);
        if (lb->released >= lb->cfg.polls) {
            lb->armed = true;
        }
        return false;
    }

    lb->pressed = any_pressed ? (uint8_t)(lb->pressed + 1u) : 0u;
    if (lb->pressed >= lb->cfg.polls) {
        lb->state = LIGHT_BOOT_NORMAL;
        return true;
    }
    return false;
}

bool light_boot_tick(light_boot_t *lb, uint32_t image, const uint16_t *adc_block)
{
    switch (lb->state) {
    case LIGHT_BOOT_ENTRY:
        entry_poll(lb, image);
        return false;
    case LIGHT_BOOT_BOOT:
        if (adc_block != NULL) {
            boot_pots(lb, adc_block);
        }
        return boot_poll(lb, image);
    default:
        return false;
    }
}

light_boot_state_t light_boot_state(const light_boot_t *lb)
{
    return lb->state;
}

light_setting_t light_boot_setting(const light_boot_t *lb)
{
    return lb->setting;
}

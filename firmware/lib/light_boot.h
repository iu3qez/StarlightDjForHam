/* Night light boot mode: entry at plug-in, live pots, exit and store request.
 *
 * Pure module: no CMSIS include. main.c feeds it the 24-bit button image (the
 * debounce.h layout) and each new ADC block once per 1 ms tick, and acts on
 * the state, the setting and the store request it returns.
 *
 * States:
 *   ENTRY   the first `polls` polls after init. The entry mask starts with
 *           every bit set and keeps only the bits that read pressed on every
 *           poll of the window. Bit 22 is folded into bit 18 (both are PB1).
 *           A bus-fault poll (image bits 0-15 all set, raw expander word
 *           0x0000) counts towards the window but clears bits 0-15 from the
 *           mask, so a stuck expander still reaches NORMAL and only a direct
 *           GPIO button can enter boot mode.
 *           At the end of the window: an empty mask goes to NORMAL, otherwise
 *           to BOOT.
 *   BOOT    each pot keeps the setting given at init until its raw value
 *           moves by at least `hysteresis` from its first sample in BOOT, then
 *           follows the pot. The exit first needs every entry bit to read
 *           released for `polls` consecutive polls; after that, any entry bit
 *           read pressed for `polls` consecutive polls goes to NORMAL and
 *           raises the store request once. A different button never exits.
 *           Bus-fault polls are ignored for the exit counts, as in debounce.
 *   NORMAL  the setting is fixed. Nothing changes any more.
 *
 * The light shows the current setting in every state. MIDI belongs to NORMAL
 * only; main.c keeps app inactive in ENTRY and BOOT.
 *
 * Single context: main loop only.
 */
#ifndef LIGHT_BOOT_H
#define LIGHT_BOOT_H

#include <stdbool.h>
#include <stdint.h>

#include "light.h"

typedef enum {
    LIGHT_BOOT_ENTRY = 0,
    LIGHT_BOOT_BOOT = 1,
    LIGHT_BOOT_NORMAL = 2,
} light_boot_state_t;

typedef struct {
    uint8_t hue_rank;        /* ADC rank index 0-8 (stock rank - 1) */
    uint8_t level_rank;      /* ADC rank index 0-8 */
    uint8_t polls;           /* entry window and exit hold, 20 at 1 ms */
    uint16_t hysteresis;     /* raw counts before a pot takes over */
    uint16_t rail_clamp_x10; /* level pot rail band, as pot_filter */
} light_boot_config_t;

typedef struct {
    uint16_t first_raw;
    bool has_first;
    bool following;
} light_boot_pot_t;

typedef struct {
    light_boot_config_t cfg;
    light_boot_state_t state;
    light_setting_t setting;
    uint32_t entry_mask;
    uint8_t window;    /* polls seen in ENTRY */
    bool armed;        /* every entry bit has been released */
    uint8_t released;  /* consecutive polls with every entry bit released */
    uint8_t pressed;   /* consecutive polls with an entry bit pressed */
    light_boot_pot_t hue_pot;
    light_boot_pot_t level_pot;
} light_boot_t;

/* Starts in ENTRY with setting as the current setting (the stored one, or the
 * default when none is stored). */
void light_boot_init(light_boot_t *lb, light_setting_t setting, const light_boot_config_t *cfg);

/* One poll. adc_block holds the 9 block averages in stock rank order, or is
 * NULL when no new block was published. Returns true once, on the poll that
 * leaves BOOT for NORMAL: store light_boot_setting() then. */
bool light_boot_tick(light_boot_t *lb, uint32_t image, const uint16_t *adc_block);

light_boot_state_t light_boot_state(const light_boot_t *lb);
light_setting_t light_boot_setting(const light_boot_t *lb);

#endif /* LIGHT_BOOT_H */

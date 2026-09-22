/* Bass/Filter boot decision (U3, KTD4, KD11).
 *
 * Pure logic, no CMSIS include (KTD3). firmware/src/boot.c reads the raw input
 * words from reset state and passes them here. This module only decides.
 */
#ifndef BOOT_DECISION_H
#define BOOT_DECISION_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    BOOT_SOURCE_UNKNOWN = 0, /* plan P1 unresolved: never jump */
    BOOT_SOURCE_GPIO = 1,    /* a direct GPIO line, sample = GPIOx->IDR */
    BOOT_SOURCE_EXPANDER = 2 /* a bit of the SPI1 expander, sample = raw 16-bit word, not inverted */
} boot_source_t;

typedef enum {
    BOOT_ACTIVE_LOW = 0,  /* pressed reads 0 (PC0-PC3, PB0, PB1, every expander bit) */
    BOOT_ACTIVE_HIGH = 1  /* pressed reads 1 (PC13) */
} boot_level_t;

typedef struct {
    boot_source_t source;
    uint8_t bit;               /* pin number (GPIO) or bit of the raw word (EXPANDER), 0-15 */
    boot_level_t active_level;
} boot_config_t;

typedef enum {
    BOOT_CONTINUE = 0,
    BOOT_JUMP = 1
} boot_decision_t;

/* Returns BOOT_JUMP only when every one of the `count` samples shows the
 * configured bit at its active level. Only bits 0-15 of each sample are used.
 *
 * Returns BOOT_CONTINUE when:
 *   - cfg or samples is NULL, count is 0, or cfg->bit > 15;
 *   - the source is BOOT_SOURCE_UNKNOWN;
 *   - any sample shows the bit inactive (debounce rule: all samples must agree);
 *   - the source is BOOT_SOURCE_EXPANDER and any sample is 0x0000, which is
 *     treated as a bus fault (KTD9: the buttons are active low, so 0xFFFF is
 *     the normal all-released word and 0x0000 would mean all 16 held at once).
 */
boot_decision_t boot_decide(const boot_config_t *cfg, const uint32_t *samples, size_t count);

#endif /* BOOT_DECISION_H */

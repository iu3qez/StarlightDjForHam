/* Button image and debounce (U7, KTD9, KTD13). Rules in debounce.h. */
#include "debounce.h"

#include <string.h>

#define BIT(n) (1u << (n))

/* Port pin numbers of the direct lines. */
#define PIN_PB0  0u
#define PIN_PB1  1u
#define PIN_PC0  0u
#define PIN_PC1  1u
#define PIN_PC2  2u
#define PIN_PC3  3u
#define PIN_PC13 13u

static bool pin_low(uint32_t idr, unsigned pin)
{
    return (idr & BIT(pin)) == 0u;
}

uint32_t debounce_build_image(uint16_t expander_raw, uint32_t gpiob_idr, uint32_t gpioc_idr)
{
    /* Same order and polarity as FUN_08007d80 (0x08007d86-0x08007e40). */
    uint32_t image = (uint32_t)(uint16_t)~expander_raw;

    if (!pin_low(gpioc_idr, PIN_PC13)) {
        image |= BIT(DEBOUNCE_BIT_PC13);
    }
    if (pin_low(gpioc_idr, PIN_PC2)) {
        image |= BIT(DEBOUNCE_BIT_PC2);
    }
    if (pin_low(gpiob_idr, PIN_PB1)) {
        image |= BIT(DEBOUNCE_BIT_PB1) | BIT(DEBOUNCE_BIT_PB1_DUP);
    }
    if (pin_low(gpioc_idr, PIN_PC0)) {
        image |= BIT(DEBOUNCE_BIT_PC0);
    }
    if (pin_low(gpioc_idr, PIN_PC3)) {
        image |= BIT(DEBOUNCE_BIT_PC3);
    }
    if (pin_low(gpioc_idr, PIN_PC1)) {
        image |= BIT(DEBOUNCE_BIT_PC1);
    }
    if (pin_low(gpiob_idr, PIN_PB0)) {
        image |= BIT(DEBOUNCE_BIT_PB0);
    }
    return image;
}

bool debounce_init(debounce_t *d, const debounce_config_t *cfg)
{
    memset(d, 0, sizeof *d);
    d->cfg = *cfg;
    d->cfg.enable_mask &= DEBOUNCE_IMAGE_MASK;

    const uint32_t both = BIT(DEBOUNCE_BIT_PB1) | BIT(DEBOUNCE_BIT_PB1_DUP);
    if ((d->cfg.enable_mask & both) == both) {
        d->cfg.enable_mask &= ~BIT(DEBOUNCE_BIT_PB1_DUP);
        return false;
    }
    return true;
}

/* Bits that are pressed, or have a change pending. */
static uint32_t busy_bits(const debounce_t *d)
{
    uint32_t busy = d->stable;
    for (unsigned b = 0; b < DEBOUNCE_BITS; b++) {
        if (d->count[b] != 0u) {
            busy |= BIT(b);
        }
    }
    return busy;
}

void debounce_set_active(debounce_t *d, bool active)
{
    if (active && !d->active) {
        d->suppressed = busy_bits(d);
    }
    d->active = active;
}

unsigned debounce_update(debounce_t *d, uint32_t image, debounce_event_t out[DEBOUNCE_BITS])
{
    image &= DEBOUNCE_IMAGE_MASK;

    /* Raw expander word 0x0000: ignore the whole poll. */
    if ((image & DEBOUNCE_EXPANDER_MASK) == DEBOUNCE_EXPANDER_MASK) {
        d->faults++;
        return 0;
    }

    if (!d->seeded) {
        d->stable = image;
        d->seeded = true;
        if (d->active) {
            d->suppressed = image;
        }
        return 0;
    }

    unsigned n = 0;
    for (unsigned b = 0; b < DEBOUNCE_BITS; b++) {
        const uint32_t m = BIT(b);
        if (((image ^ d->stable) & m) == 0u) {
            d->count[b] = 0; /* back at the debounced level, or never left it */
            continue;
        }
        /* The first poll showing the new level starts the count at 1, so the
         * level changes debounce_polls polls later. */
        if (d->count[b] <= d->cfg.debounce_polls) {
            d->count[b]++;
        }
        if (d->count[b] <= d->cfg.debounce_polls) {
            continue;
        }
        d->count[b] = 0;
        d->stable ^= m;
        const bool pressed = (d->stable & m) != 0u;

        if ((d->suppressed & m) != 0u) {
            continue; /* held at mount: silent until the release below clears it */
        }
        if (d->active && (d->cfg.enable_mask & m) != 0u) {
            out[n].bit = (uint8_t)b;
            out[n].pressed = pressed;
            n++;
        }
    }

    /* A suppressed bit is released once it is debounced released with no
     * change pending. */
    d->suppressed &= busy_bits(d);
    return n;
}

uint32_t debounce_state(const debounce_t *d)
{
    return d->stable;
}

/* Button image and debounce (U7, KTD9, KTD13, R12).
 *
 * Pure module (KTD3): no CMSIS include. firmware/src/buttons.c reads the
 * registers and passes the raw values in; the caller turns the events into
 * notes through midi_queue.
 *
 * Image layout: the 24-bit stock image built by FUN_08007d80 in the stock
 * firmware (docs/hardware.md, "Buttons"). A set bit means pressed.
 *
 *   bits 0-15   expander word from SPI1, inverted (raw bit clear = pressed)
 *   bit 16      PC1, active low
 *   bit 17      PC0, active low
 *   bit 18      PB1, active low
 *   bit 19      PC13, active high
 *   bit 20      PB0, active low
 *   bit 21      PC3, active low
 *   bit 22      PB1 again, the stock image sets both 18 and 22 (KTD6)
 *   bit 23      PC2, active low
 *
 * Debounce rules (KTD9):
 *   - Symmetric per bit: a new level becomes the debounced level once it has
 *     been read on every poll for debounce_polls polls after the first poll
 *     that showed it. With 1 ms polls and debounce_polls = 20, an event comes
 *     20 ms after the input settles. A poll that shows the old level again
 *     restarts the count.
 *   - A raw expander word of 0x0000 (all 16 pressed at once) is a bus fault.
 *     The whole poll is ignored: no event, no change to any bit or count.
 *     0xFFFF is the normal all-released word.
 *   - The first valid poll after debounce_init() seeds the debounced state
 *     without events, so a button held at power-up emits nothing then.
 *   - Mount gate (KTD13): while inactive, the state is tracked and no event is
 *     emitted. On the transition to active, every bit that is pressed, or is
 *     changing, is suppressed: it emits nothing until its debounced level is
 *     released with no change pending. After that it behaves normally.
 *   - Only bits set in enable_mask emit. Bit 22 duplicates bit 18, so at most
 *     one of them may be enabled.
 *
 * Single context: every function runs in the main loop only (KTD14).
 */
#ifndef DEBOUNCE_H
#define DEBOUNCE_H

#include <stdbool.h>
#include <stdint.h>

#define DEBOUNCE_BITS       24u
#define DEBOUNCE_IMAGE_MASK 0x00FFFFFFu

/* Stock image bit numbers for the direct GPIO lines. */
#define DEBOUNCE_BIT_PC1  16u
#define DEBOUNCE_BIT_PC0  17u
#define DEBOUNCE_BIT_PB1  18u
#define DEBOUNCE_BIT_PC13 19u
#define DEBOUNCE_BIT_PB0  20u
#define DEBOUNCE_BIT_PC3  21u
#define DEBOUNCE_BIT_PB1_DUP 22u
#define DEBOUNCE_BIT_PC2  23u

/* Image bits 0-15 all set: raw expander word 0x0000, a bus fault. */
#define DEBOUNCE_EXPANDER_MASK 0x0000FFFFu

/* True when image bits 0-15 are all set: raw expander word 0x0000, which
 * buttons_read_expander() returns on a timeout. Bits above 15 are ignored.
 * Used by debounce_update() and by light_boot.c. */
static inline bool debounce_bus_fault(uint32_t image)
{
    return (image & DEBOUNCE_EXPANDER_MASK) == DEBOUNCE_EXPANDER_MASK;
}

typedef struct {
    uint32_t enable_mask;   /* image bits that emit events */
    uint8_t debounce_polls; /* polls a new level must hold, 20 at 1 ms (KTD9) */
} debounce_config_t;

typedef struct {
    uint8_t bit;  /* stock image bit 0-23 */
    bool pressed; /* true at press (note on), false at release (note off) */
} debounce_event_t;

typedef struct {
    debounce_config_t cfg;
    uint32_t stable;     /* debounced level, set bit = pressed */
    uint32_t suppressed; /* bits held at mount, silent until released */
    uint8_t count[DEBOUNCE_BITS];
    bool seeded;
    bool active;
    uint32_t faults; /* polls ignored as bus faults, for diagnostics */
} debounce_t;

/* Builds the 24-bit stock image from the raw expander word (before the stock
 * inversion) and the GPIOB and GPIOC input data registers. */
uint32_t debounce_build_image(uint16_t expander_raw, uint32_t gpiob_idr, uint32_t gpioc_idr);

/* Starts unseeded and inactive. Returns false, and disables bit 22, if the
 * configuration enables both bit 18 and bit 22. Bits above 23 are dropped. */
bool debounce_init(debounce_t *d, const debounce_config_t *cfg);

/* Mount gate: true while mounted and not suspended (KTD13). */
void debounce_set_active(debounce_t *d, bool active);

/* One poll with an image from debounce_build_image(). A raw expander word of
 * 0x0000 shows as image bits 0-15 all set, and the poll is then ignored.
 * Writes up to DEBOUNCE_BITS events in ascending bit order to out and returns
 * how many. */
unsigned debounce_update(debounce_t *d, uint32_t image, debounce_event_t out[DEBOUNCE_BITS]);

/* Debounced level, set bit = pressed. */
uint32_t debounce_state(const debounce_t *d);

#endif /* DEBOUNCE_H */

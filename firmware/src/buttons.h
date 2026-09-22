/* Button acquisition: SPI1 input expander and 7 direct GPIO lines (U7, KTD9).
 *
 * Driver only: moves bytes between registers and firmware/lib/debounce.
 * Main loop context only (KTD14). Call after clock_init(): SCK is PCLK2 / 16,
 * 2.625 MHz at PCLK2 = 42 MHz.
 */
#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdint.h>

/* GPIO for the direct lines, PB8 chip select, PB3/PB4/PB5 on SPI1, SPI1 as in
 * the stock FUN_080074a0, then the stock init transaction once. */
void buttons_init(void);

/* One stock expander transaction. Returns the raw 16-bit button word, before
 * the stock inversion; 0xFFFF is all released. A transfer that times out
 * returns 0x0000, which debounce treats as a bus fault. */
uint16_t buttons_read_expander(void);

/* One 1 ms poll: expander read plus GPIOB and GPIOC, as the 24-bit stock image
 * from debounce_build_image(). */
uint32_t buttons_poll(void);

#endif /* BUTTONS_H */

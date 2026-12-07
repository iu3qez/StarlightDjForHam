/* Flash sector 3 (0x0800C000, 16 KB): the night light setting region.
 *
 * The linker script reserves the sector as SETTINGS and caps the program image
 * below it at 48 KB, so code never lands there. dfu-util -D erases only the
 * pages an image covers, unless :mass-erase is given (dfu-util src/dfuse.c,
 * dfuse_dnload_element(), read in the source, not tested on this console), so
 * reflashing this firmware keeps the setting.
 *
 * Erase and program follow RM0368 section 3 (Embedded Flash memory interface):
 * unlock with the two keys, 32-bit parallelism (PSIZE = 10, needs 2.7-3.6 V),
 * wait on BSY, check the SR error flags, lock again. After every erase and
 * program the data cache is reset, because cached lines of the sector would
 * still show the old bytes. The CPU stalls on flash fetches while an
 * operation runs, for the whole sector erase (duration not measured here).
 *
 * Main loop only.
 */
#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include "light_store.h"

/* Fills s with the sector 3 region and the erase and program operations. */
void flash_store_init(light_store_t *s);

#endif /* FLASH_STORE_H */

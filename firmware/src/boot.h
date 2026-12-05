/* Reset-state Bass/Filter check and jump to the ST ROM DFU bootloader (U3). */
#ifndef BOOT_H
#define BOOT_H

#include <stdint.h>

/* 1 when the image carries a working Bass/Filter DFU check, 0 otherwise
 * (BASS_FILTER_SOURCE unknown, or the expander read still a stub). An image with
 * 0 must not be flashed. Kept in the ELF so the build can read it with nm. */
extern const uint32_t starlight_dfu_check_configured;

/* Call first in main(), before any clock or peripheral init. Returns when
 * Bass/Filter is not held. Does not return when it is held. */
void boot_check_dfu(void);

#endif /* BOOT_H */

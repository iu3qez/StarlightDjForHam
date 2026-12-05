/* Board configuration for the DJControl Starlight, board (C) 2022 DJC STARLIGHT.
 *
 * Included by firmware/src only. firmware/lib modules take configuration structs
 * instead (KTD3, KTD14).
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/* ---------------------------------------------------------------------------
 * Bass/Filter, the DFU entry button (R2, KD11, KTD4)
 *
 * UNRESOLVED: plan P1 in
 * docs/plans/2026-09-22-2235-feat-step1-midi-message-set-plan.md, "Risks &
 * Dependencies". No file yet names the input that carries Bass/Filter. The
 * candidates, from docs/hardware.md "Buttons" and "Pin map":
 *
 *   direct GPIO   pull     active   stock image bit
 *   PC1           up       low      byte 2 bit 0
 *   PC0           up       low      byte 2 bit 1
 *   PC13          none     high     byte 2 bit 3 (external pull fitted)
 *   PB0           up       low      byte 2 bit 4
 *   PC3           up       low      byte 2 bit 5
 *   PB1           up       low      byte 2 bits 2 and 6
 *   PC2           up       low      byte 2 bit 7
 *   SPI1 expander bit 0-15, active low, raw word read on PB3/PB4/PB5, CS PB8
 *
 * While BASS_FILTER_SOURCE is BASS_FILTER_SOURCE_UNKNOWN the boot check is
 * compiled out and boot.c sets starlight_dfu_check_configured = 0. An image
 * built that way cannot reach DFU from the button: do not flash it. Recovery
 * would need SWD on J_DEBUG or BOOT0 (pin 60, case open).
 *
 * Finding of 2026-12-05, docs/hardware.md "How Bass/Filter at plug-in reaches
 * DFU": the stock firmware never reads a button to enter DFU. Its only jump to
 * the ROM bootloader follows a USB vendor request and a software reset
 * (RCC_FLAG_SFTRST). Bass/Filter + plug therefore most likely drives BOOT0
 * (pin 60) directly, which would make DFU recovery independent of this
 * firmware and this boot check unnecessary. Inferred, not measured: keep the
 * check and the DO-NOT-FLASH gate until pin 60 has been measured.
 *
 * To configure after P1, set BASS_FILTER_SOURCE and the matching block below.
 * The values can also be given with -D on the compiler command line.
 * ------------------------------------------------------------------------- */

#define BASS_FILTER_SOURCE_UNKNOWN  0
#define BASS_FILTER_SOURCE_GPIO     1
#define BASS_FILTER_SOURCE_EXPANDER 2

#ifndef BASS_FILTER_SOURCE
#define BASS_FILTER_SOURCE BASS_FILTER_SOURCE_UNKNOWN
#endif

/* Active level: 0 = pressed reads low, 1 = pressed reads high.
 * Same encoding as boot_level_t in firmware/lib/boot_decision.h. */
#define BASS_FILTER_ACTIVE_LOW  0
#define BASS_FILTER_ACTIVE_HIGH 1

/* GPIOx_PUPDR encoding. */
#define BASS_FILTER_PULL_NONE 0
#define BASS_FILTER_PULL_UP   1
#define BASS_FILTER_PULL_DOWN 2

#if BASS_FILTER_SOURCE == BASS_FILTER_SOURCE_GPIO
/* Port index: 0 = GPIOA, 1 = GPIOB, 2 = GPIOC. It is also the GPIOxEN bit in
 * RCC_AHB1ENR. Example for PC1: port 2, pin 1, pull up, active low. */
#ifndef BASS_FILTER_GPIO_PORT
#error "BASS_FILTER_SOURCE is GPIO: define BASS_FILTER_GPIO_PORT (0 = A, 1 = B, 2 = C)"
#endif
#ifndef BASS_FILTER_GPIO_PIN
#error "BASS_FILTER_SOURCE is GPIO: define BASS_FILTER_GPIO_PIN (0-15)"
#endif
#ifndef BASS_FILTER_GPIO_PULL
#error "BASS_FILTER_SOURCE is GPIO: define BASS_FILTER_GPIO_PULL"
#endif
#ifndef BASS_FILTER_ACTIVE_LEVEL
#error "BASS_FILTER_SOURCE is GPIO: define BASS_FILTER_ACTIVE_LEVEL"
#endif

#elif BASS_FILTER_SOURCE == BASS_FILTER_SOURCE_EXPANDER
/* Bit position in the raw 16-bit SPI1 word, before the stock inversion. The
 * stock image bytes 0 and 1 are the inverted word, so the bit number is the
 * same in both. Every expander input is active low (KTD9). */
#ifndef BASS_FILTER_EXPANDER_BIT
#error "BASS_FILTER_SOURCE is EXPANDER: define BASS_FILTER_EXPANDER_BIT (0-15)"
#endif
#ifndef BASS_FILTER_ACTIVE_LEVEL
#define BASS_FILTER_ACTIVE_LEVEL BASS_FILTER_ACTIVE_LOW
#endif

#elif BASS_FILTER_SOURCE != BASS_FILTER_SOURCE_UNKNOWN
#error "BASS_FILTER_SOURCE must be UNKNOWN, GPIO or EXPANDER"
#endif

/* ---------------------------------------------------------------------------
 * Clock tree (docs/hardware.md "Clock tree", verified on the stock firmware)
 * ------------------------------------------------------------------------- */
#define BOARD_HSE_HZ     8000000u
#define BOARD_SYSCLK_HZ  84000000u
#define BOARD_PCLK1_HZ   21000000u  /* APB1 = SYSCLK / 4 */
#define BOARD_PCLK2_HZ   42000000u  /* APB2 = SYSCLK / 2 */
#define BOARD_TIMCLK1_HZ 42000000u  /* APB1 timers: 2 x PCLK1, APB1 prescaler is not 1 */

#endif /* BOARD_CONFIG_H */

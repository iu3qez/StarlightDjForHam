/* Board configuration for the DJControl Starlight, board (C) 2022 DJC STARLIGHT.
 *
 * Included by firmware/src only. firmware/lib modules take configuration structs
 * instead (KTD3, KTD14).
 */
#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

/* ---------------------------------------------------------------------------
 * DFU entry: none in this firmware (R2, KD11, plan P1)
 *
 * Bass/Filter + plug reaches the ST ROM DFU bootloader in hardware, through
 * BOOT0 (pin 60), with BOOT1 (PB2) low. Verified 2026-12-06 by test: with this
 * firmware in flash, which has no DFU code, Bass/Filter + plug enumerated as
 * 0483:df11. See docs/hardware.md "How Bass/Filter at plug-in reaches DFU".
 * Recovery therefore does not depend on what is in flash.
 * ------------------------------------------------------------------------- */

/* ---------------------------------------------------------------------------
 * Clock tree (docs/hardware.md "Clock tree", verified on the stock firmware)
 * ------------------------------------------------------------------------- */
#define BOARD_HSE_HZ     8000000u
#define BOARD_SYSCLK_HZ  84000000u
#define BOARD_PCLK1_HZ   21000000u  /* APB1 = SYSCLK / 4 */
#define BOARD_PCLK2_HZ   42000000u  /* APB2 = SYSCLK / 2 */
#define BOARD_TIMCLK1_HZ 42000000u  /* APB1 timers: 2 x PCLK1, APB1 prescaler is not 1 */

#endif /* BOARD_CONFIG_H */

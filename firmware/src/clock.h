/* System clock, TIM5 microsecond timestamp and SysTick millisecond tick (U3, KTD14). */
#ifndef CLOCK_H
#define CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/* SYSCLK 84 MHz from the 8 MHz HSE through the PLL (M8 N336 P4 Q7), AHB 84 MHz,
 * APB1 21 MHz, APB2 42 MHz, USB 48 MHz. Then starts TIM5 at 1 MHz and SysTick
 * at 1 ms. Returns false if HSE or the PLL did not start, the FLASH_ACR
 * latency did not read back as 2 wait states, or SYSCLK did not report the
 * switch to the PLL: the core then stays on (or returns to) the 16 MHz HSI,
 * TIM5 and SysTick are not started, and USB cannot work. */
bool clock_init(void);

/* TIM5 counter, 1 us per count, wraps every 2^32 us (about 71.6 minutes).
 * Compare timestamps with unsigned subtraction: (uint32_t)(now - then). */
uint32_t clock_micros(void);

/* Milliseconds since clock_init(), incremented by SysTick. */
uint32_t clock_millis(void);

/* True once per SysTick interrupt, then cleared. If the caller is more than
 * 1 ms late, the missed ticks coalesce into one: clock_millis() gives the
 * real elapsed time. */
bool clock_tick_take(void);

#endif /* CLOCK_H */

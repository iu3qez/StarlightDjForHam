/* Firmware entry point. U3 sets the boot order. U11 extends it (KTD13 idle pin
 * states, USB, ADC, EXTI, SPI, interrupt priorities, per-tick work). */
#include <stdbool.h>

#include "boot.h"
#include "clock.h"

int main(void)
{
    /* 1. Bass/Filter check from reset state, on the 16 MHz HSI (KTD4, KD11).
     *    Does not return when the button is held: the ROM DFU bootloader runs. */
    boot_check_dfu();

    /* 2. 84 MHz from the HSE, TIM5 at 1 MHz, SysTick at 1 ms (KTD14).
     *    If the HSE fails the core stays on HSI. U11 decides what to do then. */
    (void)clock_init();

    for (;;) {
        if (clock_tick_take()) {
            /* 1 ms work, added by U11. */
        }
    }
}

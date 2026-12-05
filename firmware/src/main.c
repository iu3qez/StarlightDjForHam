/* Firmware entry point (U3, U11). Init order and main loop per KTD13, KTD14.
 *
 * main.c reads the hardware and passes plain values to firmware/lib/app.c,
 * which holds every decision. The queue drain runs in usb_poll().
 */
#include <stdbool.h>
#include <stdint.h>

#include "adc.h"
#include "app.h"
#include "boot.h"
#include "buttons.h"
#include "clock.h"
#include "jog_exti.h"
#include "stm32f4xx.h"
#include "usb.h"

/* Interrupt priorities, KTD14, highest first: jog EXTI, DMA2 stream 0 and the
 * ADC overrun interrupt, OTG_FS, SysTick. Each driver sets its own priority;
 * these checks keep the order. SysTick_Config() gives SysTick the lowest
 * level, (1 << __NVIC_PRIO_BITS) - 1. No code changes PRIGROUP, so all 4
 * priority bits are preemption bits. */
_Static_assert(JOG_EXTI_IRQ_PRIORITY < ADC_IRQ_PRIORITY, "jog EXTI above DMA2/ADC (KTD14)");
_Static_assert(ADC_IRQ_PRIORITY < USB_OTG_FS_IRQ_PRIORITY, "DMA2/ADC above OTG_FS (KTD14)");
_Static_assert(USB_OTG_FS_IRQ_PRIORITY < (1u << __NVIC_PRIO_BITS) - 1u,
               "OTG_FS above SysTick (KTD14)");

_Static_assert(ADC_RANK_COUNT == POT_FILTER_RANK_COUNT, "one pot filter rank per ADC rank");
_Static_assert(JOG_EXTI_WHEEL_COUNT == APP_JOG_COUNT, "one jog state per EXTI wheel");
_Static_assert(JOG_EXTI_WHEEL_A == MIDI_QUEUE_JOG_A && JOG_EXTI_WHEEL_B == MIDI_QUEUE_JOG_B,
               "jog indices agree between jog_exti and midi_queue");

static app_t app;

/* MODER 01 (output), push-pull, low speed, no pull, driven low. BSRR first,
 * so the pin is low from the moment it becomes an output. */
static void pin_output_low(GPIO_TypeDef *port, unsigned pin)
{
    port->BSRR = 1u << (pin + 16u);
    port->OTYPER &= ~(1u << pin);
    port->OSPEEDR &= ~(3u << (2u * pin));
    port->PUPDR &= ~(3u << (2u * pin));
    port->MODER = (port->MODER & ~(3u << (2u * pin))) | (1u << (2u * pin));
}

/* KTD13 idle pin states: TIM1 and TIM3 are not started, so the LED pins
 * (LED0 PA8-PA10, LED1 PC7-PC9) are plain outputs driven low and the RGB base
 * stays dark. The codec control line PB2 is driven low as on the stock
 * firmware (docs/hardware.md, pin map). */
static void idle_pins_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;

    for (unsigned pin = 8u; pin <= 10u; pin++) {
        pin_output_low(GPIOA, pin);
    }
    for (unsigned pin = 7u; pin <= 9u; pin++) {
        pin_output_low(GPIOC, pin);
    }
    pin_output_low(GPIOB, 2u);
}

int main(void)
{
    /* 1. Bass/Filter check from reset state, on the 16 MHz HSI (KTD4, KD11).
     *    Does not return when the button is held: the ROM DFU bootloader runs. */
    boot_check_dfu();

    /* 2. 84 MHz from the HSE, TIM5 at 1 MHz, SysTick at 1 ms (KTD14). */
    const bool clock_ok = clock_init();

    /* 3. Idle pin states (KTD13), on either clock. */
    idle_pins_init();

    if (!clock_ok) {
        /* clock_init() failed (HSE, PLL, flash wait states or the SYSCLK
         * switch timed out): the core is on the HSI, TIM5 and SysTick are not
         * running and OTG_FS has no 48 MHz clock, so nothing below can work
         * (adc_init() also waits on TIM5). Stay here with the LEDs dark. A
         * replug with Bass/Filter held still reaches DFU, because the boot
         * check above runs before the clock init. */
        for (;;) {
        }
    }

    /* 4. USB MIDI device (U4). The queue starts inactive and opens at mount. */
    midi_queue_config_t queue_cfg;
    app_queue_config(&queue_cfg);
    (void)usb_init(&queue_cfg);
    (void)app_init(&app, usb_midi_queue());

    /* 5. Inputs: ADC1 + DMA2 (U6), jog EXTI (U5), SPI1 expander and GPIO (U7).
     *    Each sets its NVIC priority, checked above. */
    adc_init();
    jog_exti_init();
    buttons_init();

    uint32_t adc_seen = 0u;
    uint16_t adc_block[ADC_RANK_COUNT];

    for (;;) {
        /* tud_task, discard of incoming MIDI and queue drain, every pass
         * (KTD14). The mount and suspend callbacks run inside it. */
        usb_poll();

        /* Mount gate for the pot filter and debounce, following the queue
         * gate set by the USB callbacks (KTD13). */
        app_set_active(&app, usb_active());

        if (clock_tick_take()) {
            app_inputs_t in = {0};

            /* Read the clock before draining, as jog_exti_drain() asks. */
            const uint32_t now_us = clock_micros();
            for (unsigned w = 0; w < JOG_EXTI_WHEEL_COUNT; w++) {
                in.jog_messages[w] =
                    jog_exti_drain(w, app_jog_filter(&app, w), app_jog_accel(&app, w), now_us);
            }

            if (adc_block_seq() != adc_seen) {
                adc_seen = adc_block_read(adc_block);
                in.adc_block = adc_block;
            }

            in.button_image = buttons_poll();

            /* midi_queue_tick (per-jog budget), then notes, CCs and jog steps. */
            app_tick(&app, &in);
        }
    }
}

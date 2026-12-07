/* Firmware entry point (U3, U11). Init order and main loop per KTD13, KTD14.
 *
 * main.c reads the hardware and passes plain values to firmware/lib/app.c and
 * firmware/lib/light_boot.c, which hold every decision. The queue drain runs
 * in usb_poll().
 *
 * Jog touch: a hand on a jog top makes that jog tune faster. The touch
 * windows run on every pass, also outside normal operation, so the touch
 * baseline is learnt by the time MIDI starts: touch_cycle says when a window
 * opens or closes, touch_sense drives PC14 and counts the edges, touch.c
 * decides, app_set_jog_touch() passes the result to the jog's acceleration.
 *
 * Night light: the RGB base shows the stored setting (or dim white when none
 * is stored) while the host has the device mounted and the bus awake, and is
 * dark otherwise. A button held at plug-in enters boot mode, where app stays
 * inactive so no MIDI is sent, two pots set hue and level, and the same button
 * pressed again stores the setting and continues as a normal MIDI controller.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adc.h"
#include "app.h"
#include "buttons.h"
#include "clock.h"
#include "flash_store.h"
#include "jog_exti.h"
#include "led_pwm.h"
#include "light.h"
#include "light_boot.h"
#include "light_store.h"
#include "stm32f4xx.h"
#include "touch.h"
#include "touch_cycle.h"
#include "touch_sense.h"
#include "usb.h"

/* Interrupt priorities, KTD14, highest first: jog EXTI, DMA2 stream 0 and the
 * ADC overrun interrupt, OTG_FS, SysTick. Each driver sets its own priority;
 * these checks keep the order. SysTick_Config() gives SysTick the lowest
 * level, (1 << __NVIC_PRIO_BITS) - 1. No code changes PRIGROUP, so all 4
 * priority bits are preemption bits. */
_Static_assert(JOG_EXTI_IRQ_PRIORITY < ADC_IRQ_PRIORITY, "jog EXTI above DMA2/ADC (KTD14)");
_Static_assert(ADC_IRQ_PRIORITY < USB_OTG_FS_IRQ_PRIORITY, "DMA2/ADC above OTG_FS (KTD14)");
/* TIM4 counts jog A touch edges: below the jog phases, above OTG_FS, so USB
 * handling cannot delay it past a missed capture. */
_Static_assert(JOG_EXTI_IRQ_PRIORITY < TOUCH_SENSE_TIM_IRQ_PRIORITY, "jog EXTI above touch TIM4");
_Static_assert(TOUCH_SENSE_TIM_IRQ_PRIORITY < USB_OTG_FS_IRQ_PRIORITY, "touch TIM4 above OTG_FS");
_Static_assert(USB_OTG_FS_IRQ_PRIORITY < (1u << __NVIC_PRIO_BITS) - 1u,
               "OTG_FS above SysTick (KTD14)");

_Static_assert(ADC_RANK_COUNT == POT_FILTER_RANK_COUNT, "one pot filter rank per ADC rank");
_Static_assert(JOG_EXTI_WHEEL_COUNT == APP_JOG_COUNT, "one jog state per EXTI wheel");
_Static_assert(JOG_EXTI_WHEEL_A == MIDI_QUEUE_JOG_A && JOG_EXTI_WHEEL_B == MIDI_QUEUE_JOG_B,
               "jog indices agree between jog_exti and midi_queue");

static app_t app;
static light_boot_t light;
static light_store_t store;
static touch_wheel_t touch[JOG_EXTI_WHEEL_COUNT];
static touch_cycle_t touch_window;

/* One touch window step when due: on close, the counts go through the touch
 * rule and the result to the jogs. A pad with no edge in a window (drive or
 * oscillator not running) counts as untouched: touch_update() reads a count
 * of 0 as a hand once a baseline exists. */
static void touch_poll(void)
{
    switch (touch_cycle_poll(&touch_window, clock_micros())) {
    case TOUCH_CYCLE_OPEN:
        touch_sense_open();
        break;
    case TOUCH_CYCLE_CLOSE: {
        uint16_t count[JOG_EXTI_WHEEL_COUNT];
        touch_sense_close(count);
        for (unsigned w = 0; w < JOG_EXTI_WHEEL_COUNT; w++) {
            const bool touched = touch_update(&touch[w], count[w]);
            const bool pad_silent = count[w] == 0u;
            app_set_jog_touch(&app, w, touched && !pad_silent);
        }
        break;
    }
    case TOUCH_CYCLE_NONE:
    default:
        break;
    }
}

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

/* Idle pin states: the LED pins (LED0 PA8-PA10, LED1 PC7-PC9) are plain
 * outputs driven low, so the RGB base is dark until led_pwm_init() hands them
 * to TIM1 and TIM3, and stays dark if the clock fails. The codec control line
 * PB2 is driven low as on the stock firmware (docs/hardware.md, pin map). */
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
    /* 1. 84 MHz from the HSE, TIM5 at 1 MHz, SysTick at 1 ms (KTD14). */
    const bool clock_ok = clock_init();

    /* 2. Idle pin states (KTD13), on either clock. */
    idle_pins_init();

    if (!clock_ok) {
        /* clock_init() failed (HSE, PLL, flash wait states or the SYSCLK
         * switch timed out): the core is on the HSI, TIM5 and SysTick are not
         * running and OTG_FS has no 48 MHz clock, so nothing below can work
         * (adc_init() also waits on TIM5). Stay here with the LEDs dark. A
         * replug with Bass/Filter held still reaches DFU, because that path
         * is BOOT0 in hardware and runs no code from flash. */
        for (;;) {
        }
    }

    /* 3. RGB base PWM at duty 0, then the stored night light setting, or dim
     *    white when none is stored, and boot mode starting its entry window. */
    led_pwm_init();
    flash_store_init(&store);
    light_setting_t setting = {LIGHT_DEFAULT_HUE, LIGHT_DEFAULT_LEVEL};
    (void)light_store_load(&store, &setting);
    light_boot_config_t light_cfg;
    app_light_config(&light_cfg);
    light_boot_init(&light, setting, &light_cfg);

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

    /* 6. Jog touch: PC14 drive, TIM4 for jog A, EXTI14 for jog B (after
     *    jog_exti_init(), which enables the shared EXTI15_10 vector). */
    for (unsigned w = 0; w < JOG_EXTI_WHEEL_COUNT; w++) {
        touch_init(&touch[w]);
    }
    touch_sense_init();
    touch_cycle_init(&touch_window, clock_micros());

    uint32_t adc_seen = 0u;
    uint16_t adc_block[ADC_RANK_COUNT];
    light_rgb_t shown = {0u, 0u, 0u};

    for (;;) {
        /* tud_task, discard of incoming MIDI and queue drain, every pass
         * (KTD14). The mount and suspend callbacks run inside it. */
        usb_poll();

        touch_poll();

        /* Mount gate for the pot filter and debounce, following the queue
         * gate set by the USB callbacks (KTD13). Outside normal operation app
         * stays inactive: debounce still tracks the buttons, so a button held
         * from boot mode is silent until released. */
        const bool usb_on = usb_active();
        const bool normal = light_boot_state(&light) == LIGHT_BOOT_NORMAL;
        app_set_active(&app, usb_on && normal);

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

            const bool store_now = light_boot_tick(&light, in.button_image, in.adc_block);

            /* midi_queue_tick (per-jog budget), then notes, CCs and jog steps.
             * Outside normal operation app is inactive and sends nothing:
             * pots and jogs are dropped, buttons only tracked. */
            app_tick(&app, &in);

            /* Leaving boot mode: store once. A failed store keeps the new
             * light until unplug; the previous record still loads next time. */
            if (store_now) {
                (void)light_store_append(&store, light_boot_setting(&light));
            }
        }

        /* Light on while mounted and awake (the USB suspend current limit is
         * 2.5 mA), written only on change. */
        const light_rgb_t want = usb_on ? light_rgb(light_boot_setting(&light))
                                        : (light_rgb_t){0u, 0u, 0u};
        if (want.red != shown.red || want.green != shown.green || want.blue != shown.blue) {
            led_pwm_set(want.red, want.green, want.blue);
            shown = want;
        }
    }
}

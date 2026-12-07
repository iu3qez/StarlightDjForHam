/* Jog touch test build: reproduces the stock touch measurement and lights the
 * RGB base from the result. Not an operating firmware: no pots, jogs, buttons
 * or night light. Measurement cycle and decision rule: docs/hardware.md, "Jog
 * touch sensing", and firmware/lib/touch.h.
 *
 * Cycle, as the stock firmware: PC14 high opens a 5.074 ms window, EXTI9 (PB9,
 * jog A) and EXTI14 (PB14, jog B) count rising edges, PC14 low closes it, the
 * counts go through touch_update(), the next window opens. The stock low time
 * between windows is the main-loop wake latency, not a fixed value; here it is
 * WINDOW_GAP_US, which is a guess.
 *
 * LEDs, zone 0 (LED0) for jog A and zone 1 (LED1) for jog B. Which zone sits
 * under which wheel is presumed, not verified:
 *   red    touched
 *   green  edges counted, not touched (dim)
 *   blue   no edge in the window: the pad oscillator is not running (dim)
 *
 * MIDI: every REPORT_WINDOWS windows, one SysEx per wheel,
 *   F0 7D 54 <wheel> <count:3> <base:3> <touched> F7
 * with count and base as 16-bit values in three 7-bit groups, MSB first.
 * The device enumerates with the operating descriptors ("StarlightDjForHam").
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "clock.h"
#include "gpio_pin.h"
#include "led_pwm.h"
#include "light.h"
#include "stm32f4xx.h"
#include "touch.h"
#include "tusb.h"
#include "usb.h"

#define WINDOW_US      5074u /* 10 x 507.4 us TIM2 periods in the stock firmware */
#define WINDOW_GAP_US  100u
#define REPORT_WINDOWS 20u   /* about 0.1 s */

/* Below OTG_FS (2) so USB keeps running if the edge rate is higher than
 * expected, above SysTick (15). */
#define TOUCH_EXTI_IRQ_PRIORITY 3u
_Static_assert(TOUCH_EXTI_IRQ_PRIORITY > USB_OTG_FS_IRQ_PRIORITY, "touch EXTI below OTG_FS");

#define PIN_DRIVE 14u /* PC14 */
#define PIN_TOUCH_A 9u  /* PB9 */
#define PIN_TOUCH_B 14u /* PB14 */

#define DUTY_TOUCH 2048u
#define DUTY_DIM   200u
_Static_assert(DUTY_TOUCH <= LIGHT_PWM_TOP, "duty within the PWM period");

static volatile uint16_t edges[2];

void EXTI9_5_IRQHandler(void)
{
    if ((EXTI->PR & EXTI_PR_PR9) != 0u) {
        EXTI->PR = EXTI_PR_PR9;
        edges[0]++;
    }
}

void EXTI15_10_IRQHandler(void)
{
    if ((EXTI->PR & EXTI_PR_PR14) != 0u) {
        EXTI->PR = EXTI_PR_PR14;
        edges[1]++;
    }
}

static void pin_output_low(GPIO_TypeDef *port, unsigned pin)
{
    port->BSRR = 1u << (pin + 16u);
    gpio_pin_mode(port, pin, PIN_MODE_OUT, PIN_PULL_NONE);
}

static void drive(bool high)
{
    GPIOC->BSRR = high ? (1u << PIN_DRIVE) : (1u << (PIN_DRIVE + 16u));
}

/* PB9 and PB14 inputs without pull, as the stock firmware. Rising edge only
 * (stock EXTI_Init at 0x080038DC, trigger 0x08). */
static void touch_inputs_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;

    gpio_pin_mode(GPIOB, PIN_TOUCH_A, PIN_MODE_INPUT, PIN_PULL_NONE);
    gpio_pin_mode(GPIOB, PIN_TOUCH_B, PIN_MODE_INPUT, PIN_PULL_NONE);

    SYSCFG->EXTICR[2] = (SYSCFG->EXTICR[2] & ~SYSCFG_EXTICR3_EXTI9_Msk) | SYSCFG_EXTICR3_EXTI9_PB;
    SYSCFG->EXTICR[3] = (SYSCFG->EXTICR[3] & ~SYSCFG_EXTICR4_EXTI14_Msk) | SYSCFG_EXTICR4_EXTI14_PB;

    const uint32_t lines = EXTI_IMR_MR9 | EXTI_IMR_MR14;
    EXTI->RTSR |= lines;
    EXTI->FTSR &= ~lines;
    EXTI->EMR &= ~lines;
    EXTI->PR = lines;
    EXTI->IMR |= lines;

    NVIC_SetPriority(EXTI9_5_IRQn, TOUCH_EXTI_IRQ_PRIORITY);
    NVIC_SetPriority(EXTI15_10_IRQn, TOUCH_EXTI_IRQ_PRIORITY);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_EnableIRQ(EXTI15_10_IRQn);
}

/* Copies and zeroes both counters with interrupts masked, so no edge is
 * counted in neither window. */
static void take_edges(uint16_t out[2])
{
    __disable_irq();
    out[0] = edges[0];
    out[1] = edges[1];
    edges[0] = 0u;
    edges[1] = 0u;
    __enable_irq();
}

static void pack_u16(uint16_t v, uint8_t *b)
{
    b[0] = (uint8_t)((v >> 14) & 0x03u);
    b[1] = (uint8_t)((v >> 7) & 0x7Fu);
    b[2] = (uint8_t)(v & 0x7Fu);
}

static void report(unsigned wheel, uint16_t count, const touch_wheel_t *w)
{
    if (!tud_midi_mounted()) {
        return;
    }
    uint8_t msg[12] = {0xF0u, 0x7Du, 0x54u, (uint8_t)wheel};
    pack_u16(count, &msg[4]);
    pack_u16(w->base, &msg[7]);
    msg[10] = w->touched ? 1u : 0u;
    msg[11] = 0xF7u;
    (void)tud_midi_stream_write(0, msg, sizeof msg);
}

static void show(unsigned wheel, uint16_t count, bool touched)
{
    if (touched) {
        led_pwm_set_zone(wheel, DUTY_TOUCH, 0u, 0u);
    } else if (count == 0u) {
        led_pwm_set_zone(wheel, 0u, 0u, DUTY_DIM);
    } else {
        led_pwm_set_zone(wheel, 0u, DUTY_DIM, 0u);
    }
}

int main(void)
{
    if (!clock_init()) {
        for (;;) {
        }
    }

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;
    /* LED pins low before led_pwm_init() takes them, PB2 (codec control) low
     * as in the operating build, PC14 low until the first window. */
    for (unsigned pin = 8u; pin <= 10u; pin++) {
        pin_output_low(GPIOA, pin);
    }
    for (unsigned pin = 7u; pin <= 9u; pin++) {
        pin_output_low(GPIOC, pin);
    }
    pin_output_low(GPIOB, 2u);
    pin_output_low(GPIOC, PIN_DRIVE);

    led_pwm_init();

    midi_queue_config_t qcfg;
    memset(&qcfg, 0, sizeof qcfg);
    (void)usb_init(&qcfg);

    touch_wheel_t wheel[2];
    touch_init(&wheel[0]);
    touch_init(&wheel[1]);

    touch_inputs_init();

    uint16_t discard[2];
    take_edges(discard);
    drive(true);
    uint32_t opened = clock_micros();
    unsigned windows = 0u;

    for (;;) {
        tud_task();
        uint8_t rx[16];
        (void)tud_midi_stream_read(rx, sizeof rx); /* host input is ignored */

        if ((uint32_t)(clock_micros() - opened) < WINDOW_US) {
            continue;
        }

        drive(false);
        uint16_t count[2];
        take_edges(count);

        windows++;
        const bool send = windows >= REPORT_WINDOWS;
        if (send) {
            windows = 0u;
        }
        for (unsigned j = 0; j < 2u; j++) {
            const bool touched = touch_update(&wheel[j], count[j]);
            show(j, count[j], touched);
            if (send) {
                report(j, count[j], &wheel[j]);
            }
        }

        const uint32_t closed = clock_micros();
        while ((uint32_t)(clock_micros() - closed) < WINDOW_GAP_US) {
        }
        take_edges(discard); /* edges while the drive was low are not counted */
        drive(true);
        opened = clock_micros();
    }
}

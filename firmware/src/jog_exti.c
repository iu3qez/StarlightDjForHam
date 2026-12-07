/* Jog wheel EXTI driver (U5, KTD7 step 1, KTD14). See jog_exti.h. */
#include "jog_exti.h"

#include "clock.h"
#include "jog_ring.h"
#include "quadrature.h"
#include "stm32f4xx.h"
#include "touch_sense.h"

#define PIN_A_A 2u  /* PD2 */
#define PIN_A_B 11u /* PC11 */
#define PIN_B_A 5u  /* PC5 */
#define PIN_B_B 10u /* PB10 */

static jog_ring_t ring[JOG_EXTI_WHEEL_COUNT];
/* Last decoded phase state per wheel. Written only by the jog handlers, which
 * share one priority and so never preempt each other. */
static uint8_t prev_state[JOG_EXTI_WHEEL_COUNT];

static uint8_t read_state(unsigned wheel)
{
    if (wheel == JOG_EXTI_WHEEL_A) {
        return quadrature_state(GPIOD->IDR & (1u << PIN_A_A), GPIOC->IDR & (1u << PIN_A_B));
    }
    return quadrature_state(GPIOC->IDR & (1u << PIN_B_A), GPIOB->IDR & (1u << PIN_B_B));
}

/* Called after the pending bit is cleared, so an edge after the read sets it
 * again and the handler runs once more. */
static void wheel_edge(unsigned wheel)
{
    uint8_t s = read_state(wheel);
    int8_t d = quadrature_step(prev_state[wheel], s);
    prev_state[wheel] = s;
    if (d != 0) {
        jog_ring_push(&ring[wheel], d, clock_micros());
    }
}

void EXTI2_IRQHandler(void)
{
    EXTI->PR = EXTI_PR_PR2;
    wheel_edge(JOG_EXTI_WHEEL_A);
}

void EXTI9_5_IRQHandler(void)
{
    if ((EXTI->PR & EXTI_PR_PR5) != 0u) {
        EXTI->PR = EXTI_PR_PR5;
        wheel_edge(JOG_EXTI_WHEEL_B);
    }
}

/* Shared vector: line 11 is jog A phase B, line 10 is jog B phase B, line 14
 * is the jog B touch input (PB14), counted for touch_sense.c. */
void EXTI15_10_IRQHandler(void)
{
    uint32_t pr = EXTI->PR & (EXTI_PR_PR10 | EXTI_PR_PR11 | EXTI_PR_PR14);
    EXTI->PR = pr;
    if ((pr & EXTI_PR_PR11) != 0u) {
        wheel_edge(JOG_EXTI_WHEEL_A);
    }
    if ((pr & EXTI_PR_PR10) != 0u) {
        wheel_edge(JOG_EXTI_WHEEL_B);
    }
    if ((pr & EXTI_PR_PR14) != 0u) {
        touch_sense_count_b();
    }
}

/* Input mode (MODER 00), no pull (PUPDR 00). */
static void pin_input_no_pull(GPIO_TypeDef *port, uint32_t pin)
{
    port->MODER &= ~(3u << (2u * pin));
    port->PUPDR &= ~(3u << (2u * pin));
}

void jog_exti_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN | RCC_AHB1ENR_GPIODEN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;

    pin_input_no_pull(GPIOD, PIN_A_A);
    pin_input_no_pull(GPIOC, PIN_A_B);
    pin_input_no_pull(GPIOC, PIN_B_A);
    pin_input_no_pull(GPIOB, PIN_B_B);

    SYSCFG->EXTICR[0] = (SYSCFG->EXTICR[0] & ~SYSCFG_EXTICR1_EXTI2_Msk) | SYSCFG_EXTICR1_EXTI2_PD;
    SYSCFG->EXTICR[1] = (SYSCFG->EXTICR[1] & ~SYSCFG_EXTICR2_EXTI5_Msk) | SYSCFG_EXTICR2_EXTI5_PC;
    SYSCFG->EXTICR[2] = (SYSCFG->EXTICR[2] & ~(SYSCFG_EXTICR3_EXTI10_Msk | SYSCFG_EXTICR3_EXTI11_Msk)) |
                        SYSCFG_EXTICR3_EXTI10_PB | SYSCFG_EXTICR3_EXTI11_PC;

    for (unsigned w = 0; w < JOG_EXTI_WHEEL_COUNT; w++) {
        jog_ring_init(&ring[w]);
        prev_state[w] = read_state(w);
    }

    const uint32_t lines = (1u << PIN_A_A) | (1u << PIN_A_B) | (1u << PIN_B_A) | (1u << PIN_B_B);
    EXTI->RTSR |= lines;
    EXTI->FTSR |= lines;
    EXTI->EMR &= ~lines;
    EXTI->PR = lines;
    EXTI->IMR |= lines;

    static const IRQn_Type irqs[] = {EXTI2_IRQn, EXTI9_5_IRQn, EXTI15_10_IRQn};
    for (unsigned i = 0; i < sizeof irqs / sizeof irqs[0]; i++) {
        NVIC_SetPriority(irqs[i], JOG_EXTI_IRQ_PRIORITY);
        NVIC_ClearPendingIRQ(irqs[i]);
        NVIC_EnableIRQ(irqs[i]);
    }
}

int32_t jog_exti_drain(unsigned wheel, jog_filter_t *f, jog_accel_t *a, uint32_t now_us)
{
    if (wheel >= JOG_EXTI_WHEEL_COUNT) {
        return 0;
    }
    jog_ring_t *r = &ring[wheel];
    int32_t messages = 0;
    int8_t dir;
    uint32_t t_us;

    while (jog_ring_pop(r, &dir, &t_us)) {
        messages += jog_accel_process(a, f, dir, t_us);
    }

    int32_t folded = jog_ring_take_folded(r);
    if (folded > JOG_EXTI_FOLDED_MAX) {
        folded = JOG_EXTI_FOLDED_MAX;
    } else if (folded < -JOG_EXTI_FOLDED_MAX) {
        folded = -JOG_EXTI_FOLDED_MAX;
    }
    const int8_t fdir = folded > 0 ? 1 : -1;
    for (int32_t n = folded > 0 ? folded : -folded; n > 0; n--) {
        messages += jog_accel_process(a, f, fdir, now_us);
    }

    jog_filter_tick(f, now_us);
    return messages;
}

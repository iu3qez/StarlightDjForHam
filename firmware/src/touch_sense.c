/* Jog touch measurement driver. See touch_sense.h. */
#include "touch_sense.h"

#include <stdbool.h>

#include "gpio_pin.h"
#include "stm32f4xx.h"

#define PIN_DRIVE   14u /* PC14 */
#define PIN_TOUCH_A 9u  /* PB9, TIM4_CH4 */
#define PIN_TOUCH_B 14u /* PB14, EXTI14 */
#define AF_TIM4     2u

/* IC4PSC = 11: one capture every 8 rising edges. */
#define CAPTURE_EDGES 8u

volatile uint16_t touch_sense_edges_b;
static volatile uint16_t edges_a;

void TIM4_IRQHandler(void)
{
    const uint32_t sr = TIM4->SR;
    if ((sr & TIM_SR_CC4IF) == 0u) {
        return;
    }
    (void)TIM4->CCR4; /* reading CCR4 clears CC4IF */
    uint16_t add = CAPTURE_EDGES;
    if ((sr & TIM_SR_CC4OF) != 0u) {
        /* A capture arrived while CC4IF was still set: one capture missed. */
        TIM4->SR = ~TIM_SR_CC4OF; /* rc_w0: writing 1 leaves the other flags */
        add = 2u * CAPTURE_EDGES;
    }
    edges_a = (uint16_t)(edges_a + add);
}

static void drive(bool high)
{
    GPIOC->BSRR = high ? (1u << PIN_DRIVE) : (1u << (PIN_DRIVE + 16u));
}

/* TIM4 from the 42 MHz APB1 timer clock, free-running, CH4 input capture on
 * TI4, rising edge, no input filter (the stock EXTI path had none), /8. */
static void tim4_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
    (void)RCC->APB1ENR;

    TIM4->CR1 = 0u;
    TIM4->PSC = 0u;
    TIM4->ARR = 0xFFFFu;
    TIM4->CCER = 0u; /* CC4S is writable only with CC4E = 0 */
    TIM4->CCMR2 = TIM_CCMR2_CC4S_0 | TIM_CCMR2_IC4PSC;
    TIM4->EGR = TIM_EGR_UG;
    TIM4->SR = 0u;
    TIM4->DIER = TIM_DIER_CC4IE;
    TIM4->CCER = TIM_CCER_CC4E; /* CC4P = CC4NP = 0: rising edge */
    TIM4->CR1 = TIM_CR1_CEN;

    NVIC_SetPriority(TIM4_IRQn, TOUCH_SENSE_TIM_IRQ_PRIORITY);
    NVIC_ClearPendingIRQ(TIM4_IRQn);
    NVIC_EnableIRQ(TIM4_IRQn);
}

/* The EXTI15_10 vector is enabled by jog_exti_init(). */
static void exti14_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    SYSCFG->EXTICR[3] = (SYSCFG->EXTICR[3] & ~SYSCFG_EXTICR4_EXTI14_Msk) | SYSCFG_EXTICR4_EXTI14_PB;
    EXTI->RTSR |= EXTI_RTSR_TR14;
    EXTI->FTSR &= ~EXTI_FTSR_TR14;
    EXTI->EMR &= ~EXTI_EMR_MR14;
    EXTI->PR = EXTI_PR_PR14;
    EXTI->IMR |= EXTI_IMR_MR14;
}

void touch_sense_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;

    /* PC14 low before it becomes an output, so the pads stay off. */
    drive(false);
    gpio_pin_mode(GPIOC, PIN_DRIVE, PIN_MODE_OUT, PIN_PULL_NONE);

    /* Inputs without pull, as the stock firmware. */
    gpio_pin_af(GPIOB, PIN_TOUCH_A, AF_TIM4);
    gpio_pin_mode(GPIOB, PIN_TOUCH_A, PIN_MODE_AF, PIN_PULL_NONE);
    gpio_pin_mode(GPIOB, PIN_TOUCH_B, PIN_MODE_INPUT, PIN_PULL_NONE);

    tim4_init();
    exti14_init();
}

void touch_sense_open(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    /* CC4E = 0 resets the input prescaler (RM0368, IC1PSC note, same for
     * channel 4); a capture pending from the gap is dropped with it. */
    TIM4->CCER = 0u;
    TIM4->SR = ~(TIM_SR_CC4IF | TIM_SR_CC4OF);
    NVIC_ClearPendingIRQ(TIM4_IRQn);
    TIM4->CCER = TIM_CCER_CC4E;
    edges_a = 0u;
    touch_sense_edges_b = 0u;
    __set_PRIMASK(primask);
    drive(true);
}

void touch_sense_close(uint16_t out[JOG_EXTI_WHEEL_COUNT])
{
    drive(false);
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    out[JOG_EXTI_WHEEL_A] = edges_a;
    out[JOG_EXTI_WHEEL_B] = touch_sense_edges_b;
    __set_PRIMASK(primask);
}

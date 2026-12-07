/* RGB base lighting PWM. Pin map and rules in led_pwm.h. */
#include "led_pwm.h"

#include "board_config.h"
#include "gpio_pin.h"
#include "light.h"
#include "stm32f4xx.h"

/* TIM1 on APB2 and TIM3 on APB1. Both APB prescalers are not 1, so each timer
 * runs at twice its bus clock: TIM1 84 MHz, TIM3 42 MHz. */
#define TIM1_CLK_HZ (2u * BOARD_PCLK2_HZ)
#define TIM3_CLK_HZ BOARD_TIMCLK1_HZ
#define TIM1_PSC    1u /* 84 MHz / 2 = 42 MHz */
#define TIM3_PSC    0u /* 42 MHz */
_Static_assert(TIM1_CLK_HZ / (TIM1_PSC + 1u) == TIM3_CLK_HZ / (TIM3_PSC + 1u),
               "both zones count at the same rate");
_Static_assert(TIM3_CLK_HZ / (TIM3_PSC + 1u) / (LIGHT_PWM_TOP + 1u) == 10253u,
               "PWM frequency is about 10.25 kHz");

/* Output compare mode 110: PWM mode 1, high while CNT < CCR. */
#define OCM_PWM1 6u

#define AF_TIM1 1u
#define AF_TIM3 2u

/* Alternate function, low speed, push-pull, no pull. AFR before MODER, so the
 * pin is never in AF mode with the wrong function. */
static void pin_af(GPIO_TypeDef *port, unsigned pin, unsigned af)
{
    gpio_pin_af(port, pin, af);
    gpio_pin_mode(port, pin, PIN_MODE_AF, PIN_PULL_NONE);
}

static void timer_start(TIM_TypeDef *tim, uint32_t psc)
{
    tim->PSC = psc;
    tim->ARR = LIGHT_PWM_TOP;
    tim->CR1 = TIM_CR1_ARPE;
    tim->EGR = TIM_EGR_UG; /* load PSC, ARR and the zero duties */
    tim->CR1 |= TIM_CR1_CEN;
}

void led_pwm_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
    (void)RCC->APB1ENR;

    /* TIM1 channels 1-3: green, red, blue. */
    TIM1->CCR1 = 0u;
    TIM1->CCR2 = 0u;
    TIM1->CCR3 = 0u;
    TIM1->CCMR1 = (OCM_PWM1 << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE |
                  (OCM_PWM1 << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM1->CCMR2 = (OCM_PWM1 << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE;
    TIM1->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E;
    TIM1->BDTR = TIM_BDTR_MOE; /* advanced timer: outputs stay off without it */
    timer_start(TIM1, TIM1_PSC);

    /* TIM3 channels 2-4: green, red, blue. */
    TIM3->CCR2 = 0u;
    TIM3->CCR3 = 0u;
    TIM3->CCR4 = 0u;
    TIM3->CCMR1 = (OCM_PWM1 << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM3->CCMR2 = (OCM_PWM1 << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE |
                  (OCM_PWM1 << TIM_CCMR2_OC4M_Pos) | TIM_CCMR2_OC4PE;
    TIM3->CCER = TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E;
    timer_start(TIM3, TIM3_PSC);

    for (unsigned pin = 8u; pin <= 10u; pin++) {
        pin_af(GPIOA, pin, AF_TIM1);
    }
    for (unsigned pin = 7u; pin <= 9u; pin++) {
        pin_af(GPIOC, pin, AF_TIM3);
    }
}

void led_pwm_set_zone(unsigned zone, uint16_t red, uint16_t green, uint16_t blue)
{
    if (zone == 0u) {
        TIM1->CCR1 = green;
        TIM1->CCR2 = red;
        TIM1->CCR3 = blue;
    } else if (zone == 1u) {
        TIM3->CCR2 = green;
        TIM3->CCR3 = red;
        TIM3->CCR4 = blue;
    }
}

void led_pwm_set(uint16_t red, uint16_t green, uint16_t blue)
{
    led_pwm_set_zone(0u, red, green, blue);
    led_pwm_set_zone(1u, red, green, blue);
}

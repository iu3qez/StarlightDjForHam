/* System clock, TIM5 and SysTick (U3, KTD14). Values from docs/hardware.md,
 * "Clock tree", verified on the stock firmware. */
#include "clock.h"

#include "board_config.h"
#include "stm32f4xx.h"

/* PLL: VCO in = 8 MHz / M = 1 MHz, VCO out = 1 MHz x N = 336 MHz,
 * SYSCLK = 336 / P = 84 MHz, USB = 336 / Q = 48 MHz. */
#define PLL_M 8u
#define PLL_N 336u
#define PLL_P 4u
#define PLL_Q 7u

#define PLLCFGR_FIELDS                                                  \
    ((PLL_M << RCC_PLLCFGR_PLLM_Pos) | (PLL_N << RCC_PLLCFGR_PLLN_Pos) | \
     (((PLL_P / 2u) - 1u) << RCC_PLLCFGR_PLLP_Pos) | RCC_PLLCFGR_PLLSRC_HSE | \
     (PLL_Q << RCC_PLLCFGR_PLLQ_Pos))

#define PLLCFGR_FIELD_MASK                                                        \
    (RCC_PLLCFGR_PLLM_Msk | RCC_PLLCFGR_PLLN_Msk | RCC_PLLCFGR_PLLP_Msk |           \
     RCC_PLLCFGR_PLLSRC_Msk | RCC_PLLCFGR_PLLQ_Msk)

/* The stock firmware writes PLLCFGR = 0x07415408. The fields above must encode
 * the same value. Reserved bits (bit 29 is 1 at reset) are preserved by the
 * read-modify-write below instead of being cleared. */
_Static_assert(PLLCFGR_FIELDS == 0x07415408u, "PLLCFGR fields differ from the stock 0x07415408");
_Static_assert(BOARD_HSE_HZ / PLL_M * PLL_N / PLL_P == BOARD_SYSCLK_HZ, "SYSCLK is not 84 MHz");
_Static_assert(BOARD_HSE_HZ / PLL_M * PLL_N / PLL_Q == 48000000u, "USB clock is not 48 MHz");
_Static_assert(BOARD_SYSCLK_HZ / 4u == BOARD_PCLK1_HZ, "APB1 is not SYSCLK / 4");
_Static_assert(BOARD_SYSCLK_HZ / 2u == BOARD_PCLK2_HZ, "APB2 is not SYSCLK / 2");

/* TIM5 on APB1. With the APB1 prescaler not 1 the timer clock is 2 x PCLK1 =
 * 42 MHz, so PSC = 41 gives 1 MHz (KTD14). */
#define TIM5_PSC (BOARD_TIMCLK1_HZ / 1000000u - 1u)
_Static_assert(TIM5_PSC == 41u, "TIM5 prescaler is not 41");

/* Busy-wait bound for HSE and PLL ready, the FLASH_ACR latency readback and
 * the SYSCLK switch status, in loop passes on the 16 MHz HSI. About 0.1 s at
 * several cycles per pass, far above the few ms a crystal needs. */
#define READY_TIMEOUT 400000u

static volatile uint32_t ms_count;
static volatile bool tick_flag;

/* Waits until (*reg & mask) == value, at most READY_TIMEOUT passes. */
static bool wait_field(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    for (uint32_t i = 0; i < READY_TIMEOUT; i++) {
        if ((*reg & mask) == value) {
            return true;
        }
    }
    return false;
}

static bool wait_set(volatile uint32_t *reg, uint32_t mask)
{
    return wait_field(reg, mask, mask);
}

static void timers_start(void)
{
    /* TIM5: free-running 32-bit up-counter at 1 MHz, no interrupt. */
    RCC->APB1ENR |= RCC_APB1ENR_TIM5EN;
    (void)RCC->APB1ENR;
    TIM5->CR1 = 0u;
    TIM5->PSC = TIM5_PSC;
    TIM5->ARR = 0xFFFFFFFFu;
    TIM5->EGR = TIM_EGR_UG; /* load PSC now instead of at the first overflow */
    TIM5->SR = 0u;
    TIM5->CR1 = TIM_CR1_CEN;

    /* SysTick: 1 ms from HCLK. SysTick_Config() also sets its priority to the
     * lowest level, below the jog EXTI, DMA2 and OTG_FS vectors (KTD14). */
    (void)SysTick_Config(BOARD_SYSCLK_HZ / 1000u);
}

bool clock_init(void)
{
    /* HSE on, 8 MHz crystal on PH0/PH1 (not bypass). */
    RCC->CR |= RCC_CR_HSEON;
    if (!wait_set(&RCC->CR, RCC_CR_HSERDY)) {
        RCC->CR &= ~RCC_CR_HSEON;
        return false;
    }

    /* PLL is off at reset, so PLLCFGR may be written. */
    RCC->PLLCFGR = (RCC->PLLCFGR & ~PLLCFGR_FIELD_MASK) | PLLCFGR_FIELDS;
    RCC->CR |= RCC_CR_PLLON;
    if (!wait_set(&RCC->CR, RCC_CR_PLLRDY)) {
        RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_HSEON);
        return false;
    }

    /* Flash: 2 wait states for 84 MHz at 2.7-3.6 V (RM0368 table 6), prefetch,
     * instruction and data caches. Set before SYSCLK rises, and read back as
     * RM0368 requires before the switch. The caches are disabled at reset, so
     * they need no reset before enabling. */
    FLASH->ACR = FLASH_ACR_LATENCY_2WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    if (!wait_field(&FLASH->ACR, FLASH_ACR_LATENCY, FLASH_ACR_LATENCY_2WS)) {
        /* SYSCLK is still the HSI; any latency is safe at 16 MHz. */
        RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_HSEON);
        return false;
    }

    /* Bus prescalers before the switch: AHB /1, APB1 /4 (21 MHz, max 42),
     * APB2 /2 (42 MHz, max 84). */
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
                RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;

    /* SYSCLK from the PLL. */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    if (!wait_field(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_PLL)) {
        /* Ask for the HSI back. PLLON and HSEON cannot be cleared while the
         * PLL is the system clock (RM0368 RCC_CR), so the clear below is
         * harmless if the switch did happen late. */
        RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
        (void)wait_field(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_HSI);
        RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_HSEON);
        return false;
    }

    /* HSE_VALUE is not defined for this build (the CMSIS default is 25 MHz), so
     * SystemCoreClockUpdate() would compute a wrong value. Set it directly. */
    SystemCoreClock = BOARD_SYSCLK_HZ;

    /* ADCCLK: ADC_CCR.ADCPRE reset value 00 is PCLK2 / 2 = 21 MHz (KTD8, max
     * 36 MHz). Not written here, because ADC_CCR needs the ADC1 clock, which U6
     * enables. U6 must leave ADCPRE at 00. */

    timers_start();
    return true;
}

uint32_t clock_micros(void)
{
    return TIM5->CNT;
}

uint32_t clock_millis(void)
{
    return ms_count;
}

bool clock_tick_take(void)
{
    /* PRIMASK guard so a SysTick between the read and the clear is not lost. */
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const bool t = tick_flag;
    tick_flag = false;
    __set_PRIMASK(primask);
    return t;
}

void SysTick_Handler(void)
{
    ms_count++;
    tick_flag = true;
}

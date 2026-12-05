/* Pot acquisition driver (U6, KTD8, KTD14). Values from docs/hardware.md,
 * "Analog inputs"; the filter decisions are in firmware/lib/pot_filter.c.
 *
 * ADC1 converts the 9 ranks in continuous scan mode. DMA2 stream 0 channel 0
 * copies DR into a circular buffer of 2 halves x 16 scans x 9 ranks. The
 * half-transfer interrupt sums the first half while the DMA fills the second,
 * the transfer-complete interrupt sums the second half and publishes the
 * block average of 32 scans. DDS = 1 keeps DMA requests going after the last
 * transfer, which circular mode needs.
 *
 * Timing: ADCCLK = PCLK2 / 2 = 21 MHz (ADC_CCR.ADCPRE = 00, see clock.c). One
 * conversion is 480 + 12 cycles = 23.4 us, one scan 211 us, one half 3.4 ms,
 * one block 6.8 ms.
 */
#include "adc.h"

#include "clock.h"
#include "stm32f4xx.h"
#include "usb.h"

_Static_assert(ADC_IRQ_PRIORITY < USB_OTG_FS_IRQ_PRIORITY,
               "DMA2 stream 0 must preempt OTG_FS (KTD14)");
_Static_assert(ADC_IRQ_PRIORITY > 0u, "the jog EXTI vectors keep priority 0 (KTD14)");

/* Stock scan order: rank 1-9 = ch7, ch4, ch5, ch1, ch3, ch6, ch14, ch0, ch2
 * = PA7, PA4, PA5, PA1, PA3, PA6, PC4, PA0, PA2. */
#define SQR3_VALUE ((7u << ADC_SQR3_SQ1_Pos) | (4u << ADC_SQR3_SQ2_Pos) | (5u << ADC_SQR3_SQ3_Pos) | \
                    (1u << ADC_SQR3_SQ4_Pos) | (3u << ADC_SQR3_SQ5_Pos) | (6u << ADC_SQR3_SQ6_Pos))
#define SQR2_VALUE ((14u << ADC_SQR2_SQ7_Pos) | (0u << ADC_SQR2_SQ8_Pos) | (2u << ADC_SQR2_SQ9_Pos))
#define SQR1_VALUE ((ADC_RANK_COUNT - 1u) << ADC_SQR1_L_Pos)

/* Sample time code 7 = 480 cycles, on channels 0-7 (SMPR2) and 14 (SMPR1). */
#define SMP_480 7u
#define SMPR2_VALUE                                                                             \
    ((SMP_480 << ADC_SMPR2_SMP0_Pos) | (SMP_480 << ADC_SMPR2_SMP1_Pos) |                        \
     (SMP_480 << ADC_SMPR2_SMP2_Pos) | (SMP_480 << ADC_SMPR2_SMP3_Pos) |                        \
     (SMP_480 << ADC_SMPR2_SMP4_Pos) | (SMP_480 << ADC_SMPR2_SMP5_Pos) |                        \
     (SMP_480 << ADC_SMPR2_SMP6_Pos) | (SMP_480 << ADC_SMPR2_SMP7_Pos))
#define SMPR1_VALUE (SMP_480 << ADC_SMPR1_SMP14_Pos)
_Static_assert(SMPR2_VALUE == 0x00FFFFFFu, "SMPR2: 480 cycles on channels 0-7");
_Static_assert(SMPR1_VALUE == 0x00007000u, "SMPR1: 480 cycles on channel 14");
_Static_assert(SQR3_VALUE == 0x0C309487u, "SQR3: ranks 1-6 = ch7, ch4, ch5, ch1, ch3, ch6");
_Static_assert(SQR2_VALUE == 0x0000080Eu, "SQR2: ranks 7-9 = ch14, ch0, ch2");

/* PA0-PA7 and PC4. */
#define PA_ADC_PINS_MODER 0x0000FFFFu /* MODER 11b (analog) on pins 0-7 */
#define PC4_MODER         (3u << GPIO_MODER_MODER4_Pos)
#define PC4_PUPDR         GPIO_PUPDR_PUPD4_Msk

#define SCANS_PER_HALF (ADC_SCANS_PER_BLOCK / 2u)
#define DMA_ITEMS      (2u * SCANS_PER_HALF * ADC_RANK_COUNT) /* 288 halfwords */
_Static_assert(DMA_ITEMS <= 0xFFFFu, "NDTR is 16 bits");

/* ADC power-up stabilisation tSTAB is 3 us max (STM32F401xB/C datasheet, ADC characteristics). */
#define ADC_TSTAB_US 10u

/* Stream 0 flags in DMA2 LISR / LIFCR. */
#define DMA_S0_ALL_FLAGS \
    (DMA_LIFCR_CFEIF0 | DMA_LIFCR_CDMEIF0 | DMA_LIFCR_CTEIF0 | DMA_LIFCR_CHTIF0 | DMA_LIFCR_CTCIF0)

static volatile uint16_t dma_buf[2][SCANS_PER_HALF][ADC_RANK_COUNT];

/* ISR only. */
static uint32_t acc[ADC_RANK_COUNT];
static bool first_half_done;

/* Written by the ISR, read by the main loop under PRIMASK. */
static volatile uint16_t published[ADC_RANK_COUNT];
static volatile uint32_t published_seq;
static volatile uint32_t restarts;

static void wait_us(uint32_t us)
{
    const uint32_t start = clock_micros();
    while ((uint32_t)(clock_micros() - start) < us) {
    }
}

static void pins_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;

    /* Analog mode, no pull. Only these pins are touched: PA9-PA12 belong to
     * USB and the LEDs. */
    GPIOA->PUPDR &= ~0x0000FFFFu;
    GPIOA->MODER |= PA_ADC_PINS_MODER;
    GPIOC->PUPDR &= ~PC4_PUPDR;
    GPIOC->MODER |= PC4_MODER;
}

static void accumulate(unsigned half)
{
    for (unsigned s = 0; s < SCANS_PER_HALF; s++) {
        for (unsigned r = 0; r < ADC_RANK_COUNT; r++) {
            acc[r] += dma_buf[half][s][r];
        }
    }
}

static void acc_clear(void)
{
    for (unsigned r = 0; r < ADC_RANK_COUNT; r++) {
        acc[r] = 0u;
    }
    first_half_done = false;
}

/* Stops ADC1 and the stream, re-arms the DMA at the buffer start and starts a
 * new scan at rank 1. RM0368 11.8.1 recovery after overrun: re-initialise the
 * DMA (address and NDTR), clear OVR, trigger a new conversion. ADON is cycled
 * so the sequencer restarts at rank 1 and the buffer stays rank-aligned. Runs
 * from adc_init and from the ADC and DMA interrupts, which share one priority,
 * so they never preempt each other. */
static void adc_start(void)
{
    ADC1->CR2 &= ~ADC_CR2_ADON;

    DMA2_Stream0->CR &= ~DMA_SxCR_EN;
    while ((DMA2_Stream0->CR & DMA_SxCR_EN) != 0u) {
    }
    DMA2->LIFCR = DMA_S0_ALL_FLAGS;
    DMA2_Stream0->PAR = (uint32_t)&ADC1->DR;
    DMA2_Stream0->M0AR = (uint32_t)&dma_buf[0][0][0];
    DMA2_Stream0->NDTR = DMA_ITEMS;
    DMA2_Stream0->FCR = 0u; /* direct mode */
    /* Channel 0, peripheral to memory, 16-bit both sides, memory increment,
     * circular, high priority, half-transfer, transfer-complete and
     * transfer-error interrupts. */
    DMA2_Stream0->CR = (0u << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_PL_1 | DMA_SxCR_MSIZE_0 |
                       DMA_SxCR_PSIZE_0 | DMA_SxCR_MINC | DMA_SxCR_CIRC | DMA_SxCR_HTIE |
                       DMA_SxCR_TCIE | DMA_SxCR_TEIE;
    DMA2_Stream0->CR |= DMA_SxCR_EN;

    acc_clear();

    ADC1->SR = 0u; /* clears OVR, STRT, EOC */
    ADC1->CR2 |= ADC_CR2_ADON;
    wait_us(ADC_TSTAB_US);
    ADC1->CR2 |= ADC_CR2_SWSTART;
}

static void adc_restart(void)
{
    restarts++;
    adc_start();
}

void adc_init(void)
{
    pins_init();

    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

    /* ADCPRE = 00: ADCCLK = PCLK2 / 2 = 21 MHz (KTD8, clock.c). Written as 00
     * so the reset value is kept even after a warm restart. */
    ADC1_COMMON->CCR &= ~ADC_CCR_ADCPRE;

    ADC1->CR2 = 0u;
    /* 12-bit, scan mode, overrun interrupt. */
    ADC1->CR1 = ADC_CR1_SCAN | ADC_CR1_OVRIE;
    ADC1->SMPR1 = SMPR1_VALUE;
    ADC1->SMPR2 = SMPR2_VALUE;
    ADC1->SQR1 = SQR1_VALUE;
    ADC1->SQR2 = SQR2_VALUE;
    ADC1->SQR3 = SQR3_VALUE;
    /* Continuous, DMA, DMA requests after the last transfer (DDS), right
     * aligned, software trigger. EOCS = 0: EOC at the end of the sequence. */
    ADC1->CR2 = ADC_CR2_CONT | ADC_CR2_DMA | ADC_CR2_DDS;

    NVIC_SetPriority(DMA2_Stream0_IRQn, ADC_IRQ_PRIORITY);
    NVIC_SetPriority(ADC_IRQn, ADC_IRQ_PRIORITY);
    NVIC_ClearPendingIRQ(DMA2_Stream0_IRQn);
    NVIC_ClearPendingIRQ(ADC_IRQn);
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);
    NVIC_EnableIRQ(ADC_IRQn);

    adc_start();
}

void DMA2_Stream0_IRQHandler(void)
{
    const uint32_t lisr = DMA2->LISR;

    if ((lisr & DMA_LISR_TEIF0) != 0u) {
        adc_restart();
        return;
    }
    if ((lisr & DMA_LISR_HTIF0) != 0u) {
        DMA2->LIFCR = DMA_LIFCR_CHTIF0;
        accumulate(0u);
        first_half_done = true;
    }
    if ((lisr & DMA_LISR_TCIF0) != 0u) {
        DMA2->LIFCR = DMA_LIFCR_CTCIF0;
        if (first_half_done) {
            accumulate(1u);
            for (unsigned r = 0; r < ADC_RANK_COUNT; r++) {
                published[r] = (uint16_t)(acc[r] >> 1);
            }
            published_seq++;
        }
        acc_clear();
    }
    /* FIFO and direct mode errors are not enabled; clear them so they do not
     * stay set. Data loss shows up as ADC OVR instead. */
    DMA2->LIFCR = DMA_LIFCR_CFEIF0 | DMA_LIFCR_CDMEIF0;
}

void ADC_IRQHandler(void)
{
    if ((ADC1->SR & ADC_SR_OVR) != 0u) {
        adc_restart();
    }
}

uint32_t adc_block_seq(void)
{
    return published_seq;
}

uint32_t adc_block_read(uint16_t out[ADC_RANK_COUNT])
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    for (unsigned r = 0; r < ADC_RANK_COUNT; r++) {
        out[r] = published[r];
    }
    const uint32_t seq = published_seq;
    __set_PRIMASK(primask);
    return seq;
}

uint32_t adc_restart_count(void)
{
    return restarts;
}

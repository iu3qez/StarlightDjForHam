/* Pot acquisition: ADC1 scan of 9 ranks with circular DMA2 stream 0 (U6, KTD8). */
#ifndef ADC_H
#define ADC_H

#include <stdint.h>

/* Stock rank order, docs/hardware.md "Analog inputs". Index 0 is rank 1. */
#define ADC_RANK_COUNT 9u

/* Scans per published block. The block average is the sum of 32 12-bit
 * conversions shifted right by 1, 0 to 65520, as on the stock firmware. */
#define ADC_SCANS_PER_BLOCK 32u

/* Preemption priority of DMA2 stream 0 and of the ADC overrun interrupt.
 * KTD14 order, highest first: jog EXTI (0), DMA2 stream 0 (1), OTG_FS (2,
 * USB_OTG_FS_IRQ_PRIORITY), SysTick (lowest). */
#define ADC_IRQ_PRIORITY 1u

/* Pins PA0-PA7 and PC4 in analog mode, ADC1 continuous scan, DMA2 stream 0
 * circular, NVIC, then the first conversion. Call after clock_init(): the
 * power-up wait uses clock_micros(). A block is published every 32 scans,
 * about 6.8 ms. */
void adc_init(void);

/* Incremented once per published block. Poll it from the main loop. */
uint32_t adc_block_seq(void);

/* Copies the latest block average of every rank into out[0..8] and returns
 * the sequence number of that block. Before the first block, returns 0 and
 * out is all 0. Main loop only. */
uint32_t adc_block_read(uint16_t out[ADC_RANK_COUNT]);

/* Number of restarts after an ADC overrun or a DMA transfer error. */
uint32_t adc_restart_count(void);

#endif /* ADC_H */

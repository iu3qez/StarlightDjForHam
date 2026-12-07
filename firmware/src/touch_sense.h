/* Jog touch measurement driver for the operating build.
 *
 * Pins and cycle: docs/hardware.md, "Jog touch sensing". PC14 drives the
 * touch pads; while it is high each pad gives an edge train whose rate a hand
 * lowers. The window timing is firmware/lib/touch_cycle.c, the touch decision
 * firmware/lib/touch.c; this driver only drives PC14 and counts rising edges.
 *
 * Jog A (PB9): TIM4_CH4 input capture, AF2, input prescaler /8. The capture
 * interrupt on the TIM4 vector adds 8 per capture, 16 when the overcapture
 * flag shows one capture was missed. PB9 cannot clock a timer: TIM4 slave
 * mode accepts only ITR0-3, TI1F_ED, TI1FP1, TI2FP2 and ETRF, TIM4_ETR is PE0
 * (not on LQFP64), TIM11 has no slave mode controller, and DMA1 has no
 * TIM4_CH4 request (RM0368 TIMx_SMCR, table 61, table 28; DS9716 AF table).
 * Counts are multiples of 8.
 *
 * Jog B (PB14): EXTI14, rising edge, as the stock firmware (EXTI_Init at
 * 0x080038DC). PB14's only timer function is TIM1_CH2N, an output, and the
 * F401 has no TIM12. EXTI14 shares the EXTI15_10 vector with the jog phase
 * lines 10 and 11, so jog_exti.c's handler counts it with
 * touch_sense_count_b(), at the jog vectors' priority 0.
 */
#ifndef TOUCH_SENSE_H
#define TOUCH_SENSE_H

#include <stdint.h>

#include "jog_exti.h"

#define TOUCH_SENSE_TIM_IRQ_PRIORITY 1u

/* Jog B edge counter, written by EXTI15_10_IRQHandler only. */
extern volatile uint16_t touch_sense_edges_b;

/* Called by EXTI15_10_IRQHandler after it cleared the EXTI14 pending bit. */
static inline void touch_sense_count_b(void)
{
    touch_sense_edges_b++;
}

/* PC14 output low, PB9 to TIM4_CH4, PB14 input on EXTI14, TIM4 running, the
 * TIM4 vector enabled. Call after jog_exti_init(), which enables the
 * EXTI15_10 vector. clock_init() must have run. */
void touch_sense_init(void);

/* Opens a window: zeroes both counts, restarts the /8 prescaler so the
 * window starts at a capture boundary, drives PC14 high. */
void touch_sense_open(void);

/* Closes a window: drives PC14 low and copies the counts of the window into
 * out[JOG_EXTI_WHEEL_A] and out[JOG_EXTI_WHEEL_B]. */
void touch_sense_close(uint16_t out[JOG_EXTI_WHEEL_COUNT]);

#endif /* TOUCH_SENSE_H */

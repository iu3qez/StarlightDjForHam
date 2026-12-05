/* Jog wheel EXTI driver (U5, KTD7 step 1, KTD14).
 *
 * Pins (docs/hardware.md, "Jog wheels"):
 *   jog A  phase A PD2  (EXTI2,  vector EXTI2)
 *          phase B PC11 (EXTI11, vector EXTI15_10)
 *   jog B  phase A PC5  (EXTI5,  vector EXTI9_5)
 *          phase B PB10 (EXTI10, vector EXTI15_10)
 *
 * All four pins are inputs with no pull, as on the stock firmware: its jog
 * init at 0x08000a28 calls GPIO_StructInit, then GPIO_Init with Mode = input
 * and PuPd = no pull for {PD2, PC5} and {PC11, PB10} (pin table at
 * 0x08009f14 in starlight_128k_backup.bin). Every line triggers on both
 * edges. The three vectors have NVIC priority 0, the highest (KTD14).
 *
 * The handlers read both phases of the wheel, decode with quadrature_step()
 * and push (direction, clock_micros()) into that wheel's jog_ring_t. Nothing
 * else runs in interrupt context.
 *
 * Direction: +1 is the phase sequence 00 -> 01 -> 11 -> 10 with the state
 * (phase A << 1) | phase B. Whether that is clockwise is not yet measured on
 * the console; if it is not, set app_t.jog_invert for that wheel (U11, app.h).
 */
#ifndef JOG_EXTI_H
#define JOG_EXTI_H

#include <stdint.h>

#include "jog_accel.h"
#include "jog_filter.h"

/* Same indices as MIDI_QUEUE_JOG_A and MIDI_QUEUE_JOG_B. */
#define JOG_EXTI_WHEEL_A     0u
#define JOG_EXTI_WHEEL_B     1u
#define JOG_EXTI_WHEEL_COUNT 2u

/* NVIC preemption priority of the three jog vectors: 0, the highest (KTD14).
 * Public so main.c can check the order against ADC_IRQ_PRIORITY and
 * USB_OTG_FS_IRQ_PRIORITY. */
#define JOG_EXTI_IRQ_PRIORITY 0u

/* Largest folded (timestamp-less) count processed per drain call. */
#define JOG_EXTI_FOLDED_MAX 512

/* Enables the GPIOB/C/D and SYSCFG clocks, configures the four pins and the
 * EXTI lines, and enables the three vectors. clock_init() must have run,
 * because the handlers read TIM5. */
void jog_exti_init(void);

/* Main loop only. Moves every count queued by the handlers of one wheel
 * through the rest rule and the acceleration, then runs jog_filter_tick()
 * with now_us. Counts that were folded on ring overflow have no timestamp and
 * are processed at now_us. Read now_us before calling. Returns the signed
 * number of one-step messages for midi_queue_add_jog(). */
int32_t jog_exti_drain(unsigned wheel, jog_filter_t *f, jog_accel_t *a, uint32_t now_us);

#endif /* JOG_EXTI_H */

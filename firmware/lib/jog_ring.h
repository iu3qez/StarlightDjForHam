/* Single-producer single-consumer ring of decoded jog counts (U5, KTD14).
 *
 * Pure module (KTD3). The producer is the EXTI handler of one wheel, the
 * consumer the main loop. head is written only by the producer, tail only by
 * the consumer, so neither side needs a critical section on a single core.
 * When the ring is full the producer adds the count to folded instead; the
 * consumer reads the change of folded since its last read. No count is lost,
 * only the timestamps of folded counts.
 *
 * Both jog vectors of one wheel run at the same NVIC priority, so they never
 * preempt each other and are one producer.
 */
#ifndef JOG_RING_H
#define JOG_RING_H

#include <stdbool.h>
#include <stdint.h>

/* Power of two, at most 128 so the uint8_t indices can hold 2 x LEN. */
#define JOG_RING_LEN 32u

typedef struct {
    volatile uint32_t t_us[JOG_RING_LEN];
    volatile int8_t dir[JOG_RING_LEN];
    volatile uint8_t head;     /* producer: pushes so far, mod 256 */
    volatile uint8_t tail;     /* consumer: pops so far, mod 256 */
    volatile int32_t folded;   /* producer: sum of counts that did not fit */
    int32_t folded_taken;      /* consumer: value of folded at the last take */
} jog_ring_t;

void jog_ring_init(jog_ring_t *r);

/* Producer. dir is +1 or -1. */
void jog_ring_push(jog_ring_t *r, int8_t dir, uint32_t t_us);

/* Consumer. Returns false when the ring is empty. */
bool jog_ring_pop(jog_ring_t *r, int8_t *dir, uint32_t *t_us);

/* Consumer. Signed sum of the counts folded since the previous call. */
int32_t jog_ring_take_folded(jog_ring_t *r);

#endif /* JOG_RING_H */

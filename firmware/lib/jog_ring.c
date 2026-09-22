/* Single-producer single-consumer ring of decoded jog counts (U5, KTD14). */
#include "jog_ring.h"

#include <stdatomic.h>

_Static_assert((JOG_RING_LEN & (JOG_RING_LEN - 1u)) == 0u, "JOG_RING_LEN must be a power of two");
_Static_assert(JOG_RING_LEN <= 128u, "uint8_t indices need JOG_RING_LEN <= 128");

void jog_ring_init(jog_ring_t *r)
{
    r->head = 0u;
    r->tail = 0u;
    r->folded = 0;
    r->folded_taken = 0;
}

void jog_ring_push(jog_ring_t *r, int8_t dir, uint32_t t_us)
{
    uint8_t head = r->head;
    if ((uint8_t)(head - r->tail) >= JOG_RING_LEN) {
        r->folded += dir;
        return;
    }
    r->t_us[head & (JOG_RING_LEN - 1u)] = t_us;
    r->dir[head & (JOG_RING_LEN - 1u)] = dir;
    /* The entry must be written before the consumer can see the new head.
     * One core: a compiler barrier is enough. */
    atomic_signal_fence(memory_order_release);
    r->head = (uint8_t)(head + 1u);
}

bool jog_ring_pop(jog_ring_t *r, int8_t *dir, uint32_t *t_us)
{
    uint8_t tail = r->tail;
    if (tail == r->head) {
        return false;
    }
    atomic_signal_fence(memory_order_acquire);
    *t_us = r->t_us[tail & (JOG_RING_LEN - 1u)];
    *dir = r->dir[tail & (JOG_RING_LEN - 1u)];
    atomic_signal_fence(memory_order_release);
    r->tail = (uint8_t)(tail + 1u);
    return true;
}

int32_t jog_ring_take_folded(jog_ring_t *r)
{
    /* folded is an aligned 32-bit word written only by the producer, so the
     * read is atomic on the Cortex-M4. */
    int32_t now = r->folded;
    int32_t delta = now - r->folded_taken;
    r->folded_taken = now;
    return delta;
}

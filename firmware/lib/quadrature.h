/* 4x quadrature decode by Gray-code transition table (U5, KTD7 step 1).
 *
 * Pure module (KTD3). A state is (phase_a << 1) | phase_b, so 0-3. The +1
 * direction is the sequence 00 -> 01 -> 11 -> 10 -> 00. Which physical
 * rotation that is depends on the sensor wiring and is unconfirmed on this
 * console: see jog_exti.h.
 */
#ifndef QUADRATURE_H
#define QUADRATURE_H

#include <stdint.h>

/* Builds a state from two phase levels (any nonzero value is high). */
static inline uint8_t quadrature_state(uint32_t phase_a, uint32_t phase_b)
{
    return (uint8_t)(((phase_a != 0u) ? 2u : 0u) | ((phase_b != 0u) ? 1u : 0u));
}

/* Returns +1 or -1 for a valid one-edge transition, 0 for no change and 0 for
 * an invalid transition where both phases changed (00 <-> 11, 01 <-> 10).
 * Only the low 2 bits of each argument are used. */
int8_t quadrature_step(uint8_t prev, uint8_t next);

#endif /* QUADRATURE_H */

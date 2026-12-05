/* 4x quadrature decode by Gray-code transition table (U5, KTD7 step 1). */
#include "quadrature.h"

/* Index: (prev << 2) | next. +1 for 00->01->11->10->00, -1 for the reverse,
 * 0 for no change and for both phases changing at once. */
static const int8_t table[16] = {
    /* prev 00 */ 0, +1, -1, 0,
    /* prev 01 */ -1, 0, 0, +1,
    /* prev 10 */ +1, 0, 0, -1,
    /* prev 11 */ 0, -1, +1, 0,
};

int8_t quadrature_step(uint8_t prev, uint8_t next)
{
    return table[((prev & 3u) << 2) | (next & 3u)];
}

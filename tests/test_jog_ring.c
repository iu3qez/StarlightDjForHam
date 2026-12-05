/* Host tests for firmware/lib/jog_ring.c, the EXTI to main loop ring
 * (U5, KTD14). */
#include <stdbool.h>
#include <stdint.h>

#include "jog_ring.h"
#include "unity.h"

static jog_ring_t r;

void setUp(void) { jog_ring_init(&r); }
void tearDown(void) {}

static void test_empty_ring_pops_nothing(void)
{
    int8_t d = 7;
    uint32_t ts = 7u;
    TEST_ASSERT_FALSE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_INT32(0, jog_ring_take_folded(&r));
}

static void test_pop_returns_pushes_in_order(void)
{
    jog_ring_push(&r, 1, 100u);
    jog_ring_push(&r, -1, 200u);
    int8_t d;
    uint32_t ts;
    TEST_ASSERT_TRUE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_INT8(1, d);
    TEST_ASSERT_EQUAL_UINT32(100u, ts);
    TEST_ASSERT_TRUE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_INT8(-1, d);
    TEST_ASSERT_EQUAL_UINT32(200u, ts);
    TEST_ASSERT_FALSE(jog_ring_pop(&r, &d, &ts));
}

/* Overflow folds into the signed counter: no count is lost. */
static void test_overflow_folds_into_signed_counter(void)
{
    for (uint32_t i = 0; i < JOG_RING_LEN; i++) {
        jog_ring_push(&r, 1, i);
    }
    jog_ring_push(&r, 1, 1000u);
    jog_ring_push(&r, 1, 1001u);
    jog_ring_push(&r, -1, 1002u);
    jog_ring_push(&r, 1, 1003u);

    int8_t d;
    uint32_t ts;
    for (uint32_t i = 0; i < JOG_RING_LEN; i++) {
        TEST_ASSERT_TRUE(jog_ring_pop(&r, &d, &ts));
        TEST_ASSERT_EQUAL_UINT32(i, ts);
    }
    TEST_ASSERT_FALSE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_INT32(2, jog_ring_take_folded(&r));
    TEST_ASSERT_EQUAL_INT32(0, jog_ring_take_folded(&r));
}

/* After a drain there is room again; folding restarts from the taken value. */
static void test_ring_reusable_after_overflow(void)
{
    for (uint32_t i = 0; i < JOG_RING_LEN + 3u; i++) {
        jog_ring_push(&r, -1, i);
    }
    int8_t d;
    uint32_t ts;
    while (jog_ring_pop(&r, &d, &ts)) {
    }
    TEST_ASSERT_EQUAL_INT32(-3, jog_ring_take_folded(&r));
    jog_ring_push(&r, 1, 5000u);
    TEST_ASSERT_TRUE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_UINT32(5000u, ts);
    TEST_ASSERT_EQUAL_INT32(0, jog_ring_take_folded(&r));
}

/* The uint8_t indices wrap past 255 without losing entries. */
static void test_indices_wrap(void)
{
    int8_t d;
    uint32_t ts;
    for (uint32_t i = 0; i < 1000u; i++) {
        jog_ring_push(&r, (i & 1u) ? -1 : 1, i);
        if ((i % 3u) == 2u) {
            for (uint32_t k = 0; k < 3u; k++) {
                TEST_ASSERT_TRUE(jog_ring_pop(&r, &d, &ts));
                TEST_ASSERT_EQUAL_UINT32(i - 2u + k, ts);
            }
        }
    }
    TEST_ASSERT_TRUE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_UINT32(999u, ts);
    TEST_ASSERT_FALSE(jog_ring_pop(&r, &d, &ts));
    TEST_ASSERT_EQUAL_INT32(0, jog_ring_take_folded(&r));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_ring_pops_nothing);
    RUN_TEST(test_pop_returns_pushes_in_order);
    RUN_TEST(test_overflow_folds_into_signed_counter);
    RUN_TEST(test_ring_reusable_after_overflow);
    RUN_TEST(test_indices_wrap);
    return UNITY_END();
}

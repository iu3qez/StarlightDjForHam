/* Host tests for firmware/lib/quadrature.c (U5, KTD7 step 1). */
#include <stdint.h>

#include "quadrature.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* +1 sequence: 00 -> 01 -> 11 -> 10 -> 00. */
static const uint8_t forward[4] = {0u, 1u, 3u, 2u};

static void test_full_cycle_forward_gives_four_plus_one(void)
{
    int32_t sum = 0;
    for (unsigned i = 0; i < 4u; i++) {
        int8_t s = quadrature_step(forward[i], forward[(i + 1u) % 4u]);
        TEST_ASSERT_EQUAL_INT8(1, s);
        sum += s;
    }
    TEST_ASSERT_EQUAL_INT32(4, sum);
}

static void test_full_cycle_backward_gives_four_minus_one(void)
{
    for (unsigned i = 0; i < 4u; i++) {
        TEST_ASSERT_EQUAL_INT8(-1, quadrature_step(forward[(i + 1u) % 4u], forward[i]));
    }
}

static void test_no_change_gives_zero(void)
{
    for (uint8_t s = 0; s < 4u; s++) {
        TEST_ASSERT_EQUAL_INT8(0, quadrature_step(s, s));
    }
}

/* Plan U5: invalid transitions (00 to 11) emit nothing. */
static void test_invalid_transitions_give_zero(void)
{
    TEST_ASSERT_EQUAL_INT8(0, quadrature_step(0u, 3u));
    TEST_ASSERT_EQUAL_INT8(0, quadrature_step(3u, 0u));
    TEST_ASSERT_EQUAL_INT8(0, quadrature_step(1u, 2u));
    TEST_ASSERT_EQUAL_INT8(0, quadrature_step(2u, 1u));
}

static void test_full_table_is_antisymmetric_and_bounded(void)
{
    for (uint8_t p = 0; p < 4u; p++) {
        for (uint8_t n = 0; n < 4u; n++) {
            int8_t s = quadrature_step(p, n);
            TEST_ASSERT_TRUE(s >= -1 && s <= 1);
            TEST_ASSERT_EQUAL_INT8(-s, quadrature_step(n, p));
        }
    }
}

static void test_upper_bits_are_ignored(void)
{
    TEST_ASSERT_EQUAL_INT8(1, quadrature_step(0xFCu, 0x01u));
}

static void test_state_from_levels(void)
{
    TEST_ASSERT_EQUAL_UINT8(0u, quadrature_state(0u, 0u));
    TEST_ASSERT_EQUAL_UINT8(1u, quadrature_state(0u, 0x800u));
    TEST_ASSERT_EQUAL_UINT8(2u, quadrature_state(0x4u, 0u));
    TEST_ASSERT_EQUAL_UINT8(3u, quadrature_state(1u, 1u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_full_cycle_forward_gives_four_plus_one);
    RUN_TEST(test_full_cycle_backward_gives_four_minus_one);
    RUN_TEST(test_no_change_gives_zero);
    RUN_TEST(test_invalid_transitions_give_zero);
    RUN_TEST(test_full_table_is_antisymmetric_and_bounded);
    RUN_TEST(test_upper_bits_are_ignored);
    RUN_TEST(test_state_from_levels);
    return UNITY_END();
}

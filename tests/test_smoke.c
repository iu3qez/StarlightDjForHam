/* Proves that the host test harness builds and runs. Needs no firmware/lib sources. */
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void test_harness_runs(void)
{
    TEST_ASSERT_EQUAL_INT(1, 1);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_harness_runs);
    return UNITY_END();
}

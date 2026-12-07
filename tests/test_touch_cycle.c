/* Host tests for firmware/lib/touch_cycle.c: the touch window timing. */
#include <stdint.h>

#include "touch_cycle.h"
#include "unity.h"

static touch_cycle_t c;

void setUp(void) {}
void tearDown(void) {}

/* Polls every step_us from `from` (exclusive) to `to` (inclusive); returns
 * the first action other than NONE, or NONE. *at receives its time. */
static touch_cycle_action_t first_action(uint32_t from, uint32_t to, uint32_t step_us, uint32_t *at)
{
    for (uint32_t t = from + step_us; (uint32_t)(t - from) <= (uint32_t)(to - from); t += step_us) {
        touch_cycle_action_t act = touch_cycle_poll(&c, t);
        if (act != TOUCH_CYCLE_NONE) {
            *at = t;
            return act;
        }
    }
    return TOUCH_CYCLE_NONE;
}

/* The cycle starts in the gap: the first window opens after the gap. */
static void test_starts_in_gap_and_opens_after_gap(void)
{
    touch_cycle_init(&c, 1000u);
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_NONE, touch_cycle_poll(&c, 1000u + TOUCH_CYCLE_GAP_US - 1u));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_OPEN, touch_cycle_poll(&c, 1000u + TOUCH_CYCLE_GAP_US));
}

/* An open window closes at 5074 us, not before. */
static void test_window_closes_at_5074_us(void)
{
    touch_cycle_init(&c, 0u);
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_OPEN, touch_cycle_poll(&c, 100u));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_NONE, touch_cycle_poll(&c, 100u + 5073u));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_CLOSE, touch_cycle_poll(&c, 100u + 5074u));
}

/* After a close, nothing at +99 us, open at +100 us. */
static void test_gap_is_100_us(void)
{
    touch_cycle_init(&c, 0u);
    (void)touch_cycle_poll(&c, 100u);
    const uint32_t closed = 100u + 5074u;
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_CLOSE, touch_cycle_poll(&c, closed));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_NONE, touch_cycle_poll(&c, closed + 99u));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_OPEN, touch_cycle_poll(&c, closed + 100u));
}

/* A poll 2 ms late closes once; the next poll does not close again, and the
 * gap is timed from the late close. */
static void test_late_poll_closes_once(void)
{
    touch_cycle_init(&c, 0u);
    (void)touch_cycle_poll(&c, 100u);
    const uint32_t late = 100u + 5074u + 2000u;
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_CLOSE, touch_cycle_poll(&c, late));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_NONE, touch_cycle_poll(&c, late + 1u));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_OPEN, touch_cycle_poll(&c, late + 100u));
}

/* Polled every 10 us for several windows: actions alternate open, close. */
static void test_actions_alternate(void)
{
    touch_cycle_init(&c, 0u);
    uint32_t t = 0u;
    touch_cycle_action_t expect = TOUCH_CYCLE_OPEN;
    for (unsigned i = 0; i < 8u; i++) {
        uint32_t at = 0u;
        TEST_ASSERT_EQUAL(expect, first_action(t, t + 6000u, 10u, &at));
        t = at;
        expect = expect == TOUCH_CYCLE_OPEN ? TOUCH_CYCLE_CLOSE : TOUCH_CYCLE_OPEN;
    }
}

/* now_us wraps past 2^32 during a window: it still closes at 5074 us. */
static void test_window_across_wrap(void)
{
    const uint32_t start = 0xFFFFFFFFu - 1000u;
    touch_cycle_init(&c, start - 100u);
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_OPEN, touch_cycle_poll(&c, start));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_NONE, touch_cycle_poll(&c, start + 5073u));
    TEST_ASSERT_EQUAL(TOUCH_CYCLE_CLOSE, touch_cycle_poll(&c, start + 5074u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_starts_in_gap_and_opens_after_gap);
    RUN_TEST(test_window_closes_at_5074_us);
    RUN_TEST(test_gap_is_100_us);
    RUN_TEST(test_late_poll_closes_once);
    RUN_TEST(test_actions_alternate);
    RUN_TEST(test_window_across_wrap);
    return UNITY_END();
}

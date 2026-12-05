/* Host tests for firmware/lib/jog_filter.c: the rest rule (U5, KTD7 steps 2
 * and 4, R7, R8, AE2, AE3). */
#include <stdbool.h>
#include <stdint.h>

#include "jog_filter.h"
#include "unity.h"

/* profiles.toml: rest_timeout 50 ms, arming_count 2. */
static const jog_filter_config_t cfg = {.rest_timeout_us = 50000u, .arming_count = 2u};

static jog_filter_t f;

void setUp(void) { jog_filter_init(&f, &cfg); }
void tearDown(void) {}

#define MS(x) ((uint32_t)((x) * 1000u))

/* Feeds n counts of dir, the first at *t, then every step_us. Returns the sum
 * of released counts; *t ends at the time of the last count. */
static int32_t feed(int8_t dir, unsigned n, uint32_t *t, uint32_t step_us)
{
    int32_t sum = 0;
    for (unsigned i = 0; i < n; i++) {
        if (i > 0u) {
            *t += step_us;
        }
        sum += jog_filter_count(&f, dir, *t).counts;
    }
    return sum;
}

static void test_starts_at_rest(void)
{
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

static void test_single_count_from_rest_is_held(void)
{
    jog_release_t r = jog_filter_count(&f, 1, MS(10));
    TEST_ASSERT_EQUAL_INT32(0, r.counts);
    TEST_ASSERT_EQUAL(JOG_FILTER_ARMING, jog_filter_state(&f));
}

/* Covers AE2. +1 then -1 from rest emits nothing and returns to rest. */
static void test_ae2_plus_then_minus_from_rest_emits_nothing(void)
{
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, 1, MS(10)).counts);
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, -1, MS(11)).counts);
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

/* Covers AE3. One count every 40 ms from rest: released at the second count
 * (both counts, marked start), then one per count. */
static void test_ae3_slow_turn_40ms_emits_after_second_then_every_count(void)
{
    uint32_t t = MS(100);
    jog_release_t r = jog_filter_count(&f, 1, t);
    TEST_ASSERT_EQUAL_INT32(0, r.counts);
    t += MS(40);
    r = jog_filter_count(&f, 1, t);
    TEST_ASSERT_EQUAL_INT32(2, r.counts);
    TEST_ASSERT_TRUE(r.start);
    TEST_ASSERT_EQUAL(JOG_FILTER_MOVING, jog_filter_state(&f));
    for (unsigned i = 0; i < 20u; i++) {
        t += MS(40);
        jog_filter_tick(&f, t - 1u); /* ticks in between must not reach rest */
        r = jog_filter_count(&f, 1, t);
        TEST_ASSERT_EQUAL_INT32(1, r.counts);
        TEST_ASSERT_FALSE(r.start);
    }
}

/* One count every 60 ms: each pair re-arms from rest, so two messages at every
 * second count, and 10 counts give 10. */
static void test_60ms_counts_release_two_at_every_second_count(void)
{
    uint32_t t = MS(1000);
    int32_t total = 0;
    for (unsigned i = 0; i < 10u; i++) {
        jog_filter_tick(&f, t); /* the main loop tick before the count */
        jog_release_t r = jog_filter_count(&f, 1, t);
        TEST_ASSERT_EQUAL_INT32((i % 2u) == 1u ? 2 : 0, r.counts);
        total += r.counts;
        t += MS(60);
    }
    TEST_ASSERT_EQUAL_INT32(10, total);
}

/* Same, without any tick call: the count path checks the timeout itself. */
static void test_60ms_counts_without_tick_still_rearm(void)
{
    uint32_t t = MS(1000);
    TEST_ASSERT_EQUAL_INT32(10, feed(1, 10, &t, MS(60)));
}

/* A single +1 from rest followed 2 s later by -1 emits nothing. */
static void test_plus_then_minus_two_seconds_later_emits_nothing(void)
{
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, 1, MS(10)).counts);
    for (uint32_t ms = 11; ms < 2010u; ms++) {
        jog_filter_tick(&f, MS(ms));
    }
    TEST_ASSERT_EQUAL(JOG_FILTER_ARMING, jog_filter_state(&f));
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, -1, MS(2010)).counts);
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

/* R8: held counts do not time out, so a +1 and another +1 2 s later emit 2. */
static void test_held_count_does_not_time_out(void)
{
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, 1, MS(10)).counts);
    for (uint32_t ms = 11; ms < 2010u; ms++) {
        jog_filter_tick(&f, MS(ms));
    }
    TEST_ASSERT_EQUAL_INT32(2, jog_filter_count(&f, 1, MS(2010)).counts);
}

static void test_moving_returns_to_rest_after_timeout_tick(void)
{
    uint32_t t = MS(10);
    TEST_ASSERT_EQUAL_INT32(2, feed(1, 2, &t, MS(5)));
    jog_filter_tick(&f, t + MS(50) - 1u);
    TEST_ASSERT_EQUAL(JOG_FILTER_MOVING, jog_filter_state(&f));
    jog_filter_tick(&f, t + MS(50));
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
    /* From rest, the next count is held again. */
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, 1, t + MS(51)).counts);
}

/* KTD7 step 4: a reversal while moving is held and enters Arming. */
static void test_reversal_in_moving_enters_arming(void)
{
    uint32_t t = MS(10);
    TEST_ASSERT_EQUAL_INT32(6, feed(1, 6, &t, MS(5)));
    t += MS(5);
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, -1, t).counts);
    TEST_ASSERT_EQUAL(JOG_FILTER_ARMING, jog_filter_state(&f));
    t += MS(5);
    jog_release_t r = jog_filter_count(&f, -1, t);
    TEST_ASSERT_EQUAL_INT32(-2, r.counts);
    TEST_ASSERT_TRUE(r.start);
    t += MS(5);
    TEST_ASSERT_EQUAL_INT32(-1, jog_filter_count(&f, -1, t).counts);
}

/* KTD7 step 4: a reversal that nets back to 0 returns to rest. */
static void test_reversal_that_nets_to_zero_returns_to_rest(void)
{
    uint32_t t = MS(10);
    (void)feed(1, 6, &t, MS(5));
    t += MS(5);
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, -1, t).counts);
    t += MS(5);
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, 1, t).counts);
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

/* A turn at 5 ms per count, then -1/+1 alternating every 5 ms for 1 s: the
 * dither starts with the reversal and releases nothing after the turn. */
static void test_turn_then_dither_emits_nothing_after_turn(void)
{
    uint32_t t = MS(10);
    TEST_ASSERT_EQUAL_INT32(10, feed(1, 10, &t, MS(5)));
    int32_t after = 0;
    for (unsigned i = 0; i < 200u; i++) {
        t += MS(5);
        jog_filter_tick(&f, t);
        after += jog_filter_count(&f, (i % 2u) == 0u ? -1 : 1, t).counts;
        TEST_ASSERT_NOT_EQUAL(JOG_FILTER_MOVING, jog_filter_state(&f));
    }
    TEST_ASSERT_EQUAL_INT32(0, after);
}

/* KTD14: TIM5 wraps at 2^32 us; the timeout uses wrap-safe subtraction. */
static void test_timestamps_across_wrap(void)
{
    uint32_t t = 0xFFFFFFFFu - MS(100);
    TEST_ASSERT_EQUAL_INT32(2, feed(1, 2, &t, MS(40)));
    for (unsigned i = 0; i < 5u; i++) { /* crosses the wrap */
        t += MS(40);
        jog_filter_tick(&f, t - MS(1));
        TEST_ASSERT_EQUAL(JOG_FILTER_MOVING, jog_filter_state(&f));
        TEST_ASSERT_EQUAL_INT32(1, jog_filter_count(&f, 1, t).counts);
    }
    TEST_ASSERT_TRUE(t < MS(200)); /* the wrap really happened */
    jog_filter_tick(&f, t + MS(50));
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

/* A tick whose time is slightly older than the last count (count arrived
 * after the main loop read the clock) must not look like a 71 min gap. */
static void test_tick_older_than_last_count_is_not_a_timeout(void)
{
    uint32_t t = MS(10);
    (void)feed(1, 2, &t, MS(5));
    jog_filter_tick(&f, t - 3u);
    TEST_ASSERT_EQUAL(JOG_FILTER_MOVING, jog_filter_state(&f));
}

static void test_zero_direction_is_ignored(void)
{
    TEST_ASSERT_EQUAL_INT32(0, jog_filter_count(&f, 0, MS(1)).counts);
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

static void test_anticlockwise_turn_releases_negative_counts(void)
{
    uint32_t t = MS(10);
    TEST_ASSERT_EQUAL_INT32(-10, feed(-1, 10, &t, MS(5)));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_starts_at_rest);
    RUN_TEST(test_single_count_from_rest_is_held);
    RUN_TEST(test_ae2_plus_then_minus_from_rest_emits_nothing);
    RUN_TEST(test_ae3_slow_turn_40ms_emits_after_second_then_every_count);
    RUN_TEST(test_60ms_counts_release_two_at_every_second_count);
    RUN_TEST(test_60ms_counts_without_tick_still_rearm);
    RUN_TEST(test_plus_then_minus_two_seconds_later_emits_nothing);
    RUN_TEST(test_held_count_does_not_time_out);
    RUN_TEST(test_moving_returns_to_rest_after_timeout_tick);
    RUN_TEST(test_reversal_in_moving_enters_arming);
    RUN_TEST(test_reversal_that_nets_to_zero_returns_to_rest);
    RUN_TEST(test_turn_then_dither_emits_nothing_after_turn);
    RUN_TEST(test_timestamps_across_wrap);
    RUN_TEST(test_tick_older_than_last_count_is_not_a_timeout);
    RUN_TEST(test_zero_direction_is_ignored);
    RUN_TEST(test_anticlockwise_turn_releases_negative_counts);
    return UNITY_END();
}

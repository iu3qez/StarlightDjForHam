/* Jog touch decision (firmware/lib/touch.c): two levels, 0.8 and 0.9 x base.
 * Counts are taken from ~/starlight/touch.log and touch2.log where they matter. */
#include "touch.h"
#include "unity.h"

static touch_wheel_t w;

void setUp(void)
{
    touch_init(&w);
}

void tearDown(void)
{
}

static bool feed(uint16_t count, unsigned n)
{
    bool t = false;
    for (unsigned i = 0; i < n; i++) {
        t = touch_update(&w, count);
    }
    return t;
}

static bool feed_seq(const uint16_t *counts, unsigned n)
{
    bool all = true;
    for (unsigned i = 0; i < n; i++) {
        all = touch_update(&w, counts[i]) && all;
    }
    return all;
}

/* Learnt, untouched baseline of `count`. */
static void settle(uint16_t count)
{
    (void)feed(count, TOUCH_STABLE_WINDOWS + 1u);
    TEST_ASSERT_EQUAL_UINT16(count, w.base);
    TEST_ASSERT_FALSE(w.touched);
}

static void test_no_touch_before_baseline(void)
{
    TEST_ASSERT_FALSE(touch_update(&w, 1000u));
    TEST_ASSERT_FALSE(touch_update(&w, 500u));
    TEST_ASSERT_FALSE(touch_update(&w, 500u));
    TEST_ASSERT_EQUAL_UINT16(0u, w.base);
}

static void test_baseline_learnt_after_51_stable_windows(void)
{
    (void)feed(1000u, TOUCH_STABLE_WINDOWS);
    TEST_ASSERT_EQUAL_UINT16(0u, w.base);
    (void)feed(1000u, 1u);
    TEST_ASSERT_EQUAL_UINT16(1000u, w.base);
}

static void test_floor_is_512_before_baseline(void)
{
    (void)feed(500u, 2u);
    TEST_ASSERT_EQUAL_UINT8(0u, w.stable);
    (void)touch_update(&w, 520u); /* span 20 from 500, above 512: stable */
    TEST_ASSERT_EQUAL_UINT8(1u, w.stable);
}

static void test_set_below_0_8(void)
{
    settle(1000u);
    TEST_ASSERT_FALSE(touch_update(&w, 800u)); /* not below 0.8 x base */
    TEST_ASSERT_TRUE(touch_update(&w, 799u));
}

static void test_release_above_0_9(void)
{
    settle(1000u);
    (void)feed(500u, 3u);
    TEST_ASSERT_TRUE(touch_update(&w, 900u)); /* not above 0.9 x base */
    TEST_ASSERT_FALSE(touch_update(&w, 901u));
}

/* Jog A, run 2: light contact spread over 0.50-0.80 x base. With the stock
 * 2/5 rule these cleared the flag. */
static void test_light_contact_held(void)
{
    static const uint16_t held[] = {780u, 690u, 650u, 700u, 760u, 720u, 680u, 640u, 820u, 850u, 790u};
    settle(1000u);
    TEST_ASSERT_TRUE(feed_seq(held, sizeof held / sizeof held[0]));
}

/* A hand between the levels for a long time is not learnt as the baseline. */
static void test_held_touch_not_learnt(void)
{
    settle(1000u);
    (void)feed(700u, 1u);
    TEST_ASSERT_TRUE(feed(850u, 500u));
    TEST_ASSERT_EQUAL_UINT16(1000u, w.base);
}

static void test_no_hand_noise_does_not_set(void)
{
    static const uint16_t noise[] = {985u, 960u, 1003u, 952u, 998u, 971u, 1000u, 955u};
    settle(1000u);
    for (unsigned i = 0; i < sizeof noise / sizeof noise[0]; i++) {
        TEST_ASSERT_FALSE(touch_update(&w, noise[i]));
    }
}

/* Untouched count drifting down to 0.85 x base: the baseline follows, so a
 * later touch is still measured against the real untouched count. */
static void test_baseline_follows_drift_down(void)
{
    settle(1000u);
    for (uint16_t c = 1000u; c >= 850u; c -= 25u) {
        (void)feed(c, 2u * (TOUCH_STABLE_WINDOWS + 1u)); /* one unstable window, then 51 stable */
    }
    TEST_ASSERT_EQUAL_UINT16(850u, w.base);
    TEST_ASSERT_FALSE(w.touched);
    TEST_ASSERT_TRUE(touch_update(&w, 600u)); /* 0.71 x 850 */
}

static void test_baseline_follows_rise(void)
{
    settle(1000u);
    for (uint16_t c = 1000u; c <= 1100u; c += 10u) {
        (void)feed(c, 6u);
    }
    (void)feed(1100u, TOUCH_STABLE_WINDOWS + 1u);
    TEST_ASSERT_EQUAL_UINT16(1100u, w.base);
    TEST_ASSERT_FALSE(w.touched);
}

/* A window with no edge (pad drive or oscillator not running) reads as a
 * hand once a baseline exists: 0 is below 0.8 x base. The operating main
 * loop masks it (firmware/src/main.c, touch_poll()). */
static void test_zero_count_reads_as_touch_after_baseline(void)
{
    settle(900u);
    TEST_ASSERT_TRUE(touch_update(&w, 0u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_no_touch_before_baseline);
    RUN_TEST(test_baseline_learnt_after_51_stable_windows);
    RUN_TEST(test_floor_is_512_before_baseline);
    RUN_TEST(test_set_below_0_8);
    RUN_TEST(test_release_above_0_9);
    RUN_TEST(test_light_contact_held);
    RUN_TEST(test_held_touch_not_learnt);
    RUN_TEST(test_no_hand_noise_does_not_set);
    RUN_TEST(test_baseline_follows_drift_down);
    RUN_TEST(test_baseline_follows_rise);
    RUN_TEST(test_zero_count_reads_as_touch_after_baseline);
    return UNITY_END();
}

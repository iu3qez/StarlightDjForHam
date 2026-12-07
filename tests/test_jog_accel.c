/* Host tests for firmware/lib/jog_accel.c, alone and behind jog_filter
 * (U5, KD2, KTD7 steps 3 and 4, R5, R6, AE1). */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "jog_accel.h"
#include "jog_filter.h"
#include "midi_queue.h"
#include "quadrature.h"
#include "unity.h"

/* The profiles.toml starting values (KTD7 step 3), in the layout of the
 * generated starlight_jog_accel_bands[]. */
static const jog_accel_band_t bands[] = {
    {1, -1, -1},
    {2, 2500, 3000},
    {4, 1000, 1200},
};
static const jog_accel_config_t acfg = {.bands = bands, .band_count = 3u, .smoothing_counts = 4u};
static const jog_filter_config_t fcfg = {.rest_timeout_us = 50000u, .arming_count = 2u};

static jog_accel_t a;
static jog_filter_t f;
static uint32_t t;

void setUp(void)
{
    jog_accel_init(&a, &acfg);
    jog_filter_init(&f, &fcfg);
    t = 1000000u;
}
void tearDown(void) {}

#define US(x) ((uint32_t)(x))
#define MS(x) ((uint32_t)((x) * 1000u))

/* n counts of dir, each step_us after the previous one (the first too). */
static int32_t turn(int8_t dir, unsigned n, uint32_t step_us)
{
    int32_t sum = 0;
    for (unsigned i = 0; i < n; i++) {
        t += step_us;
        sum += jog_accel_process(&a, &f, dir, t);
    }
    return sum;
}

/* ---- AE1, R5, R6 ---------------------------------------------------------- */

/* midi_queue sink for the value-127 check. */
static uint8_t pkts[256][4];
static uint32_t npkts;
static bool sink(void *ctx, const uint8_t p[4])
{
    (void)ctx;
    if (npkts >= 256u) {
        return false;
    }
    memcpy(pkts[npkts++], p, 4);
    return true;
}

/* Covers AE1. Ten counts clockwise at 5 ms each emit ten value-127 messages. */
static void test_ae1_ten_slow_counts_emit_ten_cw_messages(void)
{
    static const midi_queue_config_t qcfg = {
        .jog = {{.channel = 1, .cc = 1}, {.channel = 1, .cc = 2}},
        .pending_cap = 512,
        .per_tick_budget = 8,
    };
    static midi_queue_t q;
    midi_queue_init(&q, &qcfg);
    midi_queue_set_active(&q, true);
    npkts = 0;

    const int32_t expected[10] = {0, 2, 1, 1, 1, 1, 1, 1, 1, 1};
    for (unsigned i = 0; i < 10u; i++) {
        t += MS(5);
        int32_t m = jog_accel_process(&a, &f, 1, t);
        TEST_ASSERT_EQUAL_INT32(expected[i], m);
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, m);
        midi_queue_tick(&q);
        (void)midi_queue_drain(&q, sink, NULL);
    }
    TEST_ASSERT_EQUAL_UINT32(10u, npkts);
    for (uint32_t i = 0; i < npkts; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x0Bu, pkts[i][0]);
        TEST_ASSERT_EQUAL_HEX8(0xB0u, pkts[i][1]);
        TEST_ASSERT_EQUAL_HEX8(1u, pkts[i][2]);
        TEST_ASSERT_EQUAL_HEX8(MIDI_QUEUE_JOG_VALUE_CW, pkts[i][3]);
    }
}

/* Covers AE1. Ten counts at 0.8 ms each, after the first two, emit at x4. */
static void test_ae1_ten_fast_counts_after_first_two_emit_at_x4(void)
{
    TEST_ASSERT_EQUAL_INT32(2, turn(1, 2, US(800)));
    for (unsigned i = 0; i < 10u; i++) {
        TEST_ASSERT_EQUAL_INT32(4, turn(1, 1, US(800)));
    }
    TEST_ASSERT_EQUAL_UINT8(4u, jog_accel_multiplier(&a));
}

static void test_anticlockwise_fast_counts_emit_negative_x4(void)
{
    TEST_ASSERT_EQUAL_INT32(-2, turn(-1, 2, US(800)));
    TEST_ASSERT_EQUAL_INT32(-40, turn(-1, 10, US(800)));
}

/* R6: the middle band. 2.0 ms is below the 2.5 ms rising threshold of x2 and
 * above the 1.0 ms rising threshold of x4. */
static void test_middle_speed_selects_x2(void)
{
    (void)turn(1, 2, US(2000));
    TEST_ASSERT_EQUAL_INT32(20, turn(1, 10, US(2000)));
    TEST_ASSERT_EQUAL_UINT8(2u, jog_accel_multiplier(&a));
}

/* ---- Hysteresis and smoothing -------------------------------------------- */

/* An interval alternating between 2.4 ms and 2.6 ms does not flip the
 * multiplier on every count. */
static void test_alternating_2400_2600_does_not_flip_every_count(void)
{
    (void)turn(1, 2, US(2400));
    uint8_t prev = jog_accel_multiplier(&a);
    unsigned changes = 0;
    for (unsigned i = 0; i < 100u; i++) {
        (void)turn(1, 1, (i % 2u) == 0u ? US(2600) : US(2400));
        uint8_t m = jog_accel_multiplier(&a);
        if (m != prev) {
            changes++;
        }
        prev = m;
    }
    TEST_ASSERT_LESS_OR_EQUAL_UINT(1u, changes);
}

/* Between the rising (2.5 ms) and falling (3.0 ms) thresholds the band holds. */
static void test_x2_holds_between_rising_and_falling_threshold(void)
{
    (void)turn(1, 2, US(2400));
    (void)turn(1, 8, US(2400));
    TEST_ASSERT_EQUAL_UINT8(2u, jog_accel_multiplier(&a));
    (void)turn(1, 20, US(2800));
    TEST_ASSERT_EQUAL_UINT8(2u, jog_accel_multiplier(&a));
    (void)turn(1, 8, US(3100));
    TEST_ASSERT_EQUAL_UINT8(1u, jog_accel_multiplier(&a));
}

/* Slow speed does not reach x2 from x1 between 2.5 ms and 3.0 ms. */
static void test_x1_holds_between_rising_and_falling_threshold(void)
{
    (void)turn(1, 2, US(2800));
    (void)turn(1, 20, US(2800));
    TEST_ASSERT_EQUAL_UINT8(1u, jog_accel_multiplier(&a));
}

static void test_x4_holds_until_its_falling_threshold(void)
{
    (void)turn(1, 2, US(800));
    (void)turn(1, 8, US(800));
    TEST_ASSERT_EQUAL_UINT8(4u, jog_accel_multiplier(&a));
    (void)turn(1, 20, US(1100));
    TEST_ASSERT_EQUAL_UINT8(4u, jog_accel_multiplier(&a));
    (void)turn(1, 8, US(1300));
    TEST_ASSERT_EQUAL_UINT8(2u, jog_accel_multiplier(&a));
}

/* Smoothing: one short interval among long ones does not jump to x4. */
static void test_single_short_interval_is_smoothed(void)
{
    (void)turn(1, 2, US(5000));
    (void)turn(1, 4, US(5000));
    TEST_ASSERT_EQUAL_INT32(1, turn(1, 1, US(500)));
    TEST_ASSERT_EQUAL_UINT8(1u, jog_accel_multiplier(&a));
}

/* ---- Reversal and rest (KTD7 step 4) ------------------------------------- */

/* A reversal while at x4 drops to x1 and emits from the second opposite count. */
static void test_reversal_at_x4_drops_to_x1_and_emits_from_second_count(void)
{
    (void)turn(1, 12, US(800));
    TEST_ASSERT_EQUAL_UINT8(4u, jog_accel_multiplier(&a));
    TEST_ASSERT_EQUAL_INT32(0, turn(-1, 1, US(800)));
    TEST_ASSERT_EQUAL_INT32(-2, turn(-1, 1, US(800)));
    TEST_ASSERT_EQUAL_UINT8(1u, jog_accel_multiplier(&a));
}

/* A turn at 5 ms per count followed by -1/+1 alternating every 5 ms for 1 s
 * emits nothing after the turn. */
static void test_turn_then_dither_emits_nothing(void)
{
    TEST_ASSERT_EQUAL_INT32(10, turn(1, 10, MS(5)));
    int32_t after = 0;
    for (unsigned i = 0; i < 200u; i++) {
        after += turn((i % 2u) == 0u ? -1 : 1, 1, MS(5));
    }
    TEST_ASSERT_EQUAL_INT32(0, after);
}

/* After the rest timeout the next movement starts again at x1. */
static void test_rest_restarts_at_x1(void)
{
    (void)turn(1, 12, US(800));
    TEST_ASSERT_EQUAL_UINT8(4u, jog_accel_multiplier(&a));
    jog_filter_tick(&f, t + MS(50));
    TEST_ASSERT_EQUAL_INT32(0, turn(1, 1, MS(60)));
    TEST_ASSERT_EQUAL_INT32(2, turn(1, 1, US(800)));
    TEST_ASSERT_EQUAL_UINT8(1u, jog_accel_multiplier(&a));
}

/* KTD14: an interval across the TIM5 wrap is measured correctly. */
static void test_fast_spin_across_timestamp_wrap_stays_x4(void)
{
    t = 0xFFFFFFFFu - US(4000);
    (void)turn(1, 6, US(800));
    TEST_ASSERT_EQUAL_UINT8(4u, jog_accel_multiplier(&a));
    TEST_ASSERT_EQUAL_INT32(40, turn(1, 10, US(800)));
    TEST_ASSERT_TRUE(t < US(20000));
}

/* ---- Decode in front of the pipeline --------------------------------------- */

/* Invalid transitions (00 to 11) emit nothing: they decode to 0 and the
 * driver pushes nothing. */
static void test_invalid_transitions_emit_nothing(void)
{
    uint8_t prev = 0u;
    int32_t sum = 0;
    for (unsigned i = 0; i < 100u; i++) {
        uint8_t next = (i % 2u) == 0u ? 3u : 0u;
        int8_t d = quadrature_step(prev, next);
        prev = next;
        t += US(800);
        if (d != 0) {
            sum += jog_accel_process(&a, &f, d, t);
        }
    }
    TEST_ASSERT_EQUAL_INT32(0, sum);
    TEST_ASSERT_EQUAL(JOG_FILTER_REST, jog_filter_state(&f));
}

/* A clean 4x sequence decodes to one count per edge. */
static void test_decoded_sequence_feeds_counts(void)
{
    static const uint8_t seq[4] = {0u, 1u, 3u, 2u};
    uint8_t prev = 0u;
    int32_t sum = 0;
    for (unsigned i = 1; i <= 10u; i++) {
        uint8_t next = seq[i % 4u];
        int8_t d = quadrature_step(prev, next);
        prev = next;
        t += MS(5);
        sum += jog_accel_process(&a, &f, d, t);
    }
    TEST_ASSERT_EQUAL_INT32(10, sum);
}

/* ---- jog_accel alone ------------------------------------------------------- */

static void test_apply_zero_release_emits_nothing(void)
{
    jog_release_t r = {0, false};
    TEST_ASSERT_EQUAL_INT32(0, jog_accel_apply(&a, r, t));
}

static void test_start_release_is_emitted_at_x1_and_resets(void)
{
    (void)turn(1, 12, US(800));
    jog_release_t r = {-2, true};
    TEST_ASSERT_EQUAL_INT32(-2, jog_accel_apply(&a, r, t + US(800)));
    TEST_ASSERT_EQUAL_UINT8(1u, jog_accel_multiplier(&a));
}

/* ---- Touch factor: a hand on the jog top multiplies the band multiplier ---- */

static const jog_accel_config_t tcfg = {
    .bands = bands, .band_count = 3u, .smoothing_counts = 4u, .touch_multiplier = 4u};

static void touch_setup(bool touched)
{
    jog_accel_init(&a, &tcfg);
    jog_accel_set_touch(&a, touched);
}

/* Untouched with a factor of 4 configured: ten counts at 5 ms emit ten, and
 * fast counts reach x4, as without a factor. */
static void test_untouched_keeps_today_bands(void)
{
    touch_setup(false);
    TEST_ASSERT_EQUAL_INT32(10, turn(1, 10, MS(5)));
    jog_filter_init(&f, &fcfg);
    touch_setup(false);
    TEST_ASSERT_EQUAL_INT32(2, turn(1, 2, US(800)));
    TEST_ASSERT_EQUAL_INT32(4, turn(1, 1, US(800)));
}

/* Touched: ten counts at 5 ms emit 40. */
static void test_touched_slow_counts_emit_x4(void)
{
    touch_setup(true);
    TEST_ASSERT_EQUAL_INT32(40, turn(1, 10, MS(5)));
}

/* Touched: counts at 0.8 ms each emit 16 per count once in band x4. */
static void test_touched_fast_counts_emit_x16(void)
{
    touch_setup(true);
    (void)turn(1, 2, US(800));
    TEST_ASSERT_EQUAL_INT32(16, turn(1, 1, US(800)));
    TEST_ASSERT_EQUAL_INT32(160, turn(1, 10, US(800)));
}

/* Touched: the arming release of 2 counts emits 8. */
static void test_touched_start_release_emits_x4(void)
{
    touch_setup(true);
    TEST_ASSERT_EQUAL_INT32(0, turn(1, 1, MS(5)));
    TEST_ASSERT_EQUAL_INT32(8, turn(1, 1, MS(5)));
}

/* Touch released mid-turn in band x2: the next count emits 2, not 8. */
static void test_touch_released_mid_turn_drops_to_band(void)
{
    touch_setup(true);
    (void)turn(1, 10, US(2000));
    TEST_ASSERT_EQUAL_UINT8(2u, jog_accel_multiplier(&a));
    TEST_ASSERT_EQUAL_INT32(8, turn(1, 1, US(2000)));
    jog_accel_set_touch(&a, false);
    TEST_ASSERT_EQUAL_INT32(2, turn(1, 1, US(2000)));
    jog_accel_set_touch(&a, true);
    TEST_ASSERT_EQUAL_INT32(8, turn(1, 1, US(2000)));
}

/* A factor of 0 (not configured) reads as 1: touched equals untouched. */
static void test_touch_without_factor_changes_nothing(void)
{
    jog_accel_set_touch(&a, true);
    TEST_ASSERT_EQUAL_INT32(10, turn(1, 10, MS(5)));
}

/* A reset (new movement, reversal, mount gate) keeps the touch state. */
static void test_reset_keeps_touch(void)
{
    touch_setup(true);
    jog_accel_reset(&a);
    jog_release_t r = {2, true};
    TEST_ASSERT_EQUAL_INT32(8, jog_accel_apply(&a, r, t));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ae1_ten_slow_counts_emit_ten_cw_messages);
    RUN_TEST(test_ae1_ten_fast_counts_after_first_two_emit_at_x4);
    RUN_TEST(test_anticlockwise_fast_counts_emit_negative_x4);
    RUN_TEST(test_middle_speed_selects_x2);
    RUN_TEST(test_alternating_2400_2600_does_not_flip_every_count);
    RUN_TEST(test_x2_holds_between_rising_and_falling_threshold);
    RUN_TEST(test_x1_holds_between_rising_and_falling_threshold);
    RUN_TEST(test_x4_holds_until_its_falling_threshold);
    RUN_TEST(test_single_short_interval_is_smoothed);
    RUN_TEST(test_reversal_at_x4_drops_to_x1_and_emits_from_second_count);
    RUN_TEST(test_turn_then_dither_emits_nothing);
    RUN_TEST(test_rest_restarts_at_x1);
    RUN_TEST(test_fast_spin_across_timestamp_wrap_stays_x4);
    RUN_TEST(test_invalid_transitions_emit_nothing);
    RUN_TEST(test_decoded_sequence_feeds_counts);
    RUN_TEST(test_apply_zero_release_emits_nothing);
    RUN_TEST(test_start_release_is_emitted_at_x1_and_resets);
    RUN_TEST(test_untouched_keeps_today_bands);
    RUN_TEST(test_touched_slow_counts_emit_x4);
    RUN_TEST(test_touched_fast_counts_emit_x16);
    RUN_TEST(test_touched_start_release_emits_x4);
    RUN_TEST(test_touch_released_mid_turn_drops_to_band);
    RUN_TEST(test_touch_without_factor_changes_nothing);
    RUN_TEST(test_reset_keeps_touch);
    return UNITY_END();
}

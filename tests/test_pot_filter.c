/* Host tests for firmware/lib/pot_filter.c (U6, KTD8, R9, R10, R11). */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "pot_filter.h"
#include "unity.h"

/* Values from profiles.toml: hysteresis 256, rail clamp 1.5 %, ranks 1, 2 and
 * 4 assigned (indexes 0, 1, 3). Rank 3 (PA5, index 2) is unassigned (KTD8). */
#define HYST 256u
#define RANK1 0u
#define RANK3 2u
#define ASSIGNED_MASK ((1u << 0) | (1u << 1) | (1u << 3))

/* 1.5 % of 65520 is 982.8, so the bands are raw <= 982 and raw >= 64538. */
#define CLAMP_LOW  982u
#define CLAMP_HIGH 64538u

static const pot_filter_config_t cfg = {
    .hysteresis = HYST,
    .rail_clamp_x10 = 15,
    .assigned_mask = ASSIGNED_MASK,
};

static pot_filter_t f;

#define OUT_MAX 1024u
static uint8_t out[OUT_MAX];
static uint32_t n_out;

void setUp(void)
{
    n_out = 0;
    memset(out, 0, sizeof out);
    pot_filter_init(&f, &cfg);
    pot_filter_set_active(&f, true);
}

void tearDown(void) {}

/* Feeds one sample and records any emitted value. Returns true on emit. */
static bool feed(unsigned rank, uint16_t raw)
{
    uint8_t v = 0xFF;
    const bool sent = pot_filter_update(&f, rank, raw, &v);
    if (sent) {
        TEST_ASSERT_TRUE_MESSAGE(v <= 127u, "emitted value above 127");
        TEST_ASSERT_TRUE(n_out < OUT_MAX);
        out[n_out++] = v;
    }
    return sent;
}

/* Deterministic noise in [-amp, +amp]. */
static uint32_t lcg = 12345u;
static int32_t noise(int32_t amp)
{
    lcg = lcg * 1103515245u + 12345u;
    return (int32_t)((lcg >> 16) % (uint32_t)(2 * amp + 1)) - amp;
}

static void test_clamp_limits_from_config(void)
{
    TEST_ASSERT_EQUAL_UINT16(CLAMP_LOW, f.clamp_low);
    TEST_ASSERT_EQUAL_UINT16(CLAMP_HIGH, f.clamp_high);
    TEST_ASSERT_EQUAL_UINT8(0, pot_filter_value(&f, CLAMP_LOW));
    TEST_ASSERT_EQUAL_UINT8(1, pot_filter_value(&f, CLAMP_LOW + 1u));
    TEST_ASSERT_EQUAL_UINT8(126, pot_filter_value(&f, CLAMP_HIGH - 1u));
    TEST_ASSERT_EQUAL_UINT8(127, pot_filter_value(&f, CLAMP_HIGH));
    TEST_ASSERT_EQUAL_UINT8(58, pot_filter_value(&f, 30000u)); /* 30000 >> 9 */
}

static void test_rail_band_width(void)
{
    TEST_ASSERT_EQUAL_UINT16(CLAMP_LOW, pot_filter_rail_band(15u));
    TEST_ASSERT_EQUAL_UINT16(0u, pot_filter_rail_band(0u));
    TEST_ASSERT_EQUAL_UINT16(6552u, pot_filter_rail_band(100u)); /* 10 % */
    TEST_ASSERT_EQUAL_UINT16(POT_FILTER_RAW_MAX, pot_filter_rail_band(1000u));
}

static void test_wander_100_emits_nothing_after_first_send(void)
{
    feed(RANK1, 30000u); /* baseline */
    TEST_ASSERT_TRUE(feed(RANK1, 31000u));
    TEST_ASSERT_EQUAL_UINT8(31000u >> 9, out[0]);
    for (int i = 0; i < 5000; i++) {
        feed(RANK1, (uint16_t)(31000 + noise(100)));
    }
    TEST_ASSERT_EQUAL_UINT32(1, n_out);
}

static void test_sweep_emits_0_to_127_rising(void)
{
    feed(RANK1, 0u); /* baseline */
    for (uint32_t raw = 0; raw <= POT_FILTER_RAW_MAX; raw += 16u) {
        feed(RANK1, (uint16_t)raw);
    }
    TEST_ASSERT_EQUAL_UINT32(128, n_out);
    for (uint32_t i = 0; i < n_out; i++) {
        TEST_ASSERT_EQUAL_UINT8(i, out[i]);
    }
}

static void test_bottom_band_emits_0_with_noise_above_0(void)
{
    feed(RANK1, 30000u);
    TEST_ASSERT_TRUE(feed(RANK1, 600u));
    TEST_ASSERT_EQUAL_UINT8(0, out[0]);
    for (int i = 0; i < 5000; i++) {
        feed(RANK1, (uint16_t)(600 + noise(300))); /* 300..900, always above 0 */
    }
    TEST_ASSERT_EQUAL_UINT32(1, n_out);
}

static void test_bottom_band_reached_by_a_move_below_hysteresis(void)
{
    /* Last send at 1100 (value 2), end stop reads 900 (900 >> 9 is 1). */
    feed(RANK1, 30000u);
    TEST_ASSERT_TRUE(feed(RANK1, 1100u));
    TEST_ASSERT_EQUAL_UINT8(2, out[0]);
    TEST_ASSERT_TRUE(feed(RANK1, 900u));
    TEST_ASSERT_EQUAL_UINT8(0, out[1]);
    /* Noise across the band edge does not dither between 0 and 1. */
    for (int i = 0; i < 5000; i++) {
        feed(RANK1, (uint16_t)(CLAMP_LOW + noise(100)));
    }
    TEST_ASSERT_EQUAL_UINT32(2, n_out);
}

static void test_top_band_emits_127(void)
{
    feed(RANK1, 30000u);
    TEST_ASSERT_TRUE(feed(RANK1, 64600u)); /* 64600 >> 9 is 126 */
    TEST_ASSERT_EQUAL_UINT8(127, out[0]);
    for (int i = 0; i < 5000; i++) {
        feed(RANK1, (uint16_t)(65200 + noise(300)));
    }
    TEST_ASSERT_EQUAL_UINT32(1, n_out);

    /* From a send at 64300 (value 125), a 240-count move into the band sends 127. */
    pot_filter_set_active(&f, false);
    pot_filter_set_active(&f, true);
    n_out = 0;
    feed(RANK1, 30000u);
    TEST_ASSERT_TRUE(feed(RANK1, 64300u));
    TEST_ASSERT_EQUAL_UINT8(125, out[0]);
    TEST_ASSERT_TRUE(feed(RANK1, 64540u));
    TEST_ASSERT_EQUAL_UINT8(127, out[1]);
    for (int i = 0; i < 5000; i++) {
        feed(RANK1, (uint16_t)(CLAMP_HIGH + noise(100)));
    }
    TEST_ASSERT_EQUAL_UINT32(2, n_out);
}

static void test_unassigned_rank_never_emits(void)
{
    feed(RANK3, 0u);
    for (uint32_t raw = 0; raw <= POT_FILTER_RAW_MAX; raw += 16u) {
        feed(RANK3, (uint16_t)raw);
    }
    for (uint32_t raw = POT_FILTER_RAW_MAX; raw > 0; raw -= 16u) {
        feed(RANK3, (uint16_t)raw);
    }
    TEST_ASSERT_EQUAL_UINT32(0, n_out);
    /* Out-of-range rank index. */
    TEST_ASSERT_FALSE(feed(POT_FILTER_RANK_COUNT, 0u));
    TEST_ASSERT_FALSE(feed(POT_FILTER_RANK_COUNT, 60000u));
}

static void test_nothing_before_mount_first_value_only_on_move(void)
{
    pot_filter_init(&f, &cfg); /* inactive */
    for (uint32_t raw = 0; raw <= POT_FILTER_RAW_MAX; raw += 64u) {
        feed(RANK1, (uint16_t)raw);
    }
    TEST_ASSERT_EQUAL_UINT32(0, n_out);

    pot_filter_set_active(&f, true);
    /* First sample after mount is the baseline, far from the pre-mount samples. */
    TEST_ASSERT_FALSE(feed(RANK1, 20000u));
    for (int i = 0; i < 1000; i++) {
        feed(RANK1, (uint16_t)(20000 + noise(100)));
    }
    TEST_ASSERT_EQUAL_UINT32(0, n_out);
    /* Moves 300 counts; the value is still 39, and the first send goes out anyway. */
    TEST_ASSERT_TRUE(feed(RANK1, 20300u));
    TEST_ASSERT_EQUAL_UINT8(20300u >> 9, out[0]);
}

static void test_no_send_at_mount_with_pot_resting_on_a_rail(void)
{
    feed(RANK1, 10u); /* baseline inside the bottom band */
    for (int i = 0; i < 1000; i++) {
        feed(RANK1, (uint16_t)(100 + noise(90)));
    }
    TEST_ASSERT_EQUAL_UINT32(0, n_out);
}

static void test_unmount_and_remount_take_new_baseline(void)
{
    feed(RANK1, 20000u);
    TEST_ASSERT_TRUE(feed(RANK1, 30000u));
    pot_filter_set_active(&f, false);
    TEST_ASSERT_FALSE(feed(RANK1, 50000u));
    pot_filter_set_active(&f, true);
    TEST_ASSERT_FALSE(feed(RANK1, 40000u)); /* baseline, not a move from 30000 */
    TEST_ASSERT_EQUAL_UINT32(1, n_out);
}

static void test_move_exactly_at_threshold(void)
{
    feed(RANK1, 10000u); /* baseline, value 19 */
    TEST_ASSERT_FALSE(feed(RANK1, 10000u + HYST - 1u)); /* value 20, but 255 counts */
    TEST_ASSERT_TRUE(feed(RANK1, 10000u + HYST));       /* 256 counts */
    TEST_ASSERT_EQUAL_UINT8(20, out[0]);
    TEST_ASSERT_FALSE(feed(RANK1, 10256u - HYST + 1u)); /* back 255 */
    TEST_ASSERT_TRUE(feed(RANK1, 10256u - HYST));       /* back 256, value 19 */
    TEST_ASSERT_EQUAL_UINT8(19, out[1]);
}

static void test_slow_drift_below_threshold_never_emits(void)
{
    feed(RANK1, 19000u);
    TEST_ASSERT_TRUE(feed(RANK1, 20000u));
    for (uint32_t raw = 20000u; raw <= 20000u + HYST - 1u; raw++) {
        for (int k = 0; k < 10; k++) {
            feed(RANK1, (uint16_t)raw);
        }
    }
    for (uint32_t raw = 20000u + HYST - 1u; raw >= 20000u - HYST + 1u; raw--) {
        for (int k = 0; k < 10; k++) {
            feed(RANK1, (uint16_t)raw);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(1, n_out);
}

static void test_ranks_are_independent(void)
{
    feed(RANK1, 10000u);
    feed(1u, 50000u);
    TEST_ASSERT_TRUE(feed(1u, 40000u));
    TEST_ASSERT_FALSE(feed(RANK1, 10050u));
    TEST_ASSERT_EQUAL_UINT32(1, n_out);
    TEST_ASSERT_EQUAL_UINT8(40000u >> 9, out[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_clamp_limits_from_config);
    RUN_TEST(test_rail_band_width);
    RUN_TEST(test_wander_100_emits_nothing_after_first_send);
    RUN_TEST(test_sweep_emits_0_to_127_rising);
    RUN_TEST(test_bottom_band_emits_0_with_noise_above_0);
    RUN_TEST(test_bottom_band_reached_by_a_move_below_hysteresis);
    RUN_TEST(test_top_band_emits_127);
    RUN_TEST(test_unassigned_rank_never_emits);
    RUN_TEST(test_nothing_before_mount_first_value_only_on_move);
    RUN_TEST(test_no_send_at_mount_with_pot_resting_on_a_rail);
    RUN_TEST(test_unmount_and_remount_take_new_baseline);
    RUN_TEST(test_move_exactly_at_threshold);
    RUN_TEST(test_slow_drift_below_threshold_never_emits);
    RUN_TEST(test_ranks_are_independent);
    return UNITY_END();
}

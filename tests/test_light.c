/* Host tests for firmware/lib/light.c: pot mapping and PWM duty. */
#include <stdint.h>

#include "light.h"
#include "pot_filter.h"
#include "unity.h"

/* profiles.toml rail clamp 1.5 %: bands raw <= 982 and raw >= 64538. */
#define CLAMP_X10  15u
#define CLAMP_LOW  982u
#define CLAMP_HIGH 64538u

/* 92 % of 65520. */
#define WHITE_RAW 60278u

void setUp(void) {}
void tearDown(void) {}

static light_rgb_t rgb(uint16_t hue, uint8_t level)
{
    const light_setting_t s = {hue, level};
    return light_rgb(s);
}

static void test_level_zero_is_off_for_every_hue(void)
{
    for (uint16_t hue = 0; hue <= LIGHT_HUE_WHITE; hue++) {
        const light_rgb_t c = rgb(hue, 0);
        TEST_ASSERT_EQUAL_UINT16(0, c.red);
        TEST_ASSERT_EQUAL_UINT16(0, c.green);
        TEST_ASSERT_EQUAL_UINT16(0, c.blue);
    }
}

static void test_full_white_is_full_duty(void)
{
    const light_rgb_t c = rgb(LIGHT_HUE_WHITE, 255);
    TEST_ASSERT_EQUAL_UINT16(4095, c.red);
    TEST_ASSERT_EQUAL_UINT16(4095, c.green);
    TEST_ASSERT_EQUAL_UINT16(4095, c.blue);
}

static void test_level_one_white_is_one_count_not_zero(void)
{
    const light_rgb_t c = rgb(LIGHT_HUE_WHITE, 1);
    TEST_ASSERT_EQUAL_UINT16(1, c.red);
    TEST_ASSERT_EQUAL_UINT16(1, c.green);
    TEST_ASSERT_EQUAL_UINT16(1, c.blue);
}

static void test_primary_hues_light_one_channel(void)
{
    light_rgb_t c = rgb(0, 255);
    TEST_ASSERT_EQUAL_UINT16(4095, c.red);
    TEST_ASSERT_EQUAL_UINT16(0, c.green);
    TEST_ASSERT_EQUAL_UINT16(0, c.blue);

    c = rgb(512, 255);
    TEST_ASSERT_EQUAL_UINT16(0, c.red);
    TEST_ASSERT_EQUAL_UINT16(4095, c.green);
    TEST_ASSERT_EQUAL_UINT16(0, c.blue);

    c = rgb(1024, 255);
    TEST_ASSERT_EQUAL_UINT16(0, c.red);
    TEST_ASSERT_EQUAL_UINT16(0, c.green);
    TEST_ASSERT_EQUAL_UINT16(4095, c.blue);
}

static void test_hue_256_is_equal_red_and_green(void)
{
    const light_rgb_t c = rgb(256, 255);
    TEST_ASSERT_EQUAL_UINT16(4095, c.red);
    TEST_ASSERT_EQUAL_UINT16(4095, c.green);
    TEST_ASSERT_EQUAL_UINT16(0, c.blue);
}

static void test_duty_is_monotonic_in_level(void)
{
    const uint16_t hues[] = {0, 100, 256, 700, 1024, 1400, LIGHT_HUE_WHITE};
    for (unsigned h = 0; h < sizeof hues / sizeof hues[0]; h++) {
        light_rgb_t prev = rgb(hues[h], 0);
        for (unsigned level = 1; level <= 255; level++) {
            const light_rgb_t c = rgb(hues[h], (uint8_t)level);
            TEST_ASSERT_TRUE(c.red >= prev.red);
            TEST_ASSERT_TRUE(c.green >= prev.green);
            TEST_ASSERT_TRUE(c.blue >= prev.blue);
            prev = c;
        }
    }
}

static void test_level_pot_rail_bands(void)
{
    TEST_ASSERT_EQUAL_UINT8(0, light_level_from_raw(0, CLAMP_X10));
    TEST_ASSERT_EQUAL_UINT8(0, light_level_from_raw(CLAMP_LOW, CLAMP_X10));
    TEST_ASSERT_EQUAL_UINT8(255, light_level_from_raw(CLAMP_HIGH, CLAMP_X10));
    TEST_ASSERT_EQUAL_UINT8(255, light_level_from_raw(POT_FILTER_RAW_MAX, CLAMP_X10));
    const uint8_t mid = light_level_from_raw(POT_FILTER_RAW_MAX / 2u, CLAMP_X10);
    TEST_ASSERT_TRUE(mid > 120u && mid < 135u);
}

static void test_hue_pot_top_band_is_white(void)
{
    TEST_ASSERT_EQUAL_UINT16(LIGHT_HUE_WHITE, light_hue_from_raw(WHITE_RAW));
    TEST_ASSERT_EQUAL_UINT16(LIGHT_HUE_WHITE, light_hue_from_raw(POT_FILTER_RAW_MAX));
    TEST_ASSERT_TRUE(light_hue_from_raw(WHITE_RAW - 1u) <= 1535u);
    TEST_ASSERT_EQUAL_UINT16(0, light_hue_from_raw(0));
}

static void test_default_setting_is_dim_white(void)
{
    const light_rgb_t c = rgb(LIGHT_DEFAULT_HUE, LIGHT_DEFAULT_LEVEL);
    TEST_ASSERT_EQUAL_UINT16(c.red, c.green);
    TEST_ASSERT_EQUAL_UINT16(c.red, c.blue);
    /* About 0.9 % of 4095, which is 37 counts. */
    TEST_ASSERT_TRUE(c.red >= 30u && c.red <= 45u);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_level_zero_is_off_for_every_hue);
    RUN_TEST(test_full_white_is_full_duty);
    RUN_TEST(test_level_one_white_is_one_count_not_zero);
    RUN_TEST(test_primary_hues_light_one_channel);
    RUN_TEST(test_hue_256_is_equal_red_and_green);
    RUN_TEST(test_duty_is_monotonic_in_level);
    RUN_TEST(test_level_pot_rail_bands);
    RUN_TEST(test_hue_pot_top_band_is_white);
    RUN_TEST(test_default_setting_is_dim_white);
    return UNITY_END();
}

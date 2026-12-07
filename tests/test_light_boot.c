/* Host tests for firmware/lib/light_boot.c: entry, live pots, exit, store request. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "debounce.h"
#include "light.h"
#include "light_boot.h"
#include "pot_filter.h"
#include "unity.h"

#define POLLS 20u
#define HYST  256u
#define HUE_RANK   7u /* stock rank 8 */
#define LEVEL_RANK 8u /* stock rank 9 */

#define BIT(n) (1u << (n))
#define EXPANDER_BIT 5u
#define FAULT        DEBOUNCE_EXPANDER_MASK /* raw expander word 0x0000 */

static const light_boot_config_t cfg = {
    .hue_rank = HUE_RANK,
    .level_rank = LEVEL_RANK,
    .polls = POLLS,
    .hysteresis = HYST,
    .rail_clamp_x10 = 15,
};

static const light_setting_t stored = {300, 40};

static light_boot_t lb;
static uint16_t block[POT_FILTER_RANK_COUNT];
static unsigned store_requests;

void setUp(void)
{
    light_boot_init(&lb, stored, &cfg);
    for (unsigned i = 0; i < POT_FILTER_RANK_COUNT; i++) {
        block[i] = 30000u;
    }
    store_requests = 0;
}

void tearDown(void) {}

/* n polls with the same image and the current block. */
static void polls(uint32_t image, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        if (light_boot_tick(&lb, image, block)) {
            store_requests++;
        }
    }
}

static void enter_boot_with(uint32_t image)
{
    polls(image, POLLS);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
}

static void assert_setting(uint16_t hue, uint8_t level)
{
    const light_setting_t s = light_boot_setting(&lb);
    TEST_ASSERT_EQUAL_UINT16(hue, s.hue);
    TEST_ASSERT_EQUAL_UINT8(level, s.level);
}

static void test_no_button_goes_normal_without_store(void)
{
    polls(0u, POLLS - 1u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_ENTRY, light_boot_state(&lb));
    polls(0u, 1u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_NORMAL, light_boot_state(&lb));
    polls(BIT(EXPANDER_BIT), 200u);
    polls(0u, 200u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_NORMAL, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_UINT(0, store_requests);
    assert_setting(stored.hue, stored.level);
}

static void test_button_held_for_window_enters_boot(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
}

static void test_button_released_inside_window_goes_normal(void)
{
    polls(BIT(EXPANDER_BIT), POLLS - 1u);
    polls(0u, 1u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_NORMAL, light_boot_state(&lb));
}

static void test_stuck_expander_goes_normal(void)
{
    polls(FAULT, POLLS);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_NORMAL, light_boot_state(&lb));
}

static void test_direct_gpio_button_enters_through_bus_faults(void)
{
    polls(FAULT | BIT(DEBOUNCE_BIT_PC0), POLLS);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PC0), lb.entry_mask);
}

static void test_pb1_enters_through_bit_18_only(void)
{
    enter_boot_with(BIT(DEBOUNCE_BIT_PB1) | BIT(DEBOUNCE_BIT_PB1_DUP));
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PB1), lb.entry_mask);
}

static void test_pots_keep_stored_setting_until_moved(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(BIT(EXPANDER_BIT), 5u);
    assert_setting(stored.hue, stored.level);

    block[HUE_RANK] = (uint16_t)(30000u + HYST - 1u);
    block[LEVEL_RANK] = (uint16_t)(30000u - (HYST - 1u));
    polls(BIT(EXPANDER_BIT), 1u);
    assert_setting(stored.hue, stored.level);

    block[HUE_RANK] = (uint16_t)(30000u + HYST);
    polls(BIT(EXPANDER_BIT), 1u);
    assert_setting(light_hue_from_raw(block[HUE_RANK]), stored.level);

    block[LEVEL_RANK] = 50000u;
    polls(BIT(EXPANDER_BIT), 1u);
    assert_setting(light_hue_from_raw(block[HUE_RANK]), light_level_from_raw(50000u, 15));

    /* Once following, a small move is followed too. */
    block[HUE_RANK] = (uint16_t)(block[HUE_RANK] + 10u);
    polls(BIT(EXPANDER_BIT), 1u);
    assert_setting(light_hue_from_raw(block[HUE_RANK]), light_level_from_raw(50000u, 15));
}

static void test_unplug_without_exit_press_never_stores(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    block[HUE_RANK] = 50000u;
    polls(0u, 500u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_UINT(0, store_requests);
}

static void test_release_then_press_stores_live_setting_once(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(BIT(EXPANDER_BIT), 1u); /* first sample in boot mode: the pots' starting point */
    block[HUE_RANK] = 1000u;
    block[LEVEL_RANK] = 10000u;
    polls(BIT(EXPANDER_BIT), 3u);
    polls(0u, POLLS);
    polls(BIT(EXPANDER_BIT), POLLS - 1u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_UINT(0, store_requests);

    polls(BIT(EXPANDER_BIT), 1u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_NORMAL, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_UINT(1, store_requests);
    assert_setting(light_hue_from_raw(1000u), light_level_from_raw(10000u, 15));

    polls(BIT(EXPANDER_BIT), 100u);
    polls(0u, 100u);
    TEST_ASSERT_EQUAL_UINT(1, store_requests);
}

static void test_entry_button_held_long_does_not_exit(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(BIT(EXPANDER_BIT), 5000u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_UINT(0, store_requests);
}

static void test_release_must_hold_for_the_window(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(0u, POLLS - 1u);
    polls(BIT(EXPANDER_BIT), POLLS);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
}

static void test_other_button_does_not_exit(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(0u, POLLS);
    polls(BIT(EXPANDER_BIT + 1u) | BIT(DEBOUNCE_BIT_PC3), 200u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
    TEST_ASSERT_EQUAL_UINT(0, store_requests);
}

static void test_bus_faults_do_not_count_as_exit_press(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(0u, POLLS);
    polls(FAULT, 200u);
    TEST_ASSERT_EQUAL(LIGHT_BOOT_BOOT, light_boot_state(&lb));
}

static void test_level_pot_fully_down_stores_level_zero(void)
{
    enter_boot_with(BIT(EXPANDER_BIT));
    polls(BIT(EXPANDER_BIT), 1u); /* first sample in boot mode: the pots' starting point */
    block[LEVEL_RANK] = 500u; /* inside the bottom rail band */
    polls(BIT(EXPANDER_BIT), 1u);
    polls(0u, POLLS);
    polls(BIT(EXPANDER_BIT), POLLS);
    TEST_ASSERT_EQUAL_UINT(1, store_requests);
    TEST_ASSERT_EQUAL_UINT8(0, light_boot_setting(&lb).level);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_no_button_goes_normal_without_store);
    RUN_TEST(test_button_held_for_window_enters_boot);
    RUN_TEST(test_button_released_inside_window_goes_normal);
    RUN_TEST(test_stuck_expander_goes_normal);
    RUN_TEST(test_direct_gpio_button_enters_through_bus_faults);
    RUN_TEST(test_pb1_enters_through_bit_18_only);
    RUN_TEST(test_pots_keep_stored_setting_until_moved);
    RUN_TEST(test_unplug_without_exit_press_never_stores);
    RUN_TEST(test_release_then_press_stores_live_setting_once);
    RUN_TEST(test_entry_button_held_long_does_not_exit);
    RUN_TEST(test_release_must_hold_for_the_window);
    RUN_TEST(test_other_button_does_not_exit);
    RUN_TEST(test_bus_faults_do_not_count_as_exit_press);
    RUN_TEST(test_level_pot_fully_down_stores_level_zero);
    return UNITY_END();
}

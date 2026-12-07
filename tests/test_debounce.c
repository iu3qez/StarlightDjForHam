/* Host tests for firmware/lib/debounce.c (U7, KTD9, KTD13, R12). */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "debounce.h"
#include "unity.h"

/* Released inputs: expander 0xFFFF, PB0 and PB1 high, PC0-PC3 high, PC13 low. */
#define RAW_RELEASED  0xFFFFu
#define GPIOB_RELEASED 0x0003u
#define GPIOC_RELEASED 0x000Fu

#define BIT(n) (1u << (n))

/* Every bit except the PB1 duplicate at 22. */
#define ENABLE_ALL (DEBOUNCE_IMAGE_MASK & ~BIT(DEBOUNCE_BIT_PB1_DUP))

static debounce_t d;
static debounce_event_t ev[DEBOUNCE_BITS];

/* Image with the given expander bits pressed, direct lines released. */
static uint32_t expander(uint16_t pressed)
{
    return debounce_build_image((uint16_t)~pressed, GPIOB_RELEASED, GPIOC_RELEASED);
}

/* Image for a raw expander word of 0x0000, direct lines released. */
static uint32_t fault_image(void)
{
    return debounce_build_image(0x0000u, GPIOB_RELEASED, GPIOC_RELEASED);
}

static unsigned poll(uint32_t image)
{
    return debounce_update(&d, image, ev);
}

/* Feeds the same image n times and returns the total number of events. */
static unsigned poll_n(uint32_t image, unsigned n)
{
    unsigned total = 0;
    for (unsigned i = 0; i < n; i++) {
        total += poll(image);
    }
    return total;
}

static void start(uint32_t enable_mask)
{
    const debounce_config_t cfg = {.enable_mask = enable_mask, .debounce_polls = 20};
    TEST_ASSERT_TRUE(debounce_init(&d, &cfg));
    TEST_ASSERT_EQUAL_UINT(0, poll(0)); /* seed, all released */
    debounce_set_active(&d, true);
}

void setUp(void)
{
    memset(&d, 0, sizeof d);
    memset(ev, 0, sizeof ev);
}

void tearDown(void)
{
}

/* ---- image builder ------------------------------------------------------ */

static void test_image_all_released_is_zero(void)
{
    TEST_ASSERT_EQUAL_HEX32(0, debounce_build_image(RAW_RELEASED, GPIOB_RELEASED, GPIOC_RELEASED));
}

static void test_image_expander_word_is_inverted_into_bits_0_to_15(void)
{
    TEST_ASSERT_EQUAL_HEX32(BIT(0),
                            debounce_build_image(0xFFFEu, GPIOB_RELEASED, GPIOC_RELEASED));
    TEST_ASSERT_EQUAL_HEX32(BIT(15),
                            debounce_build_image(0x7FFFu, GPIOB_RELEASED, GPIOC_RELEASED));
    TEST_ASSERT_EQUAL_HEX32(0x0000FFFFu,
                            debounce_build_image(0x0000u, GPIOB_RELEASED, GPIOC_RELEASED));
}

static void test_image_pc13_is_active_high(void)
{
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PC13),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED,
                                                 GPIOC_RELEASED | BIT(13)));
}

static void test_image_pb1_sets_bits_18_and_22(void)
{
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PB1) | BIT(DEBOUNCE_BIT_PB1_DUP),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED & ~BIT(1),
                                                 GPIOC_RELEASED));
}

static void test_image_active_low_direct_lines(void)
{
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PC1),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED,
                                                 GPIOC_RELEASED & ~BIT(1)));
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PC0),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED,
                                                 GPIOC_RELEASED & ~BIT(0)));
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PB0),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED & ~BIT(0),
                                                 GPIOC_RELEASED));
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PC3),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED,
                                                 GPIOC_RELEASED & ~BIT(3)));
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PC2),
                            debounce_build_image(RAW_RELEASED, GPIOB_RELEASED,
                                                 GPIOC_RELEASED & ~BIT(2)));
}

static void test_image_ignores_other_port_pins(void)
{
    /* PB8 (chip select) high, PB3-PB5 toggling, PC7-PC9 LED outputs high. */
    TEST_ASSERT_EQUAL_HEX32(0, debounce_build_image(RAW_RELEASED,
                                                    GPIOB_RELEASED | 0x0138u,
                                                    GPIOC_RELEASED | 0x0380u));
}

/* ---- debounce ----------------------------------------------------------- */

static void test_bouncing_press_emits_one_press_20_polls_after_settling(void)
{
    start(ENABLE_ALL);
    /* Bounce for 5 polls: pressed, released, pressed, released, pressed. The
     * input settles at poll 4 and stays pressed. */
    for (unsigned i = 0; i < 5; i++) {
        TEST_ASSERT_EQUAL_UINT(0, poll((i % 2u == 0u) ? expander(BIT(0)) : expander(0)));
    }
    /* Polls 5-23: still counting. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(0)), 19));
    /* Poll 24 = settle + 20. */
    TEST_ASSERT_EQUAL_UINT(1, poll(expander(BIT(0))));
    TEST_ASSERT_EQUAL_UINT8(0, ev[0].bit);
    TEST_ASSERT_TRUE(ev[0].pressed);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(0)), 200));
    TEST_ASSERT_EQUAL_HEX32(BIT(0), debounce_state(&d));
}

static void test_release_emits_one_release(void)
{
    start(ENABLE_ALL);
    TEST_ASSERT_EQUAL_UINT(1, poll_n(expander(BIT(9)), 30));
    /* Release with two bounces, then stable released. */
    poll(expander(0));
    poll(expander(BIT(9)));
    poll(expander(0));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(0), 19));
    TEST_ASSERT_EQUAL_UINT(1, poll(expander(0)));
    TEST_ASSERT_EQUAL_UINT8(9, ev[0].bit);
    TEST_ASSERT_FALSE(ev[0].pressed);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(0), 200));
    TEST_ASSERT_EQUAL_HEX32(0, debounce_state(&d));
}

static void test_two_buttons_together_emit_two_independent_events(void)
{
    start(ENABLE_ALL);
    const uint32_t both = debounce_build_image((uint16_t)~BIT(3), GPIOB_RELEASED & ~BIT(0),
                                               GPIOC_RELEASED);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(both, 20));
    TEST_ASSERT_EQUAL_UINT(2, poll(both));
    TEST_ASSERT_EQUAL_UINT8(3, ev[0].bit);
    TEST_ASSERT_TRUE(ev[0].pressed);
    TEST_ASSERT_EQUAL_UINT8(DEBOUNCE_BIT_PB0, ev[1].bit);
    TEST_ASSERT_TRUE(ev[1].pressed);

    /* Release only bit 3: one release, PB0 stays pressed. */
    const uint32_t pb0_only = debounce_build_image(RAW_RELEASED, GPIOB_RELEASED & ~BIT(0),
                                                   GPIOC_RELEASED);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(pb0_only, 20));
    TEST_ASSERT_EQUAL_UINT(1, poll(pb0_only));
    TEST_ASSERT_EQUAL_UINT8(3, ev[0].bit);
    TEST_ASSERT_FALSE(ev[0].pressed);
    TEST_ASSERT_EQUAL_HEX32(BIT(DEBOUNCE_BIT_PB0), debounce_state(&d));
}

static void test_bus_fault_predicate(void)
{
    TEST_ASSERT_TRUE(debounce_bus_fault(fault_image()));
    TEST_ASSERT_TRUE(debounce_bus_fault(0x00FFFFFFu));
    TEST_ASSERT_TRUE(debounce_bus_fault(0xFFFFFFFFu)); /* bits above 15 ignored */
    TEST_ASSERT_FALSE(debounce_bus_fault(0u));
    TEST_ASSERT_FALSE(debounce_bus_fault(expander(0x7FFFu)));
    TEST_ASSERT_FALSE(debounce_bus_fault(expander(0xFFFEu)));
}

static void test_fault_word_on_one_poll_emits_nothing_and_keeps_state(void)
{
    start(ENABLE_ALL);
    TEST_ASSERT_EQUAL_UINT(0, poll(fault_image()));
    TEST_ASSERT_EQUAL_HEX32(0, debounce_state(&d));

    /* With a button held, a fault poll neither presses the other 15 nor
     * releases the held one. */
    TEST_ASSERT_EQUAL_UINT(1, poll_n(expander(BIT(5)), 30));
    TEST_ASSERT_EQUAL_UINT(0, poll(fault_image()));
    TEST_ASSERT_EQUAL_HEX32(BIT(5), debounce_state(&d));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(5)), 100));

    /* A long run of faults changes nothing either. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(fault_image(), 100));
    TEST_ASSERT_EQUAL_HEX32(BIT(5), debounce_state(&d));
}

static void test_fault_poll_does_not_touch_a_pending_count(void)
{
    start(ENABLE_ALL);
    /* Press seen at poll 0, fault at poll 10, event one poll later than
     * without the fault. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(2)), 10));
    TEST_ASSERT_EQUAL_UINT(0, poll(fault_image()));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(2)), 10));
    TEST_ASSERT_EQUAL_UINT(1, poll(expander(BIT(2))));
    TEST_ASSERT_EQUAL_UINT8(2, ev[0].bit);
}

static void test_ffff_right_after_a_held_button_is_a_normal_release(void)
{
    start(ENABLE_ALL);
    TEST_ASSERT_EQUAL_UINT(1, poll_n(debounce_build_image(0xFF7Fu, GPIOB_RELEASED,
                                                          GPIOC_RELEASED), 30));
    const uint32_t released = debounce_build_image(0xFFFFu, GPIOB_RELEASED, GPIOC_RELEASED);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(released, 20));
    TEST_ASSERT_EQUAL_UINT(1, poll(released));
    TEST_ASSERT_EQUAL_UINT8(7, ev[0].bit);
    TEST_ASSERT_FALSE(ev[0].pressed);
}

static void test_button_held_at_mount_is_silent_until_released_once(void)
{
    const debounce_config_t cfg = {.enable_mask = ENABLE_ALL, .debounce_polls = 20};
    TEST_ASSERT_TRUE(debounce_init(&d, &cfg));
    /* Not mounted: the held button is tracked, nothing is emitted. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(12)), 50));
    debounce_set_active(&d, true);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(12)), 100));
    /* Its release is silent too: no note off without a note on. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(0), 100));
    /* Then it behaves normally. */
    TEST_ASSERT_EQUAL_UINT(1, poll_n(expander(BIT(12)), 21));
    TEST_ASSERT_TRUE(ev[0].pressed);
    TEST_ASSERT_EQUAL_UINT(1, poll_n(expander(0), 21));
    TEST_ASSERT_FALSE(ev[0].pressed);
}

static void test_press_still_settling_at_mount_is_silent_until_released(void)
{
    const debounce_config_t cfg = {.enable_mask = ENABLE_ALL, .debounce_polls = 20};
    TEST_ASSERT_TRUE(debounce_init(&d, &cfg));
    TEST_ASSERT_EQUAL_UINT(0, poll(expander(0)));
    /* Pressed 5 polls before mount: not debounced yet at mount. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(4)), 5));
    debounce_set_active(&d, true);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(4)), 100));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(0), 100));
    TEST_ASSERT_EQUAL_UINT(1, poll_n(expander(BIT(4)), 21));
    TEST_ASSERT_TRUE(ev[0].pressed);
}

static void test_button_held_at_first_poll_while_active_is_silent(void)
{
    const debounce_config_t cfg = {.enable_mask = ENABLE_ALL, .debounce_polls = 20};
    TEST_ASSERT_TRUE(debounce_init(&d, &cfg));
    debounce_set_active(&d, true);
    /* The first poll seeds with the button already pressed. */
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(6)), 50));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(0), 50));
    TEST_ASSERT_EQUAL_UINT(1, poll_n(expander(BIT(6)), 21));
    TEST_ASSERT_TRUE(ev[0].pressed);
}

static void test_no_events_while_inactive(void)
{
    start(ENABLE_ALL);
    debounce_set_active(&d, false);
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(BIT(1)), 50));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(expander(0), 50));
    TEST_ASSERT_EQUAL_HEX32(0, debounce_state(&d));
}

static void test_only_enabled_bits_emit(void)
{
    start(BIT(1) | BIT(DEBOUNCE_BIT_PC13));
    const uint32_t img = debounce_build_image((uint16_t)~(BIT(0) | BIT(1) | BIT(2)),
                                              GPIOB_RELEASED & ~BIT(0),
                                              GPIOC_RELEASED | BIT(13));
    TEST_ASSERT_EQUAL_UINT(0, poll_n(img, 20));
    TEST_ASSERT_EQUAL_UINT(2, poll(img));
    TEST_ASSERT_EQUAL_UINT8(1, ev[0].bit);
    TEST_ASSERT_EQUAL_UINT8(DEBOUNCE_BIT_PC13, ev[1].bit);
    TEST_ASSERT_EQUAL_UINT(2, poll_n(expander(0), 21));
}

static void test_pb1_emits_once_even_if_both_duplicate_bits_are_enabled(void)
{
    const debounce_config_t cfg = {.enable_mask = DEBOUNCE_IMAGE_MASK, .debounce_polls = 20};
    TEST_ASSERT_FALSE(debounce_init(&d, &cfg));
    poll(0);
    debounce_set_active(&d, true);
    const uint32_t pb1 = debounce_build_image(RAW_RELEASED, GPIOB_RELEASED & ~BIT(1),
                                              GPIOC_RELEASED);
    TEST_ASSERT_EQUAL_UINT(1, poll_n(pb1, 21));
    TEST_ASSERT_EQUAL_UINT8(DEBOUNCE_BIT_PB1, ev[0].bit);
}

static void test_pb1_on_bit_22_alone_emits_once(void)
{
    start(BIT(DEBOUNCE_BIT_PB1_DUP));
    const uint32_t pb1 = debounce_build_image(RAW_RELEASED, GPIOB_RELEASED & ~BIT(1),
                                              GPIOC_RELEASED);
    TEST_ASSERT_EQUAL_UINT(1, poll_n(pb1, 21));
    TEST_ASSERT_EQUAL_UINT8(DEBOUNCE_BIT_PB1_DUP, ev[0].bit);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_image_all_released_is_zero);
    RUN_TEST(test_image_expander_word_is_inverted_into_bits_0_to_15);
    RUN_TEST(test_image_pc13_is_active_high);
    RUN_TEST(test_image_pb1_sets_bits_18_and_22);
    RUN_TEST(test_image_active_low_direct_lines);
    RUN_TEST(test_image_ignores_other_port_pins);
    RUN_TEST(test_bouncing_press_emits_one_press_20_polls_after_settling);
    RUN_TEST(test_release_emits_one_release);
    RUN_TEST(test_two_buttons_together_emit_two_independent_events);
    RUN_TEST(test_bus_fault_predicate);
    RUN_TEST(test_fault_word_on_one_poll_emits_nothing_and_keeps_state);
    RUN_TEST(test_fault_poll_does_not_touch_a_pending_count);
    RUN_TEST(test_ffff_right_after_a_held_button_is_a_normal_release);
    RUN_TEST(test_button_held_at_mount_is_silent_until_released_once);
    RUN_TEST(test_press_still_settling_at_mount_is_silent_until_released);
    RUN_TEST(test_button_held_at_first_poll_while_active_is_silent);
    RUN_TEST(test_no_events_while_inactive);
    RUN_TEST(test_only_enabled_bits_emit);
    RUN_TEST(test_pb1_emits_once_even_if_both_duplicate_bits_are_enabled);
    RUN_TEST(test_pb1_on_bit_22_alone_emits_once);
    return UNITY_END();
}

/* Host tests for firmware/lib/boot_decision.c (U3, KTD4, KD11). */
#include <stddef.h>
#include <stdint.h>

#include "boot_decision.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* Candidate layouts taken from docs/hardware.md "Buttons". The real Bass/Filter
 * input is still unknown (plan P1), so these only exercise the logic. */
static const boot_config_t gpio_pc1_low = {
    .source = BOOT_SOURCE_GPIO, .bit = 1, .active_level = BOOT_ACTIVE_LOW};
static const boot_config_t gpio_pc13_high = {
    .source = BOOT_SOURCE_GPIO, .bit = 13, .active_level = BOOT_ACTIVE_HIGH};
static const boot_config_t expander_bit5 = {
    .source = BOOT_SOURCE_EXPANDER, .bit = 5, .active_level = BOOT_ACTIVE_LOW};
static const boot_config_t unknown = {
    .source = BOOT_SOURCE_UNKNOWN, .bit = 0, .active_level = BOOT_ACTIVE_LOW};

#define N_SAMPLES 4u

static void fill(uint32_t *s, uint32_t value)
{
    for (size_t i = 0; i < N_SAMPLES; i++) {
        s[i] = value;
    }
}

/* Active sample gives JUMP, inactive gives CONTINUE. */
static void test_gpio_active_low_pressed_jumps(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0xFFFFu & ~(1u << 1)); /* PC1 low, every other pin high */
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
}

static void test_gpio_active_low_released_continues(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0xFFFFu);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
}

/* Polarity is honoured: an active-high line jumps on 1 and not on 0. */
static void test_gpio_active_high_polarity(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 1u << 13);
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&gpio_pc13_high, s, N_SAMPLES));
    fill(s, 0x0000u);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&gpio_pc13_high, s, N_SAMPLES));
    /* The same pin level read with the opposite polarity gives the opposite answer. */
    fill(s, 0xFFFFu & ~(1u << 1));
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
    boot_config_t pc1_high = gpio_pc1_low;
    pc1_high.active_level = BOOT_ACTIVE_HIGH;
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&pc1_high, s, N_SAMPLES));
}

/* Other buttons pressed together with Bass/Filter still give JUMP. */
static void test_gpio_other_pins_pressed_still_jumps(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0xFFFFu & ~((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3)));
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
}

static void test_expander_other_buttons_pressed_still_jumps(void)
{
    uint32_t s[N_SAMPLES];
    /* Bit 5 low (pressed), bits 0, 7 and 12 also pressed, the rest released. */
    fill(s, 0xFFFFu & ~((1u << 5) | (1u << 0) | (1u << 7) | (1u << 12)));
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&expander_bit5, s, N_SAMPLES));
}

static void test_expander_all_released_continues(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0xFFFFu); /* KTD9: 0xFFFF is the normal all-released word */
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&expander_bit5, s, N_SAMPLES));
}

/* A raw expander word of 0x0000 is a bus fault and gives CONTINUE. */
static void test_expander_zero_word_is_bus_fault(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0x0000u);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&expander_bit5, s, N_SAMPLES));
    /* One faulted word among otherwise valid pressed words also gives CONTINUE. */
    fill(s, 0xFFFFu & ~(1u << 5));
    s[2] = 0x0000u;
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&expander_bit5, s, N_SAMPLES));
}

/* 0x0000 on a GPIO port is not a bus fault: an active-low pin reads pressed. */
static void test_gpio_zero_word_is_not_bus_fault(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0x0000u);
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
}

/* All samples must agree: a single released sample gives CONTINUE. */
static void test_disagreeing_samples_continue(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0xFFFFu & ~(1u << 1));
    s[N_SAMPLES - 1] = 0xFFFFu;
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
    s[N_SAMPLES - 1] = 0xFFFFu & ~(1u << 1);
    s[0] = 0xFFFFu;
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&gpio_pc1_low, s, N_SAMPLES));
}

/* UNKNOWN source always gives CONTINUE, whatever the samples. */
static void test_unknown_source_always_continues(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0x0000u);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&unknown, s, N_SAMPLES));
    fill(s, 0xFFFFu);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&unknown, s, N_SAMPLES));
}

/* Defensive cases: no samples, NULL pointers, bit out of range. */
static void test_invalid_inputs_continue(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0x0000u);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&gpio_pc1_low, s, 0));
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&gpio_pc1_low, NULL, N_SAMPLES));
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(NULL, s, N_SAMPLES));
    boot_config_t bad = gpio_pc1_low;
    bad.bit = 16;
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&bad, s, N_SAMPLES));
}

/* Bits above 15 in a sample are ignored, so a stray high half cannot fake a fault. */
static void test_upper_half_ignored(void)
{
    uint32_t s[N_SAMPLES];
    fill(s, 0xFFFF0000u);
    TEST_ASSERT_EQUAL_INT(BOOT_CONTINUE, boot_decide(&expander_bit5, s, N_SAMPLES));
    fill(s, 0xFFFF0000u | (0xFFFFu & ~(1u << 5)));
    TEST_ASSERT_EQUAL_INT(BOOT_JUMP, boot_decide(&expander_bit5, s, N_SAMPLES));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_gpio_active_low_pressed_jumps);
    RUN_TEST(test_gpio_active_low_released_continues);
    RUN_TEST(test_gpio_active_high_polarity);
    RUN_TEST(test_gpio_other_pins_pressed_still_jumps);
    RUN_TEST(test_expander_other_buttons_pressed_still_jumps);
    RUN_TEST(test_expander_all_released_continues);
    RUN_TEST(test_expander_zero_word_is_bus_fault);
    RUN_TEST(test_gpio_zero_word_is_not_bus_fault);
    RUN_TEST(test_disagreeing_samples_continue);
    RUN_TEST(test_unknown_source_always_continues);
    RUN_TEST(test_invalid_inputs_continue);
    RUN_TEST(test_upper_half_ignored);
    return UNITY_END();
}

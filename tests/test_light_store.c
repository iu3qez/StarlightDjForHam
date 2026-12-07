/* Host tests for firmware/lib/light_store.c: the night light record log. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "light_store.h"
#include "unity.h"

/* A small region, 8 slots, so the full case is cheap. The firmware uses 16 KB. */
#define SLOTS       8u
#define REGION_SIZE (SLOTS * LIGHT_STORE_RECORD_BYTES)

static uint8_t region[REGION_SIZE];
static unsigned erases;
static bool program_fails;
static bool erase_fails;
static bool program_drops; /* reports success, writes nothing */
static uint32_t last_offset;

/* Flash behaviour: erase sets every byte to 0xFF, programming can only clear bits. */
static bool fake_erase(void *ctx)
{
    (void)ctx;
    erases++;
    if (erase_fails) {
        return false;
    }
    memset(region, 0xFF, sizeof region);
    return true;
}

static bool fake_program(void *ctx, uint32_t offset, const uint32_t words[2])
{
    (void)ctx;
    last_offset = offset;
    if (program_fails) {
        return false;
    }
    if (program_drops) {
        return true;
    }
    for (unsigned w = 0; w < 2u; w++) {
        for (unsigned b = 0; b < 4u; b++) {
            region[offset + 4u * w + b] &= (uint8_t)(words[w] >> (8u * b));
        }
    }
    return true;
}

static const light_store_t store = {
    .base = region,
    .size = REGION_SIZE,
    .erase = fake_erase,
    .program = fake_program,
    .ctx = NULL,
};

void setUp(void)
{
    memset(region, 0xFF, sizeof region);
    erases = 0;
    program_fails = false;
    erase_fails = false;
    program_drops = false;
    last_offset = 0xFFFFFFFFu;
}

void tearDown(void) {}

static light_setting_t setting(uint16_t hue, uint8_t level)
{
    const light_setting_t s = {hue, level};
    return s;
}

static void assert_loads(uint16_t hue, uint8_t level)
{
    light_setting_t got = setting(0xAAAA, 0xAA);
    TEST_ASSERT_TRUE(light_store_load(&store, &got));
    TEST_ASSERT_EQUAL_UINT16(hue, got.hue);
    TEST_ASSERT_EQUAL_UINT8(level, got.level);
}

static void test_erased_region_loads_none(void)
{
    light_setting_t got;
    TEST_ASSERT_FALSE(light_store_load(&store, &got));
}

static void test_one_record_round_trips(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(300, 40)));
    assert_loads(300, 40);
    TEST_ASSERT_EQUAL_UINT32(0, last_offset);
}

static void test_record_bytes_are_the_stored_format(void)
{
    /* The stored format is a contract across firmware versions: magic 0x4C53,
     * hue, level, pad 0, CRC-16/CCITT-FALSE of bytes 0-5, little-endian. The
     * CRC 0xA52C was computed independently of this code. */
    static const uint8_t expected[LIGHT_STORE_RECORD_BYTES] = {
        0x53, 0x4C, 0x02, 0x01, 0x03, 0x00, 0x2C, 0xA5,
    };
    TEST_ASSERT_TRUE(light_store_append(&store, setting(0x0102, 0x03)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, region, LIGHT_STORE_RECORD_BYTES);
}

static void test_three_appends_load_the_third(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(10, 1)));
    TEST_ASSERT_TRUE(light_store_append(&store, setting(20, 2)));
    TEST_ASSERT_TRUE(light_store_append(&store, setting(30, 3)));
    assert_loads(30, 3);
    TEST_ASSERT_EQUAL_UINT32(2u * LIGHT_STORE_RECORD_BYTES, last_offset);
    TEST_ASSERT_EQUAL_UINT(0, erases);
}

static void test_corrupt_newest_record_falls_back_to_previous(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(100, 50)));
    TEST_ASSERT_TRUE(light_store_append(&store, setting(200, 60)));
    region[LIGHT_STORE_RECORD_BYTES + 2u] ^= 0x01u; /* flip one hue bit in slot 1 */
    assert_loads(100, 50);
}

static void test_record_cut_after_first_word_falls_back_to_previous(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(100, 50)));
    TEST_ASSERT_TRUE(light_store_append(&store, setting(200, 60)));
    /* Power lost after the first word of slot 1: the CRC word is still erased. */
    memset(&region[LIGHT_STORE_RECORD_BYTES + 4u], 0xFF, 4u);
    assert_loads(100, 50);
}

static void test_stock_code_bytes_load_none_and_next_append_erases(void)
{
    for (unsigned i = 0; i < REGION_SIZE; i++) {
        region[i] = (uint8_t)(0x47u + 13u * i); /* arbitrary non-record bytes */
    }
    light_setting_t got;
    TEST_ASSERT_FALSE(light_store_load(&store, &got));

    TEST_ASSERT_TRUE(light_store_append(&store, setting(1536, 24)));
    TEST_ASSERT_EQUAL_UINT(1, erases);
    TEST_ASSERT_EQUAL_UINT32(0, last_offset);
    assert_loads(1536, 24);
}

static void test_full_region_erases_and_writes_slot_zero(void)
{
    for (unsigned i = 0; i < SLOTS; i++) {
        TEST_ASSERT_TRUE(light_store_append(&store, setting((uint16_t)i, (uint8_t)i)));
    }
    TEST_ASSERT_EQUAL_UINT(0, erases);

    TEST_ASSERT_TRUE(light_store_append(&store, setting(999, 99)));
    TEST_ASSERT_EQUAL_UINT(1, erases);
    TEST_ASSERT_EQUAL_UINT32(0, last_offset);
    assert_loads(999, 99);
}

static void test_failed_program_reports_failure_and_keeps_previous(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(100, 50)));
    program_fails = true;
    TEST_ASSERT_FALSE(light_store_append(&store, setting(200, 60)));
    assert_loads(100, 50);
}

static void test_failed_erase_on_full_region_reports_failure_and_keeps_newest(void)
{
    for (unsigned i = 0; i < SLOTS; i++) {
        TEST_ASSERT_TRUE(light_store_append(&store, setting((uint16_t)i, (uint8_t)i)));
    }
    erase_fails = true;
    TEST_ASSERT_FALSE(light_store_append(&store, setting(999, 99)));
    TEST_ASSERT_EQUAL_UINT(1, erases);
    /* No program after the failed erase: the last one was the slot 7 append. */
    TEST_ASSERT_EQUAL_UINT32((SLOTS - 1u) * LIGHT_STORE_RECORD_BYTES, last_offset);
    assert_loads(SLOTS - 1u, (uint8_t)(SLOTS - 1u));
}

/* The program call reports success but the bytes did not change: only the
 * read-back can tell. */
static void test_program_that_writes_nothing_reports_failure(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(100, 50)));
    program_drops = true;
    TEST_ASSERT_FALSE(light_store_append(&store, setting(200, 60)));
    assert_loads(100, 50);
}

static void test_white_and_level_zero_round_trip(void)
{
    TEST_ASSERT_TRUE(light_store_append(&store, setting(LIGHT_HUE_WHITE, 0)));
    assert_loads(LIGHT_HUE_WHITE, 0);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_erased_region_loads_none);
    RUN_TEST(test_one_record_round_trips);
    RUN_TEST(test_record_bytes_are_the_stored_format);
    RUN_TEST(test_three_appends_load_the_third);
    RUN_TEST(test_corrupt_newest_record_falls_back_to_previous);
    RUN_TEST(test_record_cut_after_first_word_falls_back_to_previous);
    RUN_TEST(test_stock_code_bytes_load_none_and_next_append_erases);
    RUN_TEST(test_full_region_erases_and_writes_slot_zero);
    RUN_TEST(test_failed_program_reports_failure_and_keeps_previous);
    RUN_TEST(test_failed_erase_on_full_region_reports_failure_and_keeps_newest);
    RUN_TEST(test_program_that_writes_nothing_reports_failure);
    RUN_TEST(test_white_and_level_zero_round_trip);
    return UNITY_END();
}

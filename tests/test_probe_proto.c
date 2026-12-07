/* LED probe SysEx protocol (firmware/probe/probe_proto.c). */
#include <string.h>

#include "probe_proto.h"
#include "unity.h"

static probe_rx_t rx;

void setUp(void)
{
    probe_rx_init(&rx);
}

void tearDown(void)
{
}

static bool feed(const uint8_t *msg, size_t len, probe_cmd_t *cmd)
{
    bool done = false;
    for (size_t i = 0; i < len; i++) {
        done = probe_rx_byte(&rx, msg[i], cmd);
    }
    return done;
}

static void test_pack_roundtrip(void)
{
    const uint32_t values[] = {0u, 1u, 0x41u << 16, 0x80000000u, 0xFFFFFFFFu, 0x12345678u};
    for (unsigned i = 0; i < sizeof values / sizeof values[0]; i++) {
        uint8_t b[5];
        probe_pack_u32(values[i], b);
        for (unsigned k = 0; k < 5u; k++) {
            TEST_ASSERT_TRUE(b[k] <= 0x7Fu);
        }
        TEST_ASSERT_EQUAL_HEX32(values[i], probe_unpack_u32(b));
    }
}

static void test_set_words(void)
{
    uint8_t msg[11] = {0xF0, 0x7D, 0x01, 2, 1, 0, 0, 0, 0, 0, 0xF7};
    probe_pack_u32(0x00410000u, &msg[5]);
    probe_cmd_t cmd;
    TEST_ASSERT_TRUE(feed(msg, sizeof msg, &cmd));
    TEST_ASSERT_EQUAL(PROBE_CMD_SET_WORDS, cmd.kind);
    TEST_ASSERT_EQUAL(2, cmd.phase);
    TEST_ASSERT_EQUAL(1, cmd.slot);
    TEST_ASSERT_EQUAL_HEX32(0x00410000u, cmd.value);
}

static void test_set_words_rejects_bad_phase_and_slot(void)
{
    uint8_t msg[11] = {0xF0, 0x7D, 0x01, 3, 0, 0, 0, 0, 0, 0, 0xF7};
    probe_cmd_t cmd;
    TEST_ASSERT_FALSE(feed(msg, sizeof msg, &cmd));
    msg[3] = 0;
    msg[4] = 2;
    TEST_ASSERT_FALSE(feed(msg, sizeof msg, &cmd));
}

static void test_phases_range(void)
{
    probe_cmd_t cmd;
    const uint8_t ok[] = {0xF0, 0x7D, 0x02, 3, 0xF7};
    TEST_ASSERT_TRUE(feed(ok, sizeof ok, &cmd));
    TEST_ASSERT_EQUAL(3, cmd.phases);
    const uint8_t zero[] = {0xF0, 0x7D, 0x02, 0, 0xF7};
    TEST_ASSERT_FALSE(feed(zero, sizeof zero, &cmd));
    const uint8_t four[] = {0xF0, 0x7D, 0x02, 4, 0xF7};
    TEST_ASSERT_FALSE(feed(four, sizeof four, &cmd));
}

static void test_short_commands_and_noise(void)
{
    probe_cmd_t cmd;
    const uint8_t noise_then_mcp[] = {0x90, 0x10, 0x7F, 0xF0, 0x7D, 0x03, 0xF7};
    TEST_ASSERT_TRUE(feed(noise_then_mcp, sizeof noise_then_mcp, &cmd));
    TEST_ASSERT_EQUAL(PROBE_CMD_MCP_TEST, cmd.kind);
    const uint8_t report[] = {0xF0, 0x7D, 0x04, 0xF7};
    TEST_ASSERT_TRUE(feed(report, sizeof report, &cmd));
    TEST_ASSERT_EQUAL(PROBE_CMD_REPORT, cmd.kind);
    const uint8_t other_mfr[] = {0xF0, 0x00, 0x03, 0xF7};
    TEST_ASSERT_FALSE(feed(other_mfr, sizeof other_mfr, &cmd));
    const uint8_t unknown[] = {0xF0, 0x7D, 0x09, 0xF7};
    TEST_ASSERT_FALSE(feed(unknown, sizeof unknown, &cmd));
}

static void test_overflow_is_dropped_and_recovers(void)
{
    probe_cmd_t cmd;
    uint8_t longmsg[24];
    memset(longmsg, 0x01, sizeof longmsg);
    longmsg[0] = 0xF0;
    longmsg[1] = 0x7D;
    longmsg[2] = 0x04;
    longmsg[23] = 0xF7;
    TEST_ASSERT_FALSE(feed(longmsg, sizeof longmsg, &cmd));
    const uint8_t report[] = {0xF0, 0x7D, 0x04, 0xF7};
    TEST_ASSERT_TRUE(feed(report, sizeof report, &cmd));
}

static void test_encode_replies(void)
{
    uint8_t out[PROBE_MSG_MAX];
    TEST_ASSERT_EQUAL(9, probe_encode_input(0xABCD1234u, out));
    TEST_ASSERT_EQUAL_HEX8(0xF0, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0x10, out[2]);
    TEST_ASSERT_EQUAL_HEX32(0xABCD1234u, probe_unpack_u32(&out[3]));
    TEST_ASSERT_EQUAL_HEX8(0xF7, out[8]);

    const uint8_t bytes[PROBE_MCP_BYTES] = {0xFF, 0x00, 0xA5, 0x5A, 0x12, 0xFE};
    const size_t n = probe_encode_mcp(bytes, out);
    TEST_ASSERT_EQUAL(16, n);
    TEST_ASSERT_EQUAL_HEX8(0x11, out[2]);
    for (unsigned i = 0; i < PROBE_MCP_BYTES; i++) {
        TEST_ASSERT_EQUAL_HEX8(bytes[i], (uint8_t)((out[3 + 2 * i] << 4) | out[4 + 2 * i]));
    }
    TEST_ASSERT_EQUAL_HEX8(0xF7, out[15]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pack_roundtrip);
    RUN_TEST(test_set_words);
    RUN_TEST(test_set_words_rejects_bad_phase_and_slot);
    RUN_TEST(test_phases_range);
    RUN_TEST(test_short_commands_and_noise);
    RUN_TEST(test_overflow_is_dropped_and_recovers);
    RUN_TEST(test_encode_replies);
    return UNITY_END();
}

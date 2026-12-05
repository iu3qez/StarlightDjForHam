/* Host tests for firmware/lib/midi_queue.c (U4, KTD7 step 5, KTD13, R5). */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "midi_capture.h"
#include "midi_queue.h"
#include "unity.h"

/* Jog A on CC 1, jog B on CC 2, channel 1, as in profiles.toml. */
static const midi_queue_config_t cfg = {
    .jog = {{.channel = 1, .cc = 1}, {.channel = 1, .cc = 2}},
    .pending_cap = 512,
    .per_tick_budget = 8,
    .stall_limit_ticks = 100,
};

static midi_queue_t q;
static capture_t cap;

static uint32_t drain(void)
{
    return midi_queue_drain(&q, capture_write, &cap);
}

void setUp(void)
{
    capture_init(&cap);
    midi_queue_init(&q, &cfg);
    midi_queue_set_active(&q, true);
}

void tearDown(void) {}

static void assert_packet(uint32_t i, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3)
{
    assert_packet4(&cap, i, b0, b1, b2, b3);
}

/* CC on cable 0: byte 0 = CIN 0xB, byte 1 = 0xB0 | (channel - 1). */
static void assert_jog(uint32_t i, uint8_t cc, uint8_t value)
{
    assert_packet(i, 0x0B, 0xB0, cc, value);
}

/* Packet encoding for note on, note off and CC, channel 1-16. */
static void test_packet_encoding(void)
{
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 10, true, 127));
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 16, 10, false, 0));
    TEST_ASSERT_TRUE(midi_queue_push_cc(&q, 3, 5, 64));
    TEST_ASSERT_EQUAL_UINT32(3, drain());
    assert_packet(0, 0x09, 0x90, 10, 127);
    assert_packet(1, 0x08, 0x8F, 10, 0);
    assert_packet(2, 0x0B, 0xB2, 5, 64);
}

/* Plan U4: one note with ten pending jog A steps leaves as the note, then
 * eight value-127 CC messages in that tick, and the last two in the next. */
static void test_note_first_then_eight_jog_per_tick(void)
{
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 10);
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 10, true, 127));

    TEST_ASSERT_EQUAL_UINT32(9, drain());
    assert_packet(0, 0x09, 0x90, 10, 127);
    for (uint32_t i = 1; i < 9; i++) {
        assert_jog(i, 1, 127);
    }
    /* Budget spent: more drains in the same tick send nothing. */
    TEST_ASSERT_EQUAL_UINT32(0, drain());
    TEST_ASSERT_EQUAL_INT32(2, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));

    midi_queue_tick(&q);
    TEST_ASSERT_EQUAL_UINT32(2, drain());
    assert_jog(9, 1, 127);
    assert_jog(10, 1, 127);
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
}

/* Plan U4: with the output closed, 50 steps collapse into +50; once it opens,
 * 8 messages go out per tick until the count is spent. */
static void test_closed_output_collapses_then_eight_per_tick(void)
{
    cap.room = 0;
    for (int i = 0; i < 50; i++) {
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 1);
        TEST_ASSERT_EQUAL_UINT32(0, drain());
        midi_queue_tick(&q);
    }
    TEST_ASSERT_EQUAL_INT32(50, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));

    cap.room = -1;
    const uint32_t expected[] = {8, 8, 8, 8, 8, 8, 2, 0};
    for (size_t t = 0; t < sizeof expected / sizeof expected[0]; t++) {
        TEST_ASSERT_EQUAL_UINT32(expected[t], drain());
        TEST_ASSERT_EQUAL_UINT32(0, drain());
        midi_queue_tick(&q);
    }
    TEST_ASSERT_EQUAL_UINT32(50, cap.n);
    for (uint32_t i = 0; i < 50; i++) {
        assert_jog(i, 1, 127);
    }
}

/* Plan U4: jog A at +40 and jog B at +3 are both served in the first tick. */
static void test_both_jogs_served_in_first_tick(void)
{
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 40);
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, 3);

    TEST_ASSERT_EQUAL_UINT32(11, drain());
    uint32_t a = 0, b = 0;
    for (uint32_t i = 0; i < cap.n; i++) {
        if (cap.pkt[i][2] == 1) {
            a++;
        } else if (cap.pkt[i][2] == 2) {
            b++;
        }
        TEST_ASSERT_EQUAL_UINT8(127, cap.pkt[i][3]);
    }
    TEST_ASSERT_EQUAL_UINT32(8, a);
    TEST_ASSERT_EQUAL_UINT32(3, b);
    TEST_ASSERT_EQUAL_INT32(32, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
}

/* Jog B is served even when the endpoint has room for only a few packets:
 * A and B alternate, so A cannot take all of the room. */
static void test_jogs_alternate_under_limited_room(void)
{
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 40);
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, 3);
    cap.room = 4;
    TEST_ASSERT_EQUAL_UINT32(4, drain());
    TEST_ASSERT_EQUAL_UINT8(1, cap.pkt[0][2]);
    TEST_ASSERT_EQUAL_UINT8(2, cap.pkt[1][2]);
    TEST_ASSERT_EQUAL_UINT8(1, cap.pkt[2][2]);
    TEST_ASSERT_EQUAL_UINT8(2, cap.pkt[3][2]);
}

/* Plan U4: opposite steps cancel in the pending count, +5 then -3 is +2. */
static void test_opposite_steps_cancel(void)
{
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 5);
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, -3);
    TEST_ASSERT_EQUAL_INT32(2, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    TEST_ASSERT_EQUAL_UINT32(2, drain());
    assert_jog(0, 1, 127);
    assert_jog(1, 1, 127);
}

/* R5: anticlockwise steps are sent as value 1. */
static void test_negative_pending_sends_value_1(void)
{
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -3);
    TEST_ASSERT_EQUAL_UINT32(3, drain());
    for (uint32_t i = 0; i < 3; i++) {
        assert_jog(i, 2, 1);
    }
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
}

/* Plan U4: events arriving before mount are discarded, and nothing is sent at
 * mount. */
static void test_events_before_mount_discarded(void)
{
    midi_queue_init(&q, &cfg); /* fresh queue starts inactive */
    TEST_ASSERT_FALSE(midi_queue_is_active(&q));
    TEST_ASSERT_FALSE(midi_queue_push_note(&q, 1, 10, true, 127));
    TEST_ASSERT_FALSE(midi_queue_push_cc(&q, 1, 3, 64));
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 7);
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -4);
    TEST_ASSERT_EQUAL_UINT32(0, drain());

    midi_queue_set_active(&q, true); /* mount */
    TEST_ASSERT_EQUAL_UINT32(0, drain());
    midi_queue_tick(&q);
    TEST_ASSERT_EQUAL_UINT32(0, drain());
    TEST_ASSERT_EQUAL_UINT32(0, cap.n);
}

/* KTD13: suspend clears pending counts and the FIFO, so nothing bursts out on
 * resume. */
static void test_suspend_clears_pending_and_fifo(void)
{
    cap.room = 0;
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 30);
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -30);
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 10, true, 127));
    TEST_ASSERT_EQUAL_UINT32(0, drain());

    midi_queue_set_active(&q, false); /* suspend */
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
    TEST_ASSERT_EQUAL_UINT16(0, midi_queue_fifo_count(&q));

    /* Steps while suspended are discarded too. */
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 5);
    TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));

    cap.room = -1;
    midi_queue_set_active(&q, true); /* resume */
    midi_queue_tick(&q);
    TEST_ASSERT_EQUAL_UINT32(0, drain());
}

/* KTD7 step 5: pending is capped at 512 messages; overshoot is discarded, in
 * both directions. */
static void test_pending_cap(void)
{
    cap.room = 0;
    for (int i = 0; i < 600; i++) {
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 1);
    }
    TEST_ASSERT_EQUAL_INT32(512, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 1000);
    TEST_ASSERT_EQUAL_INT32(512, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    /* A reversal counts down from the cap, not from the uncapped sum. */
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, -12);
    TEST_ASSERT_EQUAL_INT32(500, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));

    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -700);
    TEST_ASSERT_EQUAL_INT32(-512, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, INT32_MIN);
    TEST_ASSERT_EQUAL_INT32(-512, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, INT32_MAX);
    TEST_ASSERT_EQUAL_INT32(512, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
}

/* FIFO full: the oldest packet is dropped to make room for the newest, and the
 * drop is counted. See midi_queue.c for why oldest. */
static void test_fifo_full_drops_oldest(void)
{
    cap.room = 0;
    for (uint32_t i = 0; i < MIDI_QUEUE_FIFO_LEN; i++) {
        TEST_ASSERT_TRUE(midi_queue_push_cc(&q, 1, 3, (uint8_t)i));
    }
    TEST_ASSERT_EQUAL_UINT16(MIDI_QUEUE_FIFO_LEN, midi_queue_fifo_count(&q));
    TEST_ASSERT_FALSE(midi_queue_push_cc(&q, 1, 3, 100));
    TEST_ASSERT_FALSE(midi_queue_push_cc(&q, 1, 3, 101));
    TEST_ASSERT_EQUAL_UINT16(MIDI_QUEUE_FIFO_LEN, midi_queue_fifo_count(&q));
    TEST_ASSERT_EQUAL_UINT32(2, q.fifo_dropped);

    cap.room = -1;
    TEST_ASSERT_EQUAL_UINT32(MIDI_QUEUE_FIFO_LEN, drain());
    /* Values 0 and 1 were dropped; 2..63 then 100, 101 remain in order. */
    for (uint32_t i = 0; i < MIDI_QUEUE_FIFO_LEN - 2; i++) {
        TEST_ASSERT_EQUAL_UINT8(i + 2, cap.pkt[i][3]);
    }
    TEST_ASSERT_EQUAL_UINT8(100, cap.pkt[MIDI_QUEUE_FIFO_LEN - 2][3]);
    TEST_ASSERT_EQUAL_UINT8(101, cap.pkt[MIDI_QUEUE_FIFO_LEN - 1][3]);
}

/* A refused FIFO packet stays queued and blocks the jog backlog, so notes
 * always leave before jog messages. */
static void test_refused_packet_stays_and_blocks_jog(void)
{
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 3);
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 10, true, 127));
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 10, false, 0));
    cap.room = 1;
    TEST_ASSERT_EQUAL_UINT32(1, drain());
    TEST_ASSERT_EQUAL_UINT16(1, midi_queue_fifo_count(&q));
    TEST_ASSERT_EQUAL_INT32(3, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));

    cap.room = -1;
    TEST_ASSERT_EQUAL_UINT32(4, drain());
    assert_packet(0, 0x09, 0x90, 10, 127);
    assert_packet(1, 0x08, 0x80, 10, 0);
    assert_jog(2, 1, 127);
}

/* Finding #1: a mounted port that nobody reads (host application not started)
 * refuses every write. After the stall limit (100 ticks) the backlog is
 * discarded, so nothing stale is sent when the port opens, and input after
 * that is delivered normally. */
static void test_closed_port_discards_backlog_after_stall_limit(void)
{
    cap.room = 0;
    for (uint32_t t = 0; t < 200; t++) {
        (void)midi_queue_push_note(&q, 1, 15, (t & 1u) == 0u, 127);
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 1);
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -1);
        TEST_ASSERT_EQUAL_UINT32(0, drain());
        midi_queue_tick(&q);
        if (t >= 100u) {
            /* Both jogs and the FIFO stay empty while the port is closed. */
            TEST_ASSERT_EQUAL_UINT16(0, midi_queue_fifo_count(&q));
            TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
            TEST_ASSERT_EQUAL_INT32(0, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
        }
    }

    TEST_ASSERT_TRUE(midi_queue_is_stalled(&q));

    /* Port opens: zero stale packets. */
    cap.room = -1;
    TEST_ASSERT_EQUAL_UINT32(0, drain());
    TEST_ASSERT_EQUAL_UINT32(0, cap.n);

    /* New input is delivered, notes first, then jog steps. */
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 20, true, 127));
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 2);
    TEST_ASSERT_EQUAL_UINT32(3, drain());
    TEST_ASSERT_FALSE(midi_queue_is_stalled(&q));
    assert_packet(0, 0x09, 0x90, 20, 127);
    assert_jog(1, 1, 127);
    assert_jog(2, 1, 127);

    /* Normal operation afterwards: a later backlog is kept across ticks. */
    midi_queue_tick(&q);
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -20);
    TEST_ASSERT_EQUAL_UINT32(8, drain());
    midi_queue_tick(&q);
    TEST_ASSERT_EQUAL_INT32(-12, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));
}

/* A refusal one tick shorter than the stall limit is a short host stall
 * (KTD7): the backlog is kept and delivered. */
static void test_refusal_below_stall_limit_keeps_backlog(void)
{
    cap.room = 0;
    TEST_ASSERT_TRUE(midi_queue_push_note(&q, 1, 15, true, 127));
    for (uint32_t t = 0; t < 99; t++) {
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 1);
        midi_queue_add_jog(&q, MIDI_QUEUE_JOG_B, -1);
        TEST_ASSERT_EQUAL_UINT32(0, drain());
        midi_queue_tick(&q);
    }
    TEST_ASSERT_FALSE(midi_queue_is_stalled(&q));
    TEST_ASSERT_EQUAL_UINT16(1, midi_queue_fifo_count(&q));
    TEST_ASSERT_EQUAL_INT32(99, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
    TEST_ASSERT_EQUAL_INT32(-99, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_B));

    cap.room = -1;
    uint32_t total = 0;
    for (uint32_t t = 0; t < 20; t++) {
        total += drain();
        midi_queue_tick(&q);
    }
    TEST_ASSERT_EQUAL_UINT32(1u + 99u + 99u, total);
    assert_packet(0, 0x09, 0x90, 15, 127);
}

/* An accepted write restarts the stall count: two 60-tick refusals separated
 * by one accepted packet are two short stalls, not one long one. */
static void test_accepted_write_restarts_stall_count(void)
{
    cap.room = 0;
    midi_queue_add_jog(&q, MIDI_QUEUE_JOG_A, 200);
    for (uint32_t t = 0; t < 60; t++) {
        TEST_ASSERT_EQUAL_UINT32(0, drain());
        midi_queue_tick(&q);
    }
    cap.room = 1;
    TEST_ASSERT_EQUAL_UINT32(1, drain());
    for (uint32_t t = 0; t < 60; t++) {
        TEST_ASSERT_EQUAL_UINT32(0, drain());
        midi_queue_tick(&q);
    }
    TEST_ASSERT_EQUAL_INT32(199, midi_queue_jog_pending(&q, MIDI_QUEUE_JOG_A));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_packet_encoding);
    RUN_TEST(test_note_first_then_eight_jog_per_tick);
    RUN_TEST(test_closed_output_collapses_then_eight_per_tick);
    RUN_TEST(test_both_jogs_served_in_first_tick);
    RUN_TEST(test_jogs_alternate_under_limited_room);
    RUN_TEST(test_opposite_steps_cancel);
    RUN_TEST(test_negative_pending_sends_value_1);
    RUN_TEST(test_events_before_mount_discarded);
    RUN_TEST(test_suspend_clears_pending_and_fifo);
    RUN_TEST(test_pending_cap);
    RUN_TEST(test_fifo_full_drops_oldest);
    RUN_TEST(test_refused_packet_stays_and_blocks_jog);
    RUN_TEST(test_closed_port_discards_backlog_after_stall_limit);
    RUN_TEST(test_refusal_below_stall_limit_keeps_backlog);
    RUN_TEST(test_accepted_write_restarts_stall_count);
    return UNITY_END();
}

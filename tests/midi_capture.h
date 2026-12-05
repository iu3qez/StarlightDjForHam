/* Shared MIDI packet capture sink for the host tests (test_app.c,
 * test_midi_queue.c): capture_t, capture_write and the raw 4-byte packet
 * assertion both files used to define separately.
 *
 * `room` throttles capture_write to simulate a MIDI endpoint with limited
 * buffer room; only test_midi_queue.c uses it. capture_init() sets it to -1
 * (unlimited), which is what test_app.c relies on (it never touches room).
 */
#ifndef MIDI_CAPTURE_H
#define MIDI_CAPTURE_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"

#define CAPTURE_MAX 1024u

typedef struct {
    uint8_t pkt[CAPTURE_MAX][4];
    uint32_t n;
    int32_t room; /* packets capture_write still accepts; -1 is unlimited */
} capture_t;

static void capture_init(capture_t *c)
{
    memset(c, 0, sizeof *c);
    c->room = -1;
}

static bool capture_write(void *ctx, const uint8_t packet[4])
{
    capture_t *c = ctx;
    if (c->room == 0 || c->n >= CAPTURE_MAX) {
        return false;
    }
    if (c->room > 0) {
        c->room--;
    }
    memcpy(c->pkt[c->n], packet, 4);
    c->n++;
    return true;
}

/* Compares cap->pkt[i] against the 4 raw bytes. */
static void assert_packet4(const capture_t *cap, uint32_t i, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3)
{
    const uint8_t expected[4] = {b0, b1, b2, b3};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, cap->pkt[i], 4);
}

#endif /* MIDI_CAPTURE_H */

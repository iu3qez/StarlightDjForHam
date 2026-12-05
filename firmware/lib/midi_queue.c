/* Outgoing USB-MIDI event queue (U4, KTD7 step 5, KTD13). See midi_queue.h. */
#include "midi_queue.h"

#include <string.h>

/* Cable 0 in the high nibble of byte 0 (USB MIDI 1.0 section 4). */
#define CABLE 0u

static uint8_t status(uint8_t cin, uint8_t channel)
{
    /* channel is 1-16; out-of-range values wrap into the low nibble. */
    return (uint8_t)((cin << 4) | ((uint8_t)(channel - 1u) & 0x0Fu));
}

static void fifo_clear(midi_queue_t *q)
{
    q->head = 0;
    q->count = 0;
}

static void backlog_clear(midi_queue_t *q)
{
    fifo_clear(q);
    for (unsigned j = 0; j < MIDI_QUEUE_JOG_COUNT; j++) {
        q->pending[j] = 0;
    }
}

static void stall_reset(midi_queue_t *q)
{
    q->refusing = false;
    q->stalled = false;
    q->refused_ticks = 0;
}

/* Every write goes through here, so the stall state sees every outcome. */
static bool write_packet(midi_queue_t *q, midi_queue_write_fn write, void *ctx,
                         const uint8_t packet[4])
{
    if (write(ctx, packet)) {
        stall_reset(q);
        return true;
    }
    if (!q->refusing) {
        q->refusing = true;
        q->refused_ticks = 0;
    }
    return false;
}

/* FIFO full policy: drop the OLDEST packet and keep the newest.
 *
 * The FIFO fills only while the device is mounted and the host has stopped
 * reading the IN endpoint; 64 packets is far above what the controls produce
 * between two frames. When that happens, the newest events describe the
 * current state of the console: the latest pot value and the latest button
 * transitions. Dropping the newest would leave the host on a stale pot value
 * and would lose the most recent release of every button pressed during the
 * stall. Either policy can lose a single note on or note off; dropping the
 * oldest means the last transition of each control, the one that sets the
 * host state, is the one most likely to survive. Each drop is counted in
 * fifo_dropped. */
static bool fifo_push(midi_queue_t *q, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3)
{
    if (!q->active) {
        return false;
    }
    bool kept_all = true;
    if (q->count == MIDI_QUEUE_FIFO_LEN) {
        q->head = (uint16_t)((q->head + 1u) % MIDI_QUEUE_FIFO_LEN);
        q->count--;
        q->fifo_dropped++;
        kept_all = false;
    }
    uint8_t *p = q->fifo[(q->head + q->count) % MIDI_QUEUE_FIFO_LEN];
    p[0] = b0;
    p[1] = b1;
    p[2] = b2;
    p[3] = b3;
    q->count++;
    return kept_all;
}

void midi_queue_init(midi_queue_t *q, const midi_queue_config_t *cfg)
{
    memset(q, 0, sizeof *q);
    q->cfg = *cfg;
    if (q->cfg.stall_limit_ticks == 0u) {
        q->cfg.stall_limit_ticks = MIDI_QUEUE_STALL_LIMIT_TICKS_DEFAULT;
    }
    q->active = false;
    midi_queue_tick(q);
}

void midi_queue_set_active(midi_queue_t *q, bool active)
{
    if (!active) {
        backlog_clear(q);
        stall_reset(q);
    }
    q->active = active;
}

bool midi_queue_is_active(const midi_queue_t *q)
{
    return q->active;
}

bool midi_queue_push_note(midi_queue_t *q, uint8_t channel, uint8_t note, bool on,
                          uint8_t velocity)
{
    const uint8_t cin = on ? MIDI_QUEUE_CIN_NOTE_ON : MIDI_QUEUE_CIN_NOTE_OFF;
    return fifo_push(q, (uint8_t)((CABLE << 4) | cin), status(cin, channel),
                     (uint8_t)(note & 0x7Fu), (uint8_t)(velocity & 0x7Fu));
}

bool midi_queue_push_cc(midi_queue_t *q, uint8_t channel, uint8_t cc, uint8_t value)
{
    return fifo_push(q, (uint8_t)((CABLE << 4) | MIDI_QUEUE_CIN_CC),
                     status(MIDI_QUEUE_CIN_CC, channel), (uint8_t)(cc & 0x7Fu),
                     (uint8_t)(value & 0x7Fu));
}

void midi_queue_add_jog(midi_queue_t *q, unsigned jog, int32_t messages)
{
    if (!q->active || jog >= MIDI_QUEUE_JOG_COUNT) {
        return;
    }
    /* 64-bit sum: pending is within +/- cap and messages is any int32_t, so the
     * sum cannot overflow before the clamp. */
    const int64_t cap = q->cfg.pending_cap;
    int64_t sum = (int64_t)q->pending[jog] + messages;
    if (sum > cap) {
        sum = cap;
    } else if (sum < -cap) {
        sum = -cap;
    }
    q->pending[jog] = (int32_t)sum;
}

int32_t midi_queue_jog_pending(const midi_queue_t *q, unsigned jog)
{
    return jog < MIDI_QUEUE_JOG_COUNT ? q->pending[jog] : 0;
}

uint16_t midi_queue_fifo_count(const midi_queue_t *q)
{
    return q->count;
}

void midi_queue_tick(midi_queue_t *q)
{
    for (unsigned j = 0; j < MIDI_QUEUE_JOG_COUNT; j++) {
        q->budget[j] = q->cfg.per_tick_budget;
    }

    if (q->refusing && !q->stalled) {
        q->refused_ticks++;
        if (q->refused_ticks >= q->cfg.stall_limit_ticks) {
            q->stalled = true;
        }
    }
    /* Stalled: keep only the input pushed after this tick, as the probe that
     * detects the port opening. Everything older is stale. */
    if (q->stalled) {
        backlog_clear(q);
    }
}

bool midi_queue_is_stalled(const midi_queue_t *q)
{
    return q->stalled;
}

/* Sends one message for jog j if it has pending steps and budget.
 * Returns 1 if sent, 0 if nothing to send, -1 if the writer refused. */
static int jog_send_one(midi_queue_t *q, unsigned j, midi_queue_write_fn write, void *ctx)
{
    if (q->pending[j] == 0 || q->budget[j] == 0) {
        return 0;
    }
    const midi_queue_jog_config_t *jc = &q->cfg.jog[j];
    const bool cw = q->pending[j] > 0;
    const uint8_t pkt[4] = {
        (uint8_t)((CABLE << 4) | MIDI_QUEUE_CIN_CC),
        status(MIDI_QUEUE_CIN_CC, jc->channel),
        (uint8_t)(jc->cc & 0x7Fu),
        cw ? MIDI_QUEUE_JOG_VALUE_CW : MIDI_QUEUE_JOG_VALUE_CCW,
    };
    if (!write_packet(q, write, ctx, pkt)) {
        return -1;
    }
    q->pending[j] += cw ? -1 : 1;
    q->budget[j]--;
    return 1;
}

uint32_t midi_queue_drain(midi_queue_t *q, midi_queue_write_fn write, void *ctx)
{
    uint32_t sent = 0;
    if (!q->active) {
        return 0;
    }

    /* Notes and pot events first, in order (KTD7 step 5). */
    while (q->count > 0) {
        if (!write_packet(q, write, ctx, q->fifo[q->head])) {
            return sent;
        }
        q->head = (uint16_t)((q->head + 1u) % MIDI_QUEUE_FIFO_LEN);
        q->count--;
        sent++;
    }

    /* Jog backlog, alternating A and B one message at a time, so a jog with a
     * large backlog cannot take all the endpoint room from the other. */
    for (;;) {
        bool any = false;
        for (unsigned j = 0; j < MIDI_QUEUE_JOG_COUNT; j++) {
            const int r = jog_send_one(q, j, write, ctx);
            if (r < 0) {
                return sent;
            }
            if (r > 0) {
                sent++;
                any = true;
            }
        }
        if (!any) {
            return sent;
        }
    }
}

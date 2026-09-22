/* Outgoing USB-MIDI event queue (U4, KTD7 step 5, KTD13).
 *
 * Pure module (KTD3): no CMSIS or TinyUSB include. The caller supplies the
 * channel and CC numbers through midi_queue_config_t and the output through a
 * write callback, so the host tests can capture every packet.
 *
 * Two stores:
 *   - a FIFO of 4-byte USB-MIDI event packets for pot and button events;
 *   - one signed pending message count per jog. A positive count is sent as
 *     CC value 127 (clockwise), a negative count as CC value 1 (anticlockwise),
 *     one message per step (R5).
 *
 * Timing: midi_queue_tick() once per 1 ms tick restores the per-jog budget.
 * midi_queue_drain() may run on every main loop pass. Each drain sends the FIFO
 * first, then the jog backlog within the remaining budget.
 *
 * Gate (KTD13): while midi_queue_set_active(q, false), every push is discarded,
 * and the transition to inactive empties the FIFO and clears both pending
 * counts, so nothing bursts out at mount or on resume.
 *
 * Stall limit: the gate does not see "mounted, but no host application has the
 * MIDI input port open". In that state the IN endpoint is never read and the
 * writer refuses every packet. KTD7 sizes the jog backlog for a short host
 * stall, not for a closed port. When the writer has refused and accepted
 * nothing for stall_limit_ticks ticks, the queue enters the stalled state:
 * the FIFO and both pending counts are cleared, and each later tick clears
 * them again, so the queue holds only the input of the current tick. The drain
 * keeps offering that input to the writer; the first accepted packet ends the
 * stalled state and normal operation resumes, with nothing older than one tick
 * replayed.
 *
 * Single context: every function runs in the main loop only (KTD14).
 */
#ifndef MIDI_QUEUE_H
#define MIDI_QUEUE_H

#include <stdbool.h>
#include <stdint.h>

#define MIDI_QUEUE_JOG_COUNT 2u
#define MIDI_QUEUE_JOG_A     0u
#define MIDI_QUEUE_JOG_B     1u

/* FIFO depth in packets. 64 packets is four full-speed bulk frames of 16. */
#define MIDI_QUEUE_FIFO_LEN 64u

/* USB-MIDI 1.0 code index numbers for cable 0 (USB MIDI 1.0 spec, table 4-1). */
#define MIDI_QUEUE_CIN_NOTE_OFF 0x8u
#define MIDI_QUEUE_CIN_NOTE_ON  0x9u
#define MIDI_QUEUE_CIN_CC       0xBu

/* Stall limit default, in 1 ms ticks: well above a host scheduling stall,
 * well below a host application start. */
#define MIDI_QUEUE_STALL_LIMIT_TICKS_DEFAULT 100u

/* Jog CC values (R5). */
#define MIDI_QUEUE_JOG_VALUE_CW  127u
#define MIDI_QUEUE_JOG_VALUE_CCW 1u

typedef struct {
    uint8_t channel; /* MIDI channel 1-16, as in profiles.toml */
    uint8_t cc;      /* CC number 0-127 */
} midi_queue_jog_config_t;

typedef struct {
    midi_queue_jog_config_t jog[MIDI_QUEUE_JOG_COUNT];
    int32_t pending_cap;      /* max |pending| per jog, in messages (512, KTD7) */
    uint16_t per_tick_budget; /* max jog messages per jog per tick (8, KTD7) */
    uint16_t stall_limit_ticks; /* ticks of refused writes before the backlog is
                                 * discarded; 0 selects
                                 * MIDI_QUEUE_STALL_LIMIT_TICKS_DEFAULT */
} midi_queue_config_t;

/* Output callback. Returns false when the endpoint cannot take the packet now;
 * the drain then stops and the packet stays queued. */
typedef bool (*midi_queue_write_fn)(void *ctx, const uint8_t packet[4]);

typedef struct {
    midi_queue_config_t cfg;
    uint8_t fifo[MIDI_QUEUE_FIFO_LEN][4];
    uint16_t head;  /* index of the oldest packet */
    uint16_t count; /* packets in the FIFO */
    int32_t pending[MIDI_QUEUE_JOG_COUNT];
    uint16_t budget[MIDI_QUEUE_JOG_COUNT];
    bool active;
    bool refusing;          /* a write was refused and none accepted since */
    bool stalled;           /* refusing for stall_limit_ticks or more */
    uint16_t refused_ticks; /* ticks since the first refusal, while refusing */
    uint32_t fifo_dropped;  /* packets lost to a full FIFO, for diagnostics */
} midi_queue_t;

/* Starts inactive (not mounted), empty, with a full budget. */
void midi_queue_init(midi_queue_t *q, const midi_queue_config_t *cfg);

/* Gate: true while mounted and not suspended. Going inactive empties the FIFO,
 * clears both pending counts and leaves the stalled state. Going active sends
 * nothing by itself. */
void midi_queue_set_active(midi_queue_t *q, bool active);
bool midi_queue_is_active(const midi_queue_t *q);

/* Pot and button events. channel is 1-16. Returns false if the event was
 * discarded (inactive) or if the FIFO was full and the oldest packet was
 * dropped to make room. */
bool midi_queue_push_note(midi_queue_t *q, uint8_t channel, uint8_t note, bool on,
                          uint8_t velocity);
bool midi_queue_push_cc(midi_queue_t *q, uint8_t channel, uint8_t cc, uint8_t value);

/* Adds signed messages to a jog's pending count (+ clockwise, - anticlockwise).
 * The result is clamped to +/- pending_cap; the excess is discarded. Ignored
 * while inactive. */
void midi_queue_add_jog(midi_queue_t *q, unsigned jog, int32_t messages);
int32_t midi_queue_jog_pending(const midi_queue_t *q, unsigned jog);

/* Number of packets in the FIFO. */
uint16_t midi_queue_fifo_count(const midi_queue_t *q);

/* Call once per 1 ms tick: restores each jog's budget to per_tick_budget and
 * advances the stall count. In the stalled state it clears the FIFO and both
 * pending counts. */
void midi_queue_tick(midi_queue_t *q);

/* True in the stalled state (see the stall limit above). */
bool midi_queue_is_stalled(const midi_queue_t *q);

/* Sends the FIFO in order, then the jog backlog alternating A and B, one
 * message at a time, within each jog's remaining budget. Stops at the first
 * packet the callback refuses, which starts or continues the stall count; an
 * accepted packet resets it. Returns the number of packets sent. */
uint32_t midi_queue_drain(midi_queue_t *q, midi_queue_write_fn write, void *ctx);

#endif /* MIDI_QUEUE_H */

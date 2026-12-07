/* Application logic: control table to MIDI messages, once per 1 ms tick (U11,
 * KTD7, KTD8, KTD9, KTD13, KTD14).
 *
 * Pure module (KTD3): no CMSIS or TinyUSB include. It builds the configuration
 * structs of midi_queue, jog_filter, jog_accel, pot_filter and debounce from
 * the generated control_table.h (KTD14: only app.c and main.c include it).
 *
 * main.c reads the hardware and passes plain values in app_inputs_t:
 *   - the signed jog message counts returned by jog_exti_drain(), which runs
 *     each wheel's counts through app_jog_filter() and app_jog_accel();
 *   - the latest ADC block, only when its sequence number advanced;
 *   - the 24-bit button image from buttons_poll().
 * app_tick() turns them into pot CCs, button notes and jog steps in the
 * midi_queue, after restoring the per-jog budget with midi_queue_tick(). The
 * queue is drained by the caller (usb_poll() on the target).
 *
 * Single context: main loop only (KTD14).
 */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

#include "debounce.h"
#include "jog_accel.h"
#include "jog_filter.h"
#include "light_boot.h"
#include "midi_queue.h"
#include "pot_filter.h"

#define APP_JOG_COUNT MIDI_QUEUE_JOG_COUNT

/* pot_cc[] and button_note[] value for a source with no row. */
#define APP_UNASSIGNED 0xFFu

/* Button note velocities: the usual MIDI convention, 127 at press, 0 at
 * release (tools/profiles/thetis_m2c.py relies on it). */
#define APP_NOTE_ON_VELOCITY  127u
#define APP_NOTE_OFF_VELOCITY 0u

typedef struct {
    /* Signed one-step messages per jog from jog_exti_drain(), + clockwise. */
    int32_t jog_messages[APP_JOG_COUNT];
    /* Latest block averages, stock rank order (index 0 is rank 1), or NULL
     * when no new block was published since the previous tick. */
    const uint16_t *adc_block;
    /* 24-bit stock image from buttons_poll(), set bit = pressed. */
    uint32_t button_image;
} app_inputs_t;

typedef struct {
    midi_queue_t *queue;
    uint8_t channel; /* MIDI channel 1-16 */

    jog_accel_band_t jog_bands[JOG_ACCEL_BANDS_MAX];
    jog_filter_t jog_filter[APP_JOG_COUNT];
    jog_accel_t jog_accel[APP_JOG_COUNT];
    /* Swaps the sign of a jog's messages. Default false. The sensor polarity
     * is unconfirmed on this console (jog_exti.h, "Direction"): set it after
     * the first on-hardware turn if clockwise sends 1 instead of 127. */
    bool jog_invert[APP_JOG_COUNT];

    pot_filter_t pots;
    uint8_t pot_cc[POT_FILTER_RANK_COUNT]; /* CC per rank index, or APP_UNASSIGNED */

    debounce_t buttons;
    uint8_t button_note[DEBOUNCE_BITS]; /* note per image bit, or APP_UNASSIGNED */

    bool active;
} app_t;

/* midi_queue configuration from the control table: jog CC numbers, channel,
 * pending cap and per-tick budget. On the target it goes to usb_init(). */
void app_queue_config(midi_queue_config_t *out);

/* light_boot configuration from the control table: the hue and level pot
 * ranks, the debounce time as the poll count, and the pot hysteresis and rail
 * band. */
void app_light_config(light_boot_config_t *out);

/* Builds every module configuration from the control table. The queue must
 * already be initialised with app_queue_config(); app_init() does not reset
 * it. Starts inactive. Returns false if a control table row names a source
 * this build does not know, or if debounce_init() rejected the button mask;
 * the other rows still work. */
bool app_init(app_t *app, midi_queue_t *queue);

/* Mount gate (KTD13): true while mounted and not suspended. Gates midi_queue,
 * pot_filter and debounce together, and restarts both jog filters from rest.
 * Going inactive clears the jog pending counts and the FIFO. Going active
 * sends nothing by itself. A call with the current state does nothing. */
void app_set_active(app_t *app, bool active);

/* Jog state for jog_exti_drain(). wheel is 0 (A) or 1 (B). */
jog_filter_t *app_jog_filter(app_t *app, unsigned wheel);
jog_accel_t *app_jog_accel(app_t *app, unsigned wheel);

/* Touch state of a jog top, from touch_update() once per touch window. A
 * touched jog multiplies its messages by the control table's touch
 * multiplier from the next count. A wheel index out of range is ignored. */
void app_set_jog_touch(app_t *app, unsigned wheel, bool touched);

/* One 1 ms tick: midi_queue_tick(), then button notes in ascending bit order,
 * then pot CCs in rank order, then the jog messages. */
void app_tick(app_t *app, const app_inputs_t *in);

#endif /* APP_H */

/* Firmware entry point. U3 sets the boot order. U11 extends it (KTD13 idle pin
 * states, USB, ADC, EXTI, SPI, interrupt priorities, per-tick work). */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "boot.h"
#include "clock.h"
#include "usb.h"

#include "control_table.h"

/* CC number of the jog row named `source` in the generated control table. */
static uint8_t jog_cc(const char *source)
{
    for (unsigned i = 0; i < STARLIGHT_CONTROL_ROW_COUNT; i++) {
        const starlight_control_row_t *r = &starlight_control_rows[i];
        if (r->kind == STARLIGHT_KIND_JOG && strcmp(r->source, source) == 0) {
            return r->number;
        }
    }
    return 0; /* not reached for the committed profiles.toml */
}

int main(void)
{
    /* 1. Bass/Filter check from reset state, on the 16 MHz HSI (KTD4, KD11).
     *    Does not return when the button is held: the ROM DFU bootloader runs. */
    boot_check_dfu();

    /* 2. 84 MHz from the HSE, TIM5 at 1 MHz, SysTick at 1 ms (KTD14).
     *    If the HSE fails the core stays on HSI. U11 decides what to do then. */
    (void)clock_init();

    /* 3. USB MIDI device (U4). The queue opens at mount (KTD13). */
    const midi_queue_config_t queue_cfg = {
        .jog = {
            [MIDI_QUEUE_JOG_A] = {.channel = STARLIGHT_MIDI_CHANNEL, .cc = jog_cc("jog_a")},
            [MIDI_QUEUE_JOG_B] = {.channel = STARLIGHT_MIDI_CHANNEL, .cc = jog_cc("jog_b")},
        },
        .pending_cap = STARLIGHT_JOG_PENDING_CAP,
        .per_tick_budget = STARLIGHT_JOG_PER_TICK_BUDGET,
    };
    (void)usb_init(&queue_cfg);

    for (;;) {
        /* tud_task, discard of incoming MIDI and queue drain, every pass (KTD14). */
        usb_poll();
        if (clock_tick_take()) {
            usb_tick(); /* per-jog budget, KTD7 step 5 */
            /* Other 1 ms work, added by U11. */
        }
    }
}

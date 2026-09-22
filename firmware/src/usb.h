/* USB MIDI device on OTG_FS (U4, KTD13, KTD14). */
#ifndef USB_H
#define USB_H

#include <stdbool.h>

#include "midi_queue.h"

/* OTG_FS preemption priority. KTD14 order, highest first: the jog EXTI vectors,
 * DMA2 stream 0, OTG_FS, SysTick (lowest, set by SysTick_Config). U11 sets the
 * EXTI and DMA priorities above this value. */
#define USB_OTG_FS_IRQ_PRIORITY 2u

/* Clocks, PA11/PA12, NVIC and the TinyUSB device stack. Call after
 * clock_init() succeeded: OTG_FS needs the 48 MHz PLL Q output. The queue
 * starts inactive and opens at mount (KTD13). Returns false if TinyUSB init
 * failed. */
bool usb_init(const midi_queue_config_t *cfg);

/* Every main loop pass: runs tud_task, reads and discards incoming MIDI, and
 * drains the queue into the IN endpoint. */
void usb_poll(void);

/* Every 1 ms tick: restores the per-jog message budget (KTD7 step 5). */
void usb_tick(void);

/* The outgoing queue, for the input modules wired by U11. Main loop only. */
midi_queue_t *usb_midi_queue(void);

/* True while mounted and not suspended. */
bool usb_active(void);

#endif /* USB_H */

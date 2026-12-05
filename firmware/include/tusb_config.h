/* TinyUSB 0.21.0 configuration (U4, KTD1, KTD13). Read by tusb_option.h. */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

/* STM32F401: OTG_FS core, DWC2 driver (common/tusb_mcu.h, OPT_MCU_STM32F4). */
#define CFG_TUSB_MCU OPT_MCU_STM32F4

/* Bare metal. With OPT_OS_NONE the application must provide
 * tusb_time_millis_api() (tusb.c:64, osal/osal_none.h:34); usb.c returns
 * clock_millis(). */
#define CFG_TUSB_OS OPT_OS_NONE

#define CFG_TUSB_DEBUG 0

/* Root hub port 0 is OTG_FS on STM32 (dwc2_stm32.h:146-151). Device mode,
 * full speed. Port 1 (OTG_HS) is absent on the F401 and is not defined:
 * tusb_option.h:428-433 only needs one of the two. */
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#define CFG_TUD_ENABLED       1
#define CFG_TUD_MAX_SPEED     OPT_MODE_FULL_SPEED
#define CFG_TUH_ENABLED       0

/* VBUS sensing off: PA9 (OTG_FS_VBUS) drives LED PWM (KTD13). With 0,
 * dcd_dwc2.c:488-490 forces B-session valid through GOTGCTL and
 * dwc2_stm32.h:343-346 sets GCCFG.NOVBUSSENS and clears VBUSASEN/VBUSBSEN on
 * cores with GUID below 0x2000 (the F401 OTG_FS). */
#define CFG_TUD_VBUS_DETECT_HW 0

/* Slave (FIFO) mode; the F401 OTG_FS has no internal DMA. */
#define CFG_TUD_DWC2_SLAVE_ENABLE 1
#define CFG_TUD_DWC2_DMA_ENABLE   0

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))

#define CFG_TUD_ENDPOINT0_SIZE 64

/* Classes: one MIDI function only. */
#define CFG_TUD_CDC    0
#define CFG_TUD_MSC    0
#define CFG_TUD_HID    0
#define CFG_TUD_VENDOR 0
#define CFG_TUD_AUDIO  0
#define CFG_TUD_MIDI   1

/* Full-speed bulk endpoints are 64 bytes (16 USB-MIDI packets). The TX FIFO
 * holds two endpoint packets, so a drain can queue the 16 jog messages of one
 * tick (2 x 8, KTD7) plus FIFO events while the previous packet is in flight. */
#define CFG_TUD_MIDI_EP_BUFSIZE 64
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 128

#endif /* TUSB_CONFIG_H */

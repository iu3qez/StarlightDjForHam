/* USB descriptors: one USB MIDI 1.0 function, one cable (U4, R1, KD5).
 *
 * VID, PID and product string come from the header generated from
 * profiles.toml. This file and main.c are the only firmware/src files that
 * include it (KTD14, U4 exception for the USB identity). */
#include <stddef.h>
#include <stdint.h>

#include "stm32f4xx.h"
#include "tusb.h"

#include "control_table.h"

#define USB_MANUFACTURER "IU3QEZ"

/* Declared bus power. The stock value was not read from the Hercules
 * descriptor; 500 mA is the USB 2.0 maximum, so the console never draws more
 * than it declares. */
#define USB_MAX_POWER_MA 500

enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
};

static const tusb_desc_device_t desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    /* Class defined at interface level: USB audio / MIDI streaming. */
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = STARLIGHT_USB_VID,
    .idProduct = STARLIGHT_USB_PID,
    .bcdDevice = 0x0100,
    .iManufacturer = STRID_MANUFACTURER,
    .iProduct = STRID_PRODUCT,
    .iSerialNumber = STRID_SERIAL,
    .bNumConfigurations = 1,
};

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&desc_device;
}

enum {
    ITF_NUM_MIDI = 0,
    ITF_NUM_MIDI_STREAMING,
    ITF_NUM_TOTAL,
};

#define EPNUM_MIDI_OUT 0x01
#define EPNUM_MIDI_IN  0x81

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN)

/* The audio control interface carries the product string as iInterface, so a
 * host that names the port from the interface string also shows
 * StarlightDjForHam. */
static const uint8_t desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, USB_MAX_POWER_MA),
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, STRID_PRODUCT, EPNUM_MIDI_OUT, EPNUM_MIDI_IN,
                        CFG_TUD_MIDI_EP_BUFSIZE),
};

_Static_assert(sizeof(desc_configuration) == CONFIG_TOTAL_LEN, "configuration length");

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return desc_configuration;
}

/* Serial: the 96-bit unique ID at UID_BASE (0x1FFF7A10, RM0368 "Device electronic signature"),
 * as 24 upper-case hex digits, word 0 first, each word most significant digit
 * first. */
#define SERIAL_CHARS 24u

/* UTF-16 string descriptor buffer: header plus the longest string. */
#define DESC_STR_MAX 32u
static uint16_t desc_str[1u + DESC_STR_MAX];

static size_t ascii_to_utf16(const char *s, uint16_t *out, size_t max)
{
    size_t n = 0;
    while (s[n] != '\0' && n < max) {
        out[n] = (uint8_t)s[n];
        n++;
    }
    return n;
}

static size_t serial_to_utf16(uint16_t *out)
{
    static const char hex[] = "0123456789ABCDEF";
    const volatile uint32_t *uid = (const volatile uint32_t *)UID_BASE;
    size_t n = 0;
    for (unsigned w = 0; w < 3u; w++) {
        const uint32_t v = uid[w];
        for (int shift = 28; shift >= 0; shift -= 4) {
            out[n++] = (uint8_t)hex[(v >> shift) & 0xFu];
        }
    }
    return n;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    size_t n;

    switch (index) {
    case STRID_LANGID:
        desc_str[1] = 0x0409; /* English (United States) */
        n = 1;
        break;
    case STRID_MANUFACTURER:
        n = ascii_to_utf16(USB_MANUFACTURER, &desc_str[1], DESC_STR_MAX);
        break;
    case STRID_PRODUCT:
        n = ascii_to_utf16(STARLIGHT_USB_PRODUCT, &desc_str[1], DESC_STR_MAX);
        break;
    case STRID_SERIAL:
        n = serial_to_utf16(&desc_str[1]);
        break;
    default:
        /* Includes 0xEE, the Microsoft OS 1.0 string: not supported. */
        return NULL;
    }

    /* Byte 0: length in bytes including the header; byte 1: type. */
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2u * n + 2u));
    return desc_str;
}

_Static_assert(SERIAL_CHARS <= DESC_STR_MAX, "serial does not fit");
_Static_assert(sizeof(STARLIGHT_USB_PRODUCT) - 1u <= DESC_STR_MAX, "product string too long");

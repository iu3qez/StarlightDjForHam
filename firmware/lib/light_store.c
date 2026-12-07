/* Night light setting store. Rules and record layout in light_store.h. */
#include "light_store.h"

#define RECORD_PAD 0x00u

static uint16_t crc16_ccitt_false(const uint8_t *data, unsigned len)
{
    uint16_t crc = 0xFFFFu;
    for (unsigned i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (unsigned b = 0; b < 8u; b++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void encode(light_setting_t s, uint8_t rec[LIGHT_STORE_RECORD_BYTES])
{
    rec[0] = (uint8_t)(LIGHT_STORE_MAGIC & 0xFFu);
    rec[1] = (uint8_t)(LIGHT_STORE_MAGIC >> 8);
    rec[2] = (uint8_t)(s.hue & 0xFFu);
    rec[3] = (uint8_t)(s.hue >> 8);
    rec[4] = s.level;
    rec[5] = RECORD_PAD;
    const uint16_t crc = crc16_ccitt_false(rec, 6u);
    rec[6] = (uint8_t)(crc & 0xFFu);
    rec[7] = (uint8_t)(crc >> 8);
}

static void read_slot(const light_store_t *s, uint32_t slot, uint8_t rec[LIGHT_STORE_RECORD_BYTES])
{
    const uint32_t off = slot * LIGHT_STORE_RECORD_BYTES;
    for (unsigned i = 0; i < LIGHT_STORE_RECORD_BYTES; i++) {
        rec[i] = s->base[off + i];
    }
}

static bool decode(const uint8_t rec[LIGHT_STORE_RECORD_BYTES], light_setting_t *out)
{
    const uint16_t magic = (uint16_t)(rec[0] | (rec[1] << 8));
    const uint16_t hue = (uint16_t)(rec[2] | (rec[3] << 8));
    const uint16_t crc = (uint16_t)(rec[6] | (rec[7] << 8));
    if (magic != LIGHT_STORE_MAGIC || hue > LIGHT_HUE_WHITE ||
        crc != crc16_ccitt_false(rec, 6u)) {
        return false;
    }
    out->hue = hue;
    out->level = rec[4];
    return true;
}

static bool erased(const uint8_t rec[LIGHT_STORE_RECORD_BYTES])
{
    for (unsigned i = 0; i < LIGHT_STORE_RECORD_BYTES; i++) {
        if (rec[i] != 0xFFu) {
            return false;
        }
    }
    return true;
}

/* Both scans run from the last slot down, so a full log costs one decode. */
bool light_store_load(const light_store_t *s, light_setting_t *out)
{
    for (uint32_t i = s->size / LIGHT_STORE_RECORD_BYTES; i > 0u; i--) {
        uint8_t rec[LIGHT_STORE_RECORD_BYTES];
        read_slot(s, i - 1u, rec);
        if (decode(rec, out)) {
            return true;
        }
    }
    return false;
}

bool light_store_append(const light_store_t *s, light_setting_t setting)
{
    const uint32_t slots = s->size / LIGHT_STORE_RECORD_BYTES;
    uint32_t next = 0;
    for (uint32_t i = slots; i > 0u; i--) {
        uint8_t rec[LIGHT_STORE_RECORD_BYTES];
        read_slot(s, i - 1u, rec);
        if (!erased(rec)) {
            next = i;
            break;
        }
    }
    if (next >= slots) {
        if (!s->erase(s->ctx)) {
            return false;
        }
        next = 0;
    }

    uint8_t rec[LIGHT_STORE_RECORD_BYTES];
    encode(setting, rec);
    const uint32_t words[2] = {
        (uint32_t)rec[0] | ((uint32_t)rec[1] << 8) | ((uint32_t)rec[2] << 16) |
            ((uint32_t)rec[3] << 24),
        (uint32_t)rec[4] | ((uint32_t)rec[5] << 8) | ((uint32_t)rec[6] << 16) |
            ((uint32_t)rec[7] << 24),
    };
    if (!s->program(s->ctx, next * LIGHT_STORE_RECORD_BYTES, words)) {
        return false;
    }

    uint8_t back[LIGHT_STORE_RECORD_BYTES];
    read_slot(s, next, back);
    for (unsigned i = 0; i < LIGHT_STORE_RECORD_BYTES; i++) {
        if (back[i] != rec[i]) {
            return false;
        }
    }
    return true;
}

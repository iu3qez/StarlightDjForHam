/* Night light setting store: an append-only log of 8-byte records in one flash region.
 *
 * Pure module: no CMSIS include and no register access. The caller passes the
 * region as a read-only pointer and two operations, erase and program, which
 * firmware/src/flash_store.c implements on flash sector 3.
 *
 * Record, 8 bytes, little-endian, two 32-bit words:
 *   bytes 0-1  magic 0x4C53
 *   bytes 2-3  hue (light.h, 0-1536)
 *   byte  4    level
 *   byte  5    pad, 0x00
 *   bytes 6-7  CRC-16/CCITT-FALSE over bytes 0-5 (poly 0x1021, init 0xFFFF,
 *              no reflection, no final XOR)
 * A record whose magic or CRC does not match is not a setting. Changing this
 * layout means a new magic, so old records read as no setting.
 *
 * Rules:
 *   - Load scans every slot and returns the last valid record. Erased slots
 *     (all 0xFF) and any other bytes, such as stock firmware code left in the
 *     region, are skipped. A record with a hue above 1536 is not valid.
 *   - Append writes into the slot after the last slot that is not all 0xFF.
 *     When no slot is left it erases the region first and writes slot 0.
 *   - The magic and hue word is programmed before the word that carries the
 *     CRC, so a write cut short by power loss leaves an invalid record and
 *     the previous record still loads. Exception: when the region is full,
 *     power loss between the erase and the program leaves no record, and
 *     load returns false (the caller falls back to the default).
 *   - Append reads the record back and returns false if it does not match or
 *     an operation failed.
 *
 * Single context: main loop only.
 */
#ifndef LIGHT_STORE_H
#define LIGHT_STORE_H

#include <stdbool.h>
#include <stdint.h>

#include "light.h"

#define LIGHT_STORE_RECORD_BYTES 8u
#define LIGHT_STORE_MAGIC        0x4C53u

/* Erases the whole region to 0xFF. Returns false on failure. */
typedef bool (*light_store_erase_fn)(void *ctx);

/* Programs two 32-bit words at byte offset (a multiple of 8) from the region
 * start, words[0] first. Returns false on failure. */
typedef bool (*light_store_program_fn)(void *ctx, uint32_t offset, const uint32_t words[2]);

typedef struct {
    const volatile uint8_t *base; /* region start, read directly */
    uint32_t size;                /* bytes, a multiple of 8 */
    light_store_erase_fn erase;
    light_store_program_fn program;
    void *ctx;
} light_store_t;

/* Writes the newest valid setting to *out and returns true, or returns false
 * when the region holds none. */
bool light_store_load(const light_store_t *s, light_setting_t *out);

/* Appends setting as a new record. Returns true once it reads back. */
bool light_store_append(const light_store_t *s, light_setting_t setting);

#endif /* LIGHT_STORE_H */

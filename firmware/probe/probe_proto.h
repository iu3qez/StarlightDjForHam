/* LED probe build: SysEx protocol between tools/led_probe.py and the probe
 * firmware. Hardware-independent, built for the host tests too.
 *
 * Manufacturer ID 0x7D (non-commercial). A 32-bit value travels as five 7-bit
 * groups, least significant first.
 *
 * Host to device:
 *   F0 7D 01 p s v0 v1 v2 v3 v4 F7  set output words of phase p (0-2), slot s
 *                                    (0 = first transfer, 1 = second, read)
 *   F0 7D 02 n F7                    cycle through n phases (1-3)
 *   F0 7D 03 F7                      MCP23S17 register read test
 *   F0 7D 04 F7                      report the input words now
 * Device to host:
 *   F0 7D 10 v0..v4 F7               input words of the second transfer,
 *                                    word 0 in bits 0-15, word 1 in 16-31
 *   F0 7D 11 6 x (hi, lo) F7         the 6 bytes received in the MCP test,
 *                                    each as two 4-bit halves
 */
#ifndef PROBE_PROTO_H
#define PROBE_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROBE_MFR_ID       0x7Du
#define PROBE_PHASES_MAX   3u
#define PROBE_MCP_BYTES    6u
#define PROBE_MSG_MAX      16u

typedef enum {
    PROBE_CMD_NONE = 0,
    PROBE_CMD_SET_WORDS = 1,
    PROBE_CMD_SET_PHASES = 2,
    PROBE_CMD_MCP_TEST = 3,
    PROBE_CMD_REPORT = 4,
} probe_cmd_kind_t;

typedef struct {
    probe_cmd_kind_t kind;
    uint8_t phase;   /* SET_WORDS */
    uint8_t slot;    /* SET_WORDS */
    uint32_t value;  /* SET_WORDS: word 0 in bits 0-15, word 1 in bits 16-31 */
    uint8_t phases;  /* SET_PHASES */
} probe_cmd_t;

/* SysEx assembler fed one received byte at a time. */
typedef struct {
    uint8_t buf[PROBE_MSG_MAX];
    uint8_t len;
    bool in_sysex;
    bool overflow;
} probe_rx_t;

void probe_rx_init(probe_rx_t *rx);

/* Returns true when b completes a valid command, written to *cmd. Bytes
 * outside F0..F7, unknown commands and malformed messages are dropped. */
bool probe_rx_byte(probe_rx_t *rx, uint8_t b, probe_cmd_t *cmd);

void probe_pack_u32(uint32_t v, uint8_t out[5]);
uint32_t probe_unpack_u32(const uint8_t in[5]);

/* Writes the reply into out (at least PROBE_MSG_MAX bytes), returns length. */
size_t probe_encode_input(uint32_t input, uint8_t *out);
size_t probe_encode_mcp(const uint8_t bytes[PROBE_MCP_BYTES], uint8_t *out);

#endif /* PROBE_PROTO_H */

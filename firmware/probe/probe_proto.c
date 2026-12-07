#include "probe_proto.h"

#include <string.h>

void probe_rx_init(probe_rx_t *rx)
{
    memset(rx, 0, sizeof *rx);
}

void probe_pack_u32(uint32_t v, uint8_t out[5])
{
    for (unsigned i = 0; i < 5u; i++) {
        out[i] = (uint8_t)((v >> (7u * i)) & 0x7Fu);
    }
}

uint32_t probe_unpack_u32(const uint8_t in[5])
{
    uint32_t v = 0u;
    for (unsigned i = 0; i < 5u; i++) {
        v |= (uint32_t)(in[i] & 0x7Fu) << (7u * i);
    }
    return v;
}

/* buf holds F0 .. F7 inclusive. */
static bool decode(const uint8_t *m, unsigned len, probe_cmd_t *cmd)
{
    if (len < 4u || m[1] != PROBE_MFR_ID) {
        return false;
    }
    memset(cmd, 0, sizeof *cmd);
    switch (m[2]) {
    case PROBE_CMD_SET_WORDS:
        if (len != 11u || m[3] >= PROBE_PHASES_MAX || m[4] > 1u) {
            return false;
        }
        cmd->kind = PROBE_CMD_SET_WORDS;
        cmd->phase = m[3];
        cmd->slot = m[4];
        cmd->value = probe_unpack_u32(&m[5]);
        return true;
    case PROBE_CMD_SET_PHASES:
        if (len != 5u || m[3] < 1u || m[3] > PROBE_PHASES_MAX) {
            return false;
        }
        cmd->kind = PROBE_CMD_SET_PHASES;
        cmd->phases = m[3];
        return true;
    case PROBE_CMD_MCP_TEST:
    case PROBE_CMD_REPORT:
        if (len != 4u) {
            return false;
        }
        cmd->kind = (probe_cmd_kind_t)m[2];
        return true;
    default:
        return false;
    }
}

bool probe_rx_byte(probe_rx_t *rx, uint8_t b, probe_cmd_t *cmd)
{
    if (b == 0xF0u) {
        rx->in_sysex = true;
        rx->overflow = false;
        rx->len = 0u;
    }
    if (!rx->in_sysex) {
        return false;
    }
    if (rx->len < PROBE_MSG_MAX) {
        rx->buf[rx->len++] = b;
    } else {
        rx->overflow = true;
    }
    if (b != 0xF7u) {
        return false;
    }
    rx->in_sysex = false;
    return !rx->overflow && decode(rx->buf, rx->len, cmd);
}

size_t probe_encode_input(uint32_t input, uint8_t *out)
{
    out[0] = 0xF0u;
    out[1] = PROBE_MFR_ID;
    out[2] = 0x10u;
    probe_pack_u32(input, &out[3]);
    out[8] = 0xF7u;
    return 9u;
}

size_t probe_encode_mcp(const uint8_t bytes[PROBE_MCP_BYTES], uint8_t *out)
{
    size_t n = 0u;
    out[n++] = 0xF0u;
    out[n++] = PROBE_MFR_ID;
    out[n++] = 0x11u;
    for (unsigned i = 0; i < PROBE_MCP_BYTES; i++) {
        out[n++] = (uint8_t)(bytes[i] >> 4);
        out[n++] = (uint8_t)(bytes[i] & 0x0Fu);
    }
    out[n++] = 0xF7u;
    return n;
}

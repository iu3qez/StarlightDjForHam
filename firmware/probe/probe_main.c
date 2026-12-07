/* LED probe build: drives the SPI1 expander chain with output words set from
 * the host, reports the input words, and runs an MCP23S17 register read to
 * tell the chip type. Not an operating firmware: no pots, jogs, night light
 * or button notes. Host side: tools/led_probe.py. Protocol: probe_proto.h.
 *
 * Per 1 ms tick, phase k of n (1-3), modelled on the stock FUN_080075f0
 * (docs/hardware.md, "Buttons"):
 *   CS low, 2 x 16-bit transfer of words[k][0], CS high, short delay,
 *   CS low, 2 x 16-bit transfer of words[k][1], read, CS high.
 * The stock does the same two transfers, the first with a 3-phase OR mask.
 * Start state: every phase sends {0x0000, 0x0041} in both slots, which is
 * what the operating firmware sends.
 *
 * The probe enumerates with the operating firmware's USB descriptors, so the
 * MIDI port is still "StarlightDjForHam". The RGB base stays dark: its pins
 * stay plain outputs driven low.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "buttons.h"
#include "clock.h"
#include "probe_proto.h"
#include "stm32f4xx.h"
#include "tusb.h"
#include "usb.h"

#define PIN_CS 8u /* PB8 */
#define SPI_SPIN_LIMIT 20000u
#define REPORT_MIN_MS 20u

static uint16_t words[PROBE_PHASES_MAX][2][2];
static uint8_t phases = 1u;
static uint8_t phase;

static void cs_low(void)
{
    GPIOB->BSRR = 1u << (PIN_CS + 16u);
}

static void cs_high(void)
{
    GPIOB->BSRR = 1u << PIN_CS;
}

static bool wait_flag(uint32_t flag, bool set)
{
    for (uint32_t i = 0; i < SPI_SPIN_LIMIT; i++) {
        if (((SPI1->SR & flag) != 0u) == set) {
            return true;
        }
    }
    return false;
}

/* n frames in the current SPI frame format, CS framed. */
static bool transfer(const uint16_t *tx, uint16_t *rx, unsigned n)
{
    (void)SPI1->DR;
    cs_low();
    bool ok = true;
    for (unsigned i = 0; i < n && ok; i++) {
        SPI1->DR = tx[i];
        ok = wait_flag(SPI_SR_TXE, true) && wait_flag(SPI_SR_RXNE, true);
        rx[i] = (uint16_t)SPI1->DR;
    }
    ok = wait_flag(SPI_SR_BSY, false) && ok;
    cs_high();
    return ok;
}

static void short_delay(void)
{
    for (volatile unsigned i = 0; i < 20u; i++) {
    }
}

/* One tick: both transfers of the current phase. Returns the input words of
 * the second transfer, word 0 in bits 0-15, or 0 on a bus timeout. */
static uint32_t poll_chain(void)
{
    uint16_t rx[2] = {0u, 0u};
    (void)transfer(words[phase][0], rx, 2u);
    short_delay();
    rx[0] = rx[1] = 0u;
    if (!transfer(words[phase][1], rx, 2u)) {
        return 0u;
    }
    return (uint32_t)rx[0] | ((uint32_t)rx[1] << 16);
}

/* MCP23S17 read: opcode 0x41 (address 0, read), register, dummy. 8-bit frames,
 * MSB first, mode 3 (the MCP23S17 accepts modes 0 and 3). Reads IODIRA (0x00,
 * reset value 0xFF) and IOCON (0x0A, reset value 0x00). A shift register chain
 * returns its input data instead, which follows the buttons. */
static void mcp_test(uint8_t out[PROBE_MCP_BYTES])
{
    (void)wait_flag(SPI_SR_BSY, false);
    const uint32_t cr1 = SPI1->CR1;
    SPI1->CR1 = cr1 & ~SPI_CR1_SPE;
    SPI1->CR1 = (cr1 & ~(SPI_CR1_SPE | SPI_CR1_DFF | SPI_CR1_LSBFIRST));
    SPI1->CR1 |= SPI_CR1_SPE;

    static const uint16_t tx[2][3] = {{0x41u, 0x00u, 0x00u}, {0x41u, 0x0Au, 0x00u}};
    uint16_t rx[3];
    for (unsigned t = 0; t < 2u; t++) {
        memset(rx, 0, sizeof rx);
        (void)transfer(tx[t], rx, 3u);
        for (unsigned i = 0; i < 3u; i++) {
            out[3u * t + i] = (uint8_t)rx[i];
        }
        short_delay();
    }

    (void)wait_flag(SPI_SR_BSY, false);
    SPI1->CR1 = cr1 & ~SPI_CR1_SPE;
    SPI1->CR1 = cr1;
}

static void send(const uint8_t *msg, size_t len)
{
    if (tud_midi_mounted()) {
        (void)tud_midi_stream_write(0, msg, (uint32_t)len);
    }
}

static void apply(const probe_cmd_t *cmd, uint32_t input)
{
    uint8_t msg[PROBE_MSG_MAX];
    switch (cmd->kind) {
    case PROBE_CMD_SET_WORDS:
        words[cmd->phase][cmd->slot][0] = (uint16_t)(cmd->value & 0xFFFFu);
        words[cmd->phase][cmd->slot][1] = (uint16_t)(cmd->value >> 16);
        break;
    case PROBE_CMD_SET_PHASES:
        phases = cmd->phases;
        phase = 0u;
        break;
    case PROBE_CMD_MCP_TEST: {
        uint8_t bytes[PROBE_MCP_BYTES];
        mcp_test(bytes);
        send(msg, probe_encode_mcp(bytes, msg));
        break;
    }
    case PROBE_CMD_REPORT:
        send(msg, probe_encode_input(input, msg));
        break;
    default:
        break;
    }
}

int main(void)
{
    if (!clock_init()) {
        for (;;) {
        }
    }

    /* RGB base pins and the codec control line low, as the operating build. */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;
    GPIOA->BSRR = (7u << 8) << 16;
    GPIOA->MODER = (GPIOA->MODER & ~(0x3Fu << 16)) | (0x15u << 16);
    GPIOC->BSRR = (7u << 7) << 16;
    GPIOC->MODER = (GPIOC->MODER & ~(0x3Fu << 14)) | (0x15u << 14);
    GPIOB->BSRR = (1u << 2) << 16;
    GPIOB->MODER = (GPIOB->MODER & ~(3u << 4)) | (1u << 4);

    for (unsigned p = 0; p < PROBE_PHASES_MAX; p++) {
        for (unsigned s = 0; s < 2u; s++) {
            words[p][s][0] = 0x0000u;
            words[p][s][1] = 0x0041u;
        }
    }

    midi_queue_config_t qcfg;
    memset(&qcfg, 0, sizeof qcfg);
    (void)usb_init(&qcfg);
    buttons_init();

    probe_rx_t rx;
    probe_rx_init(&rx);
    uint32_t input = 0u;
    uint32_t reported = 0xFFFFFFFFu;
    uint32_t last_report_ms = 0u;

    for (;;) {
        tud_task();

        uint8_t buf[32];
        const uint32_t n = tud_midi_stream_read(buf, sizeof buf);
        for (uint32_t i = 0; i < n; i++) {
            probe_cmd_t cmd;
            if (probe_rx_byte(&rx, buf[i], &cmd)) {
                apply(&cmd, input);
            }
        }

        if (clock_tick_take()) {
            const uint32_t now = poll_chain();
            if (phase == 0u) {
                input = now;
            }
            phase = (uint8_t)((phase + 1u) % phases);

            const uint32_t ms = clock_millis();
            if (input != reported && (uint32_t)(ms - last_report_ms) >= REPORT_MIN_MS) {
                uint8_t msg[PROBE_MSG_MAX];
                send(msg, probe_encode_input(input, msg));
                reported = input;
                last_report_ms = ms;
            }
        }
    }
}

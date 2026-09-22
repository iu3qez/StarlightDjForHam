/* Button acquisition (U7, KTD9). Register values recovered from the stock
 * image (~/starlight/flash_lo.bin), StdPeriph calls identified by their bodies:
 *
 *   FUN_080074a0 (expander init, called at 0x080006f0)
 *     0x080074aa  RCC_AHB1PeriphClockCmd(GPIOB)
 *     0x080074dc  GPIO_Init PB8: output, push-pull, 2 MHz, no pull
 *     0x080074e6  GPIO_WriteBit(PB8, 0): chip select low
 *     0x08007506  GPIO_Init PB3/PB4/PB5: AF, push-pull, 2 MHz, no pull
 *     0x08007510  GPIO_PinAFConfig PB3, PB4, PB5 -> AF5
 *     0x0800752c  RCC_APB2PeriphClockCmd(SPI1)
 *     0x08007534  SPI_I2S_DeInit(SPI1)
 *     0x0800756e  SPI_Init (0x080044ce): full duplex, master, 16-bit, CPOL high,
 *                 CPHA 2nd edge, NSS soft, prescaler /16, LSB first, CRC poly 7
 *                 -> CR1 = 0x0B9F, then SPI_Cmd sets SPE (0x08007576)
 *     0x0800757e  tx words 0x0000, 0x0041 into RAM 0x20000372
 *     0x08007584  dummy DR read, then PB8 low (0x0800758e)
 *     0x08007594  2 x { DR = tx[i]; wait TXE; wait RXNE; rx[i] = DR }
 *     0x080075c8  wait BSY clear, then PB8 high (0x080075da)
 *
 *   FUN_080075f0 (per-poll transfer, called from the TIM2 update ISR at
 *   0x08004756, twice per 1.015 ms software tick)
 *     0x080075f8  dummy DR read, PB8 low
 *     0x08007614  unless ctx+0x158 has bit 8, 10 or 20 set: a first 2-word
 *                 transfer with a 3-phase OR mask (table 0x0800a1e6: 0xFF00,
 *                 0x00FF, 0xFF00), received words discarded, then PB8 high,
 *                 delay, PB8 low. Output side only; not reproduced here.
 *     0x0800768a  2-word transfer as in the init, rx stored at 0x20000376
 *     0x080076c8  wait BSY clear, PB8 high
 *
 *   FUN_08007d80 (image build) inverts the halfword at 0x20000376, the first
 *   received word, into image bits 0-15 (0x08007d86-0x08007d94).
 *
 * The MOSI words are output data, not a read command: the stock keeps them in
 * RAM 0x20000372 and changes them at run time (0x0800770c clears both,
 * 0x08008072 and 0x080080d4 write them). This build sends the init words on
 * every poll, the state the stock leaves right after FUN_080074a0.
 * TODO(U7): what the output bits drive is not traced; see 0x08008072 and
 * 0x080080d4 before driving them with other values.
 */
#include "buttons.h"

#include <stdbool.h>

#include "debounce.h"
#include "stm32f4xx.h"

#define PIN_SCK  3u /* PB3 */
#define PIN_MISO 4u /* PB4 */
#define PIN_MOSI 5u /* PB5 */
#define PIN_CS   8u /* PB8 */
#define SPI1_AF  5u

/* GPIOx_MODER and GPIOx_PUPDR field values. */
#define MODE_INPUT 0u
#define MODE_OUT   1u
#define MODE_AF    2u
#define PULL_NONE  0u
#define PULL_UP    1u

/* Stock init tx words (0x0800757c-0x08007580). */
static const uint16_t expander_tx[2] = {0x0000u, 0x0041u};

/* One 16-bit word takes 6.1 us at 2.625 MHz, about 512 core cycles at 84 MHz.
 * The stock waits without a limit; this bound turns a stuck flag into a fault
 * word instead of a hang. */
#define SPI_SPIN_LIMIT 20000u

static void pin_mode(GPIO_TypeDef *port, unsigned pin, uint32_t mode, uint32_t pull)
{
    port->MODER = (port->MODER & ~(3u << (2u * pin))) | (mode << (2u * pin));
    port->PUPDR = (port->PUPDR & ~(3u << (2u * pin))) | (pull << (2u * pin));
    port->OTYPER &= ~(1u << pin);                /* push-pull */
    port->OSPEEDR &= ~(3u << (2u * pin));        /* low speed, GPIO_Speed_2MHz */
}

static void pin_af(GPIO_TypeDef *port, unsigned pin, uint32_t af)
{
    const unsigned reg = pin / 8u;
    const unsigned shift = 4u * (pin % 8u);
    port->AFR[reg] = (port->AFR[reg] & ~(0xFu << shift)) | (af << shift);
}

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

/* The stock 2-word transaction. rx[0] is the button word. */
static bool expander_transfer(uint16_t rx[2])
{
    (void)SPI1->DR; /* clears a stale RXNE, as the stock does */
    cs_low();
    bool ok = true;
    for (unsigned i = 0; i < 2u && ok; i++) {
        SPI1->DR = expander_tx[i];
        ok = wait_flag(SPI_SR_TXE, true) && wait_flag(SPI_SR_RXNE, true);
        rx[i] = (uint16_t)SPI1->DR;
    }
    ok = wait_flag(SPI_SR_BSY, false) && ok;
    cs_high();
    return ok;
}

void buttons_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;

    /* Direct lines, pulls as in the stock FUN_080069a4. PC13 has an external
     * pull and is active high. */
    pin_mode(GPIOB, 0u, MODE_INPUT, PULL_UP);
    pin_mode(GPIOB, 1u, MODE_INPUT, PULL_UP);
    for (unsigned pin = 0; pin <= 3u; pin++) {
        pin_mode(GPIOC, pin, MODE_INPUT, PULL_UP);
    }
    pin_mode(GPIOC, 13u, MODE_INPUT, PULL_NONE);

    /* Chip select: output, driven low, as at 0x080074dc-0x080074e6. It stays
     * low through the SPI setup until the init transaction ends. */
    cs_low();
    pin_mode(GPIOB, PIN_CS, MODE_OUT, PULL_NONE);

    pin_mode(GPIOB, PIN_SCK, MODE_AF, PULL_NONE);
    pin_mode(GPIOB, PIN_MISO, MODE_AF, PULL_NONE);
    pin_mode(GPIOB, PIN_MOSI, MODE_AF, PULL_NONE);
    pin_af(GPIOB, PIN_SCK, SPI1_AF);
    pin_af(GPIOB, PIN_MISO, SPI1_AF);
    pin_af(GPIOB, PIN_MOSI, SPI1_AF);

    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
    (void)RCC->APB2ENR;
    /* SPI_I2S_DeInit(SPI1): pulse the peripheral reset. */
    RCC->APB2RSTR |= RCC_APB2RSTR_SPI1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_SPI1RST;

    /* CR1 = 0x0B9F: MSTR + SSI, DFF 16-bit, CPOL 1, CPHA 1, SSM, BR = 011
     * (PCLK2 / 16), LSBFIRST. CRCPR keeps its reset value 7, as SPI_Init
     * writes. I2SCFGR.I2SMOD is 0 after the reset. */
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSI | SPI_CR1_DFF | SPI_CR1_CPOL | SPI_CR1_CPHA |
                SPI_CR1_SSM | (3u << SPI_CR1_BR_Pos) | SPI_CR1_LSBFIRST;
    SPI1->CRCPR = 7u;
    SPI1->CR1 |= SPI_CR1_SPE;

    /* Stock init transaction, run once. The stock stores the read-back at
     * 0x20000376, where the first poll overwrites it; it is not used here. */
    uint16_t rx[2];
    (void)expander_transfer(rx);
}

uint16_t buttons_read_expander(void)
{
    uint16_t rx[2] = {0u, 0u};
    if (!expander_transfer(rx)) {
        return 0x0000u; /* bus fault word */
    }
    return rx[0];
}

uint32_t buttons_poll(void)
{
    const uint16_t raw = buttons_read_expander();
    return debounce_build_image(raw, GPIOB->IDR, GPIOC->IDR);
}

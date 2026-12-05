/* Reset-state Bass/Filter check and jump to the ST ROM DFU bootloader.
 *
 * U3, KTD4, KD11. Runs from main() before any clock init, so the core is on the
 * 16 MHz HSI and every peripheral is at its reset state. Nothing needs a
 * deinit sequence before the jump. Jump sequence per AN2606 for the F4.
 */
#include "boot.h"

#include "board_config.h"
#include "boot_decision.h"
#include "stm32f4xx.h"

#define SYSTEM_MEMORY_BASE 0x1FFF0000u /* ROM bootloader vector table, RM0368 */
#define HSI_HZ             16000000u

#if BASS_FILTER_SOURCE == BASS_FILTER_SOURCE_GPIO
const uint32_t starlight_dfu_check_configured = 1u;
#else
/* UNKNOWN: the check is compiled out. EXPANDER: the read is still a stub that
 * always gives CONTINUE. In both cases Bass/Filter cannot reach DFU. */
const uint32_t starlight_dfu_check_configured = 0u;
#endif

#if BASS_FILTER_SOURCE != BASS_FILTER_SOURCE_UNKNOWN

/* Sampling. The plan asks for a few microseconds of settling. A longer wait is
 * used because the button RC network is unknown: with the internal pull-up
 * (about 40 kohm) and an assumed 10 nF across the button, tau is 0.4 ms, and an
 * uncharged line would read "pressed". 1 ms settling plus 8 samples 250 us
 * apart costs about 3 ms before USB init, which the host does not notice. */
#define BOOT_SETTLE_US   1000u
#define BOOT_SAMPLE_US   250u
#define BOOT_SAMPLES     8u

#if BASS_FILTER_SOURCE == BASS_FILTER_SOURCE_GPIO

/* Busy-wait on SysTick in polled mode, clocked from HCLK = HSI. SysTick is put
 * back to its reset state afterwards (CTRL, LOAD and VAL all 0).
 * The EXPANDER read can move this out of the GPIO block when it needs it. */
static void delay_us_hsi(uint32_t us)
{
    SysTick->LOAD = (HSI_HZ / 1000000u) * us - 1u; /* 16000 - 1 for 1 ms, fits 24 bits */
    SysTick->VAL = 0u;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) {
    }
    SysTick->CTRL = 0u;
    SysTick->LOAD = 0u;
    SysTick->VAL = 0u;
}

#define BF_PORT ((GPIO_TypeDef *)(GPIOA_BASE + 0x400u * (BASS_FILTER_GPIO_PORT)))
#define BF_RCC_EN (1u << (BASS_FILTER_GPIO_PORT))

#if (BASS_FILTER_GPIO_PORT) > 2 || (BASS_FILTER_GPIO_PIN) > 15
#error "Bass/Filter GPIO out of range: port 0-2 (A-C), pin 0-15"
#endif

/* KTD4 steps 1-3. Returns the number of samples written. Restores MODER and
 * PUPDR of the port before returning. The port clock stays on until
 * release_input(). */
static uint32_t read_samples(uint32_t *samples)
{
    const uint32_t shift = 2u * (BASS_FILTER_GPIO_PIN);
    GPIO_TypeDef *const port = BF_PORT;

    /* Step 1: port clock. The read back gives the two AHB cycles RM0368
     * requires between the enable and the first register access. */
    RCC->AHB1ENR |= BF_RCC_EN;
    (void)RCC->AHB1ENR;

    const uint32_t moder = port->MODER;
    const uint32_t pupdr = port->PUPDR;

    /* Step 2: input mode (already the reset state for PB0, PB1, PC0-PC3 and
     * PC13) and the stock pull, because pins float at reset. */
    port->MODER = moder & ~(3u << shift);
    port->PUPDR = (pupdr & ~(3u << shift)) | ((uint32_t)(BASS_FILTER_GPIO_PULL) << shift);

    /* Step 3: settle, then sample. */
    delay_us_hsi(BOOT_SETTLE_US);
    for (uint32_t i = 0; i < BOOT_SAMPLES; i++) {
        samples[i] = port->IDR;
        if (i + 1u < BOOT_SAMPLES) {
            delay_us_hsi(BOOT_SAMPLE_US);
        }
    }

    port->PUPDR = pupdr;
    port->MODER = moder;
    return BOOT_SAMPLES;
}

static void release_input(void)
{
    /* KTD4 step 4, second half: disable the GPIO clock again. */
    RCC->AHB1ENR &= ~BF_RCC_EN;
}

static const boot_config_t bf_config = {
    .source = BOOT_SOURCE_GPIO,
    .bit = (uint8_t)(BASS_FILTER_GPIO_PIN),
    .active_level = (boot_level_t)(BASS_FILTER_ACTIVE_LEVEL),
};

#elif BASS_FILTER_SOURCE == BASS_FILTER_SOURCE_EXPANDER

/* TODO(P1, KTD4, KTD9): minimal SPI1 expander read.
 *
 * An MCU reset does not reset the expander, so the read must repeat the whole
 * stock init from FUN_080074a0 (write 0x0000, write 0x0041, read back two
 * 16-bit words, same SPI1 mode, prescaler and PB8 chip-select timing), then do
 * the per-poll read from FUN_08007d80. That transaction has not been
 * disassembled in enough detail yet. Before the jump, SPI1 and GPIOB must be
 * reset through RCC_APB2RSTR and RCC_AHB1RSTR.
 *
 * Until then this stub returns no sample, boot_decide() gives CONTINUE, and
 * starlight_dfu_check_configured stays 0. */
static uint32_t read_samples(uint32_t *samples)
{
    (void)samples;
    return 0u;
}

static void release_input(void)
{
}

static const boot_config_t bf_config = {
    .source = BOOT_SOURCE_EXPANDER,
    .bit = (uint8_t)(BASS_FILTER_EXPANDER_BIT),
    .active_level = (boot_level_t)(BASS_FILTER_ACTIVE_LEVEL),
};

#endif /* source */

/* KTD4 step 4 (remap) and step 5 (load MSP and reset vector, jump). */
__attribute__((noreturn)) static void jump_to_system_memory(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    /* MEM_MODE = 01: system flash mapped at 0x00000000. VTOR is still 0 because
     * SystemInit() does not set it, so the ROM vector table is the active one. */
    SYSCFG->MEMRMP = (SYSCFG->MEMRMP & ~SYSCFG_MEMRMP_MEM_MODE) | SYSCFG_MEMRMP_MEM_MODE_0;

    release_input();

    const uint32_t sp = *(volatile const uint32_t *)(SYSTEM_MEMORY_BASE + 0u);
    const uint32_t pc = *(volatile const uint32_t *)(SYSTEM_MEMORY_BASE + 4u);

    __DSB();
    __ISB();
    /* Set MSP and branch in one asm block, so no compiler-generated stack
     * access happens between the two. */
    __asm volatile(
        "msr msp, %0\n"
        "bx  %1\n"
        :
        : "r"(sp), "r"(pc)
        : "memory");
    __builtin_unreachable();
}

#endif /* BASS_FILTER_SOURCE != UNKNOWN */

void boot_check_dfu(void)
{
    /* Volatile read keeps starlight_dfu_check_configured in the ELF despite
     * --gc-sections, so the build can check it with nm. */
    (void)*(volatile const uint32_t *)&starlight_dfu_check_configured;

#if BASS_FILTER_SOURCE != BASS_FILTER_SOURCE_UNKNOWN
    uint32_t samples[BOOT_SAMPLES];
    const uint32_t n = read_samples(samples);

    if (boot_decide(&bf_config, samples, n) == BOOT_JUMP) {
        jump_to_system_memory();
    }
    release_input();
#endif
}

/* Flash sector 3 erase and program for the night light setting. Rules in flash_store.h. */
#include "flash_store.h"

#include "stm32f4xx.h"

/* Region symbols from firmware/linker/stm32f401xc.ld. */
extern const uint8_t __settings_start[];
extern const uint8_t __settings_end[];

#define SETTINGS_SECTOR 3u

#define FLASH_KEY1 0x45670123u
#define FLASH_KEY2 0xCDEF89ABu

#define PSIZE_X32 (2u << FLASH_CR_PSIZE_Pos)

#define SR_ERRORS \
    (FLASH_SR_RDERR | FLASH_SR_PGSERR | FLASH_SR_PGPERR | FLASH_SR_PGAERR | FLASH_SR_WRPERR | \
     FLASH_SR_OPERR)

static void wait_idle(void)
{
    while ((FLASH->SR & FLASH_SR_BSY) != 0u) {
    }
}

static void unlock(void)
{
    wait_idle();
    if ((FLASH->CR & FLASH_CR_LOCK) != 0u) {
        FLASH->KEYR = FLASH_KEY1;
        FLASH->KEYR = FLASH_KEY2;
    }
    FLASH->SR = SR_ERRORS | FLASH_SR_EOP; /* write 1 to clear */
}

/* Cached lines of the sector would still show the bytes from before the
 * operation, and light_store reads a slot just before it programs it. DCRST
 * only works with the data cache off. */
static void reset_data_cache(void)
{
    FLASH->ACR &= ~FLASH_ACR_DCEN;
    FLASH->ACR |= FLASH_ACR_DCRST;
    FLASH->ACR &= ~FLASH_ACR_DCRST;
    FLASH->ACR |= FLASH_ACR_DCEN;
}

/* Waits for the operation, clears the command bits, locks and resets the data
 * cache. Returns true when no error flag was set. */
static bool finish(void)
{
    wait_idle();
    const bool ok = (FLASH->SR & SR_ERRORS) == 0u;
    FLASH->CR = FLASH_CR_LOCK;
    reset_data_cache();
    return ok;
}

static bool sector_erase(void *ctx)
{
    (void)ctx;
    unlock();
    FLASH->CR = PSIZE_X32 | FLASH_CR_SER | (SETTINGS_SECTOR << FLASH_CR_SNB_Pos);
    FLASH->CR |= FLASH_CR_STRT;
    return finish();
}

static bool program_words(void *ctx, uint32_t offset, const uint32_t words[2])
{
    (void)ctx;
    const uint32_t size = (uint32_t)(__settings_end - __settings_start);
    if (offset > size - 8u || (offset & 7u) != 0u) {
        return false;
    }
    volatile uint32_t *dst = (volatile uint32_t *)(uintptr_t)(__settings_start + offset);
    unlock();
    FLASH->CR = PSIZE_X32 | FLASH_CR_PG;
    dst[0] = words[0];
    wait_idle();
    dst[1] = words[1];
    return finish();
}

void flash_store_init(light_store_t *s)
{
    s->base = __settings_start;
    s->size = (uint32_t)(__settings_end - __settings_start);
    s->erase = sector_erase;
    s->program = program_words;
    s->ctx = 0;
}

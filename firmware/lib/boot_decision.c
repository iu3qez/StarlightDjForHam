/* Bass/Filter boot decision (U3, KTD4, KD11). See boot_decision.h. */
#include "boot_decision.h"

boot_decision_t boot_decide(const boot_config_t *cfg, const uint32_t *samples, size_t count)
{
    if (cfg == NULL || samples == NULL || count == 0u || cfg->bit > 15u) {
        return BOOT_CONTINUE;
    }
    if (cfg->source != BOOT_SOURCE_GPIO && cfg->source != BOOT_SOURCE_EXPANDER) {
        return BOOT_CONTINUE;
    }

    const uint32_t mask = 1u << cfg->bit;
    const uint32_t active = (cfg->active_level == BOOT_ACTIVE_HIGH) ? mask : 0u;

    /* Debounce rule: all samples must agree. A false CONTINUE costs one
     * re-plug. A false JUMP drops the user into DFU unasked. So a single
     * disagreeing sample is enough to continue. */
    for (size_t i = 0; i < count; i++) {
        const uint32_t word = samples[i] & 0xFFFFu;
        if (cfg->source == BOOT_SOURCE_EXPANDER && word == 0x0000u) {
            return BOOT_CONTINUE; /* bus fault, KTD9 */
        }
        if ((word & mask) != active) {
            return BOOT_CONTINUE;
        }
    }
    return BOOT_JUMP;
}

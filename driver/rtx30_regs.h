#ifndef RTX30_REGS_H
#define RTX30_REGS_H

/*
 * GA106/GA10x register offsets (public reference: Nouveau/envytools).
 *
 * EARLY BRING-UP RULES:
 * - Read-only only.
 * - Only allowlisted offsets may be read by probe code.
 * - No writes until the full sequence is validated on a disposable machine.
 */

#include <stdint.h>
#include <stdbool.h>

/* BAR0 MMIO offsets */
#define NV_PMC_BOOT_0        0x00000000u
#define NV_PMC_ENABLE        0x00000200u
#define NV_PMC_DEVICE_ENABLE 0x00000600u
#define NV_PTIMER_TIME_0     0x00009400u
#define NV_PTIMER_TIME_1     0x00009410u

static const uint32_t RTX30_EARLY_READ_ALLOWLIST[] = {
    NV_PMC_BOOT_0,
    NV_PMC_ENABLE,
    NV_PMC_DEVICE_ENABLE,
    NV_PTIMER_TIME_0,
    NV_PTIMER_TIME_1,
};

static inline bool rtx30_reg_read_allowed(uint32_t offset) {
    const uint32_t count = (uint32_t)(sizeof(RTX30_EARLY_READ_ALLOWLIST) / sizeof(RTX30_EARLY_READ_ALLOWLIST[0]));
    for (uint32_t i = 0; i < count; i++) {
        if (RTX30_EARLY_READ_ALLOWLIST[i] == offset) {
            return true;
        }
    }
    return false;
}

static inline const char *rtx30_reg_name(uint32_t offset) {
    switch (offset) {
    case NV_PMC_BOOT_0:        return "NV_PMC_BOOT_0";
    case NV_PMC_ENABLE:        return "NV_PMC_ENABLE";
    case NV_PMC_DEVICE_ENABLE: return "NV_PMC_DEVICE_ENABLE";
    case NV_PTIMER_TIME_0:     return "NV_PTIMER_TIME_0";
    case NV_PTIMER_TIME_1:     return "NV_PTIMER_TIME_1";
    default:                   return "UNKNOWN";
    }
}

#endif /* RTX30_REGS_H */

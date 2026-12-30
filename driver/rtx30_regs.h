#ifndef RTX30_REGS_H
#define RTX30_REGS_H

/*
 * GA10x BAR0 registers used during read-only bring-up.
 * Cross-checked against Linux nouveau (nvkm) sources.
 * Nothing here is ever written.
 */
#include <stdint.h>

#define NV_PMC_BOOT_0              0x00000000u
#define NV_PMC_ENABLE              0x00000200u
#define NV_PMC_DEVICE_ENABLE       0x00000600u
#define NV_PTIMER_TIME_0           0x00009400u
#define NV_PTIMER_TIME_1           0x00009410u
#define NV_GA102_VIDMEM_SIZE_MB    0x001183a4u /* nouveau: ga102_fb_vidmem_size */

#define NV_PROM_BASE               0x00300000u
#define NV_PROM_SIZE               0x00100000u

#endif

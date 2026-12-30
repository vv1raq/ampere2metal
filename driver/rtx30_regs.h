#ifndef RTX30_REGS_H
#define RTX30_REGS_H

/*
 * GA10x BAR0 registers used during read-only bring-up.
 * Cross-checked against Linux nouveau (nvkm) sources.
 * Only NV_PBUS_BAR0_WINDOW and PRAMIN are written by the driver itself.
 */
#include <stdint.h>

#define NV_PMC_BOOT_0              0x00000000u
#define NV_PMC_ENABLE              0x00000200u
#define NV_PMC_DEVICE_ENABLE       0x00000600u
#define NV_PTIMER_TIME_0           0x00009400u
#define NV_PTIMER_TIME_1           0x00009410u
#define NV_GA102_VIDMEM_SIZE_MB    0x001183a4u /* nouveau: ga102_fb_vidmem_size */

#define NV_PBUS_BAR0_WINDOW        0x00001700u /* VRAM address >> 16, target 0 = vidmem */
#define NV_PRAMIN_BASE             0x00700000u
#define NV_PRAMIN_SIZE             0x00100000u
#define NV_GFW_BOOT_PLM            0x00118128u /* bit 0: progress is readable */
#define NV_GFW_BOOT_PROGRESS       0x00118234u /* low byte 0xff = complete */

#define NV_PROM_BASE               0x00300000u
#define NV_PROM_SIZE               0x00100000u

#endif

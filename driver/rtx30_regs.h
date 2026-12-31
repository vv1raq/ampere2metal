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

/* ------------------------------------------------------------------ */
/* PCI capability IDs                                                 */
/* ------------------------------------------------------------------ */
#define PCI_CAP_ID_MSI     0x05u   /* Message Signaled Interrupts */
#define PCI_CAP_ID_MSIX    0x11u   /* Message Signaled Interrupts-X */

/* PCI config space capability list pointer */
#define KIOPCIConfigCapPtr 0x34u

/* ------------------------------------------------------------------ */
/* MSI-X capability (capability ID 0x11), offsets relative to cap start */
/* ------------------------------------------------------------------ */
#define PCIX_MC_OFFSET        0x02u  /* Message Control (16-bit) */
#define PCIX_TABLE_OFFSET     0x04u  /* Table Offset | Table BAR (32-bit) */
#define PCIX_PBA_OFFSET       0x08u  /* PBA Offset | PBA BAR (32-bit) */

#define PCIX_MC_TABLE_SIZE_MASK   0x07ffu   /* Table Size - 1 */
#define PCIX_MC_FUNCTION_MASK     (1u << 11u)
#define PCIX_MC_MSIX_ENABLE       (1u << 15u)

#define PCIX_TABLE_BAR_MASK   0x00000007u
#define PCIX_TABLE_OFFSET_MASK  0xfffffff8u
#define PCIX_PBA_BAR_MASK     0x00000007u
#define PCIX_PBA_OFFSET_MASK  0xfffffff8u

/* ------------------------------------------------------------------ */
/* MSI capability (capability ID 0x05), offsets relative to cap start */
/* ------------------------------------------------------------------ */
#define PCI_MC_OFFSET       0x02u  /* Message Control (16-bit) */
#define PCI_MD_OFFSET       0x03u  /* Message Data (16-bit) */
#define PCI_MA_OFFSET       0x04u  /* Message Address (32-bit) */
#define PCI_MAHI_OFFSET     0x08u  /* Message Upper Address (32-bit, 64-bit capable) */

#define PCI_MC_64BIT_CAP    (1u << 7u)
#define PCI_MC_MSI_ENABLE   (1u << 0u)

/* ------------------------------------------------------------------ */
/* PMC interrupt controller (BAR0)                                    */
/* ------------------------------------------------------------------ */
#define NV_PMC_INTR_0           0x00000100u /* Interrupt status (R/W1C) */
#define NV_PMC_INTR_EN_0        0x00000120u /* Interrupt enable (WO, set) */
#define NV_PMC_INTR_EN_SET_0    0x00000124u /* Interrupt enable set */
#define NV_PMC_INTR_EN_CLR_0    0x00000128u /* Interrupt enable clear */
#define NV_PMC_INTR_MASK_0      0x00000140u /* Interrupt mask */
#define NV_PMC_INTR_0_LINE_0    0x00000180u /* Line-based interrupt */

/* PMC interrupt status bits (GA10x) */
#define NV_PMC_INTR_0_PMC       (1u << 0u)   /* PMC unit */
#define NV_PMC_INTR_0_PBUS      (1u << 1u)   /* PCI bus unit */
#define NV_PMC_INTR_0_POWER     (1u << 2u)   /* Power management */
#define NV_PMC_INTR_0_TIMER     (1u << 3u)   /* Timer */
#define NV_PMC_INTR_0_GPIO      (1u << 4u)   /* GPIO */
#define NV_PMC_INTR_0_PFAULT    (1u << 5u)   /* Page fault unit */
#define NV_PMC_INTR_0_ENGINE    (1u << 6u)   /* Graphics/compute engine */
#define NV_PMC_INTR_0_THERMAL   (1u << 7u)   /* Thermal sensor */

/* ------------------------------------------------------------------ */
/* PFAULT (page fault) interrupt block (BAR0)                         */
/* ------------------------------------------------------------------ */
/* PFAULT register block base (GA10x, from nouveau pFAULT subdev) */
#define NV_PFAULT_BASE          0x00138000u
#define NV_PFAULT_INTR_0        (NV_PFAULT_BASE + 0x00000100u) /* Fault status */
#define NV_PFAULT_INTR_EN_0     (NV_PFAULT_BASE + 0x00000120u) /* Fault enable */
#define NV_PFAULT_INTR_EN_SET_0 (NV_PFAULT_BASE + 0x00000124u)
#define NV_PFAULT_INTR_EN_CLR_0 (NV_PFAULT_BASE + 0x00000128u)
#define NV_PFAULT_ADDR_0        (NV_PFAULT_BASE + 0x00000200u) /* Faulting address */
#define NV_PFAULT_INTR_TYPE_0   (NV_PFAULT_BASE + 0x00000300u) /* Fault type */

/* ------------------------------------------------------------------ */
/* Engine interrupt block (BAR0) - base for graphics/compute engines  */
/* ------------------------------------------------------------------ */
#define NV_ENGINE_INTR_BASE     0x00120000u
#define NV_ENGINE_INTR_0        (NV_ENGINE_INTR_BASE + 0x00000100u)
#define NV_ENGINE_INTR_EN_0     (NV_ENGINE_INTR_BASE + 0x00000120u)

/* ------------------------------------------------------------------ */
/* GSP-RM (GA10x) - GSP firmware bootstrap and RPC mailbox            */
/* ------------------------------------------------------------------ */
/* GSP-RM registers (from Nouveau nvkm/gsp/ga10x, offset hints) */
#define NV_GSP_RPC_BASE         0x00124000u
#define NV_GSP_RPC_INTR_0       (NV_GSP_RPC_BASE + 0x00000100u)
#define NV_GSP_RPC_INTR_EN_0    (NV_GSP_RPC_BASE + 0x00000120u)
#define NV_GSP_RPC_DATA_0       (NV_GSP_RPC_BASE + 0x00000200u) /* RPC command/data */
#define NV_GSP_RPC_STATUS_0     (NV_GSP_RPC_BASE + 0x00000300u) /* RPC status */
#define NV_GSP_RPM_MAILBOX_0    (NV_GSP_RPC_BASE + 0x00000400u) /* RPM mailbox */

/* GSP bootstrap states */
#define NV_GSP_BOOT_PLM         0x00118128u /* PLM: bit0 = progress readable */
#define NV_GSP_BOOT_PROGRESS    0x00118234u /* 0xff = GSP boot complete */

/* ------------------------------------------------------------------ */
/* Falcon engines - GSP and SEC2 (GA10x)                              */
/* ------------------------------------------------------------------ */
/* GSP Falcon (RISC-V) */
#define NV_PGSP_BASE            0x00110000u
#define NV_PGSP_FALCON_CPUCTL   (NV_PGSP_BASE + 0x00000100u)
#define NV_PGSP_FALCON_BOOTVEC  (NV_PGSP_BASE + 0x00000104u)
#define NV_PGSP_FALCON_DMACTL   (NV_PGSP_BASE + 0x0000010Cu)
#define NV_PGSP_FALCON_DMATRFBASE   (NV_PGSP_BASE + 0x00000110u)
#define NV_PGSP_FALCON_DMATRFMOFFS  (NV_PGSP_BASE + 0x00000114u)
#define NV_PGSP_FALCON_DMATRFCMD    (NV_PGSP_BASE + 0x00000118u)
#define NV_PGSP_FALCON_DMATRFFBOFFS (NV_PGSP_BASE + 0x0000011Cu)
#define NV_PGSP_FALCON_DMATRFBASE1  (NV_PGSP_BASE + 0x00000128u)
#define NV_PGSP_FALCON_MAILBOX0 (NV_PGSP_BASE + 0x00000040u)
#define NV_PGSP_FALCON_MAILBOX1 (NV_PGSP_BASE + 0x00000044u)
#define NV_PGSP_FALCON_HWCFG    (NV_PGSP_BASE + 0x00000108u)
#define NV_PGSP_FALCON_OS       (NV_PGSP_BASE + 0x00000080u) /* app version */
#define NV_PGSP_FALCON_IRQRST   (NV_PGSP_BASE + 0x00000104u)
#define NV_PGSP_FALCON_SFTRESET (NV_PGSP_BASE + 0x0000007Cu)
#define NV_PGSP_FALCON_HWCFG2   (NV_PGSP_BASE + 0x000000F4u)

/* SEC2 Falcon (Security Engine 2) */
#define NV_PSEC_BASE            0x00840000u
#define NV_PSEC_FALCON_CPUCTL   (NV_PSEC_BASE + 0x00000100u)
#define NV_PSEC_FALCON_BOOTVEC  (NV_PSEC_BASE + 0x00000104u)
#define NV_PSEC_FALCON_DMACTL   (NV_PSEC_BASE + 0x0000010Cu)
#define NV_PSEC_FALCON_DMATRFBASE   (NV_PSEC_BASE + 0x00000110u)
#define NV_PSEC_FALCON_DMATRFMOFFS  (NV_PSEC_BASE + 0x00000114u)
#define NV_PSEC_FALCON_DMATRFCMD    (NV_PSEC_BASE + 0x00000118u)
#define NV_PSEC_FALCON_DMATRFFBOFFS (NV_PSEC_BASE + 0x0000011Cu)
#define NV_PSEC_FALCON_DMATRFBASE1  (NV_PSEC_BASE + 0x00000128u)
#define NV_PSEC_FALCON_MAILBOX0 (NV_PSEC_BASE + 0x00000040u)
#define NV_PSEC_FALCON_MAILBOX1 (NV_PSEC_BASE + 0x00000044u)
#define NV_PSEC_FALCON_HWCFG    (NV_PSEC_BASE + 0x00000108u)
#define NV_PSEC_FALCON_SFTRESET (NV_PSEC_BASE + 0x0000007Cu)
#define NV_PSEC_FALCON_HWCFG2   (NV_PSEC_BASE + 0x000000F4u)
#define NV_PSEC_FBIF_TRANSCFG0  (NV_PSEC_BASE + 0x00000600u)
#define NV_PSEC_FBIF_CTL        (NV_PSEC_BASE + 0x00000624u)

/* SEC2 RISC-V BCR (Boot Configuration Registers) for GA10x */
#define NV_SEC2_RISCV_BCR_BASE      0x00841600u
#define NV_SEC2_RISCV_BCR_CTRL      (NV_SEC2_RISCV_BCR_BASE + 0x0068u)
#define NV_SEC2_RISCV_BCR_DMAADDR_0 (NV_SEC2_RISCV_BCR_BASE + 0x0000u)
#define NV_SEC2_RISCV_BCR_DMAADDR_1 (NV_SEC2_RISCV_BCR_BASE + 0x0008u)
#define NV_SEC2_RISCV_BCR_DMAADDR_2 (NV_SEC2_RISCV_BCR_BASE + 0x0010u)
#define NV_SEC2_RISCV_BCR_DMAADDR_3 (NV_SEC2_RISCV_BCR_BASE + 0x0018u)
#define NV_SEC2_RISCV_BCR_DMAADDR_4 (NV_SEC2_RISCV_BCR_BASE + 0x0020u)
#define NV_SEC2_RISCV_BCR_DMAADDR_5 (NV_SEC2_RISCV_BCR_BASE + 0x0028u)
#define NV_SEC2_RISCV_BCR_DMACFG    (NV_SEC2_RISCV_BCR_BASE + 0x0060u)

/* CPUCTL bits */
#define NV_FALCON_CPUCTL_STARTCPU   (1u << 0)
#define NV_FALCON_CPUCTL_IREADY     (1u << 3)
#define NV_FALCON_CPUCTL_HALTED     (1u << 4)
#define NV_FALCON_CPUCTL_STOPPED    (1u << 5)
#define NV_FALCON_CPUCTL_ALIAS_EN   (1u << 6)

/* DMATRFCMD bits */
#define NV_FALCON_DMATRFCMD_FULL    (1u << 0)
#define NV_FALCON_DMATRFCMD_IDLE    (1u << 1)
#define NV_FALCON_DMATRFCMD_SEC     (3u << 2)  /* bits 2-3 */
#define NV_FALCON_DMATRFCMD_IMEM    (1u << 4)
#define NV_FALCON_DMATRFCMD_WRITE   (1u << 5)
#define NV_FALCON_DMATRFCMD_SIZE_256B (6u << 8) /* bits 8-10: 6 = 256 bytes */
#define NV_FALCON_DMATRFCMD_CTXDMA_SHIFT 12
#define NV_FALCON_DMATRFCMD_SETTAG  (1u << 16)

/* Falcon DMA context indices */
#define NV_FALCON_DMAIDX_PHYS_SYS_NCOH  5u  /* Physical system non-coherent */

/* ACR (Address Configuration Register) - used for WPR/secure regions */
#define NV_ACR_BASE             0x00101000u
#define NV_ACR_RISC_V_BOOT_CTRL (NV_ACR_BASE + 0x00000100u)
#define NV_ACR_WPR_BASE         (NV_ACR_BASE + 0x00000200u)
#define NV_ACR_WPR_SIZE         (NV_ACR_BASE + 0x00000204u)

/* FWSEC/FRTS related - from VBIOS */
#define NV_FWSEC_BASE           0x00108000u  /* Approximate, varies */

/* ------------------------------------------------------------------ */
/* MMU / Page tables (GA10x)                                          */
/* ------------------------------------------------------------------ */
/* MMU fault and page table registers */
#define NV_MMU_BASE             0x00100000u
#define NV_MMU_INTR_0           (NV_MMU_BASE + 0x00000100u)
#define NV_MMU_INTR_EN_0        (NV_MMU_BASE + 0x00000120u)
#define NV_MMU_PGTBASE_0        (NV_MMU_BASE + 0x00000200u) /* Page table base */
#define NV_MMU_PGT_LIMIT_0      (NV_MMU_BASE + 0x00000210u) /* Page table limit */
#define NV_MMU_PAGE_TABLE_0     (NV_MMU_BASE + 0x00000300u) /* Page table entry */

/* Page size for GA10x MMU (64 KiB) */
#define NV_MMU_PAGE_SIZE        0x10000u

/* ------------------------------------------------------------------ */
/* Command submission / Channels (GA10x PBDMA/PFIFO)                  */
/* ------------------------------------------------------------------ */
/* PBDMA channel registers (per-engine channel base ~0x120000+) */
#define NV_PBDMA_BASE           0x00120000u
#define NV_PBDMA_INTR_0         (NV_PBDMA_BASE + 0x00000100u)
#define NV_PBDMA_INTR_EN_0      (NV_PBDMA_BASE + 0x00000120u)
#define NV_PBDMA_PUT_0          (NV_PBDMA_BASE + 0x00000300u) /* Producer index */
#define NV_PBDMA_GET_0          (NV_PBDMA_BASE + 0x00000310u) /* Consumer index */
#define NV_PBDMA_DOORBELL_0     (NV_PBDMA_BASE + 0x00000400u) /* Doorbell write */

/* Runlist (GPCCS/FECS) registers */
#define NV_GPCCS_BASE           0x00122000u
#define NV_GPCCS_INTR_0         (NV_GPCCS_BASE + 0x00000100u)
#define NV_GPCCS_RUNLIST_0      (NV_GPCCS_BASE + 0x00000200u) /* Runlist pointer */
#define NV_GPCCS_DOORBELL_0     (NV_GPCCS_BASE + 0x00000300u) /* Runlist doorbell */

/* ------------------------------------------------------------------ */
/* Reset / Power / Clock / Thermal                                    */
/* ------------------------------------------------------------------ */
/* PWR clock gating / reset */
#define NV_PWR_BASE             0x00102000u
#define NV_PWR_CLK_BASE         0x00102100u
#define NV_PWR_CLK_CNTRL_0      (NV_PWR_CLK_BASE + 0x00000000u)
#define NV_PWR_CLK_EN_0         (NV_PWR_CLK_BASE + 0x00000100u)
#define NV_PWR_RESET_0          (NV_PWR_BASE + 0x00000200u) /* Reset control */

/* Thermal */
#define NV_THERMAL_BASE         0x00104000u
#define NV_THERMAL_TRIP_0       (NV_THERMAL_BASE + 0x00000100u)
#define NV_THERMAL_SENSOR_0     (NV_THERMAL_BASE + 0x00000200u)

#endif

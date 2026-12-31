#ifndef RTX30_USER_CLIENT_SHARED_H
#define RTX30_USER_CLIENT_SHARED_H

/* Kernel <-> user ABI. Writes and memory allocation need boot-arg rtx30_write=1. */
#include <stdint.h>

#define RTX30_DRIVER_NAME     "RTX30MetalDriver"
#define RTX30_DRIVER_VERSION  "0.7.0"
#define RTX30_ABI_VERSION     7u
#define RTX30_MAX_BARS        6
#define RTX30_VBIOS_CHUNK     1024u

enum RTX30UserClientMethod {
    kRTX30UCGetStatus = 0,   /* out: RTX30DriverStatus */
    kRTX30UCGetDeviceInfo,   /* out: RTX30DeviceInfo */
    kRTX30UCGetBarInfo,      /* scalar in: index; out: RTX30BarInfo */
    kRTX30UCReadReg32,       /* in/out: RTX30RegValue */
    kRTX30UCReadPciConfig32, /* in/out: RTX30RegValue */
    kRTX30UCGetChipInfo,     /* out: RTX30ChipInfo */
    kRTX30UCReadVbios,       /* scalar in: offset; out: RTX30VbiosChunk */
    kRTX30UCWriteReg32,      /* in: RTX30RegValue */
    kRTX30UCVramAlloc,       /* scalar in: size; scalar out: address */
    kRTX30UCVramFree,        /* scalar in: address */
    kRTX30UCVramRead,        /* in/out: RTX30VramChunk */
    kRTX30UCVramWrite,       /* in: RTX30VramChunk */
    kRTX30UCDmaAlloc,        /* scalar in: size; scalar out: handle, bus address */
    kRTX30UCDmaFree,         /* scalar in: handle */
    kRTX30UCReadVramBar1,    /* in: RTX30VramBar1Value; out: RTX30VramBar1Value */
    kRTX30UCWriteVramBar1,   /* in: RTX30VramBar1Value */
    kRTX30UCDmaGetSegments,  /* scalar in: handle; out: RTX30DmaSegmentList */
    kRTX30UCGetInterruptInfo,/* out: RTX30InterruptInfo */
    kRTX30UCEnableInterrupt, /* scalar in: mask */
    kRTX30UCDisableInterrupt,/* scalar in: mask */
    /* --- Item 2: Kernel driver additions --- */
    kRTX30UCGspBoot,         /* scalar in: timeout_ms; scalar out: result */
    kRTX30UCGspRpc,          /* in: RTX30GspRpc; out: RTX30GspRpc */
    kRTX30UCChannelCreate,   /* scalar in: engine; scalar out: channel id */
    kRTX30UCChannelSubmit,   /* in: RTX30ChannelSubmit; scalar out: result */
    kRTX30UCChannelWaitIdle, /* scalar in: channel id, timeout_ms; scalar out: result */
    kRTX30UCChannelDestroy,  /* scalar in: channel id; scalar out: result */
    kRTX30UCGpuReset,        /* scalar in: engine_mask, assert; scalar out: result */
    kRTX30UCReadThermal,     /* scalar out: millic */
    kRTX30UCGrInit,          /* scalar out: result */
    /* --- Item 3: MMU / Page table operations --- */
    kRTX30UCMmuAllocPagetable, /* scalar out: page table bus address */
    kRTX30UCMmuMapPage,      /* in: RTX30MmuMapPage */
    kRTX30UCMmuUnmapPage,    /* in: RTX30MmuMapPage (gpu_va only) */
    kRTX30UCMmuMapRange,     /* in: RTX30MmuMapRange */
    kRTX30UCMmuUnmapRange,   /* in: RTX30MmuMapRange (gpu_va, size only) */
    kRTX30UCMethodCount
};

/* MMU / Page table ABI structs. */
#define RTX30_MMU_FLAG_VRAM     0x1u  /* Map VRAM (default) */
#define RTX30_MMU_FLAG_SYSMEM   0x2u  /* Map system memory */
#define RTX30_MMU_FLAG_RO       0x4u  /* Read-only mapping */

typedef struct {
    uint64_t pgt_base;       /* Page table root bus address (from alloc) */
    uint64_t gpu_va;         /* GPU virtual address to map */
    uint64_t bus_addr;       /* Physical bus address to map to */
    uint32_t flags;          /* RTX30_MMU_FLAG_* */
    uint32_t reserved;
} RTX30MmuMapPage;

typedef struct {
    uint64_t pgt_base;       /* Page table root bus address (from alloc) */
    uint64_t gpu_va;         /* Start GPU virtual address */
    uint64_t bus_addr;       /* Start physical bus address */
    uint64_t size;           /* Size in bytes (64KB aligned) */
    uint32_t flags;          /* RTX30_MMU_FLAG_* */
    uint32_t reserved;
} RTX30MmuMapRange;

typedef struct {
    uint64_t pgt_base;       /* Page table root bus address */
    uint32_t va_bits;        /* VA bits (49 for GA10x) */
    uint32_t page_shift;     /* Page shift (13 for 64KB) */
    uint32_t level_bits;     /* Level bits (9 for 4-level) */
    uint32_t reserved;
} RTX30PageTableInfo;

typedef struct {
    uint32_t abi_version;
    uint32_t num_clients;
    uint32_t write_enabled;
    uint32_t gfw_ready;
    uint32_t gsp_ready;
    uint64_t bar0_length;
    char     version[16];
} RTX30DriverStatus;

/* GSP-RM RPC call ABI. */
typedef struct {
    uint32_t cmd;
    uint32_t arg0;
    uint32_t arg1;
    uint32_t out;
} RTX30GspRpc;

/* Channel submit ABI. */
typedef struct {
    uint32_t channel_id;
    uint64_t gp_get;
    uint64_t pushbuf_va;
    uint32_t dwords;
} RTX30ChannelSubmit;

/* Thermal read result. */
typedef struct {
    int32_t millic;
} RTX30ThermalInfo;

typedef struct {
    uint16_t vendor_id, device_id;
    uint16_t subsystem_vendor_id, subsystem_device_id;
    uint8_t  revision_id, bus, device, function;
    char     name[64];
} RTX30DeviceInfo;

typedef struct {
    uint32_t index;
    uint32_t present;
    uint64_t base;
    uint64_t size;
} RTX30BarInfo;

typedef struct {
    uint32_t offset;
    uint32_t value;
} RTX30RegValue;

typedef struct {
    uint32_t boot0, chipset, revision;
    uint16_t device_id;
    uint32_t vbios_size;      /* 0 if PROM was not readable */
    uint32_t vbios_images;
    uint32_t reserved;
    uint64_t vram_bytes;      /* 0 if unavailable */
    uint64_t ptimer_ns;       /* 0 if unavailable */
    char     chip_name[8];
} RTX30ChipInfo;

typedef struct {
    uint32_t offset;
    uint32_t length;          /* valid bytes in data */
    uint32_t total;
    uint32_t reserved;
    uint8_t  data[RTX30_VBIOS_CHUNK];
} RTX30VbiosChunk;

#define RTX30_VRAM_CHUNK 1024u
#define RTX30_MAX_DMA    16
#define RTX30_MAX_DMA_SEGS 16

typedef struct {
    uint64_t address;         /* start of an allocation owned by the caller */
    uint64_t offset;          /* 4-byte aligned, inside that allocation */
    uint32_t length;          /* 4-byte aligned, <= RTX30_VRAM_CHUNK */
    uint32_t reserved;
    uint8_t  data[RTX30_VRAM_CHUNK];
} RTX30VramChunk;

/* Direct BAR1 VRAM aperture access. offset is a byte offset within the BAR1
 * aperture (== GPU VRAM address). value is a 32-bit word at that offset. */
typedef struct {
    uint64_t offset;          /* byte offset within BAR1 VRAM aperture */
    uint32_t value;           /* 32-bit word read from / written to VRAM */
    uint32_t reserved;
} RTX30VramBar1Value;

/* DMA scatter-gather segment. */
typedef struct {
    uint64_t bus_address;     /* device-visible bus address of this segment */
    uint64_t length;          /* length in bytes */
} RTX30DmaSegment;

/* DMA segment list returned to user space. */
typedef struct {
    uint32_t count;           /* number of valid segments */
    uint32_t reserved;
    RTX30DmaSegment segments[RTX30_MAX_DMA_SEGS];
} RTX30DmaSegmentList;

/* Interrupt controller information returned to user space. */
typedef struct {
    uint32_t msi_x_enabled;   /* 1 if MSI-X is active */
    uint32_t msi_enabled;     /* 1 if legacy MSI is active */
    uint32_t interrupt_index; /* IOKit interrupt index */
    uint32_t pmc_intr_status; /* last PMC interrupt status */
    uint32_t pmc_intr_enable; /* PMC interrupt enable mask */
    uint32_t fault_intr_status; /* last page-fault interrupt status */
    uint32_t engine_intr_status; /* last engine interrupt status */
} RTX30InterruptInfo;

#endif

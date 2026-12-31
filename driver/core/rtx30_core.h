#ifndef RTX30_CORE_H
#define RTX30_CORE_H

/* Portable hardware logic. Builds in the kext and in host tests. */
#include <stdbool.h>
#include <stdint.h>
#include "../rtx30_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

enum rtx30_result {
    RTX30_OK = 0,
    RTX30_E_ARG = -1,
    RTX30_E_RANGE = -2,
    RTX30_E_DENIED = -3,
    RTX30_E_DEAD = -4,        /* device returns all ones */
    RTX30_E_UNSUPPORTED = -5,
    RTX30_E_NO_VBIOS = -6,
    RTX30_E_UNSTABLE = -7,
    RTX30_E_TIMEOUT = -8,
    RTX30_E_NOMEM = -9,
};

typedef struct rtx30_io {
    uint32_t (*read32)(void *ctx, uint32_t offset);
    void *ctx;
    void (*write32)(void *ctx, uint32_t offset, uint32_t value); /* NULL = read-only */
    void (*sleep_ms)(void *ctx, uint32_t ms);
    uint64_t length;          /* mapped BAR0 length in bytes */
} rtx30_io;

typedef struct rtx30_chip {
    uint32_t boot0;
    uint32_t chipset;         /* 0x172 GA102 ... 0x177 GA107 */
    uint32_t revision;
} rtx30_chip;

typedef struct rtx30_vbios {
    uint32_t prom_offset;     /* start of the PCI ROM inside the PROM window */
    uint32_t size;            /* total size of the image chain */
    uint32_t image_count;
    uint16_t vendor_id;
    uint16_t device_id;
} rtx30_vbios;

/* Any aligned BAR0 offset; the caller decides who may use these. */
int rtx30_mmio_read(const rtx30_io *io, uint32_t offset, uint32_t *out);
int rtx30_mmio_write(const rtx30_io *io, uint32_t offset, uint32_t value);

/* Waits for the on-card firmware (GFW) to finish initialising the GPU. */
int rtx30_wait_gfw(const rtx30_io *io, uint32_t timeout_ms);

/* VRAM access through the PRAMIN window. The caller must serialise calls. */
int rtx30_vram_copy(const rtx30_io *io, uint64_t vram_size, uint64_t addr,
                    void *buf, uint32_t length, int to_vram);

/* First-fit VRAM range allocator with owners. */
#define RTX30_HEAP_BLOCKS 256u
#define RTX30_VRAM_PAGE   0x10000u
typedef struct rtx30_block {
    uint64_t addr, size;
    const void *owner;        /* NULL = free */
} rtx30_block;
typedef struct rtx30_heap {
    uint32_t count;
    rtx30_block blocks[RTX30_HEAP_BLOCKS]; /* sorted by address, no gaps */
} rtx30_heap;
void rtx30_heap_init(rtx30_heap *h, uint64_t base, uint64_t size);
int rtx30_heap_alloc(rtx30_heap *h, uint64_t size, const void *owner, uint64_t *addr);
const rtx30_block *rtx30_heap_find(const rtx30_heap *h, uint64_t addr, const void *owner);
int rtx30_heap_free(rtx30_heap *h, uint64_t addr, const void *owner);
void rtx30_heap_free_owner(rtx30_heap *h, const void *owner);

/* Reads one allowlisted register. */
int rtx30_read_reg(const rtx30_io *io, uint32_t offset, uint32_t *out);
int rtx30_identify(const rtx30_io *io, rtx30_chip *out);
const char *rtx30_chipset_name(uint32_t chipset);
int rtx30_read_ptimer(const rtx30_io *io, uint64_t *ns);
int rtx30_read_vram_bytes(const rtx30_io *io, uint64_t *bytes);
int rtx30_vbios_locate(const rtx30_io *io, rtx30_vbios *out);
/* offset and length must be 4-byte aligned and inside the located ROM. */
int rtx30_vbios_read(const rtx30_io *io, const rtx30_vbios *vb,
                     uint32_t offset, void *dst, uint32_t length);

/* ------------------------------------------------------------------ */
/* GSP-RM bootstrap (GA10x)                                           */
/* ------------------------------------------------------------------ */
/* Wait for GSP-RM to finish booting (progress byte == 0xff). */
int rtx30_gsp_wait_boot(const rtx30_io *io, uint32_t timeout_ms);
/* Send a GSP-RM RPC command and wait for completion. */
int rtx30_gsp_rpc(const rtx30_io *io, uint32_t cmd, uint32_t arg0, uint32_t arg1,
                  uint32_t *out);

/* Load GSP-RM firmware via SEC2.
 * fw_ptr: pointer to GSP-RM binary (GSP_RM.bin or extracted from VBIOS)
 * fw_size: size of firmware in bytes
 * The caller must ensure fw_ptr is in accessible memory (DMA-mapped if needed).
 */
int rtx30_gsp_load_firmware(const rtx30_io *io, const void *fw_ptr, uint32_t fw_size);

/* Initialize RPC communication channel after GSP boot. */
int rtx30_gsp_init_rpc(const rtx30_io *io);

/* Check if GSP is already running. */
bool rtx30_gsp_is_running(const rtx30_io *io);

/* ------------------------------------------------------------------ */
/* MMU / Page tables (GA10x)                                          */
/* ------------------------------------------------------------------ */
/* Page table constants for GA10x (49-bit VA, 4-level, 64KB pages) */
#define RTX30_MMU_VA_BITS       49u
#define RTX30_MMU_PAGE_SHIFT    13u          /* 64KB pages (0x10000), offset bits 12-0 => shift by 13 for PTE addr field */
#define RTX30_MMU_PAGE_SIZE     (1ull << RTX30_MMU_PAGE_SHIFT)
#define RTX30_MMU_LEVEL_BITS    9u           /* 9 bits per level = 512 entries */
#define RTX30_MMU_LEVEL_ENTRIES (1u << RTX30_MMU_LEVEL_BITS)
#define RTX30_MMU_PTE_SIZE      8u           /* 64-bit PTEs */
#define RTX30_MMU_PGT_SIZE      (RTX30_MMU_LEVEL_ENTRIES * RTX30_MMU_PTE_SIZE)  /* 4KB per page table */

/* PTE bit definitions */
#define RTX30_PTE_VALID         (1ull << 0)  /* Bit 0: Valid */
#define RTX30_PTE_WRITE         (1ull << 1)  /* Bit 1: Write enable */
#define RTX30_PTE_READ          (1ull << 2)  /* Bit 2: Read enable */
#define RTX30_PTE_ADDR_SHIFT    13u          /* Bits 12-47: Physical page address (shifted by page size = 13) */
#define RTX30_PTE_KIND_SHIFT    48u          /* Bits 48-51: Memory kind/compression */
#define RTX30_PTE_KIND_MASK     (0xful << RTX30_PTE_KIND_SHIFT)
#define RTX30_PTE_COMP_SHIFT    52u          /* Bits 52-55: Compression */
#define RTX30_PTE_COMP_MASK     (0xful << RTX30_PTE_COMP_SHIFT)
#define RTX30_PTE_SYSMEM        (1ull << 56) /* Bit 56: Sysmem (non-VRAM) */
#define RTX30_PTE_PRIV          (1ull << 57) /* Bit 57: Privileged */
#define RTX30_PTE_KIND_PITCH    0x0u         /* Linear/pitch */
#define RTX30_PTE_KIND_BLOCK    0x1u         /* Block-linear */

/* Default flags for VRAM mappings */
#define RTX30_MMU_FLAG_VRAM     (RTX30_PTE_VALID | RTX30_PTE_WRITE | RTX30_PTE_READ)
#define RTX30_MMU_FLAG_SYSMEM   (RTX30_PTE_VALID | RTX30_PTE_WRITE | RTX30_PTE_READ | RTX30_PTE_SYSMEM)
#define RTX30_MMU_FLAG_RO       (RTX30_PTE_VALID | RTX30_PTE_READ)

/* Allocate and program a page table for the GPU MMU. Returns the
 * bus address of the page table root. */
int rtx30_mmu_alloc_pagetable(const rtx30_io *io, uint64_t *pgt_base);
/* Map a single GPU virtual address -> bus address in the page table. */
int rtx30_mmu_map_page(const rtx30_io *io, uint64_t pgt_base,
                       uint64_t gpu_va, uint64_t bus_addr, uint32_t flags);
/* Unmap a single GPU virtual address. */
int rtx30_mmu_unmap_page(const rtx30_io *io, uint64_t pgt_base, uint64_t gpu_va);
/* Map a contiguous range of GPU virtual addresses to bus addresses. */
int rtx30_mmu_map_range(const rtx30_io *io, uint64_t pgt_base,
                        uint64_t gpu_va, uint64_t bus_addr, uint64_t size, uint32_t flags);
/* Unmap a contiguous range of GPU virtual addresses. */
int rtx30_mmu_unmap_range(const rtx30_io *io, uint64_t pgt_base,
                          uint64_t gpu_va, uint64_t size);

/* Helper: write a PTE via PRAMIN window. */
int rtx30_mmu_pte_write(const rtx30_io *io, uint64_t pte_addr, uint64_t value);

/* ------------------------------------------------------------------ */
/* Command submission / Channels (GA10x PBDMA / GPCCS)                */
/* ------------------------------------------------------------------ */
/* Channel handle. Opaque to the caller. */
typedef uint32_t rtx30_channel;

/* Default pushbuffer size (64 KiB = 16K dwords) */
#define RTX30_DEFAULT_PUSHBUF_DWORDS 0x4000u

/* Create a command channel on the given engine (subchannel index).
 * Allocates pushbuffer in VRAM via the provided heap. */
int rtx30_channel_create(const rtx30_io *io, rtx30_heap *heap, uint32_t engine,
                         uint32_t pushbuf_dwords, rtx30_channel *out);
/* Submit a GPFIFO entry to the channel.
 * pushbuf_va: GPU virtual address of the pushbuffer segment.
 * dwords: number of 32-bit words in the pushbuffer segment.
 * Returns RTX30_OK on success. */
int rtx30_channel_submit(const rtx30_io *io, rtx30_channel ch,
                         uint64_t pushbuf_va, uint32_t dwords);
/* Wait for channel to become idle (GP_GET catches up to GP_PUT). */
int rtx30_channel_wait_idle(const rtx30_io *io, rtx30_channel ch,
                            uint32_t timeout_ms);
/* Destroy a channel and free its pushbuffer from the heap. */
int rtx30_channel_destroy(const rtx30_io *io, rtx30_heap *heap, rtx30_channel ch);

/* ------------------------------------------------------------------ */
/* Reset / Power / Clock / Thermal safety                             */
/* ------------------------------------------------------------------ */
/* Assert/deassert engine reset. */
int rtx30_engine_reset(const rtx30_io *io, uint32_t engine_mask, bool assert);
/* Read thermal sensor temperature (millidegrees C). */
int rtx30_read_thermal(const rtx30_io *io, int32_t *millic);

/* ------------------------------------------------------------------ */
/* GR / Compute bring-up (FECS / GPCCS)                               */
/* ------------------------------------------------------------------ */
/* Initialize the GR/compute engine (load microcode, set up runlist). */
int rtx30_gr_init(const rtx30_io *io);

#ifdef __cplusplus
}
#endif
#endif

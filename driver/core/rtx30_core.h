#ifndef RTX30_CORE_H
#define RTX30_CORE_H

/* Portable hardware logic. Builds in the kext and in host tests. */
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

#ifdef __cplusplus
}
#endif
#endif

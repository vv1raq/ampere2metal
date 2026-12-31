#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../driver/core/rtx30_core.h"

#define BAR_LEN 0x1000000u
static uint8_t *bar;
static int timer_flips;

static uint32_t rd(void *ctx, uint32_t off)
{
    uint32_t v;
    (void)ctx;
    if (off == NV_PTIMER_TIME_1 && timer_flips > 0)
        return (uint32_t)timer_flips--;
    memcpy(&v, bar + off, 4); /* tests run on little-endian hosts */
    return v;
}
static void w32(uint32_t off, uint32_t v) { memcpy(bar + off, &v, 4); }
static void w16(uint32_t off, uint16_t v) { memcpy(bar + off, &v, 2); }

static void put_image(uint32_t at, uint16_t units, int last)
{
    w16(at, 0xAA55);
    w16(at + 0x18, 0x20);
    memcpy(bar + at + 0x20, "PCIR", 4);
    w16(at + 0x24, 0x10de);
    w16(at + 0x26, 0x2504);
    w16(at + 0x30, units);
    w16(at + 0x34, last ? 0x80 : 0);
}

/* VRAM emulation: PRAMIN accesses go to whatever the window selects.
 * VRAM size in test is 12GB (12288 MB). Page table heap uses top 64MB (0x2FC000000 - 0x300000000).
 * VRAM copy test uses low VRAM (0 - 1MB). We allocate vram array to cover both regions. */
#define VRAM_LOW_SIZE (1ull * 1024 * 1024)       /* 1MB for VRAM copy test */
#define VRAM_HEAP_BASE 0x2FC000000ull
#define VRAM_HEAP_SIZE (64ull * 1024 * 1024)     /* 64MB for page tables */
#define VRAM_LEN (VRAM_LOW_SIZE + VRAM_HEAP_SIZE + 4096)
static uint8_t *vram = NULL;

static inline uint64_t vram_offset_from_window(uint32_t win, uint32_t off)
{
    uint64_t vram_addr = ((uint64_t)win << 16) + off - NV_PRAMIN_BASE;
    if (vram_addr < VRAM_LOW_SIZE) {
        return vram_addr;  /* Low VRAM region */
    } else if (vram_addr >= VRAM_HEAP_BASE && vram_addr < VRAM_HEAP_BASE + VRAM_HEAP_SIZE) {
        return VRAM_LOW_SIZE + (vram_addr - VRAM_HEAP_BASE);  /* High VRAM (heap) region */
    }
    return VRAM_LEN;  /* Out of bounds */
}

static uint32_t mem_rd(void *ctx, uint32_t off)
{
    uint32_t v, win;
    if (off >= NV_PRAMIN_BASE && off < NV_PRAMIN_BASE + NV_PRAMIN_SIZE) {
        memcpy(&win, bar + NV_PBUS_BAR0_WINDOW, 4);
        uint64_t idx = vram_offset_from_window(win, off);
        if (idx < VRAM_LEN && vram)
            memcpy(&v, vram + idx, 4);
        else
            v = 0;
        return v;
    }
    return rd(ctx, off);
}
static void mem_wr(void *ctx, uint32_t off, uint32_t v)
{
    uint32_t win;
    (void)ctx;
    if (off >= NV_PRAMIN_BASE && off < NV_PRAMIN_BASE + NV_PRAMIN_SIZE) {
        memcpy(&win, bar + NV_PBUS_BAR0_WINDOW, 4);
        uint64_t idx = vram_offset_from_window(win, off);
        if (idx < VRAM_LEN && vram)
            memcpy(vram + idx, &v, 4);
        return;
    }
    w32(off, v);
}

static void test_memory(void)
{
    rtx30_io ro = { .read32 = mem_rd, .length = BAR_LEN };
    rtx30_io rw = { .read32 = mem_rd, .write32 = mem_wr, .length = BAR_LEN };
    static rtx30_heap h;
    uint8_t in[32], out[32];
    uint64_t a, b, c;
    uint32_t i, win;
    int me = 0, other = 0;

    assert(rtx30_mmio_write(&ro, 0x200, 1) == RTX30_E_DENIED);
    assert(rtx30_mmio_write(&rw, 0x201, 1) == RTX30_E_ARG);
    assert(rtx30_mmio_write(&rw, BAR_LEN, 1) == RTX30_E_RANGE);

    assert(rtx30_wait_gfw(&rw, 0) == RTX30_E_TIMEOUT);
    w32(NV_GFW_BOOT_PLM, 1);
    w32(NV_GFW_BOOT_PROGRESS, 0xff);
    assert(rtx30_wait_gfw(&rw, 0) == RTX30_OK);

    for (i = 0; i < sizeof(in); i++)
        in[i] = (uint8_t)(i + 1);
    w32(NV_PBUS_BAR0_WINDOW, 7);
    /* crosses a 64 KiB window boundary */
    assert(rtx30_vram_copy(&rw, VRAM_LOW_SIZE, 0xfff0, in, 32, 1) == RTX30_OK);
    assert(!memcmp(vram + 0xfff0, in, 32));
    assert(rtx30_vram_copy(&rw, VRAM_LOW_SIZE, 0xfff0, out, 32, 0) == RTX30_OK);
    assert(!memcmp(in, out, 32));
    memcpy(&win, bar + NV_PBUS_BAR0_WINDOW, 4);
    assert(win == 7); /* restored */
    assert(rtx30_vram_copy(&rw, VRAM_LOW_SIZE, VRAM_LOW_SIZE - 4, in, 8, 1) == RTX30_E_RANGE);
    assert(rtx30_vram_copy(&ro, VRAM_LOW_SIZE, 0, in, 4, 0) == RTX30_E_DENIED);

    rtx30_heap_init(&h, 0x100000, 0x40000);
    assert(rtx30_heap_alloc(&h, 1, &me, &a) == RTX30_OK && a == 0x100000);
    assert(rtx30_heap_alloc(&h, 0x20000, &other, &b) == RTX30_OK && b == 0x110000);
    assert(rtx30_heap_alloc(&h, 0x10000, &me, &c) == RTX30_OK && c == 0x130000);
    assert(rtx30_heap_alloc(&h, 1, &me, &a) == RTX30_E_NOMEM);
    assert(rtx30_heap_free(&h, b, &me) == RTX30_E_ARG); /* not the owner */
    rtx30_heap_free_owner(&h, &me);
    assert(rtx30_heap_free(&h, b, &other) == RTX30_OK);
    assert(h.count == 1 && h.blocks[0].size == 0x40000);
}

static void test_mmu(void)
{
    rtx30_io rw = { .read32 = mem_rd, .write32 = mem_wr, .length = BAR_LEN };
    uint64_t pgt_base;
    uint64_t gpu_va = 0x100000000ull;  /* 4GB GPU VA */
    uint64_t bus_addr = VRAM_HEAP_BASE + 0x100000;  /* Some bus address in VRAM */
    int rc;

    /* Set VRAM size to 12GB */
    w32(NV_GA102_VIDMEM_SIZE_MB, 12288);

    /* Test alloc page table */
    rc = rtx30_mmu_alloc_pagetable(&rw, &pgt_base);
    assert(rc == RTX30_OK);
    assert(pgt_base != 0);

    /* Test map page */
    rc = rtx30_mmu_map_page(&rw, pgt_base, gpu_va, bus_addr, RTX30_MMU_FLAG_VRAM);
    assert(rc == RTX30_OK);

    /* Test map range */
    uint64_t range_va = gpu_va + 0x100000;  /* 1MB offset */
    uint64_t range_bus = bus_addr + 0x100000;
    rc = rtx30_mmu_map_range(&rw, pgt_base, range_va, range_bus, 0x200000, RTX30_MMU_FLAG_VRAM);  /* 2MB */
    assert(rc == RTX30_OK);

    /* Test unmap page */
    rc = rtx30_mmu_unmap_page(&rw, pgt_base, gpu_va);
    assert(rc == RTX30_OK);

    /* Test unmap range */
    rc = rtx30_mmu_unmap_range(&rw, pgt_base, range_va, 0x200000);
    assert(rc == RTX30_OK);

    /* Test error cases */
    rc = rtx30_mmu_alloc_pagetable(NULL, &pgt_base);
    assert(rc == RTX30_E_ARG);
    rc = rtx30_mmu_alloc_pagetable(&rw, NULL);
    assert(rc == RTX30_E_ARG);

    rc = rtx30_mmu_map_page(&rw, pgt_base, (1ull << 49), bus_addr, RTX30_MMU_FLAG_VRAM);  /* VA too large */
    assert(rc == RTX30_E_RANGE);
    rc = rtx30_mmu_map_page(&rw, pgt_base, gpu_va + 1, bus_addr, RTX30_MMU_FLAG_VRAM);  /* Not page aligned */
    assert(rc == RTX30_E_ARG);
    rc = rtx30_mmu_map_page(&rw, pgt_base, gpu_va, bus_addr + 1, RTX30_MMU_FLAG_VRAM);  /* Bus addr not page aligned */
    assert(rc == RTX30_E_ARG);

    rc = rtx30_mmu_map_range(&rw, pgt_base, gpu_va, bus_addr, 0x1000, RTX30_MMU_FLAG_VRAM);  /* Size not page aligned */
    assert(rc == RTX30_E_ARG);
    rc = rtx30_mmu_map_range(&rw, pgt_base, gpu_va, bus_addr, 0, RTX30_MMU_FLAG_VRAM);  /* Size zero */
    assert(rc == RTX30_E_ARG);

    rc = rtx30_mmu_unmap_page(&rw, pgt_base, (1ull << 49));
    assert(rc == RTX30_E_RANGE);
    rc = rtx30_mmu_unmap_page(&rw, pgt_base, gpu_va + 1);
    assert(rc == RTX30_E_ARG);

    rc = rtx30_mmu_unmap_range(&rw, pgt_base, gpu_va, 0x1000);
    assert(rc == RTX30_E_ARG);
    rc = rtx30_mmu_unmap_range(&rw, pgt_base, gpu_va, 0);
    assert(rc == RTX30_E_ARG);
}

int main(void)
{
    rtx30_io io = { .read32 = rd, .length = BAR_LEN };
    rtx30_chip chip;
    rtx30_vbios vb;
    uint64_t v64;
    uint32_t v32;
    uint8_t buf[8];
    const uint32_t P = NV_PROM_BASE;

    bar = calloc(1, BAR_LEN);
    assert(bar);
    vram = calloc(1, VRAM_LEN);
    assert(vram);

    w32(NV_PMC_BOOT_0, 0xb76000a1);
    assert(rtx30_identify(&io, &chip) == RTX30_OK);
    assert(chip.chipset == 0x176 && chip.revision == 0xa1);
    w32(NV_PMC_BOOT_0, 0xffffffff);
    assert(rtx30_identify(&io, &chip) == RTX30_E_DEAD);
    w32(NV_PMC_BOOT_0, 0x164000a1);
    assert(rtx30_identify(&io, &chip) == RTX30_E_UNSUPPORTED);

    assert(rtx30_read_reg(&io, 0x100000, &v32) == RTX30_E_DENIED);
    io.length = 0x1000;
    assert(rtx30_read_reg(&io, NV_PTIMER_TIME_0, &v32) == RTX30_E_RANGE);
    io.length = BAR_LEN;

    w32(NV_PTIMER_TIME_1, 2);
    w32(NV_PTIMER_TIME_0, 5);
    timer_flips = 1; /* one torn read, then stable */
    assert(rtx30_read_ptimer(&io, &v64) == RTX30_OK && v64 == ((2ull << 32) | 5));
    timer_flips = 1000;
    assert(rtx30_read_ptimer(&io, &v64) == RTX30_E_UNSTABLE);
    timer_flips = 0;

    w32(NV_GA102_VIDMEM_SIZE_MB, 12288);
    assert(rtx30_read_vram_bytes(&io, &v64) == RTX30_OK && v64 == 12ull << 30);
    w32(NV_GA102_VIDMEM_SIZE_MB, 0xbadf1100);
    assert(rtx30_read_vram_bytes(&io, &v64) == RTX30_E_DEAD);

    assert(rtx30_vbios_locate(&io, &vb) == RTX30_E_NO_VBIOS);

    /* plain ROM, two images */
    put_image(P, 1, 0);
    put_image(P + 512, 2, 1);
    assert(rtx30_vbios_locate(&io, &vb) == RTX30_OK);
    assert(vb.prom_offset == 0 && vb.image_count == 2 && vb.size == 1536);
    assert(rtx30_vbios_read(&io, &vb, 0, buf, 4) == RTX30_OK && buf[0] == 0x55 && buf[1] == 0xAA);
    assert(rtx30_vbios_read(&io, &vb, 1532, buf, 8) == RTX30_E_RANGE);
    assert(rtx30_vbios_read(&io, &vb, 0xfffffffc, buf, 8) == RTX30_E_RANGE);

    /* IFR v3 header in front of the ROM */
    memset(bar + P, 0, NV_PROM_SIZE);
    w32(P, 0x4947564E);
    w32(P + 4, 3u << 8);
    w32(P + 8, 0x100);
    w32(P + 0x100, 0x200);
    w32(P + 0x1200, 0x44524652);
    w32(P + 0x1208, 0x2000);
    put_image(P + 0x2000, 1, 1);
    assert(rtx30_vbios_locate(&io, &vb) == RTX30_OK);
    assert(vb.prom_offset == 0x2000 && vb.size == 512 && vb.device_id == 0x2504);

    /* hostile directory offset must not wrap */
    w32(P + 0x100, 0xfffff000);
    assert(rtx30_vbios_locate(&io, &vb) == RTX30_E_NO_VBIOS);

    test_memory();
    test_mmu();

    free(bar);
    free(vram);
    puts("core tests: OK");
    return 0;
}

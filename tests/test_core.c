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

/* VRAM emulation: PRAMIN accesses go to whatever the window selects. */
#define VRAM_LEN 0x40000u
static uint8_t vram[VRAM_LEN];
static uint32_t mem_rd(void *ctx, uint32_t off)
{
    uint32_t v, win;
    if (off >= NV_PRAMIN_BASE && off < NV_PRAMIN_BASE + NV_PRAMIN_SIZE) {
        memcpy(&win, bar + NV_PBUS_BAR0_WINDOW, 4);
        memcpy(&v, vram + ((uint64_t)win << 16) + off - NV_PRAMIN_BASE, 4);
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
        memcpy(vram + ((uint64_t)win << 16) + off - NV_PRAMIN_BASE, &v, 4);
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
    int me, other;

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
    assert(rtx30_vram_copy(&rw, VRAM_LEN, 0xfff0, in, 32, 1) == RTX30_OK);
    assert(!memcmp(vram + 0xfff0, in, 32));
    assert(rtx30_vram_copy(&rw, VRAM_LEN, 0xfff0, out, 32, 0) == RTX30_OK);
    assert(!memcmp(in, out, 32));
    memcpy(&win, bar + NV_PBUS_BAR0_WINDOW, 4);
    assert(win == 7); /* restored */
    assert(rtx30_vram_copy(&rw, VRAM_LEN, VRAM_LEN - 4, in, 8, 1) == RTX30_E_RANGE);
    assert(rtx30_vram_copy(&ro, VRAM_LEN, 0, in, 4, 0) == RTX30_E_DENIED);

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

    free(bar);
    puts("core tests: OK");
    return 0;
}

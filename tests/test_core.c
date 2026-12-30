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

int main(void)
{
    rtx30_io io = { rd, 0, BAR_LEN };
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

    free(bar);
    puts("core tests: OK");
    return 0;
}

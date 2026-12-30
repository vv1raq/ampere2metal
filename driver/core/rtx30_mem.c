#include "rtx30_core.h"

int rtx30_mmio_read(const rtx30_io *io, uint32_t offset, uint32_t *out)
{
    if (!io || !io->read32 || !out || (offset & 3u))
        return RTX30_E_ARG;
    if ((uint64_t)offset + 4u > io->length)
        return RTX30_E_RANGE;
    *out = io->read32(io->ctx, offset);
    return RTX30_OK;
}

int rtx30_mmio_write(const rtx30_io *io, uint32_t offset, uint32_t value)
{
    if (!io || (offset & 3u))
        return RTX30_E_ARG;
    if (!io->write32)
        return RTX30_E_DENIED;
    if ((uint64_t)offset + 4u > io->length)
        return RTX30_E_RANGE;
    io->write32(io->ctx, offset, value);
    return RTX30_OK;
}

int rtx30_wait_gfw(const rtx30_io *io, uint32_t timeout_ms)
{
    uint32_t plm, progress, waited;
    int rc;
    for (waited = 0; ; waited++) {
        if ((rc = rtx30_mmio_read(io, NV_GFW_BOOT_PLM, &plm)))
            return rc;
        if (plm == 0xFFFFFFFFu)
            return RTX30_E_DEAD;
        if (plm & 1u) {
            if ((rc = rtx30_mmio_read(io, NV_GFW_BOOT_PROGRESS, &progress)))
                return rc;
            if ((progress & 0xffu) == 0xffu)
                return RTX30_OK;
        }
        if (waited >= timeout_ms || !io->sleep_ms)
            return RTX30_E_TIMEOUT;
        io->sleep_ms(io->ctx, 1);
    }
}

int rtx30_vram_copy(const rtx30_io *io, uint64_t vram_size, uint64_t addr,
                    void *buf, uint32_t length, int to_vram)
{
    uint8_t *p = (uint8_t *)buf;
    uint32_t saved, readback, done = 0;
    int rc;
    if (!io || !buf || (addr & 3u) || (length & 3u))
        return RTX30_E_ARG;
    if (!io->write32)
        return RTX30_E_DENIED;
    /* The window register holds 24 bits of (address >> 16). */
    if (vram_size > (1ull << 40) || addr > vram_size || length > vram_size - addr)
        return RTX30_E_RANGE;
    if ((rc = rtx30_mmio_read(io, NV_PBUS_BAR0_WINDOW, &saved)))
        return rc;

    while (done < length && !rc) {
        uint64_t at = addr + done;
        uint32_t window = (uint32_t)(at >> 16);
        uint32_t off = (uint32_t)(at & 0xffffu), i;

        if ((rc = rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, window)) ||
            (rc = rtx30_mmio_read(io, NV_PBUS_BAR0_WINDOW, &readback)))
            break;
        if (readback != window) {
            rc = RTX30_E_UNSTABLE;
            break;
        }
        /* One 64 KiB step at a time, well inside the 1 MiB window. */
        for (; off < 0x10000u && done < length && !rc; off += 4u, done += 4u) {
            uint32_t word = 0;
            if (to_vram) {
                for (i = 0; i < 4u; i++)
                    word |= (uint32_t)p[done + i] << (i * 8u);
                rc = rtx30_mmio_write(io, NV_PRAMIN_BASE + off, word);
            } else {
                rc = rtx30_mmio_read(io, NV_PRAMIN_BASE + off, &word);
                for (i = 0; i < 4u; i++)
                    p[done + i] = (uint8_t)(word >> (i * 8u));
            }
        }
    }
    (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved);
    (void)rtx30_mmio_read(io, NV_PBUS_BAR0_WINDOW, &readback); /* flush */
    return rc;
}

void rtx30_heap_init(rtx30_heap *h, uint64_t base, uint64_t size)
{
    h->count = 1;
    h->blocks[0].addr = base;
    h->blocks[0].size = size & ~(uint64_t)(RTX30_VRAM_PAGE - 1u);
    h->blocks[0].owner = 0;
}

int rtx30_heap_alloc(rtx30_heap *h, uint64_t size, const void *owner, uint64_t *addr)
{
    uint32_t i, j;
    if (!h || !owner || !addr || !size || size > (1ull << 40))
        return RTX30_E_ARG;
    size = (size + RTX30_VRAM_PAGE - 1u) & ~(uint64_t)(RTX30_VRAM_PAGE - 1u);
    for (i = 0; i < h->count; i++) {
        rtx30_block *b = &h->blocks[i];
        if (b->owner || b->size < size)
            continue;
        if (b->size > size) {
            if (h->count == RTX30_HEAP_BLOCKS)
                return RTX30_E_NOMEM;
            for (j = h->count; j > i + 1u; j--)
                h->blocks[j] = h->blocks[j - 1u];
            h->blocks[i + 1u].addr = b->addr + size;
            h->blocks[i + 1u].size = b->size - size;
            h->blocks[i + 1u].owner = 0;
            h->count++;
            b->size = size;
        }
        b->owner = owner;
        *addr = b->addr;
        return RTX30_OK;
    }
    return RTX30_E_NOMEM;
}

const rtx30_block *rtx30_heap_find(const rtx30_heap *h, uint64_t addr, const void *owner)
{
    uint32_t i;
    for (i = 0; h && owner && i < h->count; i++)
        if (h->blocks[i].owner == owner && h->blocks[i].addr == addr)
            return &h->blocks[i];
    return 0;
}

/* Merge block i+1 into block i if both are free. */
static void merge(rtx30_heap *h, uint32_t i)
{
    uint32_t j;
    if (i + 1u >= h->count || h->blocks[i].owner || h->blocks[i + 1u].owner)
        return;
    h->blocks[i].size += h->blocks[i + 1u].size;
    for (j = i + 1u; j + 1u < h->count; j++)
        h->blocks[j] = h->blocks[j + 1u];
    h->count--;
}

int rtx30_heap_free(rtx30_heap *h, uint64_t addr, const void *owner)
{
    const rtx30_block *b = rtx30_heap_find(h, addr, owner);
    uint32_t i;
    if (!b)
        return RTX30_E_ARG;
    i = (uint32_t)(b - h->blocks);
    h->blocks[i].owner = 0;
    merge(h, i);
    if (i)
        merge(h, i - 1u);
    return RTX30_OK;
}

void rtx30_heap_free_owner(rtx30_heap *h, const void *owner)
{
    uint32_t i = 0;
    while (h && owner && i < h->count) {
        if (h->blocks[i].owner == owner) {
            (void)rtx30_heap_free(h, h->blocks[i].addr, owner);
            i = 0;
        } else {
            i++;
        }
    }
}

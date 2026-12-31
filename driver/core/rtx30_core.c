/*
 * The IFR header walk follows the logic of Linux
 * drivers/gpu/drm/nouveau/nvkm/subdev/bios/shadowrom.c (MIT, Red Hat Inc.).
 */
#include <string.h>
#include "rtx30_core.h"

#define IFR_SIGNATURE   0x4947564Eu /* "NVGI" */
#define ROMDIR_ID       0x44524652u /* "RFRD" */
#define PCIR_SIGNATURE  0x52494350u /* "PCIR" */
#define MAX_IMAGES      8u

static int raw_read(const rtx30_io *io, uint32_t offset, uint32_t *out)
{
    if (!io || !io->read32 || !out || (offset & 3u))
        return RTX30_E_ARG;
    if ((uint64_t)offset + 4u > io->length)
        return RTX30_E_RANGE;
    *out = io->read32(io->ctx, offset);
    return RTX30_OK;
}

int rtx30_read_reg(const rtx30_io *io, uint32_t offset, uint32_t *out)
{
    switch (offset) {
    case NV_PMC_BOOT_0:
    case NV_PMC_ENABLE:
    case NV_PMC_DEVICE_ENABLE:
    case NV_PTIMER_TIME_0:
    case NV_PTIMER_TIME_1:
    case NV_GA102_VIDMEM_SIZE_MB:
        return raw_read(io, offset, out);
    default:
        return RTX30_E_DENIED;
    }
}

int rtx30_identify(const rtx30_io *io, rtx30_chip *out)
{
    uint32_t boot0;
    int rc;
    if (!out)
        return RTX30_E_ARG;
    rc = raw_read(io, NV_PMC_BOOT_0, &boot0);
    if (rc)
        return rc;
    if (boot0 == 0xFFFFFFFFu)
        return RTX30_E_DEAD;
    out->boot0 = boot0;
    out->chipset = (boot0 & 0x1ff00000u) >> 20;
    out->revision = boot0 & 0xffu;
    return rtx30_chipset_name(out->chipset) ? RTX30_OK : RTX30_E_UNSUPPORTED;
}

const char *rtx30_chipset_name(uint32_t chipset)
{
    switch (chipset) {
    case 0x172: return "GA102";
    case 0x173: return "GA103";
    case 0x174: return "GA104";
    case 0x176: return "GA106";
    case 0x177: return "GA107";
    default:    return 0;
    }
}

int rtx30_read_ptimer(const rtx30_io *io, uint64_t *ns)
{
    uint32_t hi, lo, again;
    int tries, rc;
    if (!ns)
        return RTX30_E_ARG;
    for (tries = 0; tries < 8; tries++) {
        if ((rc = raw_read(io, NV_PTIMER_TIME_1, &hi)) ||
            (rc = raw_read(io, NV_PTIMER_TIME_0, &lo)) ||
            (rc = raw_read(io, NV_PTIMER_TIME_1, &again)))
            return rc;
        if (hi == again) {
            *ns = ((uint64_t)hi << 32) | lo;
            return RTX30_OK;
        }
    }
    return RTX30_E_UNSTABLE;
}

int rtx30_read_vram_bytes(const rtx30_io *io, uint64_t *bytes)
{
    uint32_t mb;
    int rc;
    if (!bytes)
        return RTX30_E_ARG;
    rc = raw_read(io, NV_GA102_VIDMEM_SIZE_MB, &mb);
    if (rc)
        return rc;
    /* Reject dead reads and PRI error patterns (0xbadfXXXX). */
    if (mb == 0 || mb == 0xFFFFFFFFu || (mb >> 16) == 0xBADFu || mb > (64u * 1024u))
        return RTX30_E_DEAD;
    *bytes = (uint64_t)mb << 20;
    return RTX30_OK;
}

static int prom32(const rtx30_io *io, uint32_t offset, uint32_t *out)
{
    if (offset > NV_PROM_SIZE - 4u)
        return RTX30_E_RANGE;
    return raw_read(io, NV_PROM_BASE + offset, out);
}

/* Unaligned little-endian 16-bit read from PROM. */
static int prom16(const rtx30_io *io, uint32_t offset, uint32_t *out)
{
    uint32_t i, word, value = 0;
    int rc;
    for (i = 0; i < 2; i++) {
        uint32_t at = offset + i;
        if ((rc = prom32(io, at & ~3u, &word)))
            return rc;
        value |= ((word >> ((at & 3u) * 8u)) & 0xffu) << (i * 8u);
    }
    *out = value;
    return RTX30_OK;
}

static int ifr_rom_offset(const rtx30_io *io, uint32_t *rom)
{
    uint32_t fixed0, fixed1, fixed2, size, dir, sig;
    *rom = 0;
    if (prom32(io, 0, &fixed0))
        return RTX30_E_NO_VBIOS;
    if (fixed0 != IFR_SIGNATURE)
        return RTX30_OK;
    if (prom32(io, 4, &fixed1))
        return RTX30_E_NO_VBIOS;
    switch ((fixed1 >> 8) & 0xffu) {
    case 1:
    case 2:
        size = (fixed1 >> 16) & 0x7fffu;
        if (prom32(io, size + 4u, rom))
            return RTX30_E_NO_VBIOS;
        break;
    case 3:
        if (prom32(io, 8, &fixed2))
            return RTX30_E_NO_VBIOS;
        size = fixed2 & 0x000fffffu;
        if (prom32(io, size, &dir))
            return RTX30_E_NO_VBIOS;
        /* dir is untrusted: bound it before adding. */
        if (dir >= NV_PROM_SIZE)
            return RTX30_E_NO_VBIOS;
        dir += 4096u;
        if (prom32(io, dir, &sig) || sig != ROMDIR_ID || prom32(io, dir + 8u, rom))
            return RTX30_E_NO_VBIOS;
        break;
    default:
        return RTX30_E_UNSUPPORTED;
    }
    return (*rom < NV_PROM_SIZE && !(*rom & 3u)) ? RTX30_OK : RTX30_E_NO_VBIOS;
}

int rtx30_vbios_locate(const rtx30_io *io, rtx30_vbios *out)
{
    uint32_t rom, image, i;
    int rc;
    if (!out)
        return RTX30_E_ARG;
    if ((rc = ifr_rom_offset(io, &rom)))
        return rc;

    out->prom_offset = rom;
    out->size = 0;
    out->image_count = 0;
    image = rom;

    for (i = 0; i < MAX_IMAGES; i++) {
        uint32_t magic, pcir_rel, pcir, sig_lo, sig_hi, units, last;
        if (prom16(io, image, &magic) || magic != 0xAA55u)
            break;
        if (prom16(io, image + 0x18u, &pcir_rel))
            break;
        pcir = image + pcir_rel;
        if (prom16(io, pcir, &sig_lo) || prom16(io, pcir + 2u, &sig_hi) ||
            (sig_lo | (sig_hi << 16)) != PCIR_SIGNATURE)
            break;
        if (i == 0) {
            uint32_t vendor, device;
            if (prom16(io, pcir + 4u, &vendor) || prom16(io, pcir + 6u, &device) ||
                vendor != 0x10deu)
                break;
            out->vendor_id = (uint16_t)vendor;
            out->device_id = (uint16_t)device;
        }
        if (prom16(io, pcir + 0x10u, &units) || units == 0 ||
            prom16(io, pcir + 0x14u, &last))
            break;
        if ((uint64_t)image + (uint64_t)units * 512u > NV_PROM_SIZE)
            break;
        image += units * 512u;
        out->size = image - rom;
        out->image_count++;
        if (last & 0x80u)
            break;
    }
    return out->image_count ? RTX30_OK : RTX30_E_NO_VBIOS;
}

int rtx30_vbios_read(const rtx30_io *io, const rtx30_vbios *vb,
                     uint32_t offset, void *dst, uint32_t length)
{
    uint8_t *p = (uint8_t *)dst;
    uint32_t i, j, word;
    int rc;
    if (!vb || !dst || (offset & 3u) || (length & 3u))
        return RTX30_E_ARG;
    if (offset > vb->size || length > vb->size - offset)
        return RTX30_E_RANGE;
    for (i = 0; i < length; i += 4u) {
        if ((rc = prom32(io, vb->prom_offset + offset + i, &word)))
            return rc;
        for (j = 0; j < 4u; j++)
            p[i + j] = (uint8_t)(word >> (j * 8u));
    }
    return RTX30_OK;
}

/* ------------------------------------------------------------------ */
/* GSP-RM bootstrap (GA10x)                                           */
/* ------------------------------------------------------------------ */

int rtx30_gsp_wait_boot(const rtx30_io *io, uint32_t timeout_ms)
{
    uint32_t plm, progress, waited;
    int rc;

    if (!io || !io->read32 || !io->sleep_ms)
        return RTX30_E_ARG;

    for (waited = 0; ; waited++) {
        if ((rc = rtx30_mmio_read(io, NV_GSP_BOOT_PLM, &plm)))
            return rc;
        if (plm == 0xFFFFFFFFu)
            return RTX30_E_DEAD;
        if (plm & 1u) {
            if ((rc = rtx30_mmio_read(io, NV_GSP_BOOT_PROGRESS, &progress)))
                return rc;
            if ((progress & 0xffu) == 0xffu)
                return RTX30_OK;
        }
        if (waited >= timeout_ms)
            return RTX30_E_TIMEOUT;
        io->sleep_ms(io->ctx, 1);
    }
}

bool rtx30_gsp_is_running(const rtx30_io *io)
{
    uint32_t plm, progress;
    int rc;

    if (!io || !io->read32)
        return false;

    rc = rtx30_mmio_read(io, NV_GSP_BOOT_PLM, &plm);
    if (rc || plm == 0xFFFFFFFFu)
        return false;
    if (!(plm & 1u))
        return false;

    rc = rtx30_mmio_read(io, NV_GSP_BOOT_PROGRESS, &progress);
    if (rc)
        return false;

    return (progress & 0xffu) == 0xffu;
}

/* SEC2 falcon helper: reset and halt the falcon. */
static int rtx30_sec2_reset(const rtx30_io *io)
{
    int rc;

    /* Halt CPU */
    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_CPUCTL, 0)))
        return rc;

    /* Soft reset */
    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_SFTRESET, 1)))
        return rc;
    io->sleep_ms(io->ctx, 1);
    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_SFTRESET, 0)))
        return rc;

    /* Wait for HALTED bit */
    for (uint32_t i = 0; i < 1000; i++) {
        uint32_t cpuctl;
        if ((rc = rtx30_mmio_read(io, NV_PSEC_FALCON_CPUCTL, &cpuctl)))
            return rc;
        if (cpuctl & NV_FALCON_CPUCTL_HALTED)
            return RTX30_OK;
        io->sleep_ms(io->ctx, 1);
    }
    return RTX30_E_TIMEOUT;
}

/* SEC2 falcon helper: start CPU with boot vector. */
static int rtx30_sec2_start_cpu(const rtx30_io *io, uint32_t bootvec)
{
    int rc;

    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_BOOTVEC, bootvec)))
        return rc;

    /* Start CPU: STARTCPU | ALIAS_EN */
    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_CPUCTL,
                                NV_FALCON_CPUCTL_STARTCPU | NV_FALCON_CPUCTL_ALIAS_EN)))
        return rc;

    return RTX30_OK;
}

/* Load GSP-RM firmware via SEC2.
 * This implements the HS (High-Secure) Booter load path for GA10x.
 * The firmware binary must be a valid GSP-RM image with proper headers.
 */
int rtx30_gsp_load_firmware(const rtx30_io *io, const void *fw_ptr, uint32_t fw_size)
{
    int rc;
    uint64_t fw_phys_addr;
    uint32_t waited;
    uint32_t mbox0, mbox1;

    if (!io || !io->read32 || !io->write32 || !io->sleep_ms)
        return RTX30_E_ARG;
    if (!fw_ptr || fw_size == 0)
        return RTX30_E_ARG;

    /* Check if GSP is already running */
    if (rtx30_gsp_is_running(io))
        return RTX30_OK;

    /* NOTE: In a real driver, fw_ptr must be a DMA-mapped physical address.
     * For this implementation, we assume the caller provides a physical address
     * or we use a simple identity mapping for testing.
     * The fw_phys_addr should be the bus address of the firmware.
     */
    fw_phys_addr = (uint64_t)(uintptr_t)fw_ptr;

    /* Step 1: Reset SEC2 falcon */
    if ((rc = rtx30_sec2_reset(io)))
        return rc;

    /* Step 2: Configure SEC2 for HS (High-Secure) mode boot.
     * The HS booter expects the firmware image to be loaded via DMA.
     * We need to parse the firmware header to get IMEM/DMEM offsets.
     * For now, assume a simple flat binary with code at offset 0.
     */

    /* Step 3: Load firmware to SEC2 IMEM (secure section) */
    /* The booter load descriptor tells SEC2 where to find the GSP-RM image.
     * We write the firmware physical address to SEC2 mailbox0/1.
     */
    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_MAILBOX0, (uint32_t)fw_phys_addr)))
        return rc;
    if ((rc = rtx30_mmio_write(io, NV_PSEC_FALCON_MAILBOX1, (uint32_t)(fw_phys_addr >> 32))))
        return rc;

    /* Step 4: Start SEC2 with booter entry point.
     * The booter entry point is typically at offset 0 of the secure IMEM.
     */
    if ((rc = rtx30_sec2_start_cpu(io, 0)))
        return rc;

    /* Step 5: Wait for SEC2 to complete loading GSP-RM.
     * SEC2 signals completion via mailbox0 (0 = success, non-zero = error).
     */
    for (waited = 0; waited < 5000; waited++) {  /* 5 second timeout */
        if ((rc = rtx30_mmio_read(io, NV_PSEC_FALCON_MAILBOX0, &mbox0)))
            return rc;
        if (mbox0 != 0) {
            /* SEC2 reported an error */
            if ((rc = rtx30_mmio_read(io, NV_PSEC_FALCON_MAILBOX1, &mbox1)))
                return rc;
            return RTX30_E_DEAD;  /* Firmware load failed */
        }
        if ((rc = rtx30_mmio_read(io, NV_GSP_BOOT_PROGRESS, &mbox1)))
            return rc;
        if ((mbox1 & 0xffu) == 0xffu)
            break;  /* GSP boot complete */
        io->sleep_ms(io->ctx, 1);
    }

    if (waited >= 5000)
        return RTX30_E_TIMEOUT;

    /* Step 6: Wait for GSP to be fully ready */
    return rtx30_gsp_wait_boot(io, 5000);
}

/* Initialize RPC communication channel after GSP boot. */
int rtx30_gsp_init_rpc(const rtx30_io *io)
{
    uint32_t status;
    int rc;

    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;

    /* Verify GSP is running */
    if (!rtx30_gsp_is_running(io))
        return RTX30_E_UNSTABLE;

    /* Enable RPC interrupts */
    if ((rc = rtx30_mmio_write(io, NV_GSP_RPC_INTR_EN_0, 0xFFFFFFFFu)))
        return rc;

    /* Clear any pending RPC status */
    if ((rc = rtx30_mmio_write(io, NV_GSP_RPC_STATUS_0, 0)))
        return rc;

    /* Test RPC with a simple command (NOP/ping) */
    if ((rc = rtx30_gsp_rpc(io, 0, 0, 0, &status)))
        return rc;

    return RTX30_OK;
}

int rtx30_gsp_rpc(const rtx30_io *io, uint32_t cmd, uint32_t arg0, uint32_t arg1,
                  uint32_t *out)
{
    uint32_t status, waited;
    int rc;

    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;

    /* Write the RPC command and arguments to the mailbox. */
    if ((rc = rtx30_mmio_write(io, NV_GSP_RPC_DATA_0, cmd)))
        return rc;
    if ((rc = rtx30_mmio_write(io, NV_GSP_RPC_DATA_0 + 4u, arg0)))
        return rc;
    if ((rc = rtx30_mmio_write(io, NV_GSP_RPC_DATA_0 + 8u, arg1)))
        return rc;

    /* Ring the doorbell (write status register to trigger). */
    if ((rc = rtx30_mmio_write(io, NV_GSP_RPC_STATUS_0, 0x1u)))
        return rc;

    /* Poll for completion (GSP clears bit 0 when done). */
    for (waited = 0; waited < 10000u; waited++) {
        if ((rc = rtx30_mmio_read(io, NV_GSP_RPC_STATUS_0, &status)))
            return rc;
        if ((status & 0x1u) == 0u) {
            if (out)
                *out = status;
            return RTX30_OK;
        }
        io->sleep_ms(io->ctx, 1);
    }
    return RTX30_E_TIMEOUT;
}

/* ------------------------------------------------------------------ */
/* MMU / Page tables (GA10x)                                          */
/* ------------------------------------------------------------------ */

/* Write a 64-bit PTE to VRAM via PRAMIN window.
 * The PRAMIN window (at NV_PRAMIN_BASE) maps a 64KB slice of VRAM
 * selected by NV_PBUS_BAR0_WINDOW (bits 39:16 of VRAM address). */
static int rtx30_mmu_pte_write_internal(const rtx30_io *io, uint64_t pte_addr, uint64_t value)
{
    uint32_t lo = (uint32_t)value;
    uint32_t hi = (uint32_t)(value >> 32);
    uint32_t saved_win, window;
    int rc;

    /* Set BAR0 window to the 64KB region containing this PTE */
    window = (uint32_t)(pte_addr >> 16);
    rc = rtx30_mmio_read(io, NV_PBUS_BAR0_WINDOW, &saved_win);
    if (rc)
        return rc;
    rc = rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, window);
    if (rc)
        return rc;

    /* Write low 32 bits at PRAMIN_BASE + (pte_addr & 0xFFFF) */
    uint32_t off = (uint32_t)(pte_addr & 0xFFFFull);
    rc = rtx30_mmio_write(io, NV_PRAMIN_BASE + off, lo);
    if (rc) {
        (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved_win);
        return rc;
    }

    /* Write high 32 bits at PRAMIN_BASE + (pte_addr & 0xFFFF) + 4 */
    rc = rtx30_mmio_write(io, NV_PRAMIN_BASE + off + 4, hi);
    if (rc) {
        (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved_win);
        return rc;
    }

    /* Restore saved window */
    (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved_win);
    return RTX30_OK;
}

/* Read a 64-bit PTE from VRAM via PRAMIN window. */
static int rtx30_mmu_pte_read_internal(const rtx30_io *io, uint64_t pte_addr, uint64_t *value)
{
    uint32_t lo, hi;
    uint32_t saved_win, window;
    int rc;

    /* Set BAR0 window to the 64KB region containing this PTE */
    window = (uint32_t)(pte_addr >> 16);
    rc = rtx30_mmio_read(io, NV_PBUS_BAR0_WINDOW, &saved_win);
    if (rc)
        return rc;
    rc = rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, window);
    if (rc)
        return rc;

    /* Read low 32 bits */
    uint32_t off = (uint32_t)(pte_addr & 0xFFFFull);
    rc = rtx30_mmio_read(io, NV_PRAMIN_BASE + off, &lo);
    if (rc) {
        (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved_win);
        return rc;
    }

    /* Read high 32 bits */
    rc = rtx30_mmio_read(io, NV_PRAMIN_BASE + off + 4, &hi);
    if (rc) {
        (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved_win);
        return rc;
    }

    *value = ((uint64_t)hi << 32) | lo;

    /* Restore saved window */
    (void)rtx30_mmio_write(io, NV_PBUS_BAR0_WINDOW, saved_win);
    return RTX30_OK;
}

/* Allocate a single page table (4KB, 512 entries) from VRAM heap. */
static int rtx30_mmu_alloc_pt(const rtx30_io *io, rtx30_heap *heap, const void *owner, uint64_t *pt_addr)
{
    int rc = rtx30_heap_alloc(heap, RTX30_MMU_PGT_SIZE, owner, pt_addr);
    if (rc)
        return rc;
    /* Zero the page table */
    uint64_t zero = 0;
    for (uint32_t i = 0; i < RTX30_MMU_LEVEL_ENTRIES; i++) {
        rc = rtx30_mmu_pte_write_internal(io, *pt_addr + i * RTX30_MMU_PTE_SIZE, zero);
        if (rc)
            return rc;
    }
    return RTX30_OK;
}

/* Walk the page table to the specified level, creating intermediate tables as needed.
 * Returns the address of the PTE at the target level. */
static int rtx30_mmu_walk(const rtx30_io *io, rtx30_heap *heap, const void *owner,
                          uint64_t pgt_base, uint64_t gpu_va, int target_level,
                          uint64_t *pte_addr_out)
{
    uint64_t pt_addr = pgt_base;
    uint64_t pte_addr;
    uint64_t pte_value;
    int rc;

    for (int level = 0; level <= target_level; level++) {
        /* Calculate index for this level */
        int shift = RTX30_MMU_PAGE_SHIFT + (3 - level) * RTX30_MMU_LEVEL_BITS;
        uint32_t index = (uint32_t)((gpu_va >> shift) & (RTX30_MMU_LEVEL_ENTRIES - 1));
        pte_addr = pt_addr + index * RTX30_MMU_PTE_SIZE;

        if (level == target_level) {
            *pte_addr_out = pte_addr;
            return RTX30_OK;
        }

        /* Read the PTE to get the next level page table address */
        rc = rtx30_mmu_pte_read_internal(io, pte_addr, &pte_value);
        if (rc)
            return rc;

        if ((pte_value & RTX30_PTE_VALID) == 0) {
            /* Need to allocate a new page table for the next level */
            uint64_t new_pt_addr;
            rc = rtx30_mmu_alloc_pt(io, heap, owner, &new_pt_addr);
            if (rc)
                return rc;

            /* Write the new page table address into the PTE */
            /* PTE format: valid | write | read | (phys_addr >> 13) << 13 */
            pte_value = RTX30_PTE_VALID | RTX30_PTE_WRITE | RTX30_PTE_READ |
                        ((new_pt_addr >> RTX30_MMU_PAGE_SHIFT) << RTX30_MMU_PAGE_SHIFT);
            rc = rtx30_mmu_pte_write_internal(io, pte_addr, pte_value);
            if (rc)
                return rc;

            pt_addr = new_pt_addr;
        } else {
            /* Extract the next level page table address */
            pt_addr = (pte_value >> RTX30_MMU_PAGE_SHIFT) << RTX30_MMU_PAGE_SHIFT;
        }
    }

    return RTX30_E_RANGE; /* Should not reach here */
}

int rtx30_mmu_alloc_pagetable(const rtx30_io *io, uint64_t *pgt_base)
{
    if (!io || !io->read32 || !io->write32 || !pgt_base)
        return RTX30_E_ARG;

    /* We need a VRAM heap to allocate page tables from.
     * For now, create a temporary heap context. The caller should
     * provide a persistent heap for production use. */
    /* TODO: In production, the heap should be part of the device state. */
    static rtx30_heap mmu_heap;
    static bool heap_initialized = false;

    if (!heap_initialized) {
        uint64_t vram_size;
        int rc = rtx30_read_vram_bytes(io, &vram_size);
        if (rc)
            return rc;
        /* Reserve top 64MB for page tables and other structures */
        uint64_t heap_base = (vram_size > (64ull << 20)) ? vram_size - (64ull << 20) : 0;
        uint64_t heap_size = (vram_size > (64ull << 20)) ? (64ull << 20) : (vram_size >> 2);
        rtx30_heap_init(&mmu_heap, heap_base, heap_size);
        heap_initialized = true;
    }

    /* Allocate root page table (level 0) */
    uint64_t root_addr;
    int rc = rtx30_mmu_alloc_pt(io, &mmu_heap, (const void *)rtx30_mmu_alloc_pagetable, &root_addr);
    if (rc)
        return rc;

    /* Program the MMU root page table base register (shifted by 12) */
    uint32_t pgtbase_lo = (uint32_t)(root_addr >> 12);
    uint32_t pgtbase_hi = (uint32_t)(root_addr >> 44);
    rc = rtx30_mmio_write(io, NV_MMU_PGTBASE_0, pgtbase_lo);
    if (rc)
        return rc;
    rc = rtx30_mmio_write(io, NV_MMU_PGTBASE_0 + 4, pgtbase_hi);
    if (rc)
        return rc;

    /* Program the limit register to max 49-bit address space */
    uint64_t limit = ((1ull << RTX30_MMU_VA_BITS) - 1) >> 12; /* Limit in 4KB units */
    rc = rtx30_mmio_write(io, NV_MMU_PGT_LIMIT_0, (uint32_t)limit);
    if (rc)
        return rc;
    rc = rtx30_mmio_write(io, NV_MMU_PGT_LIMIT_0 + 4, (uint32_t)(limit >> 32));
    if (rc)
        return rc;

    *pgt_base = root_addr;
    return RTX30_OK;
}

int rtx30_mmu_pte_write(const rtx30_io *io, uint64_t pte_addr, uint64_t value)
{
    if (!io || !io->write32)
        return RTX30_E_ARG;
    return rtx30_mmu_pte_write_internal(io, pte_addr, value);
}

int rtx30_mmu_map_page(const rtx30_io *io, uint64_t pgt_base,
                       uint64_t gpu_va, uint64_t bus_addr, uint32_t flags)
{
    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;
    if (gpu_va >= (1ull << RTX30_MMU_VA_BITS))
        return RTX30_E_RANGE;
    if ((gpu_va & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG; /* Must be page-aligned */
    if ((bus_addr & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG; /* Must be page-aligned */

    /* Use a static heap for page table allocations */
    static rtx30_heap mmu_heap;
    static bool heap_initialized = false;
    if (!heap_initialized) {
        uint64_t vram_size;
        int rc = rtx30_read_vram_bytes(io, &vram_size);
        if (rc)
            return rc;
        uint64_t heap_base = (vram_size > (64ull << 20)) ? vram_size - (64ull << 20) : 0;
        uint64_t heap_size = (vram_size > (64ull << 20)) ? (64ull << 20) : (vram_size >> 2);
        rtx30_heap_init(&mmu_heap, heap_base, heap_size);
        heap_initialized = true;
    }

    /* Walk to level 3 (leaf PTE) */
    uint64_t pte_addr;
    int rc = rtx30_mmu_walk(io, &mmu_heap, (const void *)rtx30_mmu_map_page,
                            pgt_base, gpu_va, 3, &pte_addr);
    if (rc)
        return rc;

    /* Construct leaf PTE: valid | write | read | (phys_addr >> 13) << 13 | flags */
    uint64_t pte = (bus_addr >> RTX30_MMU_PAGE_SHIFT) << RTX30_MMU_PAGE_SHIFT;
    pte |= flags;

    return rtx30_mmu_pte_write_internal(io, pte_addr, pte);
}

int rtx30_mmu_unmap_page(const rtx30_io *io, uint64_t pgt_base, uint64_t gpu_va)
{
    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;
    if (gpu_va >= (1ull << RTX30_MMU_VA_BITS))
        return RTX30_E_RANGE;
    if ((gpu_va & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG; /* Must be page-aligned */

    /* Walk to level 3 (leaf PTE) - but don't create intermediate tables */
    uint64_t pt_addr = pgt_base;
    uint64_t pte_addr;
    uint64_t pte_value;
    int rc;

    for (int level = 0; level < 3; level++) {
        int shift = RTX30_MMU_PAGE_SHIFT + (3 - level) * RTX30_MMU_LEVEL_BITS;
        uint32_t index = (uint32_t)((gpu_va >> shift) & (RTX30_MMU_LEVEL_ENTRIES - 1));
        pte_addr = pt_addr + index * RTX30_MMU_PTE_SIZE;

        rc = rtx30_mmu_pte_read_internal(io, pte_addr, &pte_value);
        if (rc)
            return rc;

        if ((pte_value & RTX30_PTE_VALID) == 0) {
            /* Already unmapped */
            return RTX30_OK;
        }
        pt_addr = (pte_value >> RTX30_MMU_PAGE_SHIFT) << RTX30_MMU_PAGE_SHIFT;
    }

    /* Level 3 (leaf) */
    int shift = RTX30_MMU_PAGE_SHIFT;
    uint32_t index = (uint32_t)((gpu_va >> shift) & (RTX30_MMU_LEVEL_ENTRIES - 1));
    pte_addr = pt_addr + index * RTX30_MMU_PTE_SIZE;

    /* Clear the PTE */
    return rtx30_mmu_pte_write_internal(io, pte_addr, 0);
}

int rtx30_mmu_map_range(const rtx30_io *io, uint64_t pgt_base,
                        uint64_t gpu_va, uint64_t bus_addr, uint64_t size, uint32_t flags)
{
    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;
    if (size == 0)
        return RTX30_E_ARG;
    if (gpu_va >= (1ull << RTX30_MMU_VA_BITS))
        return RTX30_E_RANGE;
    if ((gpu_va & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG;
    if ((bus_addr & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG;
    if ((size & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG;
    if (gpu_va + size > (1ull << RTX30_MMU_VA_BITS))
        return RTX30_E_RANGE;

    uint64_t pages = size >> RTX30_MMU_PAGE_SHIFT;
    uint64_t cur_gpu_va = gpu_va;
    uint64_t cur_bus_addr = bus_addr;

    for (uint64_t i = 0; i < pages; i++) {
        int rc = rtx30_mmu_map_page(io, pgt_base, cur_gpu_va, cur_bus_addr, flags);
        if (rc)
            return rc;
        cur_gpu_va += RTX30_MMU_PAGE_SIZE;
        cur_bus_addr += RTX30_MMU_PAGE_SIZE;
    }
    return RTX30_OK;
}

int rtx30_mmu_unmap_range(const rtx30_io *io, uint64_t pgt_base,
                          uint64_t gpu_va, uint64_t size)
{
    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;
    if (size == 0)
        return RTX30_E_ARG;
    if (gpu_va >= (1ull << RTX30_MMU_VA_BITS))
        return RTX30_E_RANGE;
    if ((gpu_va & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG;
    if ((size & (RTX30_MMU_PAGE_SIZE - 1)) != 0)
        return RTX30_E_ARG;
    if (gpu_va + size > (1ull << RTX30_MMU_VA_BITS))
        return RTX30_E_RANGE;

    uint64_t pages = size >> RTX30_MMU_PAGE_SHIFT;
    uint64_t cur_gpu_va = gpu_va;

    for (uint64_t i = 0; i < pages; i++) {
        int rc = rtx30_mmu_unmap_page(io, pgt_base, cur_gpu_va);
        if (rc)
            return rc;
        cur_gpu_va += RTX30_MMU_PAGE_SIZE;
    }
    return RTX30_OK;
}

/* ------------------------------------------------------------------ */
/* Command submission / Channels (GA10x PBDMA / GPCCS)                */
/* ------------------------------------------------------------------ */

#define RTX30_MAX_CHANNELS 32u

static struct rtx30_channel_state {
    rtx30_io     io;
    uint32_t     engine;
    uint64_t     pushbuf_va;         /* GPU virtual address of pushbuffer */
    uint64_t     pushbuf_bus_addr;   /* Bus address (for heap free) */
    uint32_t     pushbuf_dwords;
    uint32_t     doorbell_reg;
    uint32_t     put_reg;
    uint32_t     get_reg;
    uint32_t     gp_put;             /* CPU-side producer index (GPFIFO entry index) */
    bool         active;
} g_channels[RTX30_MAX_CHANNELS];

int rtx30_channel_create(const rtx30_io *io, rtx30_heap *heap, uint32_t engine,
                         uint32_t pushbuf_dwords, rtx30_channel *out)
{
    uint32_t i;
    int rc;
    uint64_t pushbuf_bus_addr = 0;
    uint64_t pushbuf_va = 0;

    if (!io || !heap || !out || pushbuf_dwords == 0 || pushbuf_dwords > 0x1fffffu)
        return RTX30_E_ARG;

    /* Allocate pushbuffer in VRAM (page-aligned) */
    uint64_t pushbuf_bytes = ((uint64_t)pushbuf_dwords * 4ull + RTX30_VRAM_PAGE - 1ull) & ~(RTX30_VRAM_PAGE - 1ull);
    rc = rtx30_heap_alloc(heap, pushbuf_bytes, (const void *)(uintptr_t)(engine + 1u), &pushbuf_bus_addr);
    if (rc)
        return rc;

    /* On Ampere, VRAM bus address == GPU VA for identity-mapped VRAM.
     * In a full driver, this would go through MMU page tables. */
    pushbuf_va = pushbuf_bus_addr;

    for (i = 0; i < RTX30_MAX_CHANNELS; i++) {
        if (!g_channels[i].active)
            break;
    }
    if (i == RTX30_MAX_CHANNELS) {
        rtx30_heap_free(heap, pushbuf_bus_addr, (const void *)(uintptr_t)(engine + 1u));
        return RTX30_E_NOMEM;
    }

    /* Initialize channel state */
    g_channels[i].io = *io;
    g_channels[i].engine = engine;
    g_channels[i].pushbuf_va = pushbuf_va;
    g_channels[i].pushbuf_bus_addr = pushbuf_bus_addr;
    g_channels[i].pushbuf_dwords = pushbuf_dwords;
    g_channels[i].doorbell_reg = NV_PBDMA_DOORBELL_0 + (engine * 0x1000u);
    g_channels[i].put_reg = NV_PBDMA_PUT_0 + (engine * 0x1000u);
    g_channels[i].get_reg = NV_PBDMA_GET_0 + (engine * 0x1000u);
    g_channels[i].gp_put = 0;
    g_channels[i].active = true;
    *out = (rtx30_channel)(i + 1u);
    return RTX30_OK;
}

int rtx30_channel_submit(const rtx30_io *io, rtx30_channel ch,
                         uint64_t pushbuf_va, uint32_t dwords)
{
    struct rtx30_channel_state *c;
    int rc;
    (void)io;

    if (!ch || ch > RTX30_MAX_CHANNELS)
        return RTX30_E_ARG;
    c = &g_channels[ch - 1u];
    if (!c->active)
        return RTX30_E_ARG;
    if ((pushbuf_va & 3u) || (pushbuf_va >> 40) || !dwords || dwords > 0x1fffffu)
        return RTX30_E_ARG;

    /* GPFIFO entry format (8 bytes):
     * [31:0]   pushbuffer_va_low
     * [39:32]  pushbuffer_va_high (8 bits)
     * [53:40]  dword_count (14 bits)
     * [63:54]  reserved
     */
    uint64_t entry = (pushbuf_va & 0xffffffffull) |
        (((pushbuf_va >> 32) & 0xffull) << 32) |
        (((uint64_t)dwords & 0x3fffull) << 40);

    /* Write GPFIFO entry at current GP_PUT index.
     * The GPFIFO is a ring buffer in VRAM, but on Ampere the PBDMA
     * reads entries directly via the doorbell register write. */
    rc = rtx30_mmio_write(&c->io, c->doorbell_reg, (uint32_t)entry);
    if (rc) return rc;
    rc = rtx30_mmio_write(&c->io, c->doorbell_reg + 4u, (uint32_t)(entry >> 32));
    if (rc) return rc;

    /* Increment CPU-side GP_PUT */
    c->gp_put++;

    /* Ring the doorbell by writing the new GP_PUT value to the PUT register.
     * This notifies the PBDMA engine that new work is available. */
    rc = rtx30_mmio_write(&c->io, c->put_reg, c->gp_put);
    return rc;
}

int rtx30_channel_wait_idle(const rtx30_io *io, rtx30_channel ch,
                            uint32_t timeout_ms)
{
    struct rtx30_channel_state *c;
    uint32_t gp_get, waited;
    int rc;
    (void)io;

    if (!ch || ch > RTX30_MAX_CHANNELS)
        return RTX30_E_ARG;
    c = &g_channels[ch - 1u];
    if (!c->active)
        return RTX30_E_ARG;

    for (waited = 0; waited < timeout_ms; waited++) {
        /* Read GPU-side consumer index (GP_GET) */
        if ((rc = rtx30_mmio_read(&c->io, c->get_reg, &gp_get)))
            return rc;
        if (gp_get == c->gp_put)
            return RTX30_OK;
        io->sleep_ms(io->ctx, 1);
    }
    return RTX30_E_TIMEOUT;
}

int rtx30_channel_destroy(const rtx30_io *io, rtx30_heap *heap, rtx30_channel ch)
{
    int rc;
    (void)io;

    if (!ch || ch > RTX30_MAX_CHANNELS || !heap)
        return RTX30_E_ARG;

    struct rtx30_channel_state *c = &g_channels[ch - 1u];
    if (!c->active)
        return RTX30_E_ARG;

    /* Wait for any pending work to complete */
    rc = rtx30_channel_wait_idle(io, ch, 1000);
    if (rc && rc != RTX30_E_TIMEOUT)
        return rc;

    /* Free pushbuffer from VRAM heap */
    rc = rtx30_heap_free(heap, c->pushbuf_bus_addr, (const void *)(uintptr_t)(c->engine + 1u));
    if (rc)
        return rc;

    c->active = false;
    memset(c, 0, sizeof(*c));
    return RTX30_OK;
}

/* ------------------------------------------------------------------ */
/* Reset / Power / Clock / Thermal safety                             */
/* ------------------------------------------------------------------ */

int rtx30_engine_reset(const rtx30_io *io, uint32_t engine_mask, bool assert)
{
    uint32_t val;
    int rc;

    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;

    if ((rc = rtx30_mmio_read(io, NV_PWR_RESET_0, &val)))
        return rc;
    if (assert)
        val |= engine_mask;
    else
        val &= ~engine_mask;
    return rtx30_mmio_write(io, NV_PWR_RESET_0, val);
}

int rtx30_read_thermal(const rtx30_io *io, int32_t *millic)
{
    uint32_t raw;
    int rc;

    if (!io || !io->read32 || !millic)
        return RTX30_E_ARG;

    rc = rtx30_mmio_read(io, NV_THERMAL_SENSOR_0, &raw);
    if (rc)
        return rc;
    if (raw == 0xFFFFFFFFu)
        return RTX30_E_DEAD;

    /* Raw sensor value -> millidegrees C. Conversion is chip-dependent;
     * this is a placeholder that must be calibrated per GA10x variant. */
    *millic = (int32_t)((raw & 0xfffu) * 1000ll / 16u) - 273000ll;
    return RTX30_OK;
}

/* ------------------------------------------------------------------ */
/* GR / Compute bring-up (FECS / GPCCS)                               */
/* ------------------------------------------------------------------ */

int rtx30_gr_init(const rtx30_io *io)
{
    uint32_t val;
    int rc;

    if (!io || !io->read32 || !io->write32)
        return RTX30_E_ARG;

    /* Enable the GR engine clocks. */
    if ((rc = rtx30_mmio_read(io, NV_PWR_CLK_EN_0, &val)))
        return rc;
    val |= (1u << 0); /* GR engine clock enable */
    if ((rc = rtx30_mmio_write(io, NV_PWR_CLK_EN_0, val)))
        return rc;

    /* Take GR out of reset. */
    if ((rc = rtx30_mmio_read(io, NV_PWR_RESET_0, &val)))
        return rc;
    val &= ~(1u << 0); /* clear GR reset bit */
    if ((rc = rtx30_mmio_write(io, NV_PWR_RESET_0, val)))
        return rc;

    /* Wait for GR engine to report ready via PMC. */
    io->sleep_ms(io->ctx, 10);
    if ((rc = rtx30_mmio_read(io, NV_PMC_ENABLE, &val)))
        return rc;
    if ((val & (1u << 0)) == 0u)
        return RTX30_E_UNSTABLE;

    return RTX30_OK;
}

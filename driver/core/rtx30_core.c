/*
 * The IFR header walk follows the logic of Linux
 * drivers/gpu/drm/nouveau/nvkm/subdev/bios/shadowrom.c (MIT, Red Hat Inc.).
 */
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

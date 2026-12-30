#ifndef RTX30_IDS_H
#define RTX30_IDS_H

/* Desktop RTX 30xx PCI IDs, from the public pci.ids database. */
#include <stdint.h>

#define NVIDIA_PCI_VENDOR_ID 0x10deu

static inline const char *rtx30_device_name(uint16_t id)
{
    switch (id) {
    case 0x2203: return "GeForce RTX 3090 Ti";
    case 0x2204: return "GeForce RTX 3090";
    case 0x2206: case 0x2216: return "GeForce RTX 3080";
    case 0x2208: return "GeForce RTX 3080 Ti";
    case 0x220a: return "GeForce RTX 3080 12GB";
    case 0x2482: case 0x248c: case 0x2207: return "GeForce RTX 3070 Ti";
    case 0x2484: case 0x2488: case 0x248d: return "GeForce RTX 3070";
    case 0x2486: case 0x2489: case 0x248e: case 0x24c9: return "GeForce RTX 3060 Ti";
    case 0x2487: case 0x24c7: case 0x2501: case 0x2503: case 0x2504:
    case 0x2509: case 0x2544: return "GeForce RTX 3060";
    case 0x2507: case 0x2508: case 0x2582: case 0x2583: case 0x2584:
        return "GeForce RTX 3050";
    default: return 0;
    }
}

#endif

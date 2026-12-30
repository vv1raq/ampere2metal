#ifndef RTX30_IDS_H
#define RTX30_IDS_H

/*
 * NVIDIA RTX 30xx (Ampere / GA10x) PCI IDs.
 *
 * This list is intentionally small and must be verified per board.
 * Source references to confirm against:
 *  - Linux pci.ids
 *  - Nouveau / Mesa NVK driver tables
 *  - lspci -nn output from a real card
 */

#define NVIDIA_PCI_VENDOR_ID 0x10DE

/* Common desktop Ampere device IDs (non-exhaustive). */
#define RTX_3060_GA106_DEVID      0x2503
#define RTX_3060_LITE_GA106_DEVID 0x2504
#define RTX_3060_GA104_DEVID      0x2487
#define RTX_3060TI_GA104_DEVID    0x2486
#define RTX_3070_GA104_DEVID      0x2484
#define RTX_3070TI_GA104_DEVID    0x2482
#define RTX_3080_GA102_DEVID      0x2206
#define RTX_3080TI_GA102_DEVID    0x2208
#define RTX_3090_GA102_DEVID      0x2204

static inline const char *rtx30_device_name(unsigned short devid) {
    switch (devid) {
    case RTX_3060_GA106_DEVID:      return "GeForce RTX 3060 (GA106)";
    case RTX_3060_LITE_GA106_DEVID: return "GeForce RTX 3060 Lite (GA106)";
    case RTX_3060_GA104_DEVID:      return "GeForce RTX 3060 (GA104)";
    case RTX_3060TI_GA104_DEVID:    return "GeForce RTX 3060 Ti (GA104)";
    case RTX_3070_GA104_DEVID:      return "GeForce RTX 3070 (GA104)";
    case RTX_3070TI_GA104_DEVID:    return "GeForce RTX 3070 Ti (GA104)";
    case RTX_3080_GA102_DEVID:      return "GeForce RTX 3080 (GA102)";
    case RTX_3080TI_GA102_DEVID:    return "GeForce RTX 3080 Ti (GA102)";
    case RTX_3090_GA102_DEVID:      return "GeForce RTX 3090 (GA102)";
    default:                        return "Unknown NVIDIA Ampere device";
    }
}

#endif /* RTX30_IDS_H */

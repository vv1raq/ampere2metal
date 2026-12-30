#ifndef RTX30_IDS_H
#define RTX30_IDS_H

#include <stdint.h>

#define NVIDIA_PCI_VENDOR_ID 0x10deu

/*
 * Known RTX 30xx (GA10x) PCI device IDs (seed list).
 * Must be verified per board/subsystem. Not exhaustive.
 */
#define RTX_3060_GA106_DEVID      0x2503u /* GA106 */
#define RTX_3060_LITE_GA106_DEVID 0x2504u /* GA106 Lite (confirmed local target) */
#define RTX_3060TI_GA104_DEVID    0x2486u /* GA104 */
#define RTX_3070_GA104_DEVID      0x2484u /* GA104 */
#define RTX_3070TI_GA104_DEVID    0x2482u /* GA104 */
#define RTX_3080_GA102_DEVID      0x2206u /* GA102 */
#define RTX_3080TI_GA102_DEVID    0x2208u /* GA102 */
#define RTX_3090_GA102_DEVID      0x2204u /* GA102 */

static inline const char *rtx30_device_name(uint16_t device_id) {
    switch (device_id) {
    case RTX_3060_GA106_DEVID:      return "NVIDIA GeForce RTX 3060 (GA106)";
    case RTX_3060_LITE_GA106_DEVID: return "NVIDIA GeForce RTX 3060 Lite (GA106)";
    case RTX_3060TI_GA104_DEVID:    return "NVIDIA GeForce RTX 3060 Ti (GA104)";
    case RTX_3070_GA104_DEVID:      return "NVIDIA GeForce RTX 3070 (GA104)";
    case RTX_3070TI_GA104_DEVID:    return "NVIDIA GeForce RTX 3070 Ti (GA104)";
    case RTX_3080_GA102_DEVID:      return "NVIDIA GeForce RTX 3080 (GA102)";
    case RTX_3080TI_GA102_DEVID:    return "NVIDIA GeForce RTX 3080 Ti (GA102)";
    case RTX_3090_GA102_DEVID:      return "NVIDIA GeForce RTX 3090 (GA102)";
    default:                        return "NVIDIA GeForce RTX 30xx (unknown GA10x)";
    }
}

static inline int rtx30_is_known_device(uint16_t vendor_id, uint16_t device_id) {
    if (vendor_id != NVIDIA_PCI_VENDOR_ID) {
        return 0;
    }
    switch (device_id) {
    case RTX_3060_GA106_DEVID:
    case RTX_3060_LITE_GA106_DEVID:
    case RTX_3060TI_GA104_DEVID:
    case RTX_3070_GA104_DEVID:
    case RTX_3070TI_GA104_DEVID:
    case RTX_3080_GA102_DEVID:
    case RTX_3080TI_GA102_DEVID:
    case RTX_3090_GA102_DEVID:
        return 1;
    default:
        return 0;
    }
}

#endif /* RTX30_IDS_H */

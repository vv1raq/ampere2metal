#ifndef RTX30_USER_CLIENT_SHARED_H
#define RTX30_USER_CLIENT_SHARED_H

/* Kernel <-> user ABI. Every operation is read-only. */
#include <stdint.h>

#define RTX30_DRIVER_NAME     "RTX30MetalDriver"
#define RTX30_DRIVER_VERSION  "0.4.0"
#define RTX30_ABI_VERSION     4u
#define RTX30_MAX_BARS        6
#define RTX30_VBIOS_CHUNK     1024u

enum RTX30UserClientMethod {
    kRTX30UCGetStatus = 0,   /* out: RTX30DriverStatus */
    kRTX30UCGetDeviceInfo,   /* out: RTX30DeviceInfo */
    kRTX30UCGetBarInfo,      /* scalar in: index; out: RTX30BarInfo */
    kRTX30UCReadReg32,       /* in/out: RTX30RegValue */
    kRTX30UCReadPciConfig32, /* in/out: RTX30RegValue */
    kRTX30UCGetChipInfo,     /* out: RTX30ChipInfo */
    kRTX30UCReadVbios,       /* scalar in: offset; out: RTX30VbiosChunk */
    kRTX30UCMethodCount
};

typedef struct {
    uint32_t abi_version;
    uint32_t num_clients;
    uint64_t bar0_length;
    char     version[16];
} RTX30DriverStatus;

typedef struct {
    uint16_t vendor_id, device_id;
    uint16_t subsystem_vendor_id, subsystem_device_id;
    uint8_t  revision_id, bus, device, function;
    char     name[64];
} RTX30DeviceInfo;

typedef struct {
    uint32_t index;
    uint32_t present;
    uint64_t base;
    uint64_t size;
} RTX30BarInfo;

typedef struct {
    uint32_t offset;
    uint32_t value;
} RTX30RegValue;

typedef struct {
    uint32_t boot0, chipset, revision;
    uint32_t vbios_size;      /* 0 if PROM was not readable */
    uint32_t vbios_images;
    uint32_t reserved;
    uint64_t vram_bytes;      /* 0 if unavailable */
    uint64_t ptimer_ns;       /* 0 if unavailable */
    char     chip_name[8];
} RTX30ChipInfo;

typedef struct {
    uint32_t offset;
    uint32_t length;          /* valid bytes in data */
    uint32_t total;
    uint32_t reserved;
    uint8_t  data[RTX30_VBIOS_CHUNK];
} RTX30VbiosChunk;

#endif

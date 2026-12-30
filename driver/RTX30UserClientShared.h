#ifndef RTX30_USER_CLIENT_SHARED_H
#define RTX30_USER_CLIENT_SHARED_H

/*
 * Shared ABI between RTX30MetalDriver (kernel) and user-space clients.
 *
 * SAFETY: this interface exposes READ-ONLY operations only. No MMIO writes,
 * no firmware loading, no command submission, no DMA.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RTX30_DRIVER_NAME          "RTX30MetalDriver"
#define RTX30_USER_CLIENT_CLASS    "RTX30MetalUserClient"
#define RTX30_DRIVER_VERSION       "0.3.0"
#define RTX30_DRIVER_VERSION_MAJOR 0
#define RTX30_DRIVER_VERSION_MINOR 3
#define RTX30_DRIVER_VERSION_PATCH 0

/* Maximum number of BARs reported (PCI standard). */
#define RTX30_MAX_BARS 6

/* Status / error codes returned by external methods. */
enum RTX30StatusCode {
    kRTX30StatusOk                  = 0,
    kRTX30StatusError              = -1,
    kRTX30StatusNotReady           = -2,
    kRTX30StatusBadArgument        = -3,
    kRTX30StatusRegisterNotAllowed = -4,
    kRTX30StatusOutOfRange         = -5,
    kRTX30StatusNoDevice           = -6,
    kRTX30StatusMmioUnavailable    = -7,
    kRTX30StatusUnsupported        = -8,
};

/* External method selectors (IOUserClient::externalMethod dispatch). */
enum RTX30UserClientMethod {
    kRTX30UCMethodGetDriverVersion = 0,
    kRTX30UCMethodGetDeviceInfo    = 1,
    kRTX30UCMethodGetBarInfo       = 2,
    kRTX30UCMethodReadReg32        = 3,
    kRTX30UCMethodGetStatus        = 4,
    kRTX30UCMethodReadPciConfig32  = 5,
    kRTX30UCMethodGetInterruptStatus = 6,
    kRTX30UCMethodAllocDmaBuffer   = 7,
    kRTX30UCMethodFreeDmaBuffer    = 8,
    /* Write-gated method (only available when driver is compiled with RTX30_ENABLE_MMIO_WRITE). */
    kRTX30UCMethodWriteReg32       = 9,
    kRTX30UCMethodCount
};

/* Device info returned to user space (read-only PCI identity). */
typedef struct RTX30DeviceInfo {
    uint16_t vendor_id;
    uint16_t device_id;
    uint16_t subsystem_vendor_id;
    uint16_t subsystem_device_id;
    uint8_t  revision_id;
    uint8_t  bus;
    uint8_t  device;
    uint8_t  function;
    uint32_t bar_count;
    uint64_t vram_bar_size; /* best-effort: size of largest BAR, bytes */
    char     name[64];
} RTX30DeviceInfo;

/* Single BAR descriptor. */
typedef struct RTX30BarInfo {
    uint8_t  index;
    uint8_t  is_io;
    uint8_t  is_64bit;
    uint8_t  reserved;
    uint64_t base;
    uint64_t size;
} RTX30BarInfo;

/* Driver status snapshot. */
typedef struct RTX30DriverStatus {
    uint32_t attached;       /* 1 if PCI device is attached */
    uint32_t bar0_mapped;    /* 1 if BAR0 is mapped read-only */
    uint32_t pci_open;       /* 1 if provider is opened */
    uint32_t num_clients;    /* active user clients */
    uint64_t bar0_length;    /* mapped BAR0 length, bytes */
    uint32_t interrupts_enabled; /* 1 if interrupt handler registered */
    uint32_t mmio_write_enabled; /* 1 if driver was compiled with write support */
    uint32_t dma_buffer_count;   /* active DMA buffers */
    uint32_t reserved0;
    char     version[16];
} RTX30DriverStatus;

/*
 * ReadReg32 request/response.
 * Input:  offset (byte offset into BAR0, must be 4-byte aligned and allowlisted)
 * Output: value
 */
typedef struct RTX30ReadReg32In {
    uint32_t offset;
} RTX30ReadReg32In;

typedef struct RTX30ReadReg32Out {
    uint32_t offset;
    uint32_t value;
} RTX30ReadReg32Out;

/*
 * ReadPciConfig32 request/response.
 * Input:  offset (byte offset into PCI config space, must be 4-byte aligned, < 256)
 * Output: value
 */
typedef struct RTX30ReadPciConfig32In {
    uint32_t offset;
} RTX30ReadPciConfig32In;

typedef struct RTX30ReadPciConfig32Out {
    uint32_t offset;
    uint32_t value;
} RTX30ReadPciConfig32Out;

typedef struct RTX30WriteReg32In {
    uint32_t offset;
    uint32_t value;
} RTX30WriteReg32In;

typedef struct RTX30WriteReg32Out {
    uint32_t offset;
    uint32_t value; /* value written (echo) */
} RTX30WriteReg32Out;

typedef struct RTX30InterruptStatus {
    uint32_t enabled;
    uint32_t interrupt_count;
    uint32_t last_vector;
    uint32_t reserved;
} RTX30InterruptStatus;

typedef struct RTX30AllocDmaBufferIn {
    uint32_t size;
    uint32_t options; /* reserved, must be 0 */
} RTX30AllocDmaBufferIn;

typedef struct RTX30DmaBufferInfo {
    uint64_t dma_address; /* IOVA/physical as seen by driver (best-effort) */
    uint64_t size;
    uint32_t buffer_id;
    uint32_t reserved;
} RTX30DmaBufferInfo;

typedef struct RTX30FreeDmaBufferIn {
    uint32_t buffer_id;
    uint32_t reserved;
} RTX30FreeDmaBufferIn;

#ifdef __cplusplus
}
#endif

#endif /* RTX30_USER_CLIENT_SHARED_H */

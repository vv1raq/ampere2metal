#include "RTX30MetalDriver.hpp"
#include "rtx30_ids.h"

#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>

#define super IOService
OSDefineMetaClassAndStructors(RTX30MetalDriver, IOService);

#define LOG(fmt, ...) IOLog("RTX30MetalDriver: " fmt "\n", ##__VA_ARGS__)

static IOReturn toIOReturn(int rc)
{
    switch (rc) {
    case RTX30_OK:            return kIOReturnSuccess;
    case RTX30_E_ARG:
    case RTX30_E_RANGE:       return kIOReturnBadArgument;
    case RTX30_E_DENIED:      return kIOReturnNotPermitted;
    case RTX30_E_UNSUPPORTED: return kIOReturnUnsupported;
    case RTX30_E_NO_VBIOS:    return kIOReturnNotFound;
    default:                  return kIOReturnIOError;
    }
}

bool RTX30MetalDriver::init(OSDictionary *dictionary)
{
    if (!super::init(dictionary))
        return false;
    fPCI = nullptr;
    fBAR0 = nullptr;
    fNumClients = 0;
    fLock = IOLockAlloc();
    return fLock != nullptr;
}

void RTX30MetalDriver::free(void)
{
    if (fLock) {
        IOLockFree(fLock);
        fLock = nullptr;
    }
    super::free();
}

uint32_t RTX30MetalDriver::mmioRead(void *ctx, uint32_t offset)
{
    auto *self = static_cast<RTX30MetalDriver *>(ctx);
    auto *base = reinterpret_cast<volatile const uint8_t *>(self->fBAR0->getVirtualAddress());
    return OSReadLittleInt32(base, offset);
}

bool RTX30MetalDriver::attach_hardware(void)
{
    uint16_t vendor = fPCI->configRead16(kIOPCIConfigVendorID);
    uint16_t device = fPCI->configRead16(kIOPCIConfigDeviceID);
    if (vendor != NVIDIA_PCI_VENDOR_ID || !rtx30_device_name(device)) {
        LOG("unsupported device %04x:%04x", vendor, device);
        return false;
    }
    /* Read-only policy: never enable memory decoding ourselves. */
    if (!(fPCI->configRead16(kIOPCIConfigCommand) & kIOPCICommandMemorySpace)) {
        LOG("memory space is disabled; refusing to touch BAR0");
        return false;
    }
    fBAR0 = fPCI->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0,
                                              kIOMapReadOnly | kIOMapInhibitCache);
    if (!fBAR0) {
        LOG("BAR0 map failed");
        return false;
    }
    fIO.read32 = &RTX30MetalDriver::mmioRead;
    fIO.ctx = this;
    fIO.length = fBAR0->getLength();

    int rc = rtx30_identify(&fIO, &fChip);
    if (rc != RTX30_OK) {
        LOG("chip identification failed (%d)", rc);
        return false;
    }
    LOG("%s: %s rev %02x, BOOT_0=%08x", rtx30_device_name(device),
        rtx30_chipset_name(fChip.chipset), fChip.revision, fChip.boot0);

    if (rtx30_vbios_locate(&fIO, &fVbios) == RTX30_OK) {
        LOG("VBIOS at PROM+0x%x, %u bytes, %u images",
            fVbios.prom_offset, fVbios.size, fVbios.image_count);
    } else {
        bzero(&fVbios, sizeof(fVbios));
        LOG("VBIOS not readable from PROM (ROM shadow may be active)");
    }
    return true;
}

void RTX30MetalDriver::release_hardware(void)
{
    IOLockLock(fLock);
    OSSafeReleaseNULL(fBAR0);
    if (fPCI) {
        fPCI->close(this);
        OSSafeReleaseNULL(fPCI);
    }
    IOLockUnlock(fLock);
}

bool RTX30MetalDriver::start(IOService *provider)
{
    if (!super::start(provider))
        return false;

    fPCI = OSDynamicCast(IOPCIDevice, provider);
    if (fPCI) {
        fPCI->retain();
        if (!fPCI->open(this))
            OSSafeReleaseNULL(fPCI);
    }
    if (!fPCI || !attach_hardware()) {
        release_hardware();
        super::stop(provider);
        return false;
    }
    registerService();
    return true;
}

void RTX30MetalDriver::stop(IOService *provider)
{
    release_hardware();
    super::stop(provider);
}

void RTX30MetalDriver::clientOpened(void) { OSIncrementAtomic(&fNumClients); }
void RTX30MetalDriver::clientClosed(void) { OSDecrementAtomic(&fNumClients); }

void RTX30MetalDriver::fillStatus(RTX30DriverStatus *out)
{
    bzero(out, sizeof(*out));
    out->abi_version = RTX30_ABI_VERSION;
    out->num_clients = static_cast<uint32_t>(fNumClients);
    strlcpy(out->version, RTX30_DRIVER_VERSION, sizeof(out->version));
    IOLockLock(fLock);
    out->bar0_length = fBAR0 ? fBAR0->getLength() : 0;
    IOLockUnlock(fLock);
}

/* Every hardware accessor runs under fLock and checks that we are still attached. */
#define WITH_HARDWARE(expr)                          \
    IOReturn ret = kIOReturnNotAttached;             \
    IOLockLock(fLock);                               \
    if (fPCI && fBAR0) { expr; }                     \
    IOLockUnlock(fLock);                             \
    return ret

IOReturn RTX30MetalDriver::fillDeviceInfo(RTX30DeviceInfo *out)
{
    bzero(out, sizeof(*out));
    WITH_HARDWARE({
        out->vendor_id = fPCI->configRead16(kIOPCIConfigVendorID);
        out->device_id = fPCI->configRead16(kIOPCIConfigDeviceID);
        out->subsystem_vendor_id = fPCI->configRead16(kIOPCIConfigSubSystemVendorID);
        out->subsystem_device_id = fPCI->configRead16(kIOPCIConfigSubSystemID);
        out->revision_id = fPCI->configRead8(kIOPCIConfigRevisionID);
        out->bus = fPCI->getBusNumber();
        out->device = fPCI->getDeviceNumber();
        out->function = fPCI->getFunctionNumber();
        const char *name = rtx30_device_name(out->device_id);
        strlcpy(out->name, name ? name : "unknown", sizeof(out->name));
        ret = kIOReturnSuccess;
    });
}

IOReturn RTX30MetalDriver::fillBarInfo(uint32_t index, RTX30BarInfo *out)
{
    bzero(out, sizeof(*out));
    if (index >= RTX30_MAX_BARS)
        return kIOReturnBadArgument;
    out->index = index;
    WITH_HARDWARE({
        /* Look up by config register: memory-index order is not BAR order. */
        IODeviceMemory *mem = fPCI->getDeviceMemoryWithRegister(
            static_cast<UInt8>(kIOPCIConfigBaseAddress0 + index * 4));
        if (mem) {
            out->present = 1;
            out->base = mem->getPhysicalAddress();
            out->size = mem->getLength();
        }
        ret = kIOReturnSuccess;
    });
}

IOReturn RTX30MetalDriver::fillChipInfo(RTX30ChipInfo *out)
{
    bzero(out, sizeof(*out));
    WITH_HARDWARE({
        out->boot0 = fChip.boot0;
        out->chipset = fChip.chipset;
        out->revision = fChip.revision;
        out->vbios_size = fVbios.size;
        out->vbios_images = fVbios.image_count;
        uint64_t value = 0;
        if (rtx30_read_vram_bytes(&fIO, &value) == RTX30_OK)
            out->vram_bytes = value;
        if (rtx30_read_ptimer(&fIO, &value) == RTX30_OK)
            out->ptimer_ns = value;
        strlcpy(out->chip_name, rtx30_chipset_name(fChip.chipset), sizeof(out->chip_name));
        ret = kIOReturnSuccess;
    });
}

IOReturn RTX30MetalDriver::readReg(RTX30RegValue *reg)
{
    WITH_HARDWARE(ret = toIOReturn(rtx30_read_reg(&fIO, reg->offset, &reg->value)));
}

IOReturn RTX30MetalDriver::readConfig(RTX30RegValue *reg)
{
    if ((reg->offset & 3u) || reg->offset > 0xFCu)
        return kIOReturnBadArgument;
    WITH_HARDWARE({
        reg->value = fPCI->configRead32(static_cast<UInt8>(reg->offset));
        ret = kIOReturnSuccess;
    });
}

IOReturn RTX30MetalDriver::readVbios(uint64_t offset, RTX30VbiosChunk *out)
{
    bzero(out, sizeof(*out));
    WITH_HARDWARE({
        if (!fVbios.size) {
            ret = kIOReturnNotFound;
        } else if (offset >= fVbios.size || (offset & 3u)) {
            ret = kIOReturnBadArgument;
        } else {
            out->offset = static_cast<uint32_t>(offset);
            out->total = fVbios.size;
            out->length = fVbios.size - out->offset;
            if (out->length > RTX30_VBIOS_CHUNK)
                out->length = RTX30_VBIOS_CHUNK;
            ret = toIOReturn(rtx30_vbios_read(&fIO, &fVbios, out->offset,
                                              out->data, out->length));
        }
    });
}

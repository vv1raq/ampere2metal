#include "RTX30MetalDriver.hpp"
#include "rtx30_ids.h"

#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>
#include <pexpert/pexpert.h>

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
    case RTX30_E_TIMEOUT:     return kIOReturnTimeout;
    case RTX30_E_NOMEM:       return kIOReturnNoMemory;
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
    fWriteEnabled = false;
    fGfwReady = false;
    fSavedCommand = 0;
    fVramSize = 0;
    fNextDmaHandle = 1;
    bzero(&fHeap, sizeof(fHeap));
    bzero(fDma, sizeof(fDma));
    bzero(&fIO, sizeof(fIO));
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

void RTX30MetalDriver::mmioWrite(void *ctx, uint32_t offset, uint32_t value)
{
    auto *self = static_cast<RTX30MetalDriver *>(ctx);
    auto *base = reinterpret_cast<volatile uint8_t *>(self->fBAR0->getVirtualAddress());
    OSWriteLittleInt32(base, offset, value);
    OSSynchronizeIO();
}

void RTX30MetalDriver::sleepMs(void *, uint32_t ms) { IOSleep(ms); }

bool RTX30MetalDriver::attach_hardware(void)
{
    uint16_t vendor = fPCI->configRead16(kIOPCIConfigVendorID);
    uint16_t device = fPCI->configRead16(kIOPCIConfigDeviceID);
    if (vendor != NVIDIA_PCI_VENDOR_ID || !rtx30_device_name(device)) {
        LOG("unsupported device %04x:%04x", vendor, device);
        return false;
    }
    uint32_t arg = 0;
    fWriteEnabled = PE_parse_boot_argn("rtx30_write", &arg, sizeof(arg)) && arg == 1;

    fSavedCommand = fPCI->configRead16(kIOPCIConfigCommand);
    if (fWriteEnabled) {
        fPCI->setMemoryEnable(true);
        fPCI->setBusLeadEnable(true);
    } else if (!(fSavedCommand & kIOPCICommandMemorySpace)) {
        LOG("memory space is disabled; read-only mode will not enable it");
        return false;
    }
    fBAR0 = fPCI->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0,
        kIOMapInhibitCache | (fWriteEnabled ? 0 : kIOMapReadOnly));
    if (!fBAR0) {
        LOG("BAR0 map failed");
        return false;
    }
    fIO.read32 = &RTX30MetalDriver::mmioRead;
    fIO.ctx = this;
    fIO.length = fBAR0->getLength();
    fIO.write32 = fWriteEnabled ? &RTX30MetalDriver::mmioWrite : nullptr;
    fIO.sleep_ms = &RTX30MetalDriver::sleepMs;

    int rc = rtx30_identify(&fIO, &fChip);
    if (rc != RTX30_OK) {
        LOG("chip identification failed (%d)", rc);
        return false;
    }
    LOG("%s: %s rev %02x, BOOT_0=%08x", rtx30_device_name(device),
        rtx30_chipset_name(fChip.chipset), fChip.revision, fChip.boot0);

    fGfwReady = rtx30_wait_gfw(&fIO, 4000) == RTX30_OK;
    if (!fGfwReady)
        LOG("GFW boot did not complete; VRAM is unavailable");
    if (fGfwReady && rtx30_read_vram_bytes(&fIO, &fVramSize) == RTX30_OK) {
        /* Keep clear of the console at the bottom and firmware regions at the top. */
        const uint64_t low = 256ull << 20, high = 512ull << 20;
        if (fVramSize > low + high)
            rtx30_heap_init(&fHeap, low, fVramSize - low - high);
    }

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
    for (int i = 0; i < RTX30_MAX_DMA; i++)
        releaseDma(&fDma[i]);
    fHeap.count = 0;
    OSSafeReleaseNULL(fBAR0);
    if (fPCI) {
        if (fWriteEnabled)
            fPCI->configWrite16(kIOPCIConfigCommand, fSavedCommand);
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

void RTX30MetalDriver::clientClosed(const void *owner)
{
    IOLockLock(fLock);
    rtx30_heap_free_owner(&fHeap, owner);
    for (int i = 0; i < RTX30_MAX_DMA; i++)
        if (fDma[i].owner == owner)
            releaseDma(&fDma[i]);
    IOLockUnlock(fLock);
    OSDecrementAtomic(&fNumClients);
}

void RTX30MetalDriver::fillStatus(RTX30DriverStatus *out)
{
    bzero(out, sizeof(*out));
    out->abi_version = RTX30_ABI_VERSION;
    out->num_clients = static_cast<uint32_t>(fNumClients);
    strlcpy(out->version, RTX30_DRIVER_VERSION, sizeof(out->version));
    IOLockLock(fLock);
    out->bar0_length = fBAR0 ? fBAR0->getLength() : 0;
    out->write_enabled = fWriteEnabled;
    out->gfw_ready = fGfwReady;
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
    /* Read-only mode exposes only the allowlist. */
    WITH_HARDWARE(ret = toIOReturn(fWriteEnabled
        ? rtx30_mmio_read(&fIO, reg->offset, &reg->value)
        : rtx30_read_reg(&fIO, reg->offset, &reg->value)));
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

IOReturn RTX30MetalDriver::writeReg(const RTX30RegValue *reg)
{
    WITH_HARDWARE(ret = toIOReturn(rtx30_mmio_write(&fIO, reg->offset, reg->value)));
}

IOReturn RTX30MetalDriver::vramAlloc(uint64_t size, const void *owner, uint64_t *address)
{
    WITH_HARDWARE(ret = !fWriteEnabled ? kIOReturnNotPermitted
                      : toIOReturn(rtx30_heap_alloc(&fHeap, size, owner, address)));
}

IOReturn RTX30MetalDriver::vramFree(uint64_t address, const void *owner)
{
    WITH_HARDWARE(ret = toIOReturn(rtx30_heap_free(&fHeap, address, owner)));
}

IOReturn RTX30MetalDriver::vramCopy(RTX30VramChunk *chunk, const void *owner, bool toVram)
{
    if (chunk->length > RTX30_VRAM_CHUNK)
        return kIOReturnBadArgument;
    WITH_HARDWARE({
        const rtx30_block *block = rtx30_heap_find(&fHeap, chunk->address, owner);
        if (!block || chunk->offset > block->size || chunk->length > block->size - chunk->offset)
            ret = kIOReturnBadArgument;
        else
            ret = toIOReturn(rtx30_vram_copy(&fIO, fVramSize, block->addr + chunk->offset,
                                             chunk->data, chunk->length, toVram));
    });
}

RTX30Dma *RTX30MetalDriver::findDma(uint64_t handle, const void *owner)
{
    for (int i = 0; i < RTX30_MAX_DMA; i++)
        if (fDma[i].memory && fDma[i].handle == handle && fDma[i].owner == owner)
            return &fDma[i];
    return nullptr;
}

void RTX30MetalDriver::releaseDma(RTX30Dma *dma)
{
    if (dma->command) {
        dma->command->clearMemoryDescriptor();
        dma->command->release();
    }
    OSSafeReleaseNULL(dma->memory);
    bzero(dma, sizeof(*dma));
}

IOReturn RTX30MetalDriver::dmaAlloc(uint64_t size, const void *owner,
                                    uint64_t *handle, uint64_t *busAddress)
{
    if (!size || size > (4ull << 20))
        return kIOReturnBadArgument;
    size = (size + PAGE_SIZE - 1) & ~static_cast<uint64_t>(PAGE_SIZE - 1);
    WITH_HARDWARE({
        RTX30Dma *slot = nullptr;
        for (int i = 0; i < RTX30_MAX_DMA && !slot; i++)
            if (!fDma[i].memory)
                slot = &fDma[i];
        ret = !fWriteEnabled ? kIOReturnNotPermitted : kIOReturnNoResources;
        if (fWriteEnabled && slot) {
            ret = kIOReturnNoMemory;
            slot->memory = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
                kIODirectionInOut | kIOMemoryPhysicallyContiguous | kIOMemoryKernelUserShared,
                size, 0x00007FFFFFFFF000ull);
            slot->command = IODMACommand::withSpecification(kIODMACommandOutputHost64, 47, 0,
                IODMACommand::kMapped, 0, 1);
            if (slot->memory && slot->command) {
                bzero(slot->memory->getBytesNoCopy(), size);
                ret = slot->command->setMemoryDescriptor(slot->memory);
                IODMACommand::Segment64 segment = {};
                UInt64 position = 0;
                UInt32 count = 1;
                if (ret == kIOReturnSuccess)
                    ret = slot->command->gen64IOVMSegments(&position, &segment, &count);
                if (ret == kIOReturnSuccess && (count != 1 || segment.fLength < size))
                    ret = kIOReturnDMAError;
                if (ret == kIOReturnSuccess) {
                    slot->owner = owner;
                    slot->handle = fNextDmaHandle++;
                    slot->busAddress = segment.fIOVMAddr;
                    *handle = slot->handle;
                    *busAddress = slot->busAddress;
                }
            }
            if (ret != kIOReturnSuccess)
                releaseDma(slot);
        }
    });
}

IOReturn RTX30MetalDriver::dmaFree(uint64_t handle, const void *owner)
{
    WITH_HARDWARE({
        RTX30Dma *dma = findDma(handle, owner);
        if (dma)
            releaseDma(dma);
        ret = dma ? kIOReturnSuccess : kIOReturnBadArgument;
    });
}

/* Returns a retained descriptor for IOConnectMapMemory. */
IOMemoryDescriptor *RTX30MetalDriver::dmaCopyDescriptor(uint64_t handle, const void *owner)
{
    IOMemoryDescriptor *result = nullptr;
    IOLockLock(fLock);
    RTX30Dma *dma = findDma(handle, owner);
    if (dma) {
        result = dma->memory;
        result->retain();
    }
    IOLockUnlock(fLock);
    return result;
}

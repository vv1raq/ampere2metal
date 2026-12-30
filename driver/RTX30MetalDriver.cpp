#include "RTX30MetalDriver.hpp"
#include "RTX30MetalUserClient.hpp"
#include "rtx30_ids.h"
#include "rtx30_regs.h"

#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>
#include <string.h>

OSDefineMetaClassAndStructors(RTX30MetalDriver, IOService);

bool RTX30MetalDriver::init(OSDictionary *dictionary) {
    if (!IOService::init(dictionary)) {
        return false;
    }
    fPCIDevice = nullptr;
    fBAR0Map = nullptr;
    fNumClients = 0;
    IOLog("RTX30MetalDriver: init\n");
    return true;
}

void RTX30MetalDriver::free(void) {
    IOLog("RTX30MetalDriver: free\n");
    IOService::free();
}

IOService *RTX30MetalDriver::probe(IOService *provider, SInt32 *score) {
    IOService *res = IOService::probe(provider, score);
    if (!res) {
        return nullptr;
    }

    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci) {
        return nullptr;
    }

    UInt16 vendor = pci->configRead16(kIOPCIConfigVendorID);
    UInt16 device = pci->configRead16(kIOPCIConfigDeviceID);
    if (vendor != NVIDIA_PCI_VENDOR_ID) {
        return nullptr;
    }

    IOLog("RTX30MetalDriver: probe matched NVIDIA device 0x%04x (%s)\n",
          device, rtx30_device_name(device));
    return res;
}

bool RTX30MetalDriver::start(IOService *provider) {
    if (!IOService::start(provider)) {
        return false;
    }

    /* Stage 1: attach PCI provider */
    fPCIDevice = OSDynamicCast(IOPCIDevice, provider);
    if (!fPCIDevice) {
        IOLog("RTX30MetalDriver: provider is not an IOPCIDevice\n");
        return false;
    }

    fPCIDevice->retain();
    if (!fPCIDevice->open(this)) {
        IOLog("RTX30MetalDriver: failed to open PCI device\n");
        fPCIDevice->release();
        fPCIDevice = nullptr;
        return false;
    }

    /* Stage 2: read-only PCI config identification */
    logDeviceInfo();

    /* Stage 3: map BAR0 read-only (for future allowlisted register reads) */
    if (!mapBAR0ReadOnly()) {
        IOLog("RTX30MetalDriver: BAR0 map failed (continuing without MMIO reads)\n");
        /* Non-fatal for this scaffold; we can still report PCI config/BAR metadata. */
    }

    /* Stage 4: allowlisted MMIO reads (only when BAR0 is mapped) */
    logEarlyRegistersReadOnly();

    /* Publish service for IOServiceOpen() from user space. */
    registerService();

    IOLog("RTX30MetalDriver: start complete (read-only probe + IOUserClient ready)\n");
    return true;
}

void RTX30MetalDriver::stop(IOService *provider) {
    IOLog("RTX30MetalDriver: stop\n");

    if (fBAR0Map) {
        fBAR0Map->release();
        fBAR0Map = nullptr;
    }

    if (fPCIDevice) {
        fPCIDevice->close(this);
        fPCIDevice->release();
        fPCIDevice = nullptr;
    }

    IOService::stop(provider);
}

IOReturn RTX30MetalDriver::newUserClient(task_t owningTask,
                                         void *securityID,
                                         UInt32 type,
                                         OSDictionary *properties,
                                         IOUserClient **handler) {
    (void)securityID;
    (void)properties;

    if (!handler) {
        return kIOReturnBadArgument;
    }
    *handler = nullptr;

    /* Only a single client type (0) is supported. */
    if (type != 0) {
        IOLog("RTX30MetalDriver: rejecting unknown user client type %u\n", (unsigned)type);
        return kIOReturnBadArgument;
    }

    RTX30MetalUserClient *client = OSTypeAlloc(RTX30MetalUserClient);
    if (!client) {
        return kIOReturnNoMemory;
    }

    if (!client->initWithTask(owningTask, securityID, type, properties)) {
        client->release();
        return kIOReturnBadArgument;
    }

    if (!client->attach(this)) {
        client->release();
        return kIOReturnUnsupported;
    }

    if (!client->start(this)) {
        client->detach(this);
        client->release();
        return kIOReturnUnsupported;
    }

    *handler = client;
    IOLog("RTX30MetalDriver: newUserClient created\n");
    return kIOReturnSuccess;
}

void RTX30MetalDriver::registerUserClient(RTX30MetalUserClient * /*client*/) {
    OSIncrementAtomic(&fNumClients);
    IOLog("RTX30MetalDriver: user client registered (count=%d)\n", (int)fNumClients);
}

void RTX30MetalDriver::unregisterUserClient(RTX30MetalUserClient * /*client*/) {
    if (fNumClients > 0) {
        OSDecrementAtomic(&fNumClients);
    }
    IOLog("RTX30MetalDriver: user client unregistered (count=%d)\n", (int)fNumClients);
}

void RTX30MetalDriver::logDeviceInfo(void) {
    if (!fPCIDevice) {
        return;
    }

    UInt16 vendor = fPCIDevice->configRead16(kIOPCIConfigVendorID);
    UInt16 device = fPCIDevice->configRead16(kIOPCIConfigDeviceID);
    UInt8 revision = fPCIDevice->configRead8(kIOPCIConfigRevisionID);

    IOLog("RTX30MetalDriver: vendor=0x%04x device=0x%04x revision=0x%02x name=%s\n",
          vendor, device, revision, rtx30_device_name(device));

    /* Log BARs (read-only metadata). */
    for (UInt8 bar = 0; bar < 6; bar++) {
        IODeviceMemory *mem = fPCIDevice->getDeviceMemoryWithIndex(bar);
        if (!mem) {
            continue;
        }

        IOPhysicalAddress addr = mem->getPhysicalAddress();
        IOPhysicalLength len = mem->getLength();
        IOLog("RTX30MetalDriver: BAR%u addr=0x%llx size=0x%llx\n",
              bar,
              static_cast<unsigned long long>(addr),
              static_cast<unsigned long long>(len));
    }
}

bool RTX30MetalDriver::mapBAR0ReadOnly(void) {
    if (!fPCIDevice) {
        return false;
    }

    /* BAR0 is index 0 on NVIDIA GPUs (main MMIO). */
    fBAR0Map = fPCIDevice->mapDeviceMemoryWithIndex(0, kIOMapReadOnly);
    if (!fBAR0Map) {
        IOLog("RTX30MetalDriver: failed to map BAR0 read-only\n");
        return false;
    }

    IOLog("RTX30MetalDriver: BAR0 mapped read-only (len=0x%llx)\n",
          static_cast<unsigned long long>(fBAR0Map->getLength()));
    return true;
}

UInt32 RTX30MetalDriver::readReg32AllowlistedInternal(UInt32 offset, bool *ok) {
    if (ok) {
        *ok = false;
    }

    if (!fBAR0Map) {
        return 0;
    }
    if (!rtx30_reg_read_allowed(offset)) {
        IOLog("RTX30MetalDriver: blocked read of non-allowlisted reg 0x%08x\n", offset);
        return 0;
    }

    IOByteCount len = fBAR0Map->getLength();
    if ((static_cast<IOByteCount>(offset) + sizeof(UInt32)) > len) {
        IOLog("RTX30MetalDriver: reg 0x%08x out of BAR0 bounds\n", offset);
        return 0;
    }

    volatile const UInt32 *base = reinterpret_cast<volatile const UInt32 *>(fBAR0Map->getVirtualAddress());
    UInt32 value = base[offset / sizeof(UInt32)];
    if (ok) {
        *ok = true;
    }
    return value;
}

IOReturn RTX30MetalDriver::readReg32Allowlisted(uint32_t offset, uint32_t *valueOut) {
    if (!valueOut) {
        return kIOReturnBadArgument;
    }
    *valueOut = 0;

    if (!fPCIDevice) {
        return kIOReturnNotAttached;
    }
    if (!fBAR0Map) {
        return kIOReturnNotReady;
    }
    if ((offset % 4) != 0) {
        return kIOReturnBadArgument;
    }
    if (!rtx30_reg_read_allowed(offset)) {
        return kIOReturnNotPermitted;
    }

    IOByteCount len = fBAR0Map->getLength();
    if ((static_cast<IOByteCount>(offset) + sizeof(UInt32)) > len) {
        return kIOReturnBadArgument;
    }

    volatile const UInt32 *base = reinterpret_cast<volatile const UInt32 *>(fBAR0Map->getVirtualAddress());
    *valueOut = base[offset / sizeof(UInt32)];
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::readPciConfig32(uint32_t offset, uint32_t *valueOut) {
    if (!valueOut) {
        return kIOReturnBadArgument;
    }
    *valueOut = 0;

    if (!fPCIDevice) {
        return kIOReturnNotAttached;
    }
    /* Read-only PCI config space access; align to 32-bit and keep within 256-byte window. */
    if ((offset % 4) != 0 || offset > 0xFC) {
        return kIOReturnBadArgument;
    }

    *valueOut = fPCIDevice->configRead32(static_cast<IOByteCount>(offset));
    return kIOReturnSuccess;
}

void RTX30MetalDriver::logEarlyRegistersReadOnly(void) {
    if (!fBAR0Map) {
        IOLog("RTX30MetalDriver: skipping MMIO reads (BAR0 not mapped)\n");
        return;
    }

    const UInt32 count = static_cast<UInt32>(sizeof(RTX30_EARLY_READ_ALLOWLIST) / sizeof(RTX30_EARLY_READ_ALLOWLIST[0]));
    for (UInt32 i = 0; i < count; i++) {
        UInt32 offset = RTX30_EARLY_READ_ALLOWLIST[i];
        bool ok = false;
        UInt32 value = readReg32AllowlistedInternal(offset, &ok);
        if (ok) {
            IOLog("RTX30MetalDriver: reg %-20s @0x%08x = 0x%08x\n",
                  rtx30_reg_name(offset), offset, value);
        } else {
            IOLog("RTX30MetalDriver: reg %-20s @0x%08x = <read failed>\n",
                  rtx30_reg_name(offset), offset);
        }
    }
}

IOReturn RTX30MetalDriver::fillDeviceInfo(RTX30DeviceInfo *out) {
    if (!out) {
        return kIOReturnBadArgument;
    }
    bzero(out, sizeof(*out));

    if (!fPCIDevice) {
        return kIOReturnNotAttached;
    }

    out->vendor_id = fPCIDevice->configRead16(kIOPCIConfigVendorID);
    out->device_id = fPCIDevice->configRead16(kIOPCIConfigDeviceID);
    out->subsystem_vendor_id = fPCIDevice->configRead16(kIOPCIConfigSubSystemVendorID);
    out->subsystem_device_id = fPCIDevice->configRead16(kIOPCIConfigSubSystemID);
    out->revision_id = fPCIDevice->configRead8(kIOPCIConfigRevisionID);

    /* Best-effort: bus/device/function are not exposed portably here. */
    out->bus = 0;
    out->device = 0;
    out->function = 0;

    const char *name = rtx30_device_name(out->device_id);
    if (name) {
        strncpy(out->name, name, sizeof(out->name) - 1);
        out->name[sizeof(out->name) - 1] = '\0';
    }

    uint32_t barCount = 0;
    uint64_t largest = 0;
    for (UInt8 bar = 0; bar < RTX30_MAX_BARS; bar++) {
        IODeviceMemory *mem = fPCIDevice->getDeviceMemoryWithIndex(bar);
        if (!mem) {
            continue;
        }
        barCount++;
        uint64_t len = static_cast<uint64_t>(mem->getLength());
        if (len > largest) {
            largest = len;
        }
    }
    out->bar_count = barCount;
    out->vram_bar_size = largest;

    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::fillBarInfo(uint8_t index, RTX30BarInfo *out) {
    if (!out) {
        return kIOReturnBadArgument;
    }
    bzero(out, sizeof(*out));
    out->index = index;

    if (!fPCIDevice) {
        return kIOReturnNotAttached;
    }
    if (index >= RTX30_MAX_BARS) {
        return kIOReturnBadArgument;
    }

    IODeviceMemory *mem = fPCIDevice->getDeviceMemoryWithIndex(index);
    if (!mem) {
        /* BAR not present: return success with zeroed size/base. */
        return kIOReturnSuccess;
    }

    out->base = static_cast<uint64_t>(mem->getPhysicalAddress());
    out->size = static_cast<uint64_t>(mem->getLength());
    out->is_io = 0;
    out->is_64bit = (out->size > 0xFFFFFFFFULL) ? 1 : 0;
    return kIOReturnSuccess;
}

void RTX30MetalDriver::fillStatus(RTX30DriverStatus *out) {
    if (!out) {
        return;
    }
    bzero(out, sizeof(*out));
    out->attached = (fPCIDevice != nullptr) ? 1 : 0;
    out->bar0_mapped = (fBAR0Map != nullptr) ? 1 : 0;
    out->pci_open = (fPCIDevice != nullptr) ? 1 : 0; /* best-effort; we close on stop */
    out->num_clients = (uint32_t)(fNumClients > 0 ? fNumClients : 0);
    out->bar0_length = fBAR0Map ? static_cast<uint64_t>(fBAR0Map->getLength()) : 0;
    strncpy(out->version, RTX30_DRIVER_VERSION, sizeof(out->version) - 1);
    out->version[sizeof(out->version) - 1] = '\0';
}

#include "RTX30MetalDriver.hpp"
#include "rtx30_ids.h"
#include "rtx30_regs.h"

#include <IOKit/IOLib.h>

OSDefineMetaClassAndStructors(RTX30MetalDriver, IOService);

bool RTX30MetalDriver::init(OSDictionary *dictionary) {
    if (!IOService::init(dictionary)) {
        return false;
    }
    fPCIDevice = nullptr;
    fBAR0Map = nullptr;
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

    /* Stages not implemented (intentionally): memory manager, GSP bootstrap,
     * command submission, compute/display init.
     */
    IOLog("RTX30MetalDriver: start complete (read-only probe scaffold)\n");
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

UInt32 RTX30MetalDriver::readReg32Allowlisted(UInt32 offset, bool *ok) {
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

    volatile UInt32 *base = reinterpret_cast<volatile UInt32 *>(fBAR0Map->getVirtualAddress());
    UInt32 value = base[offset / sizeof(UInt32)];
    if (ok) {
        *ok = true;
    }
    return value;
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
        UInt32 value = readReg32Allowlisted(offset, &ok);
        if (ok) {
            IOLog("RTX30MetalDriver: reg %-20s @0x%08x = 0x%08x\n",
                  rtx30_reg_name(offset), offset, value);
        } else {
            IOLog("RTX30MetalDriver: reg %-20s @0x%08x = <read failed>\n",
                  rtx30_reg_name(offset), offset);
        }
    }
}

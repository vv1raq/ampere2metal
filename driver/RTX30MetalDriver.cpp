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
    fBAR1 = nullptr;
    fBar1Size = 0;
    fBar1Mapped = false;
    fInterruptSource = nullptr;
    fInterruptIndex = 0;
    fMsixEnabled = false;
    fMsiEnabled = false;
    fMsixCapPtr = 0;
    fMsiCapPtr = 0;
    fNumClients = 0;
    fWriteEnabled = false;
    fGfwReady = false;
    fGspReady = false;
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
    /* Remember the original PCI command register so we can restore it on stop(). */
    fSavedCommand = fPCI->configRead16(kIOPCIConfigCommand);

    uint16_t vendor = fPCI->configRead16(kIOPCIConfigVendorID);
    uint16_t device = fPCI->configRead16(kIOPCIConfigDeviceID);
    if (vendor != NVIDIA_PCI_VENDOR_ID || !rtx30_device_name(device)) {
        LOG("unsupported device %04x:%04x", vendor, device);
        return false;
    }
    uint32_t arg = 0;
    fWriteEnabled = PE_parse_boot_argn("rtx30_write", &arg, sizeof(arg)) && arg == 1;

    /* Claim the device: enable memory space (BAR0 MMIO reachable) and bus
     * master (DMA) so the GPU is fully attached, regardless of rtx30_write. */
    uint16_t command = fSavedCommand | kIOPCICommandMemorySpace | kIOPCICommandBusMaster;
    if (command != fSavedCommand) {
        fPCI->configWrite16(kIOPCIConfigCommand, command);
        LOG("PCI command %04x -> %04x (memory space + bus master enabled)",
            fSavedCommand, command);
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

    /* Map BAR1 - the VRAM framebuffer aperture. Its size normally equals
     * the installed VRAM size and gives us direct byte access to video memory. */
    if (!mapBar1()) {
        LOG("BAR1 map failed; VRAM aperture will be unavailable");
    }

    /* Probe for MSI-X (preferred) or legacy MSI capability and enable it. */
    if (probeMsiX()) {
        enableMsiX();
    } else if (probeMsi()) {
        enableMsi();
    }

    return true;
}

void RTX30MetalDriver::release_hardware(void)
{
    IOLockLock(fLock);
    /* Disable interrupt delivery before tearing down mappings. */
    if (fInterruptSource) {
        fInterruptSource->disable();
        /* Remove from work loop if still attached. */
        IOWorkLoop *workLoop = getWorkLoop();
        if (workLoop)
            workLoop->removeEventSource(fInterruptSource);
        OSSafeReleaseNULL(fInterruptSource);
    }
    disableMsi();
    for (int i = 0; i < RTX30_MAX_DMA; i++)
        releaseDma(&fDma[i]);
    fHeap.count = 0;
    unmapBar1();
    OSSafeReleaseNULL(fBAR0);
    if (fPCI) {
        /* Give back the PCI command register exactly as we found it. */
        fPCI->configWrite16(kIOPCIConfigCommand, fSavedCommand);
        fPCI->close(this);
        OSSafeReleaseNULL(fPCI);
    }
    fMsixEnabled = false;
    fMsiEnabled = false;
    fMsixCapPtr = 0;
    fMsiCapPtr = 0;
    fGfwReady = false;
    fGspReady = false;
    IOLockUnlock(fLock);
}

bool RTX30MetalDriver::mapBar1(void)
{
    if (fBar1Mapped)
        return true;
    fBAR1 = fPCI->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress1,
        kIOMapInhibitCache | (fWriteEnabled ? 0 : kIOMapReadOnly));
    if (!fBAR1) {
        LOG("BAR1 map failed");
        return false;
    }
    fBar1Size = fBAR1->getLength();
    fBar1Mapped = true;
    LOG("BAR1 mapped: size=%llu bytes (VRAM aperture)", fBar1Size);
    return true;
}

void RTX30MetalDriver::unmapBar1(void)
{
    if (fBAR1) {
        OSSafeReleaseNULL(fBAR1);
        fBar1Size = 0;
        fBar1Mapped = false;
    }
}

IOReturn RTX30MetalDriver::readVramBar1(uint64_t offset, uint32_t *value)
{
    if (!value || !fBar1Mapped || !fBAR1)
        return kIOReturnNotAttached;
    if ((offset & 3u) || offset >= fBar1Size)
        return kIOReturnBadArgument;
    auto *base = reinterpret_cast<volatile const uint8_t *>(fBAR1->getVirtualAddress());
    *value = OSReadLittleInt32(base, static_cast<uint32_t>(offset));
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::writeVramBar1(uint64_t offset, uint32_t value)
{
    if (!fWriteEnabled || !fBar1Mapped || !fBAR1)
        return kIOReturnNotAttached;
    if ((offset & 3u) || offset >= fBar1Size)
        return kIOReturnBadArgument;
    auto *base = reinterpret_cast<volatile uint8_t *>(fBAR1->getVirtualAddress());
    OSWriteLittleInt32(base, static_cast<uint32_t>(offset), value);
    OSSynchronizeIO();
    return kIOReturnSuccess;
}

bool RTX30MetalDriver::dmaPrepareSegments(RTX30Dma *dma)
{
    UInt64 position = 0;
    UInt32 count = RTX30_MAX_DMA_SEGS;
    IOReturn ret = dma->command->gen64IOVMSegments(&position, dma->segments, &count);
    if (ret != kIOReturnSuccess || count == 0)
        return false;
    dma->segCount = static_cast<uint32_t>(count);
    dma->size = 0;
    for (uint32_t i = 0; i < count; i++)
        dma->size += dma->segments[i].fLength;
    return true;
}

IOReturn RTX30MetalDriver::dmaGetSegments(uint64_t handle, const void *owner,
                                          RTX30DmaSegmentList *list)
{
    if (!list)
        return kIOReturnBadArgument;
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    struct RTX30Dma *dma = findDma(handle, owner);
    IOReturn ret;
    if (!dma) {
        ret = kIOReturnBadArgument;
    } else {
        bzero(list, sizeof(*list));
        list->count = dma->segCount > RTX30_MAX_DMA_SEGS ? RTX30_MAX_DMA_SEGS : dma->segCount;
        for (uint32_t i = 0; i < list->count; i++) {
            list->segments[i].bus_address = dma->segments[i].fIOVMAddr;
            list->segments[i].length = dma->segments[i].fLength;
        }
        ret = kIOReturnSuccess;
    }
    IOLockUnlock(fLock);
    return ret;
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

    /* Register the MSI/MSI-X interrupt event source on our work loop. */
    fInterruptSource = IOInterruptEventSource::interruptEventSource(
        this, &RTX30MetalDriver::interruptHandler, this, fInterruptIndex);
    if (fInterruptSource) {
        IOWorkLoop *workLoop = getWorkLoop();
        if (workLoop) {
            workLoop->addEventSource(fInterruptSource);
            fInterruptSource->enable();
            LOG("interrupt event source registered (index=%d, msix=%d, msi=%d)",
                fInterruptIndex, fMsixEnabled, fMsiEnabled);
        } else {
            OSSafeReleaseNULL(fInterruptSource);
            LOG("no work loop available; interrupts disabled");
        }
    } else {
        LOG("failed to create interrupt event source");
    }

    return true;
}

void RTX30MetalDriver::stop(IOService *provider)
{
    release_hardware();
    super::stop(provider);
}

/* ------------------------------------------------------------------ */
/* MSI / MSI-X capability probing                                     */
/* ------------------------------------------------------------------ */

bool RTX30MetalDriver::probeMsiX(void)
{
    uint8_t capPtr = fPCI->configRead8(static_cast<UInt8>(KIOPCIConfigCapPtr));
    while (capPtr != 0) {
        uint8_t capId = fPCI->configRead8(capPtr);
        if (capId == PCI_CAP_ID_MSIX) {
            fMsixCapPtr = capPtr;
            uint16_t mc = fPCI->configRead16(capPtr + PCIX_MC_OFFSET);
            LOG("MSI-X capability at 0x%02x, table size=%u, enable=%d",
                capPtr, (mc & PCIX_MC_TABLE_SIZE_MASK) + 1u,
                (mc & PCIX_MC_MSIX_ENABLE) ? 1 : 0);
            return true;
        }
        capPtr = fPCI->configRead8(capPtr + 1u); /* next capability pointer */
    }
    LOG("no MSI-X capability found");
    return false;
}

bool RTX30MetalDriver::probeMsi(void)
{
    uint8_t capPtr = fPCI->configRead8(static_cast<UInt8>(KIOPCIConfigCapPtr));
    while (capPtr != 0) {
        uint8_t capId = fPCI->configRead8(capPtr);
        if (capId == PCI_CAP_ID_MSI) {
            fMsiCapPtr = capPtr;
            uint16_t mc = fPCI->configRead16(capPtr + PCI_MC_OFFSET);
            LOG("MSI capability at 0x%02x, 64-bit-capable=%d, enable=%d",
                capPtr, (mc & PCI_MC_64BIT_CAP) ? 1 : 0,
                (mc & PCI_MC_MSI_ENABLE) ? 1 : 0);
            return true;
        }
        capPtr = fPCI->configRead8(capPtr + 1u);
    }
    LOG("no MSI capability found");
    return false;
}

bool RTX30MetalDriver::enableMsiX(void)
{
    if (!fMsixCapPtr)
        return false;

    /* Read the MSI-X Table Offset/BAR to locate the table. */
    uint32_t tableInfo = fPCI->configRead32(fMsixCapPtr + PCIX_TABLE_OFFSET);
    uint8_t tableBar = static_cast<uint8_t>(tableInfo & PCIX_TABLE_BAR_MASK);
    uint32_t tableOffset = tableInfo & PCIX_TABLE_OFFSET_MASK;

    LOG("MSI-X table: BAR=%u offset=0x%x", tableBar, tableOffset);

    /* Enable MSI-X by setting the enable bit in Message Control. */
    uint16_t mc = fPCI->configRead16(fMsixCapPtr + PCIX_MC_OFFSET);
    mc |= PCIX_MC_MSIX_ENABLE;
    fPCI->configWrite16(fMsixCapPtr + PCIX_MC_OFFSET, mc);

    /* Verify the enable bit stuck. */
    mc = fPCI->configRead16(fMsixCapPtr + PCIX_MC_OFFSET);
    if (mc & PCIX_MC_MSIX_ENABLE) {
        fMsixEnabled = true;
        fInterruptIndex = 0;
        LOG("MSI-X enabled");
        return true;
    }

    LOG("MSI-X enable failed");
    return false;
}

bool RTX30MetalDriver::enableMsi(void)
{
    if (!fMsiCapPtr)
        return false;

    uint16_t mc = fPCI->configRead16(fMsiCapPtr + PCI_MC_OFFSET);
    mc |= PCI_MC_MSI_ENABLE;
    fPCI->configWrite16(fMsiCapPtr + PCI_MC_OFFSET, mc);

    mc = fPCI->configRead16(fMsiCapPtr + PCI_MC_OFFSET);
    if (mc & PCI_MC_MSI_ENABLE) {
        fMsiEnabled = true;
        fInterruptIndex = 0;
        LOG("MSI enabled");
        return true;
    }

    LOG("MSI enable failed");
    return false;
}

void RTX30MetalDriver::disableMsi(void)
{
    if (fMsixEnabled && fMsixCapPtr) {
        uint16_t mc = fPCI->configRead16(fMsixCapPtr + PCIX_MC_OFFSET);
        mc &= ~static_cast<uint16_t>(PCIX_MC_MSIX_ENABLE);
        fPCI->configWrite16(fMsixCapPtr + PCIX_MC_OFFSET, mc);
        fMsixEnabled = false;
        LOG("MSI-X disabled");
    } else if (fMsiEnabled && fMsiCapPtr) {
        uint16_t mc = fPCI->configRead16(fMsiCapPtr + PCI_MC_OFFSET);
        mc &= ~static_cast<uint16_t>(PCI_MC_MSI_ENABLE);
        fPCI->configWrite16(fMsiCapPtr + PCI_MC_OFFSET, mc);
        fMsiEnabled = false;
        LOG("MSI disabled");
    }
}

/* ------------------------------------------------------------------ */
/* Interrupt handling                                                 */
/* ------------------------------------------------------------------ */

void RTX30MetalDriver::interruptHandler(OSObject *owner, IOInterruptEventSource *sender, int intIndex)
{
    auto *self = static_cast<RTX30MetalDriver *>(owner);
    if (!self)
        return;
    self->handleInterrupt();
}

void RTX30MetalDriver::handleInterrupt(void)
{
    uint32_t intrStatus = 0;
    IOReturn ret;

    ret = readRegImpl(&intrStatus); /* direct PMC_INTR_0 read via BAR0 */
    if (ret != kIOReturnSuccess)
        return;

    if (intrStatus == 0 || intrStatus == 0xFFFFFFFFu)
        return; /* spurious or dead device */

    /* Acknowledge by writing back the status bits (W1C). */
    writeRegImpl(NV_PMC_INTR_0, intrStatus);

    fInterruptPmcStatus = intrStatus;

    IOLockLock(fLock);
    processPmcInterrupt(intrStatus);
    IOLockUnlock(fLock);

    LOG("interrupt: PMC_INTR_0=%08x", intrStatus);
}

void RTX30MetalDriver::processPmcInterrupt(uint32_t intrStatus)
{
    if (intrStatus & NV_PMC_INTR_0_PMC)
        LOG("interrupt: PMC");
    if (intrStatus & NV_PMC_INTR_0_PBUS)
        LOG("interrupt: PBUS");
    if (intrStatus & NV_PMC_INTR_0_POWER)
        LOG("interrupt: POWER");
    if (intrStatus & NV_PMC_INTR_0_TIMER)
        LOG("interrupt: TIMER");
    if (intrStatus & NV_PMC_INTR_0_GPIO)
        LOG("interrupt: GPIO");
    if (intrStatus & NV_PMC_INTR_0_PFAULT) {
        LOG("interrupt: PFAULT (page fault)");
        processFaultInterrupt();
    }
    if (intrStatus & NV_PMC_INTR_0_ENGINE) {
        LOG("interrupt: ENGINE");
        processEngineInterrupts();
    }
    if (intrStatus & NV_PMC_INTR_0_THERMAL)
        LOG("interrupt: THERMAL");
}

void RTX30MetalDriver::processFaultInterrupt(void)
{
    uint32_t faultStatus, faultAddr, faultType;
    if (rtx30_mmio_read(&fIO, NV_PFAULT_INTR_0, &faultStatus) != RTX30_OK)
        return;
    fInterruptFaultStatus = faultStatus;

    if (faultStatus & 1u) { /* pending fault */
        rtx30_mmio_read(&fIO, NV_PFAULT_ADDR_0, &faultAddr);
        rtx30_mmio_read(&fIO, NV_PFAULT_INTR_TYPE_0, &faultType);
        LOG("page fault: status=%08x addr=%08x type=%08x",
            faultStatus, faultAddr, faultType);
        /* Acknowledge the fault interrupt. */
        rtx30_mmio_write(&fIO, NV_PFAULT_INTR_0, faultStatus);
    }
}

void RTX30MetalDriver::processEngineInterrupts(void)
{
    uint32_t engineStatus;
    if (rtx30_mmio_read(&fIO, NV_ENGINE_INTR_0, &engineStatus) != RTX30_OK)
        return;
    fInterruptEngineStatus = engineStatus;

    if (engineStatus != 0 && engineStatus != 0xFFFFFFFFu) {
        LOG("engine interrupt: status=%08x", engineStatus);
        rtx30_mmio_write(&fIO, NV_ENGINE_INTR_0, engineStatus); /* W1C ack */
    }
}

/* ------------------------------------------------------------------ */
/* Interrupt info / enable / disable (user client)                    */
/* ------------------------------------------------------------------ */

IOReturn RTX30MetalDriver::fillInterruptInfo(RTX30InterruptInfo *out)
{
    if (!out)
        return kIOReturnBadArgument;
    bzero(out, sizeof(*out));
    out->msi_x_enabled = fMsixEnabled ? 1u : 0u;
    out->msi_enabled = fMsiEnabled ? 1u : 0u;
    out->interrupt_index = static_cast<uint32_t>(fInterruptIndex);
    out->pmc_intr_status = fInterruptPmcStatus;
    out->pmc_intr_enable = 0; /* not cached */
    out->fault_intr_status = fInterruptFaultStatus;
    out->engine_intr_status = fInterruptEngineStatus;
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::enableInterrupt(uint32_t mask)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret = toIOReturn(rtx30_mmio_write(&fIO, NV_PMC_INTR_EN_SET_0, mask));
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::disableInterrupt(uint32_t mask)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret = toIOReturn(rtx30_mmio_write(&fIO, NV_PMC_INTR_EN_CLR_0, mask));
    IOLockUnlock(fLock);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Low-level register helpers used by the interrupt path              */
/* ------------------------------------------------------------------ */

IOReturn RTX30MetalDriver::readRegImpl(uint32_t *value)
{
    if (!fBAR0 || !fPCI)
        return kIOReturnNotAttached;
    auto *base = reinterpret_cast<volatile const uint8_t *>(fBAR0->getVirtualAddress());
    *value = OSReadLittleInt32(base, NV_PMC_INTR_0);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::writeRegImpl(uint32_t offset, uint32_t value)
{
    if (!fBAR0 || !fPCI)
        return kIOReturnNotAttached;
    auto *base = reinterpret_cast<volatile uint8_t *>(fBAR0->getVirtualAddress());
    OSWriteLittleInt32(base, offset, value);
    OSSynchronizeIO();
    return kIOReturnSuccess;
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
    out->gsp_ready = fGspReady;
    IOLockUnlock(fLock);
}



IOReturn RTX30MetalDriver::fillDeviceInfo(RTX30DeviceInfo *out)
{
    bzero(out, sizeof(*out));
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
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
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::fillBarInfo(uint32_t index, RTX30BarInfo *out)
{
    bzero(out, sizeof(*out));
    if (index >= RTX30_MAX_BARS)
        return kIOReturnBadArgument;
    out->index = index;
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IODeviceMemory *mem = fPCI->getDeviceMemoryWithRegister(
        static_cast<UInt8>(kIOPCIConfigBaseAddress0 + index * 4));
    if (mem) {
        out->present = 1;
        out->base = mem->getPhysicalAddress();
        out->size = mem->getLength();
    }
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::fillChipInfo(RTX30ChipInfo *out)
{
    bzero(out, sizeof(*out));
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    out->boot0 = fChip.boot0;
    out->chipset = fChip.chipset;
    out->revision = fChip.revision;
    out->device_id = fPCI->configRead16(kIOPCIConfigDeviceID);
    out->vbios_size = fVbios.size;
    out->vbios_images = fVbios.image_count;
    uint64_t value = 0;
    if (rtx30_read_vram_bytes(&fIO, &value) == RTX30_OK)
        out->vram_bytes = value;
    if (rtx30_read_ptimer(&fIO, &value) == RTX30_OK)
        out->ptimer_ns = value;
    strlcpy(out->chip_name, rtx30_chipset_name(fChip.chipset), sizeof(out->chip_name));
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::readReg(RTX30RegValue *reg)
{
    /* Read-only mode exposes only the allowlist. */
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret = toIOReturn(fWriteEnabled
        ? rtx30_mmio_read(&fIO, reg->offset, &reg->value)
        : rtx30_read_reg(&fIO, reg->offset, &reg->value));
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::readConfig(RTX30RegValue *reg)
{
    if ((reg->offset & 3u) || reg->offset > 0xFCu)
        return kIOReturnBadArgument;
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    reg->value = fPCI->configRead32(static_cast<UInt8>(reg->offset));
    IOLockUnlock(fLock);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalDriver::readVbios(uint64_t offset, RTX30VbiosChunk *out)
{
    bzero(out, sizeof(*out));
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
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
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::writeReg(const RTX30RegValue *reg)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret = toIOReturn(rtx30_mmio_write(&fIO, reg->offset, reg->value));
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::vramAlloc(uint64_t size, const void *owner, uint64_t *address)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret = !fWriteEnabled ? kIOReturnNotPermitted
                      : toIOReturn(rtx30_heap_alloc(&fHeap, size, owner, address));
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::vramFree(uint64_t address, const void *owner)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret = toIOReturn(rtx30_heap_free(&fHeap, address, owner));
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::vramCopy(RTX30VramChunk *chunk, const void *owner, bool toVram)
{
    if (chunk->length > RTX30_VRAM_CHUNK)
        return kIOReturnBadArgument;
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    const rtx30_block *block = rtx30_heap_find(&fHeap, chunk->address, owner);
    if (!block || chunk->offset > block->size || chunk->length > block->size - chunk->offset)
        ret = kIOReturnBadArgument;
    else
        ret = toIOReturn(rtx30_vram_copy(&fIO, fVramSize, block->addr + chunk->offset,
                                         chunk->data, chunk->length, toVram));
    IOLockUnlock(fLock);
    return ret;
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
    if (!size || size > (64ull << 20))
        return kIOReturnBadArgument;
    size = (size + PAGE_SIZE - 1) & ~static_cast<uint64_t>(PAGE_SIZE - 1);
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    struct RTX30Dma *slot = nullptr;
    for (int i = 0; i < RTX30_MAX_DMA && !slot; i++)
        if (!fDma[i].memory)
            slot = &fDma[i];
    ret = !fWriteEnabled ? kIOReturnNotPermitted : kIOReturnNoResources;
    if (fWriteEnabled && slot) {
        ret = kIOReturnNoMemory;
        slot->memory = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
            kIODirectionInOut | kIOMemoryPhysicallyContiguous | kIOMemoryKernelUserShared,
            size, 0x00007FFFFFFFF000ull);
        /* Ask the DMA engine for up to RTX30_MAX_DMA_SEGS scatter-gather segments. */
        slot->command = IODMACommand::withSpecification(kIODMACommandOutputHost64, 47, 0,
            IODMACommand::kMapped, 0, RTX30_MAX_DMA_SEGS);
        if (slot->memory && slot->command) {
            bzero(slot->memory->getBytesNoCopy(), size);
            ret = slot->command->setMemoryDescriptor(slot->memory);
            if (ret == kIOReturnSuccess)
                ret = dmaPrepareSegments(slot) ? kIOReturnSuccess : kIOReturnDMAError;
            if (ret == kIOReturnSuccess) {
                slot->owner = owner;
                slot->handle = fNextDmaHandle++;
                slot->busAddress = slot->segments[0].fIOVMAddr;
                *handle = slot->handle;
                *busAddress = slot->busAddress;
            }
        }
        if (ret != kIOReturnSuccess)
            releaseDma(slot);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::dmaFree(uint64_t handle, const void *owner)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    struct RTX30Dma *dma = findDma(handle, owner);
    if (dma)
        releaseDma(dma);
    IOReturn ret = dma ? kIOReturnSuccess : kIOReturnBadArgument;
    IOLockUnlock(fLock);
    return ret;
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

/* ------------------------------------------------------------------ */
/* Item 2: GA10x GSP-RM bootstrap                                     */
/* ------------------------------------------------------------------ */

IOReturn RTX30MetalDriver::gspBoot(uint32_t timeout_ms, uint32_t *result)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else {
        int rc = rtx30_gsp_wait_boot(&fIO, timeout_ms);
        fGspReady = (rc == RTX30_OK);
        if (result)
            *result = (rc == RTX30_OK) ? 0u : (uint32_t)(-rc);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::gspRpc(const RTX30GspRpc *rpc)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!fGspReady) {
        ret = kIOReturnUnsupported;
    } else {
        uint32_t out = 0;
        int rc = rtx30_gsp_rpc(&fIO, rpc->cmd, rpc->arg0, rpc->arg1, &out);
        RTX30GspRpc reply = *rpc;
        reply.out = out;
        /* The struct output is written by the caller's dispatch wrapper. */
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Item 2: Command submission / channels                              */
/* ------------------------------------------------------------------ */

IOReturn RTX30MetalDriver::channelCreate(uint32_t engine, uint64_t *channel_id)
{
    if (!channel_id)
        return kIOReturnBadArgument;
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!fGfwReady) {
        ret = kIOReturnUnsupported;
    } else {
        /* Allocate pushbuffer from VRAM heap. */
        uint32_t pushbuf_dwords = 4096u; /* 16 KiB pushbuffer */
        rtx30_channel ch;
        int rc = rtx30_channel_create(&fIO, &fHeap, engine, pushbuf_dwords, &ch);
        if (rc == RTX30_OK) {
            *channel_id = ch;
            ret = kIOReturnSuccess;
        } else {
            ret = toIOReturn(rc);
        }
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::channelSubmit(const RTX30ChannelSubmit *submit,
                                         uint32_t *result)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!submit || !result) {
        ret = kIOReturnBadArgument;
    } else {
        int rc = rtx30_channel_submit(&fIO, (rtx30_channel)submit->channel_id,
                                      submit->pushbuf_va, submit->dwords);
        *result = (rc == RTX30_OK) ? 0u : (uint32_t)(-rc);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::channelWaitIdle(uint32_t channel_id, uint32_t timeout_ms,
                                           uint32_t *result)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!channel_id || !result) {
        ret = kIOReturnBadArgument;
    } else {
        int rc = rtx30_channel_wait_idle(&fIO, (rtx30_channel)channel_id, timeout_ms);
        *result = (rc == RTX30_OK) ? 0u : (uint32_t)(-rc);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::channelDestroy(uint32_t channel_id, uint32_t *result)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!channel_id || !result) {
        ret = kIOReturnBadArgument;
    } else {
        int rc = rtx30_channel_destroy(&fIO, &fHeap, (rtx30_channel)channel_id);
        *result = (rc == RTX30_OK) ? 0u : (uint32_t)(-rc);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Item 2: Reset / power / clock / thermal                            */
/* ------------------------------------------------------------------ */

IOReturn RTX30MetalDriver::gpuReset(uint32_t engine_mask, bool assert, uint32_t *result)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!result) {
        ret = kIOReturnBadArgument;
    } else {
        int rc = rtx30_engine_reset(&fIO, engine_mask, assert);
        *result = (rc == RTX30_OK) ? 0u : (uint32_t)(-rc);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::readThermal(int32_t *millic)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!millic) {
        ret = kIOReturnBadArgument;
    } else {
        int rc = rtx30_read_thermal(&fIO, millic);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::grInit(uint32_t *result)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!result) {
        ret = kIOReturnBadArgument;
    } else {
        int rc = rtx30_gr_init(&fIO);
        *result = (rc == RTX30_OK) ? 0u : (uint32_t)(-rc);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Item 3: MMU / Page table operations                                */
/* ------------------------------------------------------------------ */

IOReturn RTX30MetalDriver::mmuAllocPagetable(uint64_t *pgt_base)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!pgt_base) {
        ret = kIOReturnBadArgument;
    } else if (!fGfwReady) {
        ret = kIOReturnUnsupported;
    } else {
        int rc = rtx30_mmu_alloc_pagetable(&fIO, pgt_base);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::mmuMapPage(const RTX30MmuMapPage *map)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!map) {
        ret = kIOReturnBadArgument;
    } else if (!fGfwReady) {
        ret = kIOReturnUnsupported;
    } else {
        int rc = rtx30_mmu_map_page(&fIO, map->pgt_base, map->gpu_va, map->bus_addr, map->flags);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::mmuUnmapPage(const RTX30MmuMapPage *map)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!map) {
        ret = kIOReturnBadArgument;
    } else if (!fGfwReady) {
        ret = kIOReturnUnsupported;
    } else {
        int rc = rtx30_mmu_unmap_page(&fIO, map->pgt_base, map->gpu_va);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::mmuMapRange(const RTX30MmuMapRange *map)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!map) {
        ret = kIOReturnBadArgument;
    } else if (!fGfwReady) {
        ret = kIOReturnUnsupported;
    } else {
        int rc = rtx30_mmu_map_range(&fIO, map->pgt_base, map->gpu_va, map->bus_addr, map->size, map->flags);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

IOReturn RTX30MetalDriver::mmuUnmapRange(const RTX30MmuMapRange *map)
{
    IOLockLock(fLock);
    if (!(fPCI && fBAR0)) {
        IOLockUnlock(fLock);
        return kIOReturnNotAttached;
    }
    IOReturn ret;
    if (!fWriteEnabled) {
        ret = kIOReturnNotPermitted;
    } else if (!map) {
        ret = kIOReturnBadArgument;
    } else if (!fGfwReady) {
        ret = kIOReturnUnsupported;
    } else {
        int rc = rtx30_mmu_unmap_range(&fIO, map->pgt_base, map->gpu_va, map->size);
        ret = toIOReturn(rc);
    }
    IOLockUnlock(fLock);
    return ret;
}

/* ------------------------------------------------------------------ */
/* Item 2: GSP interrupt processing                                   */
/* ------------------------------------------------------------------ */

void RTX30MetalDriver::processGspInterrupt(void)
{
    uint32_t status = 0;
    if (rtx30_mmio_read(&fIO, NV_GSP_RPC_INTR_0, &status) != RTX30_OK)
        return;
    if (status & 0x1u) {
        /* Acknowledge GSP RPC completion. */
        rtx30_mmio_write(&fIO, NV_GSP_RPC_INTR_0, status);
        LOG("GSP-RM RPC interrupt: status=%08x", status);
    }
}

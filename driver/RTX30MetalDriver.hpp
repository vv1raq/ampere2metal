#ifndef RTX30_METAL_DRIVER_HPP
#define RTX30_METAL_DRIVER_HPP

/*
 * Read-only PCI driver for NVIDIA GA10x.
 * No MMIO writes, no PCI config writes, no DMA, no firmware.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOLocks.h>
#include <IOKit/pci/IOPCIDevice.h>

#include "RTX30UserClientShared.h"
#include "core/rtx30_core.h"

class RTX30MetalDriver : public IOService {
    OSDeclareDefaultStructors(RTX30MetalDriver);

public:
    virtual bool init(OSDictionary *dictionary = nullptr) override;
    virtual void free(void) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    void     clientOpened(void);
    void     clientClosed(void);

    void     fillStatus(RTX30DriverStatus *out);
    IOReturn fillDeviceInfo(RTX30DeviceInfo *out);
    IOReturn fillBarInfo(uint32_t index, RTX30BarInfo *out);
    IOReturn fillChipInfo(RTX30ChipInfo *out);
    IOReturn readReg(RTX30RegValue *io);
    IOReturn readConfig(RTX30RegValue *io);
    IOReturn readVbios(uint64_t offset, RTX30VbiosChunk *out);

private:
    IOPCIDevice *fPCI;
    IOMemoryMap *fBAR0;
    IOLock      *fLock;       /* guards fPCI/fBAR0 against stop() */
    rtx30_io     fIO;
    rtx30_chip   fChip;
    rtx30_vbios  fVbios;
    SInt32       fNumClients;

    static uint32_t mmioRead(void *ctx, uint32_t offset);
    bool attach_hardware(void);
    void release_hardware(void);
};

#endif

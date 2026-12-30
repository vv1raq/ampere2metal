#ifndef RTX30_METAL_DRIVER_HPP
#define RTX30_METAL_DRIVER_HPP

/*
 * PCI driver for NVIDIA GA10x. Read-only unless booted with rtx30_write=1.
 * No firmware loading, no command submission.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOLocks.h>
#include <IOKit/pci/IOPCIDevice.h>

#include "RTX30UserClientShared.h"
#include "core/rtx30_core.h"

struct RTX30Dma {
    IOBufferMemoryDescriptor *memory;
    IODMACommand *command;
    const void   *owner;
    uint64_t      handle;
    uint64_t      busAddress;
};

class RTX30MetalDriver : public IOService {
    OSDeclareDefaultStructors(RTX30MetalDriver);

public:
    virtual bool init(OSDictionary *dictionary = nullptr) override;
    virtual void free(void) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    void     clientOpened(void);
    void     clientClosed(const void *owner);

    IOReturn writeReg(const RTX30RegValue *reg);
    IOReturn vramAlloc(uint64_t size, const void *owner, uint64_t *address);
    IOReturn vramFree(uint64_t address, const void *owner);
    IOReturn vramCopy(RTX30VramChunk *chunk, const void *owner, bool toVram);
    IOReturn dmaAlloc(uint64_t size, const void *owner, uint64_t *handle, uint64_t *busAddress);
    IOReturn dmaFree(uint64_t handle, const void *owner);
    IOMemoryDescriptor *dmaCopyDescriptor(uint64_t handle, const void *owner);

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

    bool         fWriteEnabled;
    bool         fGfwReady;
    uint16_t     fSavedCommand;
    uint64_t     fVramSize;
    uint64_t     fNextDmaHandle;
    rtx30_heap   fHeap;
    RTX30Dma     fDma[RTX30_MAX_DMA];

    static void mmioWrite(void *ctx, uint32_t offset, uint32_t value);
    static void sleepMs(void *ctx, uint32_t ms);
    RTX30Dma *findDma(uint64_t handle, const void *owner);
    static void releaseDma(RTX30Dma *dma);
    static uint32_t mmioRead(void *ctx, uint32_t offset);
    bool attach_hardware(void);
    void release_hardware(void);
};

#endif

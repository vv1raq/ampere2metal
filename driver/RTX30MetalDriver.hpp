#ifndef RTX30_METAL_DRIVER_HPP
#define RTX30_METAL_DRIVER_HPP

/*
 * PCI driver for NVIDIA GA10x. Read-only unless booted with rtx30_write=1.
 * No firmware loading, no command submission.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOLocks.h>
#include <IOKit/pci/IOPCIDevice.h>

#include "RTX30UserClientShared.h"
#include "core/rtx30_core.h"

struct RTX30Dma {
    IOBufferMemoryDescriptor *memory;
    IODMACommand *command;
    const void   *owner;
    uint64_t      handle;       /* cookie returned to user space */
    uint64_t      busAddress;   /* bus address of first segment */
    uint64_t      size;         /* total allocation size in bytes */
    uint32_t      segCount;     /* number of valid segments */
    IODMACommand::Segment64 segments[RTX30_MAX_DMA_SEGS];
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
    IOReturn dmaGetSegments(uint64_t handle, const void *owner, RTX30DmaSegmentList *list);

    void     fillStatus(RTX30DriverStatus *out);
    IOReturn fillDeviceInfo(RTX30DeviceInfo *out);
    IOReturn fillBarInfo(uint32_t index, RTX30BarInfo *out);
    IOReturn fillChipInfo(RTX30ChipInfo *out);
    IOReturn readReg(RTX30RegValue *io);
    IOReturn readConfig(RTX30RegValue *io);
    IOReturn readVbios(uint64_t offset, RTX30VbiosChunk *out);
    IOReturn readVramBar1(uint64_t offset, uint32_t *value);
    IOReturn writeVramBar1(uint64_t offset, uint32_t value);
    IOReturn fillInterruptInfo(RTX30InterruptInfo *out);
    IOReturn enableInterrupt(uint32_t mask);
    IOReturn disableInterrupt(uint32_t mask);

    /* --- Item 2: Kernel driver additions --- */
    IOReturn gspBoot(uint32_t timeout_ms, uint32_t *result);
    IOReturn gspRpc(const RTX30GspRpc *rpc);
    IOReturn channelCreate(uint32_t engine, uint64_t *channel_id);
    IOReturn channelSubmit(const RTX30ChannelSubmit *submit, uint32_t *result);
    IOReturn channelWaitIdle(uint32_t channel_id, uint32_t timeout_ms, uint32_t *result);
    IOReturn channelDestroy(uint32_t channel_id, uint32_t *result);
    IOReturn gpuReset(uint32_t engine_mask, bool assert, uint32_t *result);
    IOReturn readThermal(int32_t *millic);
    IOReturn grInit(uint32_t *result);

    /* --- Item 3: MMU / Page table operations --- */
    IOReturn mmuAllocPagetable(uint64_t *pgt_base);
    IOReturn mmuMapPage(const RTX30MmuMapPage *map);
    IOReturn mmuUnmapPage(const RTX30MmuMapPage *map);
    IOReturn mmuMapRange(const RTX30MmuMapRange *map);
    IOReturn mmuUnmapRange(const RTX30MmuMapRange *map);

private:
    IOPCIDevice *fPCI;
    IOMemoryMap *fBAR0;
    IOMemoryMap *fBAR1;         /* BAR1 VRAM aperture mapping */
    uint64_t     fBar1Size;     /* size of BAR1 mapping in bytes */
    bool         fBar1Mapped;   /* true once BAR1 is mapped */
    IOInterruptEventSource *fInterruptSource; /* IOKit interrupt dispatch */
    int          fInterruptIndex;  /* interrupt index (0 for MSI/MSI-X) */
    bool         fMsixEnabled;     /* MSI-X enabled */
    bool         fMsiEnabled;      /* MSI enabled */
    uint8_t      fMsixCapPtr;      /* MSI-X capability pointer */
    uint8_t      fMsiCapPtr;       /* MSI capability pointer */
    uint32_t     fInterruptPmcStatus;   /* last PMC interrupt status */
    uint32_t     fInterruptFaultStatus; /* last page-fault interrupt status */
    uint32_t     fInterruptEngineStatus;/* last engine interrupt status */
    IOLock      *fLock;       /* guards fPCI/fBAR0/fBAR1 against stop() */
    rtx30_io     fIO;
    rtx30_chip   fChip;
    rtx30_vbios  fVbios;
    SInt32       fNumClients;

    bool         fWriteEnabled;
    bool         fGfwReady;
    bool         fGspReady;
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

    /* BAR1 VRAM aperture */
    bool mapBar1(void);
    void unmapBar1(void);
    IOReturn readVramBar1(uint64_t offset, uint32_t *value);
    IOReturn writeVramBar1(uint64_t offset, uint32_t value);

    /* DMA helpers */
    bool dmaPrepareSegments(RTX30Dma *dma);

    /* Low-level BAR0 register access (used by interrupt path) */
    IOReturn readRegImpl(uint32_t *value);
    IOReturn writeRegImpl(uint32_t offset, uint32_t value);

    /* MSI / MSI-X */
    bool probeMsiX(void);
    bool probeMsi(void);
    bool enableMsiX(void);
    bool enableMsi(void);
    void disableMsi(void);

    /* Interrupt handling */
    static void interruptHandler(void *owner, void *interruptSource, int intIndex);
    void handleInterrupt(void);
    void processPmcInterrupt(uint32_t intrStatus);
    void processFaultInterrupt(void);
    void processEngineInterrupts(void);

    /* GSP-RM */
    void processGspInterrupt(void);
};

#endif

#ifndef RTX30_METAL_DRIVER_HPP
#define RTX30_METAL_DRIVER_HPP

/*
 * Experimental IOKit PCI driver for RTX 30xx (Ampere).
 *
 * STATUS: research driver skeleton with read-only IOUserClient interface.
 * - No MMIO writes.
 * - Read-only PCI config + BAR metadata.
 * - Read-only BAR0 mapping for allowlisted register reads.
 * - No firmware loading. No command submission. No DMA.
 */

#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOLib.h>

#include "RTX30UserClientShared.h"

class RTX30MetalUserClient;

#define RTX30_MAX_DMA_BUFFERS 16

struct RTX30DmaBuffer {
    IOBufferMemoryDescriptor *md;
    uint64_t dmaAddress;
    uint64_t size;
    uint32_t id;
    bool     inUse;
};

class RTX30MetalDriver : public IOService {
    OSDeclareDefaultStructors(RTX30MetalDriver);

public:
    virtual bool init(OSDictionary *dictionary = nullptr) override;
    virtual void free(void) override;
    virtual IOService *probe(IOService *provider, SInt32 *score) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    /* IOUserClient factory (called by IOKit when a user-space client connects). */
    virtual IOReturn newUserClient(task_t owningTask,
                                   void *securityID,
                                   UInt32 type,
                                   OSDictionary *properties,
                                   IOUserClient **handler) override;

    /* Called by RTX30MetalUserClient. */
    void registerUserClient(RTX30MetalUserClient *client);
    void unregisterUserClient(RTX30MetalUserClient *client);

    /* Read-only query API used by the user client. */
    IOReturn fillDeviceInfo(RTX30DeviceInfo *out);
    IOReturn fillBarInfo(uint8_t index, RTX30BarInfo *out);
    IOReturn readReg32Allowlisted(uint32_t offset, uint32_t *valueOut);
    IOReturn readPciConfig32(uint32_t offset, uint32_t *valueOut);
    IOReturn writeReg32Allowlisted(uint32_t offset, uint32_t value); /* gated by RTX30_ENABLE_MMIO_WRITE */
    void     fillStatus(RTX30DriverStatus *out);
    void     fillInterruptStatus(RTX30InterruptStatus *out);

    /* DMA buffer management (for IOUserClient mapping). */
    IOReturn allocDmaBuffer(uint32_t size, uint32_t options, RTX30DmaBufferInfo *out);
    IOReturn freeDmaBuffer(uint32_t bufferId);
    IOMemoryDescriptor *dmaBufferDescriptor(uint32_t bufferId);

    /* Interrupt handler (called from workloop). */
    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *src, int count);

private:
    IOPCIDevice *fPCIDevice;
    IOMemoryMap *fBAR0Map;
    SInt32       fNumClients;

    IOWorkLoop            *fWorkLoop;
    IOInterruptEventSource *fInterruptSource;
    UInt32                 fInterruptCount;
    bool                   fInterruptsEnabled;

    RTX30DmaBuffer         fDmaBuffers[RTX30_MAX_DMA_BUFFERS];
    UInt32                 fNextDmaBufferId;

    void logDeviceInfo(void);
    bool mapBAR0ReadOnly(void);
    UInt32 readReg32AllowlistedInternal(UInt32 offset, bool *ok);
    void logEarlyRegistersReadOnly(void);

    bool setupInterrupts(void);
    void teardownInterrupts(void);
    void resetDmaBuffers(void);
    int  findDmaBufferSlotById(uint32_t id);
    int  findFreeDmaBufferSlot(void);
};

#endif /* RTX30_METAL_DRIVER_HPP */

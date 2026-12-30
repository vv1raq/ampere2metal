#ifndef RTX30_METAL_DRIVER_HPP
#define RTX30_METAL_DRIVER_HPP

/*
 * Experimental IOKit PCI driver skeleton for RTX 30xx (Ampere).
 *
 * STATUS: research scaffold only.
 * - No MMIO writes.
 * - Read-only PCI config + BAR metadata.
 * - Optional read-only BAR0 mapping for allowlisted register reads.
 * - No firmware loading. No command submission.
 */

#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>

class RTX30MetalDriver : public IOService {
    OSDeclareDefaultStructors(RTX30MetalDriver);

public:
    virtual bool init(OSDictionary *dictionary = nullptr) override;
    virtual void free(void) override;
    virtual IOService *probe(IOService *provider, SInt32 *score) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

private:
    IOPCIDevice *fPCIDevice;
    IOMemoryMap *fBAR0Map;

    void logDeviceInfo(void);
    bool mapBAR0ReadOnly(void);
    UInt32 readReg32Allowlisted(UInt32 offset, bool *ok);
    void logEarlyRegistersReadOnly(void);
};

#endif /* RTX30_METAL_DRIVER_HPP */

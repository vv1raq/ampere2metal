#ifndef RTX30_METAL_USER_CLIENT_HPP
#define RTX30_METAL_USER_CLIENT_HPP

#include <IOKit/IOUserClient.h>
#include "RTX30MetalDriver.hpp"
#include "RTX30UserClientShared.h"

/*
 * IOUserClient for RTX30MetalDriver.
 *
 * Exposes a small, read-only ABI to user space:
 * - driver version / status
 * - PCI device identity and BAR metadata
 * - allowlisted BAR0 register reads
 *
 * No writes, no DMA, no firmware loading.
 */
class RTX30MetalUserClient : public IOUserClient {
    OSDeclareDefaultStructors(RTX30MetalUserClient);

public:
    virtual bool initWithTask(task_t owningTask,
                              void *securityToken,
                              UInt32 type,
                              OSDictionary *properties) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    virtual IOReturn clientClose(void) override;
    virtual IOReturn clientDied(void) override;

    /* Primary dispatch for IOConnectCall* methods. */
    virtual IOReturn externalMethod(uint32_t selector,
                                    IOExternalMethodArguments *arguments,
                                    IOExternalMethodDispatch *dispatch,
                                    OSObject *target,
                                    void *reference) override;

protected:
    static IOReturn sGetDriverVersion(OSObject *target, void *reference, IOExternalMethodArguments *args);
    static IOReturn sGetDeviceInfo(OSObject *target, void *reference, IOExternalMethodArguments *args);
    static IOReturn sGetBarInfo(OSObject *target, void *reference, IOExternalMethodArguments *args);
    static IOReturn sReadReg32(OSObject *target, void *reference, IOExternalMethodArguments *args);
    static IOReturn sGetStatus(OSObject *target, void *reference, IOExternalMethodArguments *args);
    static IOReturn sReadPciConfig32(OSObject *target, void *reference, IOExternalMethodArguments *args);

private:
    task_t            fTask;
    RTX30MetalDriver *fDriver;

    IOReturn methodGetDriverVersion(IOExternalMethodArguments *args);
    IOReturn methodGetDeviceInfo(IOExternalMethodArguments *args);
    IOReturn methodGetBarInfo(IOExternalMethodArguments *args);
    IOReturn methodReadReg32(IOExternalMethodArguments *args);
    IOReturn methodGetStatus(IOExternalMethodArguments *args);
    IOReturn methodReadPciConfig32(IOExternalMethodArguments *args);

    static const IOExternalMethodDispatch sMethods[kRTX30UCMethodCount];
};

#endif /* RTX30_METAL_USER_CLIENT_HPP */

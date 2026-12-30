#ifndef RTX30_METAL_USER_CLIENT_HPP
#define RTX30_METAL_USER_CLIENT_HPP

#include <IOKit/IOUserClient.h>
#include "RTX30MetalDriver.hpp"

/* Administrator-only, read-only access to RTX30MetalDriver. */
class RTX30MetalUserClient : public IOUserClient {
    OSDeclareDefaultStructors(RTX30MetalUserClient);

public:
    virtual bool initWithTask(task_t owningTask, void *securityToken,
                              UInt32 type) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;
    virtual IOReturn clientClose(void) override;
    virtual IOReturn externalMethod(uint32_t selector,
                                    IOExternalMethodArguments *arguments,
                                    IOExternalMethodDispatch *dispatch,
                                    OSObject *target,
                                    void *reference) override;

private:
    RTX30MetalDriver *fDriver;
    static const IOExternalMethodDispatch sMethods[kRTX30UCMethodCount];

    static IOReturn sStatus(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sDevice(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sBar(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sReg(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sConfig(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sChip(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVbios(OSObject *, void *, IOExternalMethodArguments *);
};

#endif

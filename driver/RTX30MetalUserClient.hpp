#ifndef RTX30_METAL_USER_CLIENT_HPP
#define RTX30_METAL_USER_CLIENT_HPP

#include <IOKit/IOUserClient.h>
#include "RTX30MetalDriver.hpp"

/* Administrator-only access to RTX30MetalDriver. */
class RTX30MetalUserClient : public IOUserClient {
    OSDeclareDefaultStructors(RTX30MetalUserClient);

public:
    virtual bool initWithTask(task_t owningTask, void *securityToken,
                              UInt32 type) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;
    virtual IOReturn clientClose(void) override;
    virtual IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options,
                                         IOMemoryDescriptor **memory) override;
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
    static IOReturn sWrite(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVramAlloc(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVramFree(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVramRead(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVramWrite(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sDmaAlloc(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sDmaFree(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVramBar1Read(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sVramBar1Write(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sDmaGetSegments(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sInterruptInfo(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sEnableInterrupt(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sDisableInterrupt(OSObject *, void *, IOExternalMethodArguments *);
    /* --- Item 2: Kernel driver additions --- */
    static IOReturn sGspBoot(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sGspRpc(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sChannelCreate(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sChannelSubmit(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sChannelWaitIdle(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sChannelDestroy(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sGpuReset(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sReadThermal(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sGrInit(OSObject *, void *, IOExternalMethodArguments *);
    /* --- Item 3: MMU / Page table operations --- */
    static IOReturn sMmuAllocPagetable(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sMmuMapPage(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sMmuUnmapPage(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sMmuMapRange(OSObject *, void *, IOExternalMethodArguments *);
    static IOReturn sMmuUnmapRange(OSObject *, void *, IOExternalMethodArguments *);
};

#endif

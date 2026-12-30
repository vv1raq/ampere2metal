#include "RTX30MetalUserClient.hpp"
#include <IOKit/IOLib.h>

#define super IOUserClient
OSDefineMetaClassAndStructors(RTX30MetalUserClient, IOUserClient);

/* { function, scalar in, struct in, scalar out, struct out }: sizes are enforced by IOKit. */
const IOExternalMethodDispatch RTX30MetalUserClient::sMethods[kRTX30UCMethodCount] = {
    { &RTX30MetalUserClient::sStatus, 0, 0, 0, sizeof(RTX30DriverStatus) },
    { &RTX30MetalUserClient::sDevice, 0, 0, 0, sizeof(RTX30DeviceInfo) },
    { &RTX30MetalUserClient::sBar,    1, 0, 0, sizeof(RTX30BarInfo) },
    { &RTX30MetalUserClient::sReg,    0, sizeof(RTX30RegValue), 0, sizeof(RTX30RegValue) },
    { &RTX30MetalUserClient::sConfig, 0, sizeof(RTX30RegValue), 0, sizeof(RTX30RegValue) },
    { &RTX30MetalUserClient::sChip,   0, 0, 0, sizeof(RTX30ChipInfo) },
    { &RTX30MetalUserClient::sVbios,  1, 0, 0, sizeof(RTX30VbiosChunk) },
    { &RTX30MetalUserClient::sWrite,     0, sizeof(RTX30RegValue), 0, 0 },
    { &RTX30MetalUserClient::sVramAlloc, 1, 0, 1, 0 },
    { &RTX30MetalUserClient::sVramFree,  1, 0, 0, 0 },
    { &RTX30MetalUserClient::sVramRead,  0, sizeof(RTX30VramChunk), 0, sizeof(RTX30VramChunk) },
    { &RTX30MetalUserClient::sVramWrite, 0, sizeof(RTX30VramChunk), 0, 0 },
    { &RTX30MetalUserClient::sDmaAlloc,  1, 0, 2, 0 },
    { &RTX30MetalUserClient::sDmaFree,   1, 0, 0, 0 },
};

bool RTX30MetalUserClient::initWithTask(task_t owningTask, void *securityToken, UInt32 type)
{
    if (type != 0 ||
        clientHasPrivilege(securityToken, kIOClientPrivilegeAdministrator) != kIOReturnSuccess)
        return false;
    fDriver = nullptr;
    return super::initWithTask(owningTask, securityToken, type);
}

bool RTX30MetalUserClient::start(IOService *provider)
{
    fDriver = OSDynamicCast(RTX30MetalDriver, provider);
    if (!fDriver || !super::start(provider))
        return false;
    fDriver->clientOpened();
    return true;
}

void RTX30MetalUserClient::stop(IOService *provider)
{
    if (fDriver)
        fDriver->clientClosed(this);
    super::stop(provider);
}

IOReturn RTX30MetalUserClient::clientClose(void)
{
    if (!isInactive())
        terminate();
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::externalMethod(uint32_t selector,
                                              IOExternalMethodArguments *arguments,
                                              IOExternalMethodDispatch *,
                                              OSObject *, void *)
{
    if (selector >= kRTX30UCMethodCount)
        return kIOReturnUnsupported;
    if (isInactive() || !fDriver)
        return kIOReturnNotAttached;
    return super::externalMethod(selector, arguments,
                                 const_cast<IOExternalMethodDispatch *>(&sMethods[selector]),
                                 this, nullptr);
}

#define DRIVER(t) (static_cast<RTX30MetalUserClient *>(t)->fDriver)
#define OUT(T)    static_cast<T *>(args->structureOutput)

IOReturn RTX30MetalUserClient::sStatus(OSObject *t, void *, IOExternalMethodArguments *args)
{
    DRIVER(t)->fillStatus(OUT(RTX30DriverStatus));
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::sDevice(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->fillDeviceInfo(OUT(RTX30DeviceInfo));
}

IOReturn RTX30MetalUserClient::sBar(OSObject *t, void *, IOExternalMethodArguments *args)
{
    if (args->scalarInput[0] >= RTX30_MAX_BARS)
        return kIOReturnBadArgument;
    return DRIVER(t)->fillBarInfo(static_cast<uint32_t>(args->scalarInput[0]), OUT(RTX30BarInfo));
}

IOReturn RTX30MetalUserClient::sReg(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30RegValue v = *static_cast<const RTX30RegValue *>(args->structureInput);
    v.value = 0;
    IOReturn ret = DRIVER(t)->readReg(&v);
    *OUT(RTX30RegValue) = v;
    return ret;
}

IOReturn RTX30MetalUserClient::sConfig(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30RegValue v = *static_cast<const RTX30RegValue *>(args->structureInput);
    v.value = 0;
    IOReturn ret = DRIVER(t)->readConfig(&v);
    *OUT(RTX30RegValue) = v;
    return ret;
}

IOReturn RTX30MetalUserClient::sChip(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->fillChipInfo(OUT(RTX30ChipInfo));
}

IOReturn RTX30MetalUserClient::sVbios(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->readVbios(args->scalarInput[0], OUT(RTX30VbiosChunk));
}

IOReturn RTX30MetalUserClient::sWrite(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->writeReg(static_cast<const RTX30RegValue *>(args->structureInput));
}

IOReturn RTX30MetalUserClient::sVramAlloc(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->vramAlloc(args->scalarInput[0], t, &args->scalarOutput[0]);
}

IOReturn RTX30MetalUserClient::sVramFree(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->vramFree(args->scalarInput[0], t);
}

IOReturn RTX30MetalUserClient::sVramRead(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30VramChunk *out = OUT(RTX30VramChunk);
    *out = *static_cast<const RTX30VramChunk *>(args->structureInput);
    bzero(out->data, sizeof(out->data));
    return DRIVER(t)->vramCopy(out, t, false);
}

IOReturn RTX30MetalUserClient::sVramWrite(OSObject *t, void *, IOExternalMethodArguments *args)
{
    /* IOKit's input buffer is const; the core only reads it when writing VRAM. */
    auto *in = static_cast<const RTX30VramChunk *>(args->structureInput);
    return DRIVER(t)->vramCopy(const_cast<RTX30VramChunk *>(in), t, true);
}

IOReturn RTX30MetalUserClient::sDmaAlloc(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->dmaAlloc(args->scalarInput[0], t,
                               &args->scalarOutput[0], &args->scalarOutput[1]);
}

IOReturn RTX30MetalUserClient::sDmaFree(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->dmaFree(args->scalarInput[0], t);
}

IOReturn RTX30MetalUserClient::clientMemoryForType(UInt32 type, IOOptionBits *options,
                                                   IOMemoryDescriptor **memory)
{
    if (isInactive() || !fDriver)
        return kIOReturnNotAttached;
    *memory = fDriver->dmaCopyDescriptor(type, this);
    if (!*memory)
        return kIOReturnBadArgument;
    *options = 0;
    return kIOReturnSuccess;
}

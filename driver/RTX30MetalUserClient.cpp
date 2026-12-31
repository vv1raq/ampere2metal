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
    { &RTX30MetalUserClient::sVramBar1Read,  0, sizeof(RTX30VramBar1Value), 0, sizeof(RTX30VramBar1Value) },
    { &RTX30MetalUserClient::sVramBar1Write, 0, sizeof(RTX30VramBar1Value), 0, 0 },
    { &RTX30MetalUserClient::sDmaGetSegments, 1, 0, 0, sizeof(RTX30DmaSegmentList) },
    { &RTX30MetalUserClient::sInterruptInfo,  0, 0, 0, sizeof(RTX30InterruptInfo) },
    { &RTX30MetalUserClient::sEnableInterrupt,1, 0, 0, 0 },
    { &RTX30MetalUserClient::sDisableInterrupt,1, 0, 0, 0 },
    /* --- Item 2 additions --- */
    { &RTX30MetalUserClient::sGspBoot,        1, 0, 1, 0 },            /* scalar in: timeout_ms; scalar out: result */
    { &RTX30MetalUserClient::sGspRpc,         0, sizeof(RTX30GspRpc), 0, sizeof(RTX30GspRpc) },
    { &RTX30MetalUserClient::sChannelCreate,  1, 0, 1, 0 },            /* scalar in: engine; scalar out: channel_id */
    { &RTX30MetalUserClient::sChannelSubmit,  0, sizeof(RTX30ChannelSubmit), 1, 0 }, /* struct in; scalar out: result */
    { &RTX30MetalUserClient::sChannelWaitIdle, 2, 0, 1, 0 },           /* scalar in: channel_id, timeout_ms; scalar out: result */
    { &RTX30MetalUserClient::sChannelDestroy, 1, 0, 1, 0 },            /* scalar in: channel_id; scalar out: result */
    { &RTX30MetalUserClient::sGpuReset,       2, 0, 1, 0 },            /* scalar in: engine_mask, assert; scalar out: result */
    { &RTX30MetalUserClient::sReadThermal,    0, 0, 1, sizeof(RTX30ThermalInfo) }, /* scalar out: millic */
    { &RTX30MetalUserClient::sGrInit,         0, 0, 1, 0 },            /* scalar out: result */
    /* --- Item 3: MMU / Page table operations --- */
    { &RTX30MetalUserClient::sMmuAllocPagetable, 0, 0, 1, 0 },         /* scalar out: pgt_base */
    { &RTX30MetalUserClient::sMmuMapPage,      0, sizeof(RTX30MmuMapPage), 0, 0 }, /* struct in */
    { &RTX30MetalUserClient::sMmuUnmapPage,    0, sizeof(RTX30MmuMapPage), 0, 0 }, /* struct in (gpu_va only) */
    { &RTX30MetalUserClient::sMmuMapRange,     0, sizeof(RTX30MmuMapRange), 0, 0 }, /* struct in */
    { &RTX30MetalUserClient::sMmuUnmapRange,   0, sizeof(RTX30MmuMapRange), 0, 0 }, /* struct in (gpu_va, size only) */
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

IOReturn RTX30MetalUserClient::sVramBar1Read(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30VramBar1Value v = *static_cast<const RTX30VramBar1Value *>(args->structureInput);
    IOReturn ret = DRIVER(t)->readVramBar1(v.offset, &v.value);
    *static_cast<RTX30VramBar1Value *>(args->structureOutput) = v;
    return ret;
}

IOReturn RTX30MetalUserClient::sVramBar1Write(OSObject *t, void *, IOExternalMethodArguments *args)
{
    const RTX30VramBar1Value *in = static_cast<const RTX30VramBar1Value *>(args->structureInput);
    return DRIVER(t)->writeVramBar1(in->offset, in->value);
}

IOReturn RTX30MetalUserClient::sDmaGetSegments(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->dmaGetSegments(args->scalarInput[0], t,
                                     static_cast<RTX30DmaSegmentList *>(args->structureOutput));
}

IOReturn RTX30MetalUserClient::sInterruptInfo(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->fillInterruptInfo(static_cast<RTX30InterruptInfo *>(args->structureOutput));
}

IOReturn RTX30MetalUserClient::sEnableInterrupt(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->enableInterrupt(static_cast<uint32_t>(args->scalarInput[0]));
}

IOReturn RTX30MetalUserClient::sDisableInterrupt(OSObject *t, void *, IOExternalMethodArguments *args)
{
    return DRIVER(t)->disableInterrupt(static_cast<uint32_t>(args->scalarInput[0]));
}

/* --- Item 2: Kernel driver additions --- */

IOReturn RTX30MetalUserClient::sGspBoot(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint32_t result = 0;
    IOReturn ret = DRIVER(t)->gspBoot(static_cast<uint32_t>(args->scalarInput[0]), &result);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = result;
    return ret;
}

IOReturn RTX30MetalUserClient::sGspRpc(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30GspRpc in = *static_cast<const RTX30GspRpc *>(args->structureInput);
    IOReturn ret = DRIVER(t)->gspRpc(&in);
    if (ret == kIOReturnSuccess)
        *static_cast<RTX30GspRpc *>(args->structureOutput) = in;
    return ret;
}

IOReturn RTX30MetalUserClient::sChannelCreate(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint64_t channel_id = 0;
    IOReturn ret = DRIVER(t)->channelCreate(static_cast<uint32_t>(args->scalarInput[0]), &channel_id);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = channel_id;
    return ret;
}

IOReturn RTX30MetalUserClient::sChannelSubmit(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30ChannelSubmit sub = *static_cast<const RTX30ChannelSubmit *>(args->structureInput);
    uint32_t result = 0;
    IOReturn ret = DRIVER(t)->channelSubmit(&sub, &result);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = result;
    return ret;
}

IOReturn RTX30MetalUserClient::sChannelWaitIdle(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint32_t result = 0;
    IOReturn ret = DRIVER(t)->channelWaitIdle(static_cast<uint32_t>(args->scalarInput[0]),
                                              static_cast<uint32_t>(args->scalarInput[1]),
                                              &result);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = result;
    return ret;
}

IOReturn RTX30MetalUserClient::sChannelDestroy(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint32_t result = 0;
    IOReturn ret = DRIVER(t)->channelDestroy(static_cast<uint32_t>(args->scalarInput[0]), &result);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = result;
    return ret;
}

IOReturn RTX30MetalUserClient::sGpuReset(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint32_t result = 0;
    IOReturn ret = DRIVER(t)->gpuReset(static_cast<uint32_t>(args->scalarInput[0]),
                                       static_cast<bool>(args->scalarInput[1]),
                                       &result);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = result;
    return ret;
}

IOReturn RTX30MetalUserClient::sReadThermal(OSObject *t, void *, IOExternalMethodArguments *args)
{
    int32_t millic = 0;
    IOReturn ret = DRIVER(t)->readThermal(&millic);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = static_cast<uint32_t>(millic);
    return ret;
}

IOReturn RTX30MetalUserClient::sGrInit(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint32_t result = 0;
    IOReturn ret = DRIVER(t)->grInit(&result);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = result;
    return ret;
}

/* --- Item 3: MMU / Page table operations --- */

IOReturn RTX30MetalUserClient::sMmuAllocPagetable(OSObject *t, void *, IOExternalMethodArguments *args)
{
    uint64_t pgt_base = 0;
    IOReturn ret = DRIVER(t)->mmuAllocPagetable(&pgt_base);
    if (ret == kIOReturnSuccess)
        args->scalarOutput[0] = pgt_base;
    return ret;
}

IOReturn RTX30MetalUserClient::sMmuMapPage(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30MmuMapPage map = *static_cast<const RTX30MmuMapPage *>(args->structureInput);
    return DRIVER(t)->mmuMapPage(&map);
}

IOReturn RTX30MetalUserClient::sMmuUnmapPage(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30MmuMapPage map = *static_cast<const RTX30MmuMapPage *>(args->structureInput);
    return DRIVER(t)->mmuUnmapPage(&map);
}

IOReturn RTX30MetalUserClient::sMmuMapRange(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30MmuMapRange map = *static_cast<const RTX30MmuMapRange *>(args->structureInput);
    return DRIVER(t)->mmuMapRange(&map);
}

IOReturn RTX30MetalUserClient::sMmuUnmapRange(OSObject *t, void *, IOExternalMethodArguments *args)
{
    RTX30MmuMapRange map = *static_cast<const RTX30MmuMapRange *>(args->structureInput);
    return DRIVER(t)->mmuUnmapRange(&map);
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

#include "RTX30MetalUserClient.hpp"
#include "rtx30_ids.h"
#include "rtx30_regs.h"

#include <IOKit/IOLib.h>

OSDefineMetaClassAndStructors(RTX30MetalUserClient, IOUserClient);

/*
 * Dispatch table for external methods.
 *
 * Each entry: function pointer, scalar input count, struct input size,
 * scalar output count, struct output size.
 * Use kIOUCVariableStructureSize (0xffffffff) for variable-sized structs.
 */
const IOExternalMethodDispatch RTX30MetalUserClient::sMethods[kRTX30UCMethodCount] = {
    /* kRTX30UCMethodGetDriverVersion */
    { (IOExternalMethodAction)&RTX30MetalUserClient::sGetDriverVersion, 0, 0, 0, sizeof(RTX30DriverStatus) },
    /* kRTX30UCMethodGetDeviceInfo */
    { (IOExternalMethodAction)&RTX30MetalUserClient::sGetDeviceInfo, 0, 0, 0, sizeof(RTX30DeviceInfo) },
    /* kRTX30UCMethodGetBarInfo */
    { (IOExternalMethodAction)&RTX30MetalUserClient::sGetBarInfo, 1, 0, 0, sizeof(RTX30BarInfo) },
    /* kRTX30UCMethodReadReg32 */
    { (IOExternalMethodAction)&RTX30MetalUserClient::sReadReg32, 0, sizeof(RTX30ReadReg32In), 0, sizeof(RTX30ReadReg32Out) },
    /* kRTX30UCMethodGetStatus */
    { (IOExternalMethodAction)&RTX30MetalUserClient::sGetStatus, 0, 0, 0, sizeof(RTX30DriverStatus) },
    /* kRTX30UCMethodReadPciConfig32 */
    { (IOExternalMethodAction)&RTX30MetalUserClient::sReadPciConfig32, 0, sizeof(RTX30ReadPciConfig32In), 0, sizeof(RTX30ReadPciConfig32Out) },
};

bool RTX30MetalUserClient::initWithTask(task_t owningTask,
                                        void *securityToken,
                                        UInt32 type,
                                        OSDictionary *properties) {
    if (!IOUserClient::initWithTask(owningTask, securityToken, type, properties)) {
        return false;
    }
    fTask = owningTask;
    fDriver = nullptr;
    return true;
}

bool RTX30MetalUserClient::start(IOService *provider) {
    if (!IOUserClient::start(provider)) {
        return false;
    }

    fDriver = OSDynamicCast(RTX30MetalDriver, provider);
    if (!fDriver) {
        IOLog("RTX30MetalUserClient: provider is not RTX30MetalDriver\n");
        return false;
    }

    fDriver->retain();
    fDriver->registerUserClient(this);
    IOLog("RTX30MetalUserClient: start (task=%p)\n", fTask);
    return true;
}

void RTX30MetalUserClient::stop(IOService *provider) {
    IOLog("RTX30MetalUserClient: stop\n");
    if (fDriver) {
        fDriver->unregisterUserClient(this);
        fDriver->release();
        fDriver = nullptr;
    }
    IOUserClient::stop(provider);
}

IOReturn RTX30MetalUserClient::clientClose(void) {
    IOLog("RTX30MetalUserClient: clientClose\n");
    /* Detach from provider but do not terminate the service. */
    if (fDriver) {
        terminate();
    }
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::clientDied(void) {
    IOLog("RTX30MetalUserClient: clientDied\n");
    return clientClose();
}

IOReturn RTX30MetalUserClient::externalMethod(uint32_t selector,
                                              IOExternalMethodArguments *arguments,
                                              IOExternalMethodDispatch *dispatch,
                                              OSObject *target,
                                              void *reference) {
    if (selector >= kRTX30UCMethodCount) {
        IOLog("RTX30MetalUserClient: unknown selector %u\n", selector);
        return kIOReturnBadArgument;
    }

    dispatch = const_cast<IOExternalMethodDispatch *>(&sMethods[selector]);
    target = this;
    reference = nullptr;

    return IOUserClient::externalMethod(selector, arguments, dispatch, target, reference);
}

/* ---------- static trampolines ---------- */

IOReturn RTX30MetalUserClient::sGetDriverVersion(OSObject *target, void *, IOExternalMethodArguments *args) {
    auto *self = OSDynamicCast(RTX30MetalUserClient, target);
    if (!self) return kIOReturnBadArgument;
    return self->methodGetDriverVersion(args);
}
IOReturn RTX30MetalUserClient::sGetDeviceInfo(OSObject *target, void *, IOExternalMethodArguments *args) {
    auto *self = OSDynamicCast(RTX30MetalUserClient, target);
    if (!self) return kIOReturnBadArgument;
    return self->methodGetDeviceInfo(args);
}
IOReturn RTX30MetalUserClient::sGetBarInfo(OSObject *target, void *, IOExternalMethodArguments *args) {
    auto *self = OSDynamicCast(RTX30MetalUserClient, target);
    if (!self) return kIOReturnBadArgument;
    return self->methodGetBarInfo(args);
}
IOReturn RTX30MetalUserClient::sReadReg32(OSObject *target, void *, IOExternalMethodArguments *args) {
    auto *self = OSDynamicCast(RTX30MetalUserClient, target);
    if (!self) return kIOReturnBadArgument;
    return self->methodReadReg32(args);
}
IOReturn RTX30MetalUserClient::sGetStatus(OSObject *target, void *, IOExternalMethodArguments *args) {
    auto *self = OSDynamicCast(RTX30MetalUserClient, target);
    if (!self) return kIOReturnBadArgument;
    return self->methodGetStatus(args);
}

IOReturn RTX30MetalUserClient::sReadPciConfig32(OSObject *target, void *, IOExternalMethodArguments *args) {
    auto *self = OSDynamicCast(RTX30MetalUserClient, target);
    if (!self) return kIOReturnBadArgument;
    return self->methodReadPciConfig32(args);
}

/* ---------- method implementations ---------- */

IOReturn RTX30MetalUserClient::methodGetDriverVersion(IOExternalMethodArguments *args) {
    if (!args || !args->structureOutput || args->structureOutputSize < sizeof(RTX30DriverStatus)) {
        return kIOReturnBadArgument;
    }
    if (!fDriver) {
        return kIOReturnNotAttached;
    }
    RTX30DriverStatus status = {};
    fDriver->fillStatus(&status);
    /* Only version is strictly required, but we return full status for convenience. */
    bzero(args->structureOutput, args->structureOutputSize);
    memcpy(args->structureOutput, &status, sizeof(status));
    args->structureOutputSize = sizeof(status);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::methodGetDeviceInfo(IOExternalMethodArguments *args) {
    if (!args || !args->structureOutput || args->structureOutputSize < sizeof(RTX30DeviceInfo)) {
        return kIOReturnBadArgument;
    }
    if (!fDriver) {
        return kIOReturnNotAttached;
    }

    RTX30DeviceInfo info = {};
    IOReturn ret = fDriver->fillDeviceInfo(&info);
    if (ret != kIOReturnSuccess) {
        return ret;
    }

    bzero(args->structureOutput, args->structureOutputSize);
    memcpy(args->structureOutput, &info, sizeof(info));
    args->structureOutputSize = sizeof(info);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::methodGetBarInfo(IOExternalMethodArguments *args) {
    if (!args || !args->structureOutput || args->structureOutputSize < sizeof(RTX30BarInfo)) {
        return kIOReturnBadArgument;
    }
    if (!fDriver) {
        return kIOReturnNotAttached;
    }

    uint32_t barIndex = static_cast<uint32_t>(args->scalarInput[0]);
    if (barIndex >= RTX30_MAX_BARS) {
        return kIOReturnBadArgument;
    }

    RTX30BarInfo bar = {};
    IOReturn ret = fDriver->fillBarInfo(static_cast<uint8_t>(barIndex), &bar);
    if (ret != kIOReturnSuccess) {
        return ret;
    }

    bzero(args->structureOutput, args->structureOutputSize);
    memcpy(args->structureOutput, &bar, sizeof(bar));
    args->structureOutputSize = sizeof(bar);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::methodReadReg32(IOExternalMethodArguments *args) {
    if (!args || !args->structureInput || !args->structureOutput) {
        return kIOReturnBadArgument;
    }
    if (args->structureInputSize < sizeof(RTX30ReadReg32In) ||
        args->structureOutputSize < sizeof(RTX30ReadReg32Out)) {
        return kIOReturnBadArgument;
    }
    if (!fDriver) {
        return kIOReturnNotAttached;
    }

    const RTX30ReadReg32In *in = reinterpret_cast<const RTX30ReadReg32In *>(args->structureInput);
    RTX30ReadReg32Out out = {};
    out.offset = in->offset;
    out.value = 0;

    IOReturn ret = fDriver->readReg32Allowlisted(in->offset, &out.value);
    if (ret != kIOReturnSuccess) {
        return ret;
    }

    bzero(args->structureOutput, args->structureOutputSize);
    memcpy(args->structureOutput, &out, sizeof(out));
    args->structureOutputSize = sizeof(out);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::methodGetStatus(IOExternalMethodArguments *args) {
    if (!args || !args->structureOutput || args->structureOutputSize < sizeof(RTX30DriverStatus)) {
        return kIOReturnBadArgument;
    }
    if (!fDriver) {
        return kIOReturnNotAttached;
    }

    RTX30DriverStatus status = {};
    fDriver->fillStatus(&status);

    bzero(args->structureOutput, args->structureOutputSize);
    memcpy(args->structureOutput, &status, sizeof(status));
    args->structureOutputSize = sizeof(status);
    return kIOReturnSuccess;
}

IOReturn RTX30MetalUserClient::methodReadPciConfig32(IOExternalMethodArguments *args) {
    if (!args || !args->structureInput || !args->structureOutput) {
        return kIOReturnBadArgument;
    }
    if (args->structureInputSize < sizeof(RTX30ReadPciConfig32In) ||
        args->structureOutputSize < sizeof(RTX30ReadPciConfig32Out)) {
        return kIOReturnBadArgument;
    }
    if (!fDriver) {
        return kIOReturnNotAttached;
    }

    const RTX30ReadPciConfig32In *in = reinterpret_cast<const RTX30ReadPciConfig32In *>(args->structureInput);
    RTX30ReadPciConfig32Out out = {};
    out.offset = in->offset;
    out.value = 0;

    IOReturn ret = fDriver->readPciConfig32(in->offset, &out.value);
    if (ret != kIOReturnSuccess) {
        return ret;
    }

    bzero(args->structureOutput, args->structureOutputSize);
    memcpy(args->structureOutput, &out, sizeof(out));
    args->structureOutputSize = sizeof(out);
    return kIOReturnSuccess;
}

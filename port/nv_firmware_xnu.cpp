/*
 * GSP firmware loading: reads gsp_ga10x.bin and friends from the kext's
 * Resources. The files come from NVIDIA's driver package and are not in this repo.
 * Must be called without locks held: it blocks until the request is answered.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <libkern/OSKextLib.h>
#include <string.h>

#define NV_FIRMWARE_FOR_NAME(name) name ".bin"
#include <nv-firmware.h>
extern "C" {
#include <os-interface.h>
}

struct fw_blob { NvU32 size; NvU32 pad[3]; };
struct fw_request { IOLock *lock; fw_blob *blob; bool done; };

static void fw_done(OSKextRequestTag, OSReturn result, const void *data,
                    uint32_t length, void *context)
{
    fw_request *r = static_cast<fw_request *>(context);
    IOLockLock(r->lock);
    if (result == kOSReturnSuccess && data && length && length < (256u << 20)) {
        r->blob = static_cast<fw_blob *>(IOMalloc(sizeof(fw_blob) + length));
        if (r->blob) {
            r->blob->size = length;
            memcpy(r->blob + 1, data, length); /* data dies with this callback */
        }
    }
    r->done = true;
    IOLockWakeup(r->lock, r, true);
    IOLockUnlock(r->lock);
}

extern "C" const void *NV_API_CALL nv_get_firmware(struct nv_state_t *, nv_firmware_type_t type,
    nv_firmware_chip_family_t family, const void **buf, NvU32 *size)
{
    const char *path = nv_firmware_for_chip_family(type, family);
    if (!path || !*path || !buf || !size)
        return nullptr;
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;

    fw_request r = { IOLockAlloc(), nullptr, false };
    if (!r.lock)
        return nullptr;
    OSKextRequestTag tag;
    if (OSKextRequestResource(OSKextGetCurrentIdentifier(), name, fw_done, &r, &tag)
            == kOSReturnSuccess) {
        AbsoluteTime deadline;
        clock_interval_to_deadline(30, kSecondScale, &deadline);
        IOLockLock(r.lock);
        while (!r.done) {
            if (IOLockSleepDeadline(r.lock, &r, deadline, THREAD_UNINT) == THREAD_TIMED_OUT) {
                IOLockUnlock(r.lock);
                void *ignored = nullptr;
                bool cancelled = OSKextCancelRequest(tag, &ignored) == kOSReturnSuccess;
                IOLockLock(r.lock);
                /* If cancel failed the callback is running: wait for it, r is on our stack. */
                while (!cancelled && !r.done)
                    IOLockSleep(r.lock, &r, THREAD_UNINT);
                break;
            }
        }
        IOLockUnlock(r.lock);
    }
    IOLockFree(r.lock);
    if (!r.blob) {
        IOLog("nvport: firmware %s not loaded\n", name);
        return nullptr;
    }
    *buf = r.blob + 1;
    *size = r.blob->size;
    return r.blob;
}

extern "C" void NV_API_CALL nv_put_firmware(const void *handle)
{
    fw_blob *b = static_cast<fw_blob *>(const_cast<void *>(handle));
    if (b)
        IOFree(b, sizeof(fw_blob) + b->size);
}

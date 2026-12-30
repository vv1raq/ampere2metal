/*
 * XNU implementation of the basic part of NVIDIA's os-interface.h.
 * Functions not defined here are deliberately absent (no fake stubs), so the
 * link fails until they are written.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <kern/clock.h>
#include <kern/task.h>
#include <kern/thread.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <sys/proc.h>
#include <sys/random.h>
#include <libkern/libkern.h>

#include "nvport.h"
extern "C" {
#include <os-interface.h>
}

extern "C" {

NvU64 os_page_size = PAGE_SIZE;
NvU64 os_page_mask = ~(static_cast<NvU64>(PAGE_SIZE) - 1);
NvU8  os_page_shift = PAGE_SHIFT;

/* ---- memory. IOMalloc may block: callers must not hold a spinlock. ---- */
struct alloc_header { NvU64 size; NvU64 pad; };

NV_STATUS NV_API_CALL os_alloc_mem(void **out, NvU64 size)
{
    if (!out || !size || size > 0x7fffffffULL)
        return NV_ERR_INVALID_ARGUMENT;
    alloc_header *h = static_cast<alloc_header *>(IOMalloc(size + sizeof(*h)));
    if (!h)
        return NV_ERR_NO_MEMORY;
    h->size = size;
    *out = h + 1;
    return NV_OK;
}

void NV_API_CALL os_free_mem(void *p)
{
    if (!p)
        return;
    alloc_header *h = static_cast<alloc_header *>(p) - 1;
    IOFree(h, h->size + sizeof(*h));
}

void *NV_API_CALL os_mem_copy(void *d, const void *s, NvU32 n) { return memcpy(d, s, n); }
void *NV_API_CALL os_mem_set(void *d, NvU8 v, NvU32 n) { return memset(d, v, n); }
NvS32 NV_API_CALL os_mem_cmp(const NvU8 *a, const NvU8 *b, NvU32 n) { return memcmp(a, b, n); }

NV_STATUS NV_API_CALL os_memcpy_from_user(void *d, const void *s, NvU32 n)
{
    return copyin(reinterpret_cast<user_addr_t>(s), d, n) ? NV_ERR_INVALID_ADDRESS : NV_OK;
}
NV_STATUS NV_API_CALL os_memcpy_to_user(void *d, const void *s, NvU32 n)
{
    return copyout(s, reinterpret_cast<user_addr_t>(d), n) ? NV_ERR_INVALID_ADDRESS : NV_OK;
}

/* ---- strings ---- */
char *NV_API_CALL os_string_copy(char *d, const char *s)
{
    char *p = d;
    while ((*p++ = *s++) != '\0') {}
    return d;
}
NvU32 NV_API_CALL os_string_length(const char *s) { return static_cast<NvU32>(strlen(s)); }
NvS32 NV_API_CALL os_string_compare(const char *a, const char *b) { return strcmp(a, b); }
NvU32 NV_API_CALL os_strtoul(const char *s, char **end, NvU32 base)
{
    return static_cast<NvU32>(strtoul(s, end, static_cast<int>(base)));
}
NvS32 NV_API_CALL os_vsnprintf(char *buf, NvU32 size, const char *fmt, va_list ap)
{
    return vsnprintf(buf, size, fmt, ap);
}
NvS32 NV_API_CALL os_snprintf(char *buf, NvU32 size, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    NvS32 n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

/* ---- time ---- */
NvU64 NV_API_CALL os_get_monotonic_time_ns(void)
{
    uint64_t abs = 0, ns = 0;
    clock_get_uptime(&abs);
    absolutetime_to_nanoseconds(abs, &ns);
    return ns;
}
NvU64 NV_API_CALL os_get_monotonic_time_ns_hr(void) { return os_get_monotonic_time_ns(); }
NvU64 NV_API_CALL os_get_monotonic_tick_resolution_ns(void) { return 1000; }
NV_STATUS NV_API_CALL os_get_system_time(NvU32 *sec, NvU32 *usec)
{
    clock_sec_t s = 0;
    clock_usec_t u = 0;
    clock_get_calendar_microtime(&s, &u);
    *sec = static_cast<NvU32>(s);
    *usec = static_cast<NvU32>(u);
    return NV_OK;
}
NV_STATUS NV_API_CALL os_delay(NvU32 ms) { IOSleep(ms); return NV_OK; }
NV_STATUS NV_API_CALL os_delay_us(NvU32 us)
{
    if (us >= 1000)
        IOSleep(us / 1000);
    IODelay(us % 1000);
    return NV_OK;
}

/* ---- identity ---- */
NvU32 NV_API_CALL os_get_current_process(void) { return static_cast<NvU32>(proc_selfpid()); }
void NV_API_CALL os_get_current_process_name(char *buf, NvU32 len)
{
    proc_selfname(buf, static_cast<int>(len));
}
NV_STATUS NV_API_CALL os_get_current_thread(NvU64 *id)
{
    *id = thread_tid(current_thread());
    return NV_OK;
}
NV_STATUS NV_API_CALL os_get_random_bytes(NvU8 *buf, NvU16 n)
{
    read_random(buf, n);
    return NV_OK;
}

/* ---- locks ---- */
NV_STATUS NV_API_CALL os_alloc_spinlock(void **out)
{
    *out = IOSimpleLockAlloc();
    return *out ? NV_OK : NV_ERR_NO_MEMORY;
}
void NV_API_CALL os_free_spinlock(void *l) { IOSimpleLockFree(static_cast<IOSimpleLock *>(l)); }
NvU64 NV_API_CALL os_acquire_spinlock(void *l)
{
    return IOSimpleLockLockDisableInterrupt(static_cast<IOSimpleLock *>(l));
}
void NV_API_CALL os_release_spinlock(void *l, NvU64 state)
{
    IOSimpleLockUnlockEnableInterrupt(static_cast<IOSimpleLock *>(l),
                                      static_cast<IOInterruptState>(state));
}

NV_STATUS NV_API_CALL os_alloc_mutex(void **out)
{
    *out = IOLockAlloc();
    return *out ? NV_OK : NV_ERR_NO_MEMORY;
}
void NV_API_CALL os_free_mutex(void *m) { if (m) IOLockFree(static_cast<IOLock *>(m)); }
NV_STATUS NV_API_CALL os_acquire_mutex(void *m) { IOLockLock(static_cast<IOLock *>(m)); return NV_OK; }
NV_STATUS NV_API_CALL os_cond_acquire_mutex(void *m)
{
    return IOLockTryLock(static_cast<IOLock *>(m)) ? NV_OK : NV_ERR_TIMEOUT_RETRY;
}
void NV_API_CALL os_release_mutex(void *m) { IOLockUnlock(static_cast<IOLock *>(m)); }

void *NV_API_CALL os_alloc_semaphore(NvU32 value)
{
    semaphore_t s = nullptr;
    if (semaphore_create(kernel_task, &s, SYNC_POLICY_FIFO, static_cast<int>(value)) != KERN_SUCCESS)
        return nullptr;
    return s;
}
void NV_API_CALL os_free_semaphore(void *s)
{
    semaphore_destroy(kernel_task, static_cast<semaphore_t>(s));
}
NV_STATUS NV_API_CALL os_acquire_semaphore(void *s)
{
    return semaphore_wait(static_cast<semaphore_t>(s)) == KERN_SUCCESS ? NV_OK : NV_ERR_GENERIC;
}
NV_STATUS NV_API_CALL os_cond_acquire_semaphore(void *s)
{
    mach_timespec_t zero = { 0, 0 };
    return semaphore_timedwait(static_cast<semaphore_t>(s), zero) == KERN_SUCCESS
        ? NV_OK : NV_ERR_TIMEOUT_RETRY;
}
NV_STATUS NV_API_CALL os_release_semaphore(void *s)
{
    return semaphore_signal(static_cast<semaphore_t>(s)) == KERN_SUCCESS ? NV_OK : NV_ERR_GENERIC;
}

/* ---- PCI config. The kext registers its device before starting RM. ---- */
static IOPCIDevice *gDevice;

void nvport_set_pci_device(void *device) { gDevice = static_cast<IOPCIDevice *>(device); }

void *NV_API_CALL os_pci_init_handle(NvU32 domain, NvU8 bus, NvU8 slot, NvU8 function,
                                     NvU16 *vendor, NvU16 *device)
{
    if (!gDevice || domain != 0 || gDevice->getBusNumber() != bus ||
        gDevice->getDeviceNumber() != slot || gDevice->getFunctionNumber() != function)
        return nullptr;
    if (vendor)
        *vendor = gDevice->extendedConfigRead16(0);
    if (device)
        *device = gDevice->extendedConfigRead16(2);
    return gDevice;
}

#define PCI_ACCESS(suffix, type, bits)                                              \
    NV_STATUS NV_API_CALL os_pci_read_##suffix(void *h, NvU32 off, type *v)         \
    {                                                                               \
        if (!h || !v || off + bits / 8 > 4096)                                      \
            return NV_ERR_INVALID_ARGUMENT;                                         \
        *v = static_cast<IOPCIDevice *>(h)->extendedConfigRead##bits(off);          \
        return NV_OK;                                                               \
    }                                                                               \
    NV_STATUS NV_API_CALL os_pci_write_##suffix(void *h, NvU32 off, type v)         \
    {                                                                               \
        if (!h || off + bits / 8 > 4096)                                            \
            return NV_ERR_INVALID_ARGUMENT;                                         \
        static_cast<IOPCIDevice *>(h)->extendedConfigWrite##bits(off, v);           \
        return NV_OK;                                                               \
    }
PCI_ACCESS(byte, NvU8, 8)
PCI_ACCESS(word, NvU16, 16)
PCI_ACCESS(dword, NvU32, 32)

/* ---- physical mappings ---- */
#define MAX_MAPS 256
static struct { void *va; IOMemoryMap *map; } gMaps[MAX_MAPS];
static IOLock *gMapLock;

int nvport_init(void)
{
    gMapLock = IOLockAlloc();
    return gMapLock ? 0 : -1;
}
void nvport_exit(void)
{
    if (gMapLock)
        IOLockFree(gMapLock);
    gMapLock = nullptr;
    gDevice = nullptr;
}

void *NV_API_CALL os_map_kernel_space(NvU64 phys, NvU64 size, NvU32 mode)
{
    IOOptionBits cache = mode == NV_MEMORY_WRITECOMBINED ? kIOMapWriteCombineCache
                       : mode == NV_MEMORY_CACHED ? kIOMapDefaultCache
                       : kIOMapInhibitCache;
    IOMemoryDescriptor *md = IOMemoryDescriptor::withPhysicalAddress(phys, size, kIODirectionInOut);
    if (!md)
        return nullptr;
    IOMemoryMap *map = md->map(cache);
    md->release(); /* the map keeps its own reference */
    if (!map)
        return nullptr;
    void *va = reinterpret_cast<void *>(map->getVirtualAddress());
    IOLockLock(gMapLock);
    int i = 0;
    while (i < MAX_MAPS && gMaps[i].map)
        i++;
    if (i < MAX_MAPS) {
        gMaps[i].va = va;
        gMaps[i].map = map;
    }
    IOLockUnlock(gMapLock);
    if (i == MAX_MAPS) {
        map->release();
        return nullptr;
    }
    return va;
}

void NV_API_CALL os_unmap_kernel_space(void *va, NvU64)
{
    IOLockLock(gMapLock);
    for (int i = 0; i < MAX_MAPS; i++) {
        if (gMaps[i].map && gMaps[i].va == va) {
            gMaps[i].map->release();
            gMaps[i].map = nullptr;
            break;
        }
    }
    IOLockUnlock(gMapLock);
}

} /* extern "C" */

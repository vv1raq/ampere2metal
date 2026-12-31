/* Reader/writer locks, wait queues and context queries. */
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <kern/locks.h>
#include <sys/proc.h>

extern "C" {
#include <os-interface.h>
}

/* IORWLockUnlock needs no mode, so both directions share one release path. */
struct os_wait_queue { IOLock *lock; bool done; };

extern "C" {

void *NV_API_CALL os_alloc_rwlock(void) { return IORWLockAlloc(); }
void NV_API_CALL os_free_rwlock(void *l) { if (l) IORWLockFree(static_cast<IORWLock *>(l)); }
NV_STATUS NV_API_CALL os_acquire_rwlock_read(void *l)
{
    IORWLockRead(static_cast<IORWLock *>(l));
    return NV_OK;
}
NV_STATUS NV_API_CALL os_acquire_rwlock_write(void *l)
{
    IORWLockWrite(static_cast<IORWLock *>(l));
    return NV_OK;
}
static NV_STATUS try_rw(void *l, lck_rw_type_t type)
{
    lck_rw_t *m = IORWLockGetMachLock(static_cast<IORWLock *>(l));
    return lck_rw_try_lock(m, type) ? NV_OK : NV_ERR_TIMEOUT_RETRY;
}
NV_STATUS NV_API_CALL os_cond_acquire_rwlock_read(void *l) { return try_rw(l, LCK_RW_TYPE_SHARED); }
NV_STATUS NV_API_CALL os_cond_acquire_rwlock_write(void *l) { return try_rw(l, LCK_RW_TYPE_EXCLUSIVE); }
void NV_API_CALL os_release_rwlock_read(void *l) { IORWLockUnlock(static_cast<IORWLock *>(l)); }
void NV_API_CALL os_release_rwlock_write(void *l) { IORWLockUnlock(static_cast<IORWLock *>(l)); }

/* Linux semantics: a completion. Once woken it stays signalled. */
NV_STATUS NV_API_CALL os_alloc_wait_queue(os_wait_queue **out)
{
    os_wait_queue *q = static_cast<os_wait_queue *>(IOMalloc(sizeof(*q)));
    if (!q)
        return NV_ERR_NO_MEMORY;
    q->done = false;
    q->lock = IOLockAlloc();
    if (!q->lock) {
        IOFree(q, sizeof(*q));
        return NV_ERR_NO_MEMORY;
    }
    *out = q;
    return NV_OK;
}
void NV_API_CALL os_free_wait_queue(os_wait_queue *q)
{
    if (!q)
        return;
    IOLockFree(q->lock);
    IOFree(q, sizeof(*q));
}
static void wait_done(os_wait_queue *q, wait_interrupt_t interruptible)
{
    IOLockLock(q->lock);
    while (!q->done)
        if (IOLockSleep(q->lock, q, interruptible) == THREAD_INTERRUPTED)
            break;
    IOLockUnlock(q->lock);
}
void NV_API_CALL os_wait_uninterruptible(os_wait_queue *q) { wait_done(q, THREAD_UNINT); }
void NV_API_CALL os_wait_interruptible(os_wait_queue *q) { wait_done(q, THREAD_ABORTSAFE); }
void NV_API_CALL os_wake_up(os_wait_queue *q)
{
    IOLockLock(q->lock);
    q->done = true;
    IOLockWakeup(q->lock, q, false);
    IOLockUnlock(q->lock);
}

NvBool NV_API_CALL os_is_administrator(void) { return proc_suser(current_proc()) == 0; }

} /* extern "C" */

#pragma once
#include <IOKit/IOLib.h>
struct IOLock; struct IOSimpleLock; typedef int IOInterruptState; typedef uint64_t AbsoluteTime;
#define THREAD_UNINT 0
#define THREAD_TIMED_OUT 1
#define kSecondScale 1000000000
extern "C" { IOLock*IOLockAlloc(); void IOLockFree(IOLock*); void IOLockLock(IOLock*); void IOLockUnlock(IOLock*); bool IOLockTryLock(IOLock*);
int IOLockSleep(IOLock*,void*,int); int IOLockSleepDeadline(IOLock*,void*,AbsoluteTime,int); void IOLockWakeup(IOLock*,void*,bool);
IOSimpleLock*IOSimpleLockAlloc(); void IOSimpleLockFree(IOSimpleLock*); IOInterruptState IOSimpleLockLockDisableInterrupt(IOSimpleLock*); void IOSimpleLockUnlockEnableInterrupt(IOSimpleLock*,IOInterruptState);
void clock_interval_to_deadline(uint32_t,uint32_t,AbsoluteTime*); }
struct IORWLock; struct lck_rw_t;
typedef int wait_interrupt_t;
#define THREAD_ABORTSAFE 2
#define THREAD_INTERRUPTED 2
extern "C" { IORWLock*IORWLockAlloc(); void IORWLockFree(IORWLock*); void IORWLockRead(IORWLock*); void IORWLockWrite(IORWLock*); void IORWLockUnlock(IORWLock*); lck_rw_t*IORWLockGetMachLock(IORWLock*); }

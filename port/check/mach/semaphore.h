#pragma once
typedef void *semaphore_t; typedef int kern_return_t; typedef struct { unsigned tv_sec; int tv_nsec; } mach_timespec_t;
#define KERN_SUCCESS 0
#define SYNC_POLICY_FIFO 0
extern "C" { kern_return_t semaphore_wait(semaphore_t); kern_return_t semaphore_timedwait(semaphore_t,mach_timespec_t); kern_return_t semaphore_signal(semaphore_t); }

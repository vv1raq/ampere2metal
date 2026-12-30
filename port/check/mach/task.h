#pragma once
#include <kern/task.h>
#include <mach/semaphore.h>
extern "C" { kern_return_t semaphore_create(task_t,semaphore_t*,int,int); kern_return_t semaphore_destroy(task_t,semaphore_t); }

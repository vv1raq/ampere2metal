#pragma once
#include <IOKit/IOLocks.h>
typedef unsigned lck_rw_type_t;
#define LCK_RW_TYPE_SHARED 1
#define LCK_RW_TYPE_EXCLUSIVE 2
extern "C" int lck_rw_try_lock(lck_rw_t*,lck_rw_type_t);

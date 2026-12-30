#pragma once
#include <stdint.h>
typedef uint64_t user_addr_t;
extern "C" { int copyin(user_addr_t,void*,size_t); int copyout(const void*,user_addr_t,size_t); }

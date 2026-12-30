#pragma once
#include <stdint.h>
typedef void *thread_t;
extern "C" { thread_t current_thread(); uint64_t thread_tid(thread_t); }

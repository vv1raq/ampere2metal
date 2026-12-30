#pragma once
#include <stdint.h>
typedef unsigned long clock_sec_t; typedef int clock_usec_t;
extern "C" { void clock_get_uptime(uint64_t*); void absolutetime_to_nanoseconds(uint64_t,uint64_t*); void clock_get_calendar_microtime(clock_sec_t*,clock_usec_t*); }

/* Minimal stand-ins for XNU headers: type checking only, not the real SDK. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#define PAGE_SHIFT 12
#endif
extern "C" { void *IOMalloc(size_t); void IOFree(void*, size_t); void IOSleep(unsigned); void IODelay(unsigned); void IOLog(const char*, ...); }

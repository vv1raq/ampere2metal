#pragma once
#include <IOKit/IOLib.h>
typedef uint32_t IOOptionBits;
enum { kIOMapDefaultCache, kIOMapInhibitCache, kIOMapWriteCombineCache }; enum { kIODirectionInOut=3 };
struct IOMemoryMap { uintptr_t getVirtualAddress(); void release(); };
struct IOMemoryDescriptor { static IOMemoryDescriptor*withPhysicalAddress(uint64_t,uint64_t,int); IOMemoryMap*map(IOOptionBits); void release(); };

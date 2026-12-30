#pragma once
#include <stdint.h>
struct IOPCIDevice { uint8_t getBusNumber(), getDeviceNumber(), getFunctionNumber();
 uint8_t extendedConfigRead8(uint64_t); uint16_t extendedConfigRead16(uint64_t); uint32_t extendedConfigRead32(uint64_t);
 void extendedConfigWrite8(uint64_t,uint8_t); void extendedConfigWrite16(uint64_t,uint16_t); void extendedConfigWrite32(uint64_t,uint32_t); };

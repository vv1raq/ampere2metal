#pragma once
#include <stdint.h>
typedef int OSReturn; typedef uint32_t OSKextRequestTag;
#define kOSReturnSuccess 0
typedef void (*OSKextRequestResourceCallback)(OSKextRequestTag,OSReturn,const void*,uint32_t,void*);
extern "C" { const char*OSKextGetCurrentIdentifier(); OSReturn OSKextRequestResource(const char*,const char*,OSKextRequestResourceCallback,void*,OSKextRequestTag*); OSReturn OSKextCancelRequest(OSKextRequestTag,void**); }

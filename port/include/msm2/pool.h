#pragma once
#include "msm2/settings.h"

namespace msm2::pool {
//3132740: backing/owned+0/+c, block bytes/exponent+10/+14, data+18,
// size classes[32]+28/count+68, slab free list+70, class heads[32]+98.
struct alignas(8) Header {uint8_t b[0x118]{};};
//312b9a0: free head/base+0/+8, stride/capacity/used/next+10/+14/+18/+1c,
// optional owning thread+20. Native release decrements before range testing.
struct alignas(8) FreeList {uint8_t b[0x28]{};};
struct Env : settings::PageMemoryEnv {
    virtual uint32_t ThreadId()=0;
    [[noreturn]] virtual void DivisionFault()=0;
};
void Reset(Header&); //3132740
void Initialize(Header&,uint64_t bytes,const uint16_t* sizes,int64_t count,
                uint32_t exponent,const char* name,uint32_t flags,
                const uint64_t& actualGranularity,Env&); //31323b0;actual837c930
void Destroy(Header&,Env&); //31322b0;owned3134090 release,then reset
void* Allocate(Header&,uint64_t bytes,Env&); //3132850
bool Free(Header&,void* allocation,Env&); //31329a0
uint64_t Size(const Header&,const void* allocation); //31322f0
void ResetFreeList(void*); //312b9a0
void InitializeFreeList(void*,void* base,uint32_t capacity,uint32_t stride,Env&); //312bb00
void* AllocateFreeList(void*,Env&); //312b920
void ReleaseFreeList(void*,void* allocation,Env&); //312b9c0
} //namespace msm2::pool

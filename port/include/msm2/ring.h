// MSM2 RingAllocator 3134xxx: a byte ring (header {write u32, wrap end u32}+0, read+8, used+0xc, base+0x10, size+0x18,
// largest request+0x1c, peak used+0x20) guarded by its section+0x28, with "space freed" +0x58 and "data ready" +0x60
// conditions. Writers reserve then commit; readers peek/read then release.
#pragma once
#include <cstdint>

namespace msm2::ring {
struct Services {
    virtual ~Services()=default;
    virtual bool InitializeSection(void* section,uint32_t spinCount)=0;  //3083310
    virtual void InitializeCondition(void* condition)=0;                 //30832f0
    virtual void Lock(void* section)=0;                                   //3083150
    virtual void Unlock(void* section)=0;                                 //3083340
    virtual void Wake(void* condition)=0;                                 //3083360 WakeConditionVariable
    virtual void WakeAll(void* condition)=0;                              //30830e0 WakeAllConditionVariable
    virtual void Sleep(void* condition,void* section)=0;                  //3083390 SleepConditionVariableCS(INFINITE)
    virtual int64_t Counter()=0;                                          //QueryPerformanceCounter
};
void Initialize(void* ring,void* memory,uint32_t bytes,Services&);  //3134a60
// 3134810: the reserved address or null; `waited` accumulates counter ticks spent waiting (-1 when not waiting).
void* Reserve(void* ring,uint32_t bytes,int64_t* waited,uint8_t wait,Services&);
void Commit(void* ring,uint32_t bytes,Services&);  //3134510
uint8_t Read(void* ring,void* destination,uint32_t bytes,Services&);  //3134b80
void* Peek(void* ring,uint32_t bytes,uint8_t wait,Services&);  //31345f0 over 31346d0
void Release(void* ring,uint32_t bytes,Services&);  //3134b20
// 3134cc0: claim `bytes` at the write cursor without making them readable (fixed-size slots such as load jobs);
// waits on "space freed" when `wait`. Returns the address or null.
void* Allocate(void* ring,uint32_t bytes,uint8_t wait,Services&);
void Publish(void* ring,uint32_t bytes,Services&);  //31344b0: make claimed bytes readable, wake readers
uint64_t Readable(const void* ring);  //31347b0
}  // namespace msm2::ring

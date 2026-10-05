// MSM2 thread records (.data c149e70: 255 x 0x40 {thread id+0, handle+8, name+0x10, procedure+0x18, argument+0x20,
// slot+0x28, priority+0x2c, affinity+0x30, busy+0x38}, allocation granularity c14de30) and thread start/exit
// 30833c0/3083de0/3083860/30835e0, plus the static "Main" registration 2949d0.
#pragma once
#include <cstdint>

namespace msm2::threads {
struct alignas(16) ThreadTable { uint8_t b[0x3fc8]{}; };  // c149e70..c14de38
constexpr uint32_t kTableRva=0xc149e70;
struct Services {
    virtual ~Services()=default;
    virtual uint32_t CurrentThreadId()=0;  //GetCurrentThreadId
    virtual void* CurrentThread()=0;       //GetCurrentThread pseudo-handle
    virtual void RecordStack(uint64_t bytes)=0;  //30f75f0: thread count c1b1070 and the "Threads" statistics
    // CreateThread(0, stack, 3083860, record, CREATE_SUSPENDED, &id): the new OS thread runs StartThread(record).
    virtual void* CreateSuspended(uint64_t stack,void* record,uint32_t& id)=0;
    virtual bool DebuggerPresent()=0;      //IsDebuggerPresent
    virtual void Name(void* record,const char* name)=0;  //3083c90
    virtual void Resume(void* handle)=0;   //ResumeThread
    // On the new thread (3083860): module TLS+0xb4, SetThreadPriority, SetThreadAffinityMask, then the procedure.
    virtual void SetThreadSlot(uint32_t slot)=0;
    virtual void SetPriority(void* handle,int32_t priority)=0;
    virtual void SetAffinity(void* handle,uint64_t mask)=0;
    virtual void Run(uint64_t procedure,void* argument)=0;
};
// 30833c0: claims the first free slot; null when all 255 are busy.
uint8_t* CreateRecord(ThreadTable&,const char* name,uint64_t stack,Services&);
// 2949d0's thread-record half (its TLS+0xb0 half is 3083b80's RegisterMainThread).
void RegisterMain(ThreadTable&,uint64_t mainStack,Services&);
// 3083de0: the thread id, 0 on failure.
uint64_t Create(ThreadTable&,uint64_t procedure,void* argument,uint64_t stack,int32_t priority,const char* name,
                int32_t affinity,Services&);
void Start(uint8_t* record,const int32_t* priorities,Services&);  //3083860; priorities = a018ca0
uint64_t Exit(ThreadTable&,uint64_t value,Services&);  //30835e0
}  // namespace msm2::threads

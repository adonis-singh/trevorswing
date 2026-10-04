#pragma once
#include "msm2/settings.h"

namespace msm2::scratch {
//3132ed0: borrowed backing, capacity+8, front+c/back+10, alignment+14, flags+18.
struct alignas(8) Header {uint8_t b[0x38]{};};
struct alignas(8) Scope {uint8_t b[0x10]{};};  //2af35f0: header, saved front, saved counter+28
struct MainThreadState {
    uint32_t& nextIndex;uint32_t& mainIndex;uint32_t& currentIndex;  //a018c94/a018c98/actual TLS+b0
};
uint32_t RegisterMainThread(MainThreadState&);  //3083b80; zero TLS acquires prior native atomic counter
bool IsMainThread(const MainThreadState&);  //30838d0; no registration/default identity
struct Env : settings::PageMemoryEnv {
    [[noreturn]] virtual void DivisionFault()=0;  //3132c33, actual837c948 page size is0
};
struct SelectionServices {
    virtual ~SelectionServices()=default;
    virtual bool IsMainThread()=0;  //30838d0, actual TLS/main-thread identity
    virtual Header* WorkerScratch()=0;  //2a6c730, actual worker TLS/table
};
void Construct(Header&);  //3132eb0; clears0..2f, preserves retained name+30
void Initialize(Header&,void* backing,uint32_t capacity,uint32_t alignment,uint32_t flags,
                const char* name,void* extra,uint32_t count);  //3132ed0; owns no pages
void* Allocate(Header&,uint64_t bytes,uint64_t alignment,const uint64_t& pageSize,Env&);  //3132ba0
Scope* BeginScope(Scope&,Header& mainScratch,SelectionServices&);  //2af35f0
void EndScope(Scope&,const uint64_t& pageSize);  //2af3660, restores front/counter, owns no backing
void* AllocateCurrent(uint64_t bytes,uint64_t alignment,uint64_t flags,Header& mainScratch,
                      SelectionServices&,const uint64_t& pageSize,Env&);  //2af4490, flags forwarded but unused
}  // namespace msm2::scratch

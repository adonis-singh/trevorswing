// Original MSM2 OS thunks use real recursive locks and actual native thread IDs.
#include "tse/platform_sync.h"
#include "pe.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <latch>
#include <stdexcept>
#include <thread>
#include <vector>
#if defined(__linux__)
#include <unistd.h>
#include <sys/syscall.h>
#endif

namespace {
using namespace tse;
PlatformSync* providerBinding;
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
#if defined(__x86_64__)
#define MSABI __attribute__((ms_abi))
#else
#define MSABI
#endif
int32_t MSABI Initialize(void* section,uint32_t spin) {return !providerBinding->initialize(section,spin);}
void MSABI Enter(void* section) {providerBinding->lock(section);}
void MSABI Leave(void* section) {providerBinding->unlock(section);}
uint32_t MSABI ThreadId() {return PlatformSync::threadId();}
}
int main() {
    PlatformSync provider;providerBinding=&provider;
    const auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    exe.set_import("kernel32.dll!InitializeCriticalSectionAndSpinCount",reinterpret_cast<void*>(&Initialize));
    exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<void*>(&Enter));
    exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<void*>(&Leave));
    exe.set_import("kernel32.dll!GetCurrentThreadId",reinterpret_cast<void*>(&ThreadId));
    using InitFn=bool(MSABI*)(void*,uint32_t,const char*,uint8_t);
    using LockFn=void(MSABI*)(void*);
    using IdFn=uint64_t(MSABI*)();
    const auto nativeInit=reinterpret_cast<InitFn>(exe.at(0x3083310));
    const auto nativeEnter=reinterpret_cast<LockFn>(exe.at(0x3083150));
    const auto nativeLeave=reinterpret_cast<LockFn>(exe.at(0x3083340));
    const auto nativeId=reinterpret_cast<IdFn>(exe.at(0x30836f0));
    Require(nativeId()==PlatformSync::threadId(),"native thread thunk returned a different ID");
#if defined(__linux__)
    Require(nativeId()==uint64_t(syscall(SYS_gettid)),"thread ID is not the actual kernel thread");
#endif
    alignas(16) std::array<uint8_t,48> section{};
    Require(nativeInit(section.data(),0x50,"Unnamed Critical Section",1),"native lock initialization failed");
    Require(bool(provider.initialize(section.data(),0x50)),"duplicate lock initialization was accepted");
    Require(bool(provider.initialize(nullptr,0)),"null lock initialization was accepted");
    nativeEnter(section.data());nativeEnter(section.data());
    std::latch waiting(1);
    auto blocked=std::async(std::launch::async,[&] {
        waiting.count_down();nativeEnter(section.data());nativeLeave(section.data());return nativeId();
    });
    waiting.wait();
    Require(blocked.wait_for(std::chrono::milliseconds(10))==std::future_status::timeout,"recursive lock did not exclude another thread");
    nativeLeave(section.data());
    Require(blocked.wait_for(std::chrono::milliseconds(10))==std::future_status::timeout,"first release discarded the recursive lock");
    bool heldRejected=false;
    try {provider.destroy(section.data());}catch(const std::logic_error&) {heldRejected=true;}
    Require(heldRejected,"held critical section was destroyed");
    nativeLeave(section.data());
    Require(blocked.get()!=nativeId(),"worker ID aliases the main thread");
    constexpr unsigned workers=4,iterations=12000;
    std::array<uint64_t,workers> ids{};
    uint64_t total=0,checksum=0;
    std::latch ready(workers),go(1);
    std::vector<std::thread> threads;
    for(unsigned index=0;index<workers;++index)threads.emplace_back([&,index] {
        ids[index]=nativeId();ready.count_down();go.wait();
        for(unsigned step=0;step<iterations;++step) {
            nativeEnter(section.data());
            const uint64_t next=total+1;
            if(step%7==0)nativeEnter(section.data());
            total=next;checksum+=index+1;
            if(step%7==0)nativeLeave(section.data());
            nativeLeave(section.data());
        }
    });
    ready.wait();go.count_down();for(auto& thread:threads)thread.join();
    Require(total==workers*iterations,"concurrent lock users lost updates");
    Require(checksum==iterations*workers*(workers+1)/2,"concurrent protected payload is incorrect");
    for(unsigned i=0;i<workers;++i)for(unsigned j=i+1;j<workers;++j)Require(ids[i]!=ids[j],"concurrent thread IDs alias");
    provider.destroy(section.data());
    bool absentRejected=false;
    try {provider.lock(section.data());}catch(const std::logic_error&) {absentRejected=true;}
    Require(absentRejected,"deleted critical section was accepted");
    Require(!provider.initialize(section.data(),0),"released section address cannot be reused");
    provider.lock(section.data());provider.unlock(section.data());provider.destroy(section.data());
    std::printf("platform sync: original four thunks, %u protected updates/%llu checksum; recursive exclusion, actual IDs and lifetime PASS\n",
        workers*iterations,static_cast<unsigned long long>(checksum));
}

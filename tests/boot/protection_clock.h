// Native d8c8c0 hardware leaves: RDTSC after its self-decode, shared time at 7ffe0014.
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <signal.h>
#include <sys/prctl.h>
#include <ucontext.h>
#include <unistd.h>

namespace protection_test {
inline uint64_t nativeBase,stamp,tickDelta;
inline uint32_t low;
inline unsigned nativeTicks,nativeShared;
inline bool running;

inline void hardwareRead(int,siginfo_t* info,void* context) {
    auto& regs=static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    const auto ip=uint64_t(regs[REG_RIP]);
    if(running&&(ip==nativeBase+0x54fac||ip==nativeBase+0x54fae||
                 ip==nativeBase+0x21e6f9||ip==nativeBase+0x278499)&&
       *reinterpret_cast<const uint16_t*>(ip)==0x310f) {
        const uint64_t sample=stamp+uint64_t(nativeTicks)*tickDelta;
        regs[REG_RAX]=uint32_t(sample);regs[REG_RDX]=uint32_t(sample>>32);regs[REG_RIP]+=2;
        ++nativeTicks;return;
    }
    if(running&&ip==nativeBase+0x533d316&&uint64_t(info->si_addr)==0x7ffe0014&&
       uint64_t(regs[REG_RAX])==0x7ffe0014&&*reinterpret_cast<const uint16_t*>(ip)==0x008b) {
        regs[REG_RAX]=low;regs[REG_RIP]+=2;++nativeShared;return;
    }
    // No original guard/controller code is patched to choose a return target.
    char message[160];const int count=std::snprintf(message,sizeof message,
        "unexpected native protection fault ip%llx address%llx\n",
        (unsigned long long)(ip-nativeBase),(unsigned long long)info->si_addr);
    (void)write(STDERR_FILENO,message,size_t(count));_exit(3);
}

class ClockSignals {
    // A host signal frame must never overwrite the guest's compared stack bytes.
    alignas(16)std::array<uint8_t,65536> storage_{};
    stack_t priorStack_{};
    struct sigaction priorSignal_{};
public:
    ClockSignals() {
        stack_t alternate{storage_.data(),0,storage_.size()};
        if(sigaltstack(&alternate,&priorStack_))throw std::runtime_error("native clock signal stack");
        struct sigaction action{};action.sa_sigaction=hardwareRead;
        action.sa_flags=SA_SIGINFO|SA_NODEFER|SA_ONSTACK;sigemptyset(&action.sa_mask);
        if(sigaction(SIGSEGV,&action,&priorSignal_)) {
            sigaltstack(&priorStack_,nullptr);
            throw std::runtime_error("native clock fault provider");
        }
    }
    ClockSignals(const ClockSignals&)=delete;
    ClockSignals& operator=(const ClockSignals&)=delete;
    ~ClockSignals() {
        sigaction(SIGSEGV,&priorSignal_,nullptr);
        sigaltstack(&priorStack_,nullptr);
    }
    template<class F> decltype(auto) run(F&& function) {
        if(running)throw std::logic_error("nested native clock fault run");
        if(prctl(PR_SET_TSC,PR_TSC_SIGSEGV))throw std::runtime_error("native RDTSC provider unavailable");
        running=true;
        struct RestoreTsc {
            ~RestoreTsc(){if(prctl(PR_SET_TSC,PR_TSC_ENABLE))_exit(4);running=false;}
        } restore;
        return std::forward<F>(function)();
    }
};
}

// Native d8c8c0 guard until its real5906b63 controller: only hardware reads controlled.
#include "protection.h"
#include "../math/pe.h"
#include "../math/site.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#include <stdexcept>
#include <signal.h>
#include <sys/prctl.h>
#include <ucontext.h>
#include <unistd.h>

namespace {
uint64_t nativeBase,stamp;
uint32_t low;
unsigned nativeTicks,nativeShared;
bool running;
void hardwareRead(int,siginfo_t* info,void* context) {
    auto& regs=static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    const auto ip=uint64_t(regs[REG_RIP]);
    if(running&&(ip==nativeBase+0x54fac||ip==nativeBase+0x54fae)&&
       *reinterpret_cast<const uint16_t*>(ip)==0x310f) {
        regs[REG_RAX]=uint32_t(stamp);regs[REG_RDX]=uint32_t(stamp>>32);regs[REG_RIP]+=2;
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
}
int main(int argc,char** argv)try {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);nativeBase=image.base;
    // Hardware faults must not put a Linux signal frame into the guest stack.
    alignas(16)std::array<uint8_t,65536> signalStorage{};
    stack_t alternate{signalStorage.data(),0,signalStorage.size()},oldAlternate{};
    if(sigaltstack(&alternate,&oldAlternate))throw std::runtime_error("native clock signal stack");
    struct RestoreStack {stack_t prior;~RestoreStack(){sigaltstack(&prior,nullptr);}} restoreStack{oldAlternate};
    struct sigaction action{},prior{};action.sa_sigaction=hardwareRead;
    action.sa_flags=SA_SIGINFO|SA_NODEFER|SA_ONSTACK;sigemptyset(&action.sa_mask);
    if(sigaction(SIGSEGV,&action,&prior))throw std::runtime_error("native clock fault provider");
    struct RestoreSignal {struct sigaction prior;~RestoreSignal(){sigaction(SIGSEGV,&prior,nullptr);}} signal{prior};
    // Boundary is the actual guard-selected controller, before its first instruction.
    // The guard entry and every return rewrite/decode instruction remain unpatched.
    site::Patch finish(image.va(0x5906b63));
    std::vector<uint8_t> cold(image.size),before(image.size),wanted(image.size);
    std::memcpy(cold.data(),reinterpret_cast<void*>(image.base),image.size);
    alignas(16)std::array<uint8_t,16384> stack{};
    std::mt19937_64 random(0xd8c8c0);
    unsigned checks=0,retained=0,ticks=0,shared=0,continuations=0;
    unsigned actualTicks=0,actualShared=0,actualContinuation=0;
    tse::boot::ProtectionServices services;
    services.timestampCounter=[&]{++actualTicks;return stamp;};
    services.systemTimeLow=[&]{++actualShared;return low;};
    services.continuation=[&](uint32_t target,tse::boot::CallbackRegisters&) {
        if(target!=0x5906b63)throw std::runtime_error("wrong guard continuation");
        ++actualContinuation;
    };
    for(unsigned trial=0;trial<256;++trial) {
        if(trial%4==0)std::memcpy(reinterpret_cast<void*>(image.base),cold.data(),image.size);
        else ++retained;
        low=uint32_t(1735044880u+trial*160000u);stamp=0x1800030000000000ull+trial*50000000ull;
        for(auto& byte:stack)byte=uint8_t(random());
        const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-2048)+(trial%2?8:0);
        site::Ctx input{},expected{};
        for(auto& x:input.xmm)for(auto& value:x){const uint32_t bits=uint32_t(random());std::memcpy(&value,&bits,4);}
        for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=trial&2?4:8;
        // Caller return and shadow area are preserved, even when RSP alignment changes.
        const auto initialStack=stack;
        std::memcpy(before.data(),reinterpret_cast<void*>(image.base),image.size);
        nativeTicks=nativeShared=0;running=true;
        if(prctl(PR_SET_TSC,PR_TSC_SIGSEGV))throw std::runtime_error("native RDTSC provider unavailable");
        site::run(image.va(0xd8c8c0),input,expected);
        if(prctl(PR_SET_TSC,PR_TSC_ENABLE))_exit(4);
        running=false;
        const auto expectedStack=stack;
        std::memcpy(wanted.data(),reinterpret_cast<void*>(image.base),image.size);
        std::memcpy(reinterpret_cast<void*>(image.base),before.data(),image.size);stack=initialStack;
        tse::boot::CallbackRegisters actual;
        static_assert(sizeof actual==sizeof input);std::memcpy(&actual,&input,sizeof actual);
        actualTicks=actualShared=actualContinuation=0;
        tse::boot::populationCycleEntry(actual,services);
        checks+=6;
        if(std::memcmp(&actual,&expected,sizeof actual)||stack!=expectedStack||
           std::memcmp(reinterpret_cast<void*>(image.base),wanted.data(),image.size)||
           actualTicks!=nativeTicks||actualShared!=nativeShared||actualContinuation!=1) {
            std::fprintf(stderr,"guard trial%u cpu%d stack%d image%d ticks%u/%u shared%u/%u continuation%u\n",trial,
                std::memcmp(&actual,&expected,sizeof actual)==0,stack==expectedStack,
                std::memcmp(reinterpret_cast<void*>(image.base),wanted.data(),image.size)==0,
                actualTicks,nativeTicks,actualShared,nativeShared,actualContinuation);
            for(unsigned k=0;k<16;++k)if(actual.gpr[k]!=expected.gpr[k])
                std::fprintf(stderr,"gpr%u %llx/%llx\n",k,(unsigned long long)actual.gpr[k],(unsigned long long)expected.gpr[k]);
            for(size_t k=0;k<stack.size();++k)if(stack[k]!=expectedStack[k]){
                std::fprintf(stderr,"stack offset%lld %02x/%02x\n",(long long)(reinterpret_cast<uint64_t>(stack.data()+k)-rsp),stack[k],expectedStack[k]);break;}
            return 1;
        }
        ticks+=actualTicks;shared+=actualShared;continuations+=actualContinuation;
    }
    for(unsigned missing=0;missing<3;++missing) {
        auto absent=services;
        if(!missing)absent.timestampCounter={};else if(missing==1)absent.systemTimeLow={};else absent.continuation={};
        tse::boot::CallbackRegisters registers{};bool rejected=false;
        try{tse::boot::populationCycleEntry(registers,absent);}catch(const std::logic_error&){rejected=true;}
        ++checks;if(!rejected)throw std::runtime_error("unbound hardware/controller accepted");
    }
    std::printf("protection cycle:256 native entries/%u retained/%u wholeCPU-16KiBStack-wholeImage-clock-continuation checks/0; %u RDTSC/%u shared-time/%u actual-target calls;3 required-provider guards\n",
        retained,checks,ticks,shared,continuations);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"protection oracle: %s\n",error.what());return 1;}

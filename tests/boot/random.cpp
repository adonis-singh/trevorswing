// Installed UCRT rand/srand: per-thread streams plus production import-slot dispatch.
#include "boot.h"
#include "host.h"
#include "../math/pe.h"
#include "tse/simd.h"
#include "../../engine/src/core/lifted/crt.h"
#include <array>
#include <atomic>
#include <barrier>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <thread>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
using Rand=int(__attribute__((ms_abi))*)();
using Seed=void(__attribute__((ms_abi))*)(uint32_t);
// Native UCRT uses TlsGetValue for thread_data; the real Wine-thread probe verifies
// the fresh +1c seed is1. Other bytes stay guarded while the original code executes.
thread_local std::array<uint8_t,4096> nativeData{};
thread_local std::array<uint8_t,128> nativeTeb{};
__attribute__((ms_abi)) void* nativeTls(uint32_t){return nativeData.data();}
__attribute__((ms_abi)) uint64_t nativeZero(){return 0;}
__attribute__((ms_abi)) void nativeVoid(){}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto library=pe::map(argv[1],0x5e0000000000);
    pe::bind_imports(library,[](const auto&,const std::string& name)->uint64_t {
        if(name=="TlsGetValue")return (uint64_t)&nativeTls;
        if(name=="GetLastError"||name=="__wine_dbg_get_channel_flags"||name=="IsBadStringPtrA")return (uint64_t)&nativeZero;
        if(name=="SetLastError")return (uint64_t)&nativeVoid;
        return 0;
    });
    auto nativeRand=(Rand)library.export_va("rand");auto nativeSeed=(Seed)library.export_va("srand");
    using SetErr=int(__attribute__((ms_abi))*)(int);
    using GetErr=int(__attribute__((ms_abi))*)(int*);
    using Token=char*(__attribute__((ms_abi))*)(char*,const char*);
    const auto nativeSetErr=(SetErr)library.export_va("_set_errno");
    const auto nativeGetErr=(GetErr)library.export_va("_get_errno");
    const auto nativeToken=(Token)library.export_va("strtok");
    tse::boot::host::hostSetLastError(0xdeadbeef);tse::boot::host::hostSetErrno(12345);
    const uint32_t mainSeed=0xdeadbeef;crtRandSeed=mainSeed;
    constexpr unsigned workers=8,cases=100000;
    std::barrier start(workers);std::atomic<uint64_t> checks=0,bad=0;
    std::vector<std::thread> threads;
    for(unsigned index=0;index<workers;++index)threads.emplace_back([&,index] {
        auto check=[&](bool ok){++checks;if(!ok)++bad;};
        uint64_t oldGs=0,self=(uint64_t)nativeTeb.data();
        std::memcpy(nativeTeb.data()+0x30,&self,8);
        if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,self))std::abort();
        uint32_t one=1;std::memcpy(nativeData.data()+0x1c,&one,4);check(crtRandSeed==1);
        alignas(16)std::array<uint8_t,4096> stack{};
        const uint64_t rsp=(uint64_t)stack.data()+stack.size()-256+8;
        auto portRand=[&]{tse::boot::CallbackRegisters r{};tse::boot::runImportCallback(rsp,0x512292c,r);check(r.gpr[4]==rsp);return r.gpr[0];};
        auto portSeed=[&](uint64_t seed){tse::boot::CallbackRegisters r{};r.gpr[1]=seed;tse::boot::runImportCallback(rsp,0x5122934,r);check(r.gpr[4]==rsp);};
        auto import=[&](uint64_t slot,uint64_t a=0,uint64_t b=0){tse::boot::CallbackRegisters r{};r.gpr[1]=a;r.gpr[2]=b;tse::boot::runImportCallback(rsp,slot,r);check(r.gpr[4]==rsp);return r.gpr[0];};
        int error=1;check(import(0x5121464)==0);check(import(0x512254c,(uint64_t)&error)==0&&error==0);
        const int fresh[]={41,18467,6334,26500,19169,15724,11478,29358};
        for(int expected:fresh){check(nativeRand()==expected);check(portRand()==uint64_t(expected));}
        std::mt19937_64 rng(0x6d200+index);start.arrive_and_wait();
        for(unsigned i=0;i<cases;++i) {
            if(i%7==0){const auto value=rng();nativeSeed(uint32_t(value));portSeed(value);check(crtRandSeed==uint32_t(value));}
            for(unsigned draw=0;draw<3;++draw){
                check(portRand()==uint64_t(nativeRand()));uint32_t expected;
                std::memcpy(&expected,nativeData.data()+0x1c,4);check(crtRandSeed==expected);
            }
            const auto value=rng();const int err=int(uint32_t(value));
            check(nativeSetErr(err)==int(import(0x51225ac,value)));
            int nativeError=0,portError=0;check(nativeGetErr(&nativeError)==int(import(0x512254c,(uint64_t)&portError)));
            check(nativeError==portError);
            import(0x51216dc,value);check(import(0x5121464)==uint32_t(value));
            if(i%97==0){
                std::array<char,64> original{},ported{};
                std::snprintf(original.data(),original.size(),",%u:alpha,,beta;:%u,",index,i);ported=original;
                const char delimiters[]=",:;";bool first=true;
                for(unsigned token=0;token<6;++token){
                    auto* n=nativeToken(first?original.data():nullptr,delimiters);
                    const auto h=import(0x51228ac,first?(uint64_t)ported.data():0,(uint64_t)delimiters);first=false;
                    check(bool(n)==bool(h));if(n)check(uint64_t(n-original.data())==h-(uint64_t)ported.data());
                    check(original==ported);std::this_thread::yield();if(!n)break;
                }
            }
            if(i%997==0)std::this_thread::yield();
        }
        if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))std::abort();
    });
    for(auto& thread:threads)thread.join();++checks;if(crtRandSeed!=mainSeed)++bad;
    ++checks;int mainError=0;tse::boot::host::hostGetErrno((uint64_t)&mainError);
    if(mainError!=12345||tse::boot::host::hostGetLastError()!=0xdeadbeef)++bad;
    std::printf("boot_random_test:8 threads/2400064 rand calls/%llu checks/%llu mismatches; main seed/error retained; native errno/token streams\n",
        (unsigned long long)checks.load(),(unsigned long long)bad.load());
    return bad?1:0;
}

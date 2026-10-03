// Original GTA TLS leaves138930/138950/91dbd0 run against each worker's actual TEB.
#include "boot.h"
#include "../math/pe.h"
#include "../../engine/src/core/lifted/teb.h"
#include <array>
#include <atomic>
#include <barrier>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

struct State {
    alignas(16)std::array<uint8_t,0x80> teb{};
    std::array<uint64_t,8> slots{};
    alignas(16)std::array<uint8_t,0x800> tls{};
    State() {
        const uint64_t ptr=(uint64_t)slots.data();
        std::memcpy(teb.data()+0x58,&ptr,8);slots.fill((uint64_t)tls.data());
    }
};
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);
    using Set=void(__attribute__((ms_abi))*)(uint64_t);
    using Get=uint64_t(__attribute__((ms_abi))*)();
    const auto set0=(Set)image.va(0x138930),set1=(Set)image.va(0x138950);
    const auto get=(Get)image.va(0x91dbd0);
    const uint32_t slot=3;std::memcpy((void*)image.va(0x2e97518),&slot,4);
    useTls((uint64_t)gTlsBlock);
    const auto mainTeb=tse::nativeTeb();const auto mainSlots=gTlsSlots[slot];
    constexpr unsigned workers=8,cases=100000;
    std::barrier start(workers);std::atomic<uint64_t> checks=0,bad=0,calls=0;
    std::array<const uint8_t*,workers> defaults{};
    std::vector<std::thread> threads;
    for(unsigned index=0;index<workers;++index)threads.emplace_back([&,index] {
        auto check=[&](bool ok){++checks;if(!ok)++bad;};
        defaults[index]=tse::nativeTeb();check(defaults[index]==gTeb);
        check(gTlsSlots[slot]==0);useTls((uint64_t)gTlsBlock);
        check(gTlsSlots[slot]==(uint64_t)gTlsBlock);
        State native,actual,nested;
        uint64_t oldGs=0;
        if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||
           syscall(SYS_arch_prctl,ARCH_SET_GS,native.teb.data()))std::abort();
        alignas(16)std::array<uint8_t,4096> stack{};
        const auto rsp=(uint64_t)stack.data()+stack.size()-256+8;
        const auto guardedStack=stack;
        const auto guardedNative=native.teb,guardedActual=actual.teb;
        const auto guardedSlots=actual.slots;
        std::mt19937_64 rng(0x138930+index);
        start.arrive_and_wait();
        {
            tse::NativeTebScope outer(actual.teb.data());
            check(tse::nativeTeb()==actual.teb.data());
            for(unsigned i=0;i<cases;++i) {
                const auto a=rng(),b=rng(),value=rng();
                std::memcpy(native.tls.data()+0x7a0,&value,8);
                std::memcpy(actual.tls.data()+0x7a0,&value,8);
                set0(a);set1(b);const auto nativeResult=get();calls+=3;
                tse::boot::runCallback(rsp,image.va(0x138930),a);
                tse::boot::runCallback(rsp,image.va(0x138950),b);
                check(tse::boot::runCallback(rsp,image.va(0x91dbd0),0)==nativeResult);
                check(actual.tls==native.tls);check(actual.teb==guardedActual);
                check(native.teb==guardedNative);check(actual.slots==guardedSlots);
                check(stack==guardedStack);
                if(i%997==0) {
                    try {
                        tse::NativeTebScope inner(nested.teb.data());
                        check(tse::nativeTeb()==nested.teb.data());
                        tse::boot::runCallback(rsp,image.va(0x138930),value);
                        uint64_t stored=0;std::memcpy(&stored,nested.tls.data()+0x5c0,8);check(stored==value);
                        throw 1;
                    }catch(int){}
                    check(tse::nativeTeb()==actual.teb.data());
                    check(actual.tls==native.tls);std::this_thread::yield();
                }
            }
            bool rejected=false;try{tse::NativeTebScope invalid(nullptr);}
            catch(const std::invalid_argument&){rejected=true;}
            check(rejected);check(tse::nativeTeb()==actual.teb.data());
        }
        check(tse::nativeTeb()==defaults[index]);check(gTlsSlots[slot]==(uint64_t)gTlsBlock);
        if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))std::abort();
    });
    for(auto& thread:threads)thread.join();
    for(unsigned i=0;i<workers;++i)for(unsigned j=i+1;j<workers;++j) {
        ++checks;if(defaults[i]==defaults[j])++bad;
    }
    ++checks;if(tse::nativeTeb()!=mainTeb||gTlsSlots[slot]!=mainSlots)++bad;
    std::printf("boot_teb_test: %u workers/%llu native calls/%llu checks/%llu differences; nested scope/exception/default TLS retained\n",
        workers,(unsigned long long)calls.load(),(unsigned long long)checks.load(),(unsigned long long)bad.load());
    return bad?1:0;
}

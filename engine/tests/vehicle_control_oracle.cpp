// Native6d58b0 retained channel history and6d6340 held query: whole pure original leaves, no patches.
#include "tse/vehicle_tasks.h"
#include "tse/simd.h"
#include "../../tests/math/pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

namespace { uint64_t imageBase; }
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t address) { return address-imageBase; }
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"control bad target%llx/site%llx\n",(unsigned long long)target,(unsigned long long)site);
    std::exit(2);
}
[[noreturn]] void liftUnreached(uint64_t site) { liftBadTarget(site,site); }
template<class T> void put(void* p,T v) { std::memcpy(p,&v,sizeof v); }
struct State {
    alignas(16) std::array<uint8_t,0x68> channel{};
    alignas(16) std::array<uint8_t,0x520> history{};
    bool operator==(const State&) const = default;
};
int main(int argc,char** argv) {
    if(argc!=2 && argc!=3) return 2;
    const uint64_t cases=argc==3?std::strtoull(argv[2],nullptr,10):200000;
    if(!cases)return 2;
    auto image=pe::map(argv[1]);imageBase=image.base;
    using Update=void(__attribute__((ms_abi)) *)(void*,uint32_t,uint32_t);
    using Held=uint8_t(__attribute__((ms_abi)) *)(void*,uint32_t,float,const tse::veh::ControlQueryOptions*);
    const auto update=reinterpret_cast<Update>(image.va(0x6d58b0));
    const auto held=reinterpret_cast<Held>(image.va(0x6d6340));
    // Native GTA MXCSR from the same driving captures (DAZ off, flush-to-zero on).
    tse::simd::setcsr(0x9f80);
    State state{},initial{},expected{};
    alignas(16) std::array<uint8_t,0x2000> stack{};
    const uint64_t rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x100+8);
    const uint64_t channel=reinterpret_cast<uint64_t>(state.channel.data()+16);
    const uint64_t history=reinterpret_cast<uint64_t>(state.history.data()+16);
    std::mt19937_64 rng(0x6d58b0);
    uint64_t checks=0,positive=0,unchanged=0,nullHistory=0,wraps=0;
    for(uint64_t i=0;i<cases;++i) {
        if(i%257==0) {
            for(auto& b:state.channel)b=uint8_t(rng());
            for(auto& b:state.history)b=uint8_t(rng());
            // Native ring indices are6bits; all64 samples and surrounding guards retain independent bytes.
            put(reinterpret_cast<void*>(channel+0x39),uint8_t(rng()&63));
        }
        const bool hasHistory=i%17!=0;
        put(reinterpret_cast<void*>(channel+0x40),hasHistory?history:uint64_t(0));
        if(!hasHistory)++nullHistory;
        put(reinterpret_cast<void*>(channel),std::bit_cast<float>(uint32_t(rng())));
        put(reinterpret_cast<void*>(channel+0xc),std::bit_cast<float>(uint32_t(rng())));
        // Actual input metadata triples at+28 and native empty triple at3e0a758; no replacement policy.
        for(unsigned n=0;n<3;++n) {
            put(reinterpret_cast<void*>(channel+0x28+n*4),uint32_t(rng()));
            put(reinterpret_cast<void*>(image.va(0x3e0a758+n*4)),uint32_t(rng()));
        }
        if(i%11==0)put(reinterpret_cast<void*>(channel+0x34),uint32_t(-1));
        else if(i%11==1)std::memcpy(reinterpret_cast<void*>(channel+0x34),reinterpret_cast<void*>(channel+0x28),4);
        if(i%7==0)put(reinterpret_cast<void*>(channel+0x3c),uint32_t(rng()));
        const uint8_t phase=i%5==0?state.channel[16+0x38]:uint8_t(rng());
        if(phase==state.channel[16+0x38])++unchanged;
        const uint8_t oldIndex=state.channel[16+0x39];
        const uint32_t tick=i%13==0?uint32_t(-1):uint32_t(rng());
        initial=state;
        update(reinterpret_cast<void*>(channel),phase,tick);expected=state;
        if(oldIndex==63 && state.channel[16+0x39]==0)++wraps;
        state=initial;tse::veh::updateControlHistory(rsp,channel,phase,tick);
        checks+=2;
        if(state!=expected || std::memcmp(state.channel.data(),initial.channel.data(),16) ||
           std::memcmp(state.channel.data()+0x58,initial.channel.data()+0x58,16) ||
           std::memcmp(state.history.data(),initial.history.data(),16) ||
           std::memcmp(state.history.data()+0x510,initial.history.data()+0x510,16)) {
            std::fprintf(stderr,"history case%llu differs\n",(unsigned long long)i);return 1;
        }
        // Held query requires an existing native ring. Explicit positive/negative/zero/NaN thresholds,
        // option masks and time-underflow cases share the exact retained state from the native update.
        put(reinterpret_cast<void*>(channel+0x40),history);
        if(i%19==0) {
            put(reinterpret_cast<void*>(channel),1.0f);
            for(unsigned n=0;n<64;++n) {
                put(reinterpret_cast<void*>(history+n*0x14),i&1?1.0f:0.0f);
                put(reinterpret_cast<void*>(history+n*0x14+4),uint32_t(1000+n));
            }
            put(reinterpret_cast<void*>(channel+0x39),uint8_t(63));
            put(reinterpret_cast<void*>(channel+0x3a),uint8_t(1));
        }
        const uint32_t duration=i%19==0?100:uint32_t(rng());
        const float threshold=i%19==0?0.5f:std::bit_cast<float>(uint32_t(rng()));
        tse::veh::ControlQueryOptions options{i%19==0?0.0f:std::bit_cast<float>(uint32_t(rng())),
                                             i%19==0?8u:uint32_t(rng())};
        const auto beforeOptions=std::bit_cast<std::array<uint8_t,8>>(options);
        initial=state;
        const auto er=held(reinterpret_cast<void*>(channel),duration,threshold,&options);
        const auto pr=tse::veh::heldControl(rsp,channel,duration,threshold,options);
        positive+=er!=0;checks+=3;
        if(er!=pr || state!=initial || std::bit_cast<std::array<uint8_t,8>>(options)!=beforeOptions) {
            std::fprintf(stderr,"held case%llu result%u/%u state/options differ\n",(unsigned long long)i,er,pr);return 1;
        }
    }
    if(!positive || !unchanged || !nullHistory || !wraps)return 1;
    std::printf("vehicle control:%llu retained updates+queries/%llu checks0;positive%llu unchanged%llu null%llu wrap%llu\n",
                (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)positive,
                (unsigned long long)unchanged,(unsigned long long)nullHistory,(unsigned long long)wraps);
}

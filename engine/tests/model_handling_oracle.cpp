// Native model setup 1337d50/134b400: complete object/statistic writes, with original subtype getters and CRT.
#include <array>
#include <bit>
#include <random>
#include <fstream>
#include <map>
#include "tse/cache.h"
#include "gta_dump.h"
#include "tse/vehicle.h"
#include "tse/vehicle_handling.h"
#include "tse/vehicle_boot.h"
#include "tse/simd.h"
#include "boot.h"

namespace {
uint64_t imageBase;
template<class T> void put(void* p,T v) { std::memcpy(p,&v,sizeof v); }
struct State {
    std::array<uint8_t,0x560> model;
    std::array<uint8_t,0x180> handling;
    std::array<std::array<uint8_t,0x100>,8> sub;
    std::array<uint64_t,8> subPointers;
    std::array<uint64_t,4> handlingPointers;
};
}
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t address) { return address-imageBase; }
[[noreturn]] void liftBadTarget(uint64_t a,uint64_t b) { std::fprintf(stderr,"bad target %llx/%llx\n",(unsigned long long)a,(unsigned long long)b); std::exit(2); }
[[noreturn]] void liftUnreached(uint64_t a) { std::fprintf(stderr,"unreached %llx\n",(unsigned long long)a); std::exit(2); }
int main(int argc,char** argv) {
    if(argc!=2&&argc!=3&&argc!=5)return 2;
    gd::load_images(argv[1],tse::veh::kGtaBase); imageBase=gd::g_exe.base;
    gd::thread_setup(); // Wine sqrtf error paths read the native Windows TEB.
    tse::simd::setcsr(0x9f80);
    using Setup=void(__attribute__((ms_abi)) *)(void*);
    using Speed=void(__attribute__((ms_abi)) *)(void*,void*);
    auto native=reinterpret_cast<Setup>(G(0x1337d50));
    auto speed=reinterpret_cast<Speed>(G(0x134b400));
    const uint64_t cases=argc>=3?std::strtoull(argv[2],nullptr,10):200000;
    if(!cases)return 2;
    State s{},before{},expected{};
    std::array<uint8_t,23*20> stats{},expectedStats{};
    alignas(16) std::array<uint8_t,0x10000> stack{};
    uint64_t rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x1000+8);
    std::mt19937_64 rng(0x1337d50134b400ull);
    uint64_t checks=0,bad=0,trailer=0,empty=0,flying=0;
    auto check=[&](bool ok,uint64_t i,const char* what) { ++checks; if(!ok&&bad++<10)std::printf("case%llu %s differs\n",(unsigned long long)i,what); };
    auto floats=[&](auto& bytes) {
        for(size_t j=0;j+4<=bytes.size();j+=4) {
            // Ordinary signed finite inputs, signed zero, denormals, infinities and both NaN forms.
            static constexpr uint32_t special[]={0,0x80000000,1,0x807fffff,0x7f800000,0xff800000,0x7fc12345,0x7f812345};
            uint32_t v=rng()%8==0?special[rng()%8]:std::bit_cast<uint32_t>(float(int(rng()%200001)-100000)/128.f);
            put(bytes.data()+j,v);
        }
    };
    struct Services final : tse::traffic::TrafficServices {
        void call(LiftCpu&,uint64_t,bool) final {
            std::fprintf(stderr,"handling: unexpected external service\n");std::abort();
        }
    } services;
    tse::veh::BootVehicleBindings binding(services);
    uint64_t bootChecks=0;
    auto bootCall=[&](uint32_t root,uint64_t a,uint64_t b,uint64_t i) {
        tse::boot::CallbackRegisters registers{};
        for(auto& reg:registers.gpr)reg=rng();
        for(auto& lanes:registers.xmm)for(auto& lane:lanes)lane=uint32_t(rng());
        registers.gpr[1]=a;registers.gpr[2]=b;
        const auto initial=registers;
        tse::boot::runCallback(rsp,G(root),registers);
        bool preserved=registers.gpr[4]==rsp;
        for(unsigned reg:{3u,5u,6u,7u,12u,13u,14u,15u})preserved &= registers.gpr[reg]==initial.gpr[reg];
        for(unsigned reg=6;reg<16;++reg)preserved &= registers.xmm[reg]==initial.xmm[reg];
        check(preserved,i,"boot nonvolatile registers/entry stack");++bootChecks;
    };
    for(uint64_t i=0;i<cases;++i) {
        floats(s.model); floats(s.handling); floats(stats);
        for(auto& sub:s.sub)floats(sub);
        static constexpr uint32_t vts[]={0x2643ff0,0x263dfe0,0x263e020,0x263e080,0x263e0a0};
        const unsigned n=i%9;
        if(!n)++empty;
        for(unsigned j=0;j<8;++j) {
            const unsigned kind=(i+j)%5;
            put(s.sub[j].data(),imageBase+vts[kind]);
            put(s.sub[j].data()+0xc8,int32_t(i%2+1));
            s.subPointers[j]=(i+j)%7==0?0:(uint64_t)s.sub[j].data();
            if(j<n&&kind==1&&i%2==0&&s.subPointers[j])++flying;
        }
        put(s.handling.data()+0x158,(uint64_t)s.subPointers.data());
        put(s.handling.data()+0x160,uint16_t(n));
        s.handlingPointers.fill(0); s.handlingPointers[i%4]=(uint64_t)s.handling.data();
        put((void*)G(0x4359470),(uint64_t)s.handlingPointers.data());
        put((void*)G(0x471dc00),int32_t(23));
        put((void*)G(0x4713cc0),uint32_t(0xcbb2be0e)); // trailers model hash, native initialized global.
        put(s.model.data()+0x4b8,uint32_t(i%4));
        s.model[0x548]=uint8_t((i%23)|(i&0xe0));
        put(s.model.data()+0x340,uint32_t(i%11));
        put(s.model.data()+0x18,uint32_t(i%3==0?0xcbb2be0e:rng()));
        if(i%3==0)++trailer;
        before=s;
        std::memcpy((void*)G(0x471da34),stats.data(),stats.size());
        native(s.model.data()); expected=s;
        std::memcpy(expectedStats.data(),(void*)G(0x471da34),stats.size());
        s=before; std::memcpy((void*)G(0x471da34),stats.data(),stats.size());
        tse::veh::setupModelHandling(rsp,(uint64_t)s.model.data());
        check(s.model==expected.model,i,"model"); check(s.handling==expected.handling,i,"handling");
        check(s.sub==expected.sub,i,"subhandling");
        check(s.subPointers==expected.subPointers&&s.handlingPointers==expected.handlingPointers,i,"lists");
        check(std::memcmp((void*)G(0x471da34),expectedStats.data(),stats.size())==0,i,"class stats");
        s=before;std::memcpy((void*)G(0x471da34),stats.data(),stats.size());
        bootCall(0x1337d50,(uint64_t)s.model.data(),0,i);
        check(s.model==expected.model,i,"boot model");check(s.handling==expected.handling,i,"boot handling");
        check(s.sub==expected.sub,i,"boot subhandling");
        check(s.subPointers==expected.subPointers&&s.handlingPointers==expected.handlingPointers,i,"boot lists");
        check(std::memcmp((void*)G(0x471da34),expectedStats.data(),stats.size())==0,i,"boot class stats");bootChecks+=5;
        s=before; speed(s.model.data(),s.handling.data()); expected=s;
        s=before; tse::veh::handlingTopSpeed(rsp,(uint64_t)s.model.data(),(uint64_t)s.handling.data());
        check(std::memcmp(&s,&expected,sizeof s)==0,i,"speed whole state");
        s=before;bootCall(0x134b400,(uint64_t)s.model.data(),(uint64_t)s.handling.data(),i);
        check(std::memcmp(&s,&expected,sizeof s)==0,i,"boot speed whole state");++bootChecks;
    }
    std::printf("Model handling %llu cases/%llu checks/%llu mismatches; matching model%llu empty%llu flying%llu: %s\n",(unsigned long long)cases,(unsigned long long)checks,(unsigned long long)bad,(unsigned long long)trailer,(unsigned long long)empty,(unsigned long long)flying,bad?"FAIL":"PASS");
    std::printf("Actual boot model handling:%llu cases/%llu checks0; live input globals,registered native roots; %s\n",
        (unsigned long long)cases,(unsigned long long)bootChecks,bad?"FAIL":"PASS");
    if(argc==5) {
        tse::CacheFile cache(argv[3]);
        auto handling=cache.bytes("handling"),subs=cache.bytes("subhandling");
        std::ifstream file(argv[4],std::ios::binary);
        if(!file)return 2;
        auto read=[&](void* p,size_t n) { file.read((char*)p,n); if(!file)std::exit(2); };
        uint32_t count; read(&count,4);
        struct Live { std::array<uint8_t,0x170> h; std::vector<std::array<uint8_t,0x100>> sub; std::vector<bool> present; };
        std::map<uint32_t,Live> live;
        auto u32=[](const uint8_t* p) { uint32_t v;std::memcpy(&v,p,4);return v; };
        auto u64=[](const uint8_t* p) { uint64_t v;std::memcpy(&v,p,8);return v; };
        for(uint32_t k=0;k<count;++k) {
            uint64_t address; uint32_t n; Live l;
            read(&address,8); read(l.h.data(),l.h.size()); read(&n,4);
            l.sub.resize(n);
            for(auto& sub:l.sub) { read(&address,8); l.present.push_back(address!=0);read(sub.data(),sub.size()); }
            live.emplace(u32(l.h.data()+8),std::move(l));
        }
        uint64_t rawExact=0,runtimeExact=0,subExact=0,subTotal=0,weaponExcluded=0,cacheChecks=0;
        for(size_t off=0;off<handling.size();off+=0x170) {
            s={}; stats.fill(0);std::memcpy(s.handling.data(),handling.data()+off,0x170);
            const auto hash=u32(s.handling.data()+8);
            const auto it=live.find(hash); if(it==live.end())return 2;
            const Live& l=it->second;
            unsigned n;uint16_t nn;std::memcpy(&nn,s.handling.data()+0x160,2);n=nn;
            const uint64_t first=u64(s.handling.data()+0x158);
            if(n>8||n!=l.sub.size()||(first+n)*0x100>subs.size())return 2;
            std::array<int,8> types{};
            for(unsigned j=0;j<n;++j) {
                std::memcpy(s.sub[j].data(),subs.data()+(first+j)*0x100,0x100);
                const int typ=int32_t(u32(s.sub[j].data()));types[j]=typ;
                static const std::map<int,uint32_t> vt={{-1,0x2643ff0},{0,0x263dfc0},{1,0x263dfe0},{2,0x263dfe0},{3,0x263e020},{4,0x263e000},{5,0x263e060},{7,0x263e080},{8,0x263e0a0},{9,0x263e040},{10,0x263e0c0}};
                if(typ==-2) { s.subPointers[j]=0;continue; }
                put(s.sub[j].data(),imageBase+vt.at(typ));s.subPointers[j]=(uint64_t)s.sub[j].data();
            }
            auto equalHandling=[&]() { for(unsigned j=8;j<0x170;j+=4)if(!(j>=0x140&&j<0x160)&&u32(s.handling.data()+j)!=u32(l.h.data()+j))return false;return true; };
            rawExact+=equalHandling();
            put(s.handling.data()+0x158,(uint64_t)s.subPointers.data());
            s.handlingPointers[0]=(uint64_t)s.handling.data();
            put((void*)G(0x4359470),(uint64_t)s.handlingPointers.data());
            // Recorded TRAILER handling is shared by trailers; other model hashes cannot enter this fixup.
            put(s.model.data()+0x18,uint32_t(hash==0x5c27aa11?0xcbb2be0e:0));
            before=s;std::memcpy((void*)G(0x471da34),stats.data(),stats.size());
            native(s.model.data());expected=s;std::memcpy(expectedStats.data(),(void*)G(0x471da34),stats.size());
            s=before;std::memcpy((void*)G(0x471da34),stats.data(),stats.size());
            tse::veh::setupModelHandling(rsp,(uint64_t)s.model.data());
            check(std::memcmp(&s,&expected,sizeof s)==0,off/0x170,"cache native state");
            check(std::memcmp((void*)G(0x471da34),expectedStats.data(),stats.size())==0,off/0x170,"cache native stats");cacheChecks+=2;
            s=before;std::memcpy((void*)G(0x471da34),stats.data(),stats.size());
            bootCall(0x1337d50,(uint64_t)s.model.data(),0,off/0x170);
            check(std::memcmp(&s,&expected,sizeof s)==0,off/0x170,"cache boot state");
            check(std::memcmp((void*)G(0x471da34),expectedStats.data(),stats.size())==0,off/0x170,"cache boot stats");cacheChecks+=2;
            const bool hOkay=equalHandling();runtimeExact+=hOkay;check(hOkay,hash,"live handling");
            static const std::map<int,unsigned> sizes={{-1,8},{0,0x60},{1,0xd0},{2,0xd0},{3,0xb0},{4,0x40},{5,0x40},{7,0x30},{8,0x50},{10,0xc0}};
            for(unsigned j=0;j<n;++j) {
                const int typ=types[j];if(typ==9) { ++weaponExcluded;continue; }
                ++subTotal;bool okay=typ==-2?!l.present[j]:l.present[j];
                if(okay&&typ!=-2)for(unsigned k=8;k<sizes.at(typ);k+=4)if(!(typ==8&&k>=0x40&&k<0x48)&&u32(s.sub[j].data()+k)!=u32(l.sub[j].data()+k))okay=false;
                subExact+=okay;check(okay,hash,"live subhandling");
            }
        }
        std::printf("Installed cache: native %llu checks; raw handling%llu/%zu -> runtime%llu/%zu; subhandling%llu/%llu; weapon bodies excluded%llu; total mismatches%llu\n",(unsigned long long)cacheChecks,(unsigned long long)rawExact,handling.size()/0x170,(unsigned long long)runtimeExact,handling.size()/0x170,(unsigned long long)subExact,(unsigned long long)subTotal,(unsigned long long)weaponExcluded,(unsigned long long)bad);
    }
    return bad?1:0;
}

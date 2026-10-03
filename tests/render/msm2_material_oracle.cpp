// Native 0x2ae7140 writes MaterialGpuCB for 64 materials at a time. Only device registration, uniforms and
// dispatch are adapted; graph reads, half conversions, flags and default BRDF packing execute in the original.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include "../math/pe.h"
#include "msm2_hero.h"
#define MSABI __attribute__((ms_abi))
namespace {
std::array<uint32_t,64> indices;
std::array<uint32_t,64*24> records;
MSABI void nothing() {}
MSABI uint64_t zero() { return 0; }
MSABI void* allocate(void*,uint32_t bytes,uint32_t slot) {
    if(slot==1 && bytes==256) return indices.data();
    if(slot==2 && bytes==6144) return records.data();
    std::abort();
}
void jump(const pe::Image& e,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(e.va(rva));
    p[0]=0x48,p[1]=0xb8;
    const auto address=reinterpret_cast<uint64_t>(target);
    std::memcpy(p+2,&address,8);
    p[10]=0xff,p[11]=0xe0;
}
template<class T> void put(void* p,size_t offset,T value) { std::memcpy(static_cast<char*>(p)+offset,&value,sizeof value); }
}
int main() {
    const auto exe=pe::map(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    for(uint32_t rva:{0x2c64c30u,0x2ccb440u,0x2c64680u}) jump(exe,rva,reinterpret_cast<void*>(&nothing));
    for(uint32_t rva:{0x2caead0u,0x2c49640u}) jump(exe,rva,reinterpret_cast<void*>(&zero));
    jump(exe,0x2cc0e60,reinterpret_cast<void*>(&allocate));
    std::array<uint64_t,80> vtable;
    vtable.fill(reinterpret_cast<uint64_t>(&nothing));
    const uint64_t device=reinterpret_cast<uint64_t>(vtable.data());
    *reinterpret_cast<uint64_t*>(exe.va(0xc0bc770))=reinterpret_cast<uint64_t>(&device);
    *reinterpret_cast<uint8_t*>(exe.va(0xc0bcd40))=0;
    std::array<std::array<uint8_t,256>,64> materials{},graphs{};
    std::array<std::array<uint8_t,3*640>,64> passes{};
    std::array<std::array<uint32_t,16>,64> brdfs{};
    *reinterpret_cast<uint64_t*>(exe.va(0x9f16058))=reinterpret_cast<uint64_t>(materials.data());
    *reinterpret_cast<uint32_t*>(exe.va(0x9f160b4))=32767;
    std::array<int16_t,64> ids{};
    for(uint32_t i=0;i<64;++i) ids[i]=int16_t(i);
    struct List { void* data; uint32_t count,capacity; } list{ids.data(),64,64};
    const uint64_t input[2]{0,reinterpret_cast<uint64_t>(&list)};
    const auto run=reinterpret_cast<void(MSABI*)(const void*)>(exe.va(0x2ae7140));
    std::mt19937 random(17);
    size_t checks=0,failures=0,cases=0;
    constexpr uint32_t specials[]{0,0x80000000,1,0x80000001,0x007fffff,0x00800000,0x33800000,0x387fc000,
        0x38800000,0x3f800000,0xbf800000,0x477fe000,0x477ff000,0x7f800000,0xff800000,0x7fc00000,0x7f800001,0xffc12345};
    for(uint32_t batch=0;batch<3126;++batch) {
        std::array<tse::Msm2MaterialGpuInput,64> source;
        auto value=[&]() { return std::bit_cast<float>(batch<2 ? specials[random()%std::size(specials)] : uint32_t(random())); };
        for(uint32_t i=0;i<64;++i) {
            auto& m=source[i];
            m.flags=(uint64_t(random())<<32)|random(),m.graphFlags=(uint64_t(random())<<32)|random();
            m.runtimeFlags=random(),m.valueE0=random();
            m.value70=value(),m.value74=value(),m.value78=value();
            m.fadeStart=uint8_t(random()),m.fadeEnd=uint8_t(random()),m.valueB8=uint8_t(random()),m.valueF4=int16_t(random());
            const uint8_t count=uint8_t(random()%4);
            if(!count) m.runtimeFlags &= ~0x200u;
            for(uint32_t j=0;j<count;++j) {
                m.passes.push_back({(uint64_t(random())<<32)|random(),value(),value()});
                put(passes[i].data(),j*640+0x38,m.passes.back().flags);
                put(passes[i].data(),j*640+0x44,m.passes.back().value44);
                put(passes[i].data(),j*640+0x48,m.passes.back().value48);
            }
            for(auto& word:brdfs[i]) word=random();
            if(random()&1) m.brdf=&brdfs[i];
            put(materials[i].data(),0x40,reinterpret_cast<uint64_t>(graphs[i].data()));
            put(materials[i].data(),0x60,m.flags);put(materials[i].data(),0x68,m.runtimeFlags);
            put(materials[i].data(),0x70,m.value70);put(materials[i].data(),0x74,m.value74);put(materials[i].data(),0x78,m.value78);
            put(materials[i].data(),0xb8,m.valueB8);put(materials[i].data(),0xb9,m.fadeStart);put(materials[i].data(),0xba,m.fadeEnd);
            put(materials[i].data(),0xd8,reinterpret_cast<uint64_t>(m.brdf));put(materials[i].data(),0xe0,m.valueE0);
            put(materials[i].data(),0xf4,m.valueF4);
            put(graphs[i].data(),0x40,reinterpret_cast<uint64_t>(passes[i].data()));
            put(graphs[i].data(),0x98,m.graphFlags);put(graphs[i].data(),0xa6,count);
        }
        records.fill(0xcdcdcdcd),list.count=64;
        run(input);
        for(size_t i=0;i<64;++i) {
            const auto result=tse::msm2MaterialGpu(source[i]);
            ++cases;
            if(indices[i]!=i) { ++failures; std::printf("uniform index %zu != %u\n",i,indices[i]); }
            for(size_t word=0;word<24;++word) {
                ++checks;
                if(result[word]==records[i*24+word]) continue;
                if(failures++<12) std::printf("case %zu word %zu: port %08x native %08x\n",cases,word,result[word],records[i*24+word]);
            }
        }
    }
    std::printf("material: %zu cases, %zu words, %zu mismatches\n%s\n",cases,checks,failures,failures?"FAIL":"PASS");
    return failures?1:0;
}

// SceneObject initialization 0x2b16b20 and GPU packing 0x2b18450 against the original executable.
// No numeric adapters: the original uses its real matrix/half/dither helpers and Wine roundf.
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
template<class T> void put(void* p,size_t offset,T value) { std::memcpy(static_cast<char*>(p)+offset,&value,sizeof value); }
}
int main() {
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2";
    const auto exe=pe::map(install+"/Spider-Man2.exe");
    const auto ucrt=pe::map(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    *reinterpret_cast<uint64_t*>(exe.va(0x529b7d8))=ucrt.export_va("roundf");
    const auto init=reinterpret_cast<void(MSABI*)(void*,const void*)>(exe.va(0x2b16b20));
    const auto pack=reinterpret_cast<void(MSABI*)(const void*,void*)>(exe.va(0x2b18450));
    const auto table=tse::msm2ObjectDither(install);
    size_t failures=0,initChecks=0,packChecks=0;
    if(std::memcmp(table.data(),reinterpret_cast<void*>(exe.va(0xa018890)),512)) {
        std::puts("installed dither table differs from mapped original");return 1;
    }
    std::mt19937 rng(59);
    constexpr uint32_t special[]{0,0x80000000,1,0x80000001,0x7fffff,0x800000,0x38000000,0x3f000000,
        0xbf000000,0x3f800000,0xbf800000,0x477fe000,0x7f800000,0xff800000,0x7fc00000,0x7f800001,0xffc12345};
    const uint32_t previousCsr=simd::getcsr();
    for(uint32_t mode:{0u,0x8040u}) {
    simd::setcsr((previousCsr&~0x8040u)|mode);
    rng.seed(59);
    for(size_t n=0;n<200000;++n) {
        auto value=[&]() { return std::bit_cast<float>(n<2048?special[rng()%std::size(special)]:uint32_t(rng())); };
        tse::Msm2Matrix matrix;
        for(auto& v:matrix) v=value();
        if(n%8==0) matrix={1,0,0,0,0,1,0,0,0,0,1,0,float(int(rng()%4000)-2000),float(int(rng()%4000)-2000),float(int(rng()%4000)-2000),1};
        else if(n%8==1) {
            const float s=float(int(rng()%1000)-500)*.01f;
            matrix={s,0,0,0,0,s,0,0,0,0,s,0,0,0,0,1};
        }
        tse::Msm2SceneObject native,ported;
        for(auto& b:native) b=uint8_t(rng());
        ported=native;
        init(native.data(),matrix.data());
        tse::msm2InitSceneObject(ported,matrix);
        for(size_t byte=0;byte<native.size();++byte) {
            ++initChecks;
            if(native[byte]==ported[byte]) continue;
            if(failures++<12) std::printf("initialize csr%x case %zu byte %zx: port%02x native%02x\n",mode,n,byte,ported[byte],native[byte]);
        }
        // Alternate native initialization and arbitrary placed inputs, covering optional model/volume fields.
        if(n&1) {
            for(auto& b:native) b=uint8_t(rng());
            for(size_t i=0;i<16;++i) put(native.data(),i*4,value());
            for(size_t off:{0x4cu,0x70u,0x74u,0x78u}) put(native.data(),off,value());
        }
        std::array<uint8_t,192> model{},volume{},volumeExtra{};
        tse::Msm2ObjectGpuRefs refs;
        refs.model80=int16_t(rng()),refs.modelA4=int16_t(rng());
        refs.defaultModel=(n%4==0),refs.dither=&table;
        auto* modelPtr=refs.defaultModel?reinterpret_cast<uint8_t*>(exe.va(0xbd55640)):model.data();
        put(modelPtr,0x80,refs.model80),put(modelPtr,0xa4,refs.modelA4);
        put(native.data(),0x80,reinterpret_cast<uint64_t>(modelPtr));
        if(n%3==0) { put(native.data(),0xa6,int16_t(0));put(native.data(),0x9c,int16_t(0)); }
        tse::Msm2ObjectGpuRefs::Volume v{uint16_t(rng()),uint16_t(rng()),int16_t(rng()),uint8_t(rng()),uint8_t(rng()),uint32_t(rng()),uint32_t(rng())};
        put(volume.data(),0x40,v.flags40);put(volume.data(),0x44,v.value44);put(volume.data(),0x46,v.value46);
        put(volume.data(),0x78,v.value78);put(volume.data(),0xa8,reinterpret_cast<uint64_t>(volumeExtra.data()));
        volume[0xbe]=v.valueBE,volume[0xbf]=v.valueBF;put(volumeExtra.data(),0x14,v.valueB8);
        *reinterpret_cast<uint64_t*>(exe.va(0xc0bd450))=reinterpret_cast<uint64_t>(volume.data());
        put(native.data(),0x94,uint16_t(n%5==0?0xffff:0));
        if(n%5) refs.volume=&v;
        std::array<uint32_t,32> expected;expected.fill(0xcdcdcdcd);
        pack(native.data(),expected.data());
        const auto result=tse::msm2ObjectGpu(native,refs);
        for(size_t word=0;word<result.size();++word) {
            ++packChecks;
            if(result[word]==expected[word]) continue;
            if(failures++<12) std::printf("pack csr%x case %zu word %zu: port%08x native%08x\n",mode,n,word,result[word],expected[word]);
        }
    }
    }
    simd::setcsr(previousCsr);
    std::printf("objects: 400000 cases (both FTZ/DAZ modes), %zu initialization bytes, %zu GPU words, %zu mismatches\n%s\n",
                initChecks,packChecks,failures,failures?"FAIL":"PASS");
    return failures?1:0;
}

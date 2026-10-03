// SceneObject initialization 0x2b16b20 and GPU packing 0x2b18450 against the original executable.
// No numeric adapters: the original uses its real matrix/half/dither helpers and Wine roundf.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csetjmp>
#include <set>
#include <random>
#include "../math/pe.h"
#include "msm2_hero.h"
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> void put(void* p,size_t offset,T value) { std::memcpy(static_cast<char*>(p)+offset,&value,sizeof value); }
std::jmp_buf modelStop;
alignas(16) std::array<uint8_t,0x200> modelPlaced;
MSABI void placedHeader() { std::longjmp(modelStop,1); }
MSABI uint64_t nameIndex() { return 0; }
void jump(const pe::Image& image,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(image.va(rva));p[0]=0x48;p[1]=0xb8;
    const auto address=reinterpret_cast<uint64_t>(target);std::memcpy(p+2,&address,8);p[10]=0xff;p[11]=0xe0;
}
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
    // Execute the native DAT1/header placement prefix. Name registry lookup does not affect these fields;
    // stop only after the original +80/+a4 stores, before GPU/model streaming and skeleton placement.
    jump(exe,0x30bcfd0,reinterpret_cast<void*>(&nameIndex));
    jump(exe,0x2afc0e8,reinterpret_cast<void*>(&placedHeader));
    // Interior boundary has call-site stack alignment; CALL gives the host stub a normal MSABI entry.
    *reinterpret_cast<uint8_t*>(exe.va(0x2afc0e8)+11)=0xd0;
    const msm2::assets::Archives archives(install);
    std::set<std::string> models;
    for(const auto& suit:msm2::LoadSuitCatalogue(archives)) {
        auto collect=[&](const msm2::SuitVariant* variant) {
            for(const auto& part:msm2::ResolveSuit(archives,suit,variant).parts)
                if(!part.model.empty())models.insert(part.model.ends_with(".actor")?msm2::assets::ActorModel(archives,part.model):part.model);
        };
        collect(nullptr);for(const auto& variant:suit.variants)collect(&variant);
    }
    models.insert("characters/prop/prop_web_cone/prop_web_cone_spread_reduced.model");
    size_t modelChecks=0;
    const auto place=reinterpret_cast<bool(MSABI*)(void*,const void*,void*,void*,uint32_t)>(exe.va(0x2afbfc0));
    for(const auto& path:models) {
        auto bytes=archives.Extract(path);const msm2::assets::Dat1 data(bytes);
        const auto loaded=msm2::assets::LoadModel(archives,path);
        modelPlaced.fill(0);
        if(!setjmp(modelStop)) {
            place(modelPlaced.data(),data.base,nullptr,nullptr,0);
            std::fprintf(stderr,"model header stop not reached: %s\n",path.c_str());return 1;
        }
        for(size_t i=0;i<2;++i) {
            int16_t expected;std::memcpy(&expected,modelPlaced.data()+(i?0xa4:0x80),2);++modelChecks;
            if(expected!=loaded.sceneFields[i]) {++failures;std::printf("model %s field%zu: %d/%d\n",path.c_str(),i,loaded.sceneFields[i],expected);}
        }
    }
    std::printf("native model header: %zu installed models/%zu fields/%zu total mismatches\n",models.size(),modelChecks,failures);
    std::printf("objects: 400000 cases (both FTZ/DAZ modes), %zu initialization bytes, %zu GPU words, %zu mismatches\n%s\n",
                initChecks,packChecks,failures,failures?"FAIL":"PASS");
    return failures?1:0;
}

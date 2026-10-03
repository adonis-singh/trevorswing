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
#include "msm2/ledge.h"
#include "msm2/webmesh_tube.h"
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> void put(void* p,size_t offset,T value) { std::memcpy(static_cast<char*>(p)+offset,&value,sizeof value); }
std::jmp_buf modelStop;
alignas(16) std::array<uint8_t,0x200> modelPlaced;
MSABI void placedHeader() { std::longjmp(modelStop,1); }
MSABI uint64_t nameIndex() { return 0; }
MSABI uint64_t instanceStorage() { return 0; }
MSABI void instanceDirty() {}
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
    // Original CRT initializer completes the runtime identity at a019980.
    reinterpret_cast<void(MSABI*)()>(exe.va(0x294fa0))();
    const auto init=reinterpret_cast<void(MSABI*)(void*,const void*)>(exe.va(0x2b16b20));
    const auto pack=reinterpret_cast<void(MSABI*)(const void*,void*)>(exe.va(0x2b18450));
    const auto transform=reinterpret_cast<void(MSABI*)(void*,const void*,const void*,const void*)>(exe.va(0x2cf5bd0));
    const auto classified=reinterpret_cast<void(MSABI*)(void*,const void*,const void*,const void*,uint8_t,const void*)>(exe.va(0x2cf5cb0));
    const auto frustum=reinterpret_cast<bool(MSABI*)(const void*,const void*,float)>(exe.va(0x2c6e280));
    const auto table=tse::msm2ObjectDither(install);
    size_t failures=0,initChecks=0,packChecks=0,transformChecks=0,classifiedChecks=0,frustumChecks=0;
    std::vector<uint64_t> registry(0x40000);
    put(reinterpret_cast<void*>(exe.base),0xc0bdbf8,reinterpret_cast<uint64_t>(registry.data()));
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
        // Whole native placement keeps the same 128-byte model/curve prefix.
        // Compare every byte (including caller-owned fields) and its actual dirty
        // registry side effect; the matrix classifier is not stubbed.
        msm2::Mat4 m;std::memcpy(&m,matrix.data(),sizeof m);
        const msm2::Vec3 centre{value(),value(),value()},half{value(),value(),value()};
        const std::array<float,4> sphere{centre.x,centre.y,centre.z,value()};
        const uint32_t id=n%3?uint32_t(rng()):0,word=(id>>6)&0x3ffff;
        put(native.data(),0x64,id);
        msm2::ledge::CurveXform header;std::memcpy(&header,native.data(),sizeof header);
        const float clock=value();put(reinterpret_cast<void*>(exe.base),0xc10e6f4,clock);
        const uint64_t initial=(uint64_t(rng())<<32)|rng();registry[word]=initial;
        const size_t neighbour=(word+1)%registry.size();const uint64_t guard=(uint64_t(rng())<<32)|rng();registry[neighbour]=guard;
        transform(native.data(),matrix.data(),sphere.data(),&half);
        const auto dirty=msm2::ledge::SetHeader(header,m,centre,sphere[3],half,clock);
        for(size_t byte=0;byte<sizeof header;++byte) {
            ++transformChecks;const auto result=reinterpret_cast<const uint8_t*>(&header)[byte];
            if(native[byte]!=result&&failures++<12)
                std::printf("transform csr%x case%zu byte%zx: port%02x native%02x\n",mode,n,byte,result,native[byte]);
        }
        const uint64_t expectedDirty=initial|(id?(uint64_t(1)<<(id&63)):0);
        transformChecks+=3;
        if((dirty!=id||registry[word]!=expectedDirty||registry[neighbour]!=guard)&&failures++<12)
            std::printf("transform dirty csr%x case%zu id%x result%x\n",mode,n,id,dirty);
        // Caller-provided classes include high bits: native OR does not mask them.
        const uint8_t cls=uint8_t(rng());const msm2::Vec3 scale{value(),value(),value()};
        std::memcpy(&header,native.data(),sizeof header);registry[word]=initial;
        classified(native.data(),matrix.data(),sphere.data(),&half,cls,&scale);
        const auto classifiedDirty=msm2::ledge::SetHeaderClassified(header,m,centre,sphere[3],half,cls,scale,clock);
        for(size_t byte=0;byte<sizeof header;++byte) {
            ++classifiedChecks;const auto result=reinterpret_cast<const uint8_t*>(&header)[byte];
            if(native[byte]!=result&&failures++<12)
                std::printf("classified csr%x case%zu byte%zx: port%02x native%02x\n",mode,n,byte,result,native[byte]);
        }
        classifiedChecks+=3;
        if((classifiedDirty!=id||registry[word]!=expectedDirty||registry[neighbour]!=guard)&&failures++<12)
            std::printf("classified dirty csr%x case%zu id%x result%x\n",mode,n,id,classifiedDirty);
        std::array<std::array<float,4>,6> planes;
        for(auto& plane:planes)for(auto& v:plane)v=value();
        msm2::Vec3 sphereCentre=centre;float sphereRadius=sphere[3];
        if(n%8<4) {
            sphereCentre={0,0,0};sphereRadius=.5f;
            for(size_t i=0;i<6;++i) {planes[i]={};planes[i][i/2]=i%2?-1.f:1.f;planes[i][3]=1;}
            if(n%8==1)planes[(n/8)%6][3]=-.5f;
            if(n%8==2)planes[(n/8)%6][3]=value();
            if(n%8==3)sphereCentre={value(),value(),value()};
        }
        std::array<uint8_t,0x340> view{};std::memcpy(view.data()+0x2e0,planes.data(),96);
        const bool nativeVisible=frustum(view.data(),&sphereCentre,sphereRadius);
        const bool portVisible=msm2::SplineSphereInFrustum(planes,sphereCentre,sphereRadius);++frustumChecks;
        if(nativeVisible!=portVisible&&failures++<12)std::printf("frustum csr%x case%zu: port%d native%d\n",mode,n,portVisible,nativeVisible);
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
    // Full native template + rigid placement + GPU builder. Only external
    // instance storage/registry notification are stubbed; numeric placement,
    // model flag mapping, half conversion and dither run original code.
    jump(exe,0x2b13070,reinterpret_cast<void*>(&instanceStorage));
    jump(exe,0x2cf6400,reinterpret_cast<void*>(&instanceDirty));
    const auto makeTemplate=reinterpret_cast<void*(MSABI*)(void*)>(exe.va(0x2b122f0));
    const auto rigidPlace=reinterpret_cast<bool(MSABI*)(void*,const void*,const void*,bool,bool)>(exe.va(0x2b19ac0));
    size_t templateChecks=0,rigidChecks=0;
    for(uint32_t mode:{0u,0x8040u}) {
        simd::setcsr((previousCsr&~0x8040u)|mode);rng.seed(2819);
        for(size_t n=0;n<100000;++n) {
            auto value=[&]() {return std::bit_cast<float>(n<2048?special[rng()%std::size(special)]:uint32_t(rng()));};
            tse::Msm2SceneObject description,ported,native;
            for(auto& byte:description)byte=uint8_t(rng());
            ported=description;makeTemplate(description.data());tse::msm2InitSceneTemplate(ported);
            for(size_t byte=0;byte<description.size();++byte) {
                ++templateChecks;
                if(description[byte]!=ported[byte]&&failures++<12)
                    std::printf("template csr%x case%zu byte%zx: port%02x native%02x\n",mode,n,byte,ported[byte],description[byte]);
            }
            for(size_t i=0;i<16;++i)put(description.data(),4*i,value());
            description[0x5c]=uint8_t(rng());
            for(size_t offset:{0x70u,0x74u,0x78u})put(description.data(),offset,value());
            put(description.data(),0x88,(uint64_t(rng())<<32)|rng());
            for(size_t offset:{0x9au,0x9cu,0xa6u,0xf0u,0xf2u,0xf4u,0xf6u,0xf8u,0xfau})
                put(description.data(),offset,uint16_t(rng()));
            description[0xac]=uint8_t(rng());
            put(description.data(),0x112,uint16_t(0));
            for(size_t offset:{0x124u,0x128u,0x12cu})put(description.data(),offset,uint32_t(0));
            msm2::assets::Model source;const uint8_t kind=uint8_t(rng());
            source.sceneKind=kind;
            source.sceneFields={int16_t(rng()),int16_t(rng())};
            for(auto& x:source.boundsSphere)x=value();for(auto& x:source.boundsHalf)x=value();
            alignas(16) std::array<uint8_t,0x200> model{};
            put(model.data(),0x40,(uint64_t(rng())<<32)|rng());model[0x56]=kind;
            put(model.data(),0x80,source.sceneFields[0]);put(model.data(),0xa4,source.sceneFields[1]);
            std::memcpy(model.data()+0xe0,source.boundsSphere.data(),16);
            std::memcpy(model.data()+0xf0,source.boundsHalf.data(),12);
            native.fill(0);makeTemplate(native.data());put(native.data(),0x64,uint32_t(0));
            if(!rigidPlace(native.data(),model.data(),description.data(),false,true)) {
                std::puts("native rigid placement returned false");return 1;
            }
            std::array<uint32_t,32> expected;pack(native.data(),expected.data());
            const auto result=tse::msm2RigidObjectGpu(description,source,table);
            for(size_t word=0;word<result.size();++word) {
                ++rigidChecks;
                if(result[word]!=expected[word]&&failures++<12)
                    std::printf("rigid csr%x case%zu word%zu: port%08x native%08x\n",mode,n,word,result[word],expected[word]);
            }
        }
    }
    simd::setcsr(previousCsr);
    // Execute the native DAT1/header placement prefix. Name registry lookup does not affect these fields;
    // stop after the original kind/header stores, before bounds-dependent bit9,
    // GPU/model streaming and skeleton placement.
    jump(exe,0x30bcfd0,reinterpret_cast<void*>(&nameIndex));
    jump(exe,0x2afc141,reinterpret_cast<void*>(&placedHeader));
    // Interior boundary has call-site stack alignment; CALL gives the host stub a normal MSABI entry.
    *reinterpret_cast<uint8_t*>(exe.va(0x2afc141)+11)=0xd0;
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
    const auto swing=msm2::assets::LoadConfig(archives,"configs/hero/hero_swingconfig.config");
    const auto knots=msm2::assets::LoadConfig(archives,swing.content.at("RopeManagerData").at("KnotListConfig").text);
    for(const auto& knot:knots.content.at("KnotList").items)models.insert(knot.at("KnotModel").text);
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
        for(size_t i=0;i<7;++i) {
            const auto* source=i<4?loaded.boundsSphere.data()+i:loaded.boundsHalf.data()+i-4;
            uint32_t expected,result;std::memcpy(&expected,modelPlaced.data()+0xe0+4*i,4);std::memcpy(&result,source,4);++modelChecks;
            if(expected!=result) {++failures;std::printf("model %s bounds%zu: %08x/%08x\n",path.c_str(),i,result,expected);}
        }
        uint64_t flags;std::memcpy(&flags,modelPlaced.data()+0x40,8);modelChecks+=2;
        if(flags!=loaded.headerFlags||modelPlaced[0x56]!=loaded.sceneKind) {
            ++failures;std::printf("model %s header flags/kind differ\n",path.c_str());
        }
    }
    std::printf("native model header: %zu installed models/%zu fields/%zu total mismatches\n",models.size(),modelChecks,failures);
    std::printf("classified placement: %zu whole-header/dirty checks\n",classifiedChecks);
    std::printf("sphere frustum: %zu original return checks\n",frustumChecks);
    std::printf("native template: %zu bytes; rigid placement: %zu GPU words\n",templateChecks,rigidChecks);
    std::printf("objects: 400000 cases (both FTZ/DAZ modes), %zu transform/dirty checks, %zu initialization bytes, %zu GPU words, %zu mismatches\n%s\n",
                transformChecks,initChecks,packChecks,failures,failures?"FAIL":"PASS");
    return failures?1:0;
}

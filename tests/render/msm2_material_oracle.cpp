// Native 0x2ae7140 writes MaterialGpuCB for 64 materials at a time. Only device registration, uniforms and
// dispatch are adapted; graph reads, half conversions, flags and default BRDF packing execute in the original.
#include <array>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <memory>
#include <map>
#include "msm2/suits.h"
#include "../math/pe.h"
#include "msm2_hero.h"
#define MSABI __attribute__((ms_abi))
namespace {
std::array<uint32_t,64> indices;
std::array<uint32_t,64*24> records;
std::vector<std::unique_ptr<uint8_t[]>> allocations;
void* graph = nullptr;
uint64_t readyAddress = 0;
size_t furTextureCalls=0;
MSABI void* graphOf() { return graph; }
// Terminal texture lookup: native fallback handle is returned, and the original four authored lookups still run.
// These handles are not read by MaterialGpu's numeric writer; texture pixels are checked separately.
MSABI void* textureOf(void*,const char* path,void* fallback,void*,const char*) {
    if(!path||!fallback)std::abort();++furTextureCalls;return fallback;
}
MSABI void* assetAllocate(uint32_t bytes) {
    allocations.push_back(std::make_unique<uint8_t[]>(bytes));
    return allocations.back().get();
}
MSABI uint8_t ready(void* material) { reinterpret_cast<void(MSABI*)(void*)>(readyAddress)(material); return 1; }
MSABI void* copy(void* dst,const void* src,size_t bytes) { return std::memcpy(dst,src,bytes); }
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
    std::printf("material records: %zu cases, %zu words, %zu mismatches\n",cases,checks,failures);
    // The original asset initializer itself reads the DAT1. Only graph compilation/residency and the
    // graph texture/constant rebinding are adapted; its material header initialization is not replicated here.
    readyAddress=exe.va(0x2ae5160);
    for(uint32_t rva:{0x2aec550u,0x2aed270u}) jump(exe,rva,reinterpret_cast<void*>(&graphOf));
    for(uint32_t rva:{0x295f430u,0x2aedbc0u,0x2aed930u,0x2af3820u}) jump(exe,rva,reinterpret_cast<void*>(&nothing));
    jump(exe,0x30bcfd0,reinterpret_cast<void*>(&zero));
    jump(exe,0x2af3750,reinterpret_cast<void*>(&assetAllocate));
    jump(exe,0x2ae6a50,reinterpret_cast<void*>(&ready));
    jump(exe,0x2da2d50,reinterpret_cast<void*>(&textureOf));
    jump(exe,0x506fbf9,reinterpret_cast<void*>(&copy));
    msm2::assets::Archives archives(std::string(std::getenv("HOME"))+"/Games/MSM2");
    const msm2::assets::Dag dag(std::string(std::getenv("HOME"))+"/Games/MSM2");
    std::map<uint64_t,std::string> paths;
    auto addPart=[&](const std::string& part,auto& self)->void {
        for(const auto& dependency:dag.Dependencies(part)) {
            if(dependency.ends_with(".material")) paths.try_emplace(msm2::assets::AssetId(dependency),dependency);
            if(dependency.ends_with(".model") || (part.ends_with(".actor") && dependency.ends_with(".actor"))) self(dependency,self);
        }
    };
    for(const auto& suit:msm2::LoadSuitCatalogue(archives)) {
        auto add=[&](const msm2::SuitVariant* variant) {
            const auto look=msm2::ResolveSuit(archives,suit,variant);
            for(const auto& part:look.parts) if(!part.model.empty()) addPart(part.model,addPart);
            for(const auto& override:look.materials) if(!override.material.empty()) paths.try_emplace(msm2::assets::AssetId(override.material),override.material);
        };
        add(nullptr);
        for(const auto& variant:suit.variants) add(&variant);
    }
    size_t assetCases=0,assetWords=0,specialized=0,defaultGraphs=0,furCases=0,furWords=0;
    std::vector<std::string> names;
    for(const auto& [id,name]:paths) names.push_back(name);
    const auto load=reinterpret_cast<uint8_t(MSABI*)(void*,const void*)>(exe.va(0x2ae5dc0));
    const auto defaults=tse::Msm2MaterialSettings::Defaults();
    using Init=uint8_t(MSABI*)(void*);
    reinterpret_cast<Init>(exe.va(0x2fec860))(reinterpret_cast<void*>(exe.va(0xc144158)));
    reinterpret_cast<Init>(exe.va(0x2feca60))(reinterpret_cast<void*>(exe.va(0xc144170)));
    reinterpret_cast<Init>(exe.va(0x2fec590))(reinterpret_cast<void*>(exe.va(0xc144190)));
    const std::array<float,6> fields{defaults.value158,defaults.value170,defaults.value174,defaults.value178,defaults.value1D8,defaults.value1DC};
    constexpr std::array<uint32_t,6> locations{0xc144158,0xc144170,0xc144174,0xc144178,0xc1441d8,0xc1441dc};
    for(size_t i=0;i<fields.size();++i) {
        uint32_t original;std::memcpy(&original,reinterpret_cast<void*>(exe.va(locations[i])),4);
        if(std::bit_cast<uint32_t>(fields[i])!=original) { ++failures;std::printf("native setting default +%x differs\n",locations[i]); }
    }
    for(const auto settings:{defaults,tse::Msm2MaterialSettings{.25f,.2f,.1f,.001f,.3f,.2f},
                            tse::Msm2MaterialSettings{0,0,0,0,.1f,.8f}}) {
        *reinterpret_cast<float*>(exe.va(0xc144158))=settings.value158;
        *reinterpret_cast<float*>(exe.va(0xc144170))=settings.value170;
        *reinterpret_cast<float*>(exe.va(0xc144174))=settings.value174;
        *reinterpret_cast<float*>(exe.va(0xc144178))=settings.value178;
        *reinterpret_cast<float*>(exe.va(0xc1441d8))=settings.value1D8;
        *reinterpret_cast<float*>(exe.va(0xc1441dc))=settings.value1DC;
        for(size_t start=0;start<names.size();start+=64) {
            allocations.clear();
            std::array<std::array<uint32_t,24>,64> expected;
            std::array<bool,64> present{};
            for(size_t i=0;i<64;++i) {
                const auto& name=names[std::min(start+i,names.size()-1)];
                const auto bytes=archives.Extract(name);
                const msm2::assets::Dat1 dat(bytes);
                uint16_t sectionCount,extraCount;
                std::memcpy(&sectionCount,dat.base+12,2),std::memcpy(&extraCount,dat.base+14,2);
                const char* built=dat.String(16+12*sectionCount+8*extraCount);
                uint64_t flags;std::memcpy(&flags,dat.Section(0xE1275683).data()+8,8);
                if(flags&0x08000000) {
                    if(specialized++<12) std::printf("specialized material family flags %llx: %s\n",static_cast<unsigned long long>(flags),name.c_str());
                    materials[i].fill(0);continue;
                }
                if(!(flags&0x10000000)&&!dat.Has(0xBBFC8900) && built[std::strlen(built)+1]==0) {
                    ++defaultGraphs;
                    std::printf("unresolved standard material graph dependency: %s\n",name.c_str());
                    ++failures;materials[i].fill(0);continue;
                }
                const auto material=msm2::assets::LoadMaterial(archives,name);
                expected[i]=tse::msm2MaterialGpu(material,settings);
                materials[i].fill(0),graphs[i].fill(0),passes[i].fill(0);
                graphs[i][0]=4,graphs[i][0xae]=255,graphs[i][0xaf]=255;
                if(material.graphPasses.size()>3) { std::fprintf(stderr,"too many test graph passes: %s\n",name.c_str()); return 1; }
                for(size_t j=0;j<material.graphPasses.size();++j) {
                    const auto& p=material.graphPasses[j];
                    put(passes[i].data(),j*640+0x38,p.flags);
                    put(passes[i].data(),j*640+0x40,p.value110);
                    put(passes[i].data(),j*640+0x44,p.value114);
                    put(passes[i].data(),j*640+0x4c,p.value118);
                    graphs[i][0xa7]=p.type;
                }
                put(graphs[i].data(),0x40,reinterpret_cast<uint64_t>(passes[i].data()));
                put(graphs[i].data(),0x98,material.graphFlags);
                put(graphs[i].data(),0xa6,uint8_t(material.graphPasses.size()));
                put(graphs[i].data(),0xb2,material.graphValueF4);
                std::memcpy(graphs[i].data()+0xb8,material.graphBrdfDefaults.data(),64);
                graph=graphs[i].data();
                if(!load(materials[i].data(),dat.base)) { std::fprintf(stderr,"native asset initialization failed: %s\n",name.c_str());return 1; }
                present[i]=start+i<names.size();
                if(present[i]&&material.fur) {
                    ++furCases;
                    const auto* placed=reinterpret_cast<const uint8_t*>(*reinterpret_cast<const uint64_t*>(materials[i].data()+0x58));
                    if(!placed)std::abort();
                    for(size_t word=0;word<9;++word) {
                        uint32_t actual;std::memcpy(&actual,placed+word*4,4);++furWords;failures+=actual!=material.fur->words[word];
                    }
                    uint64_t wind;std::memcpy(&wind,placed+0x24,8);++furWords;failures+=wind!=0;
                }
            }
            list.count=64;
            run(input);
            for(size_t i=0;i<64;++i) if(present[i]) {
                ++assetCases;
                for(size_t word=0;word<24;++word) {
                    ++assetWords;
                    if(expected[i][word]==records[i*24+word]) continue;
                    if(failures++<12) std::printf("asset %s word %zu: port %08x native %08x\n",names[start+i].c_str(),word,expected[i][word],records[i*24+word]);
                }
            }
        }
    }
    std::printf("suit assets: %zu unique materials, %zu cases, %zu words, %zu specialized / %zu unresolved standard graph dependencies\n%s\n",
                names.size(),assetCases,assetWords,specialized,defaultGraphs,failures?"FAIL":"PASS");
    std::printf("native fur initialization:%zu cases/%zu authored+wind words/%zu original texture lookups\n",
                furCases,furWords,furTextureCalls);
    return failures?1:0;
}

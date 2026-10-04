// Whole native fur batch2b08850. Only terminal device/uniform/texture/program services are adapted;
// original b4/b2 writes, clamping, unordered VS selection and CVTT instance count execute in the PE.
#include "msm2_hero.h"
#include "../math/pe.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#define MSABI __attribute__((ms_abi))
namespace {
struct Record {tse::Msm2FurGpu gpu;uint32_t vertex=0,pixel=0;bool drawn=false;};
std::vector<Record> records;
std::array<uint32_t,8> materialPrior;
uint64_t context,device;
bool aligned=false;
MSABI void nothing() {}
MSABI uint8_t alignment() {return aligned;}
MSABI void* uniform(void* owner,uint32_t bytes,uint32_t slot,uint32_t align,uint32_t flags) {
    if(reinterpret_cast<uint64_t>(owner)!=device||bytes!=32||flags!=2)std::abort();
    if(slot==4&&align==1) {records.emplace_back();return records.back().gpu.model.data();}
    if(slot==2&&align==(aligned?1u:16u)) {records.back().gpu.material=materialPrior;return records.back().gpu.material.data();}
    std::abort();
}
MSABI uint64_t vertex(uint32_t id) {records.back().vertex=id;return 0x12340000ull+id;}
MSABI uint64_t pixel(uint32_t id) {records.back().pixel=id;return 0x56780000ull+id;}
MSABI void pipeline(void* owner,const void* data) {
    const uint64_t expected[]{0x12340000ull+records.back().vertex,0,0,0,uint64_t(4)<<32};
    if(reinterpret_cast<uint64_t>(owner)!=context||std::memcmp(data,expected,sizeof(expected)))std::abort();
}
MSABI void bindPixel(void* owner,uint64_t state,uint32_t a,uint32_t b) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state!=0x56780000ull+records.back().pixel||a||b)std::abort();
}
MSABI void draw(void* owner,uint32_t indices,uint64_t instances,uint32_t firstIndex,int32_t baseVertex,uint32_t firstInstance) {
    if(reinterpret_cast<uint64_t>(owner)!=device||indices!=36||firstIndex!=7||baseVertex||firstInstance)std::abort();
    records.back().gpu.instances=std::bit_cast<int64_t>(instances);records.back().drawn=true;
}
void jump(const pe::Image& e,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(e.va(rva));p[0]=0x48,p[1]=0xb8;
    const auto address=reinterpret_cast<uint64_t>(target);std::memcpy(p+2,&address,8);p[10]=0xff,p[11]=0xe0;
}
template<class T>void put(void* p,size_t offset,T value) {std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof(value));}
}
int main() {
    const auto image=pe::map(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    for(uint32_t rva:{0x29f4a70u,0x2c654d0u,0x2cc5990u,0x2aea040u,0x2c65a60u,0x2c64680u,0x29785f0u})
        jump(image,rva,reinterpret_cast<void*>(&nothing));
    jump(image,0x2ccb440,reinterpret_cast<void*>(&alignment));
    jump(image,0x2cc0e60,reinterpret_cast<void*>(&uniform));
    jump(image,0x2caed70,reinterpret_cast<void*>(&vertex));jump(image,0x2caec90,reinterpret_cast<void*>(&pixel));
    jump(image,0x2c64e90,reinterpret_cast<void*>(&pipeline));
    std::array<uint64_t,48> vtable{};vtable.fill(reinterpret_cast<uint64_t>(&nothing));
    vtable[9]=reinterpret_cast<uint64_t>(&bindPixel);vtable[20]=reinterpret_cast<uint64_t>(&draw);
    const uint64_t object=reinterpret_cast<uint64_t>(vtable.data());device=reinterpret_cast<uint64_t>(&object);
    context=image.va(0xc0bc770);put(reinterpret_cast<void*>(context),0,device);
    put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,uint8_t(0));
    put(reinterpret_cast<void*>(image.va(0xc0bc4b4)),0,uint32_t(71));
    put(reinterpret_cast<void*>(image.va(0xc0bc4b8)),0,uint32_t(83));
    put(reinterpret_cast<void*>(image.va(0xc0ba9c8)),0,uint32_t(97));
    std::array<uint8_t,0x1ba0> view{};put(reinterpret_cast<void*>(image.va(0xc0b17a0)),0,reinterpret_cast<uint64_t>(view.data()));
    std::array<uint32_t,4> subset{36,0,7,0};
    put(reinterpret_cast<void*>(image.va(0x9f167a8)),0,uint32_t(1));put(reinterpret_cast<void*>(image.va(0x9f16790)),0,uint32_t(0));
    put(reinterpret_cast<void*>(image.va(0x9f167c0)),0,reinterpret_cast<uint64_t>(subset.data()));
    std::array<std::array<uint8_t,0x60>,4> textures{};
    std::array<uint8_t,0x80> entry{},material{},fur{};
    put(entry.data(),0x48,reinterpret_cast<uint64_t>(material.data()));put(entry.data(),0x78,reinterpret_cast<uint64_t>(fur.data()));
    for(size_t i=0;i<textures.size();++i)put(fur.data(),0x30+8*i,reinterpret_cast<uint64_t>(textures[i].data()));
    const uint64_t list[]{0,reinterpret_cast<uint64_t>(entry.data())};
    const auto run=reinterpret_cast<void(MSABI*)(const void*,int32_t)>(image.va(0x2b08850));
    std::mt19937 random(0x2b08850);size_t checks=0,differences=0,wind=0,preserved=0;
    constexpr uint32_t special[]{0,0x80000000,1,0x80000001,0x007fffff,0x00800000,0x3f000000,0x3f800000,
        0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345,0xffa12345};
    records.reserve(1);
    for(uint32_t n=0;n<200000;++n) {
        auto bits=[&] {return n<256?special[random()%std::size(special)]:uint32_t(random());};
        for(size_t offset=0;offset<0x2c;offset+=4)put(fur.data(),offset,bits());
        for(auto& word:materialPrior)word=random();
        const uint32_t layersBits=n%3?std::bit_cast<uint32_t>(1.f+float(random()%128)/3.f):bits();
        const float layers=std::bit_cast<float>(layersBits),viewWind=std::bit_cast<float>(bits());
        const uint32_t length=bits();put(entry.data(),0x70,layersBits);put(entry.data(),0x74,length);
        put(view.data(),0x1b94,viewWind);aligned=n&1;
        records.clear();run(list,1);
        if(records.size()!=1||!records.front().drawn)std::abort();
        tse::Msm2FurGpu expected;expected.material=materialPrior;tse::msm2FurGpu(expected,fur,layers,length,viewWind);
        const auto& actual=records.front();
        for(size_t i=0;i<8;++i) {
            checks+=2;differences+=actual.gpu.model[i]!=expected.model[i];differences+=actual.gpu.material[i]!=expected.material[i];
        }
        checks+=3;differences+=actual.gpu.instances!=expected.instances;
        differences+=actual.vertex!=(expected.windShader?83u:71u);differences+=actual.pixel!=97;
        wind+=expected.windShader;preserved+=actual.gpu.material[6]==materialPrior[6]&&actual.gpu.material[7]==materialPrior[7];
        if(differences&&n<12)std::printf("fur case%u accumulated%zu differences\n",n,differences);
    }
    records.clear();run(list,0);run(list,-1); // native empty/negative batches emit no draw records
    ++checks;differences+=!records.empty();
    bool guarded=false;try {tse::Msm2FurGpu out;tse::msm2FurGpu(out,{fur.data(),0x2b},1,0,0);}catch(const std::invalid_argument&){guarded=true;}
    differences+=!guarded;
    std::printf("native fur batch:200000 cases/%zu record/count/program checks/%zu differences,%zu wind,%zu preserved tails,guard%u\n%s\n",
                checks,differences,wind,preserved,unsigned(guarded),differences?"FAIL":"PASS");
    return differences?1:0;
}

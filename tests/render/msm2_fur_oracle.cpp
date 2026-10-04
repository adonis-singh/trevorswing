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
// Enter the original LoD block with its actual source registers/frame locals.
// Its original 2c92540/2b4b370/2b597e0/2b596e0 helpers remain untouched.
// The following pass-queue append is replaced by RET; no LoD instruction is replaced.
extern "C" {uint64_t nativeFurLod=0;}
extern "C" {uint64_t nativeFurMap=0;}
extern "C" __attribute__((naked,noinline)) void runFurLod(const void*,const void*,const void*,void*) {
    __asm__ volatile(
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n sub $0x400,%rsp\n"
        "mov %rdi,%r15\n mov %rcx,%rdi\n mov %rsi,%r14\n lea 0x80(%rsp),%rbp\n"
        "mov %rdx,0x180(%rbp)\n movl $0x3f800000,-0x54(%rbp)\n vxorps %xmm15,%xmm15,%xmm15\n"
        "call *nativeFurLod(%rip)\n add $0x400,%rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
// Complete original fur/default-texture group through 2d9f016's live RNG restoration.
extern "C" __attribute__((naked,noinline)) void runFurMap() {
    __asm__ volatile(
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n sub $0x20500,%rsp\n"
        "lea 0x100(%rsp),%rbp\n xor %r15d,%r15d\n mov $32,%r14d\n"
        "mov $0x3f800000,%eax\n vmovd %eax,%xmm7\n vxorps %xmm8,%xmm8,%xmm8\n"
        "call *nativeFurMap(%rip)\n add $0x20500,%rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
namespace {
struct Record {tse::Msm2FurGpu gpu;uint32_t vertex=0,pixel=0;bool drawn=false;};
std::vector<Record> records;
std::array<uint32_t,8> materialPrior;
uint64_t context,device;
bool aligned=false;
std::vector<std::vector<uint8_t>> allocations;
std::vector<msm2::assets::Texture> created;
MSABI void nothing() {}
MSABI void* allocate(uint32_t bytes,uint32_t flags,const void*) {
    if(flags||(bytes!=0x80000&&bytes!=0xaa000))std::abort();
    allocations.emplace_back(bytes);return allocations.back().data();
}
MSABI void texture(void*,uint32_t format,uint32_t a,uint32_t dimension,uint32_t width,uint32_t height,
                   uint32_t layers,const uint8_t* data,const void*,uint32_t mips) {
    if(a!=1||(created.empty()&&(format!=61||dimension||width!=128||height!=128||layers!=32||mips!=4)))std::abort();
    const size_t bytes=created.empty()?0xaa000:256;
    if(!created.empty()&&(format!=28||width!=8||height!=8||layers!=1||mips!=1))std::abort();
    created.push_back({width,height,layers,mips,format,{data,data+bytes}});
}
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
    // Sources resolved by the original scene collector before 2b49710. No resource,
    // actor, camera, or render-settings lookup is replaced inside the numeric block.
    std::array<uint8_t,0x228> state{};
    std::array<uint8_t,0x28> scene{};
    std::array<uint8_t,0x80> sourceMaterial{},sourceSubset{},sourceObject{},viewActor{},lodEntry{};
    float scaleOverride=0;uint8_t singleLayer=0;
    const uint64_t objectPointer=reinterpret_cast<uint64_t>(sourceObject.data());
    put(state.data(),0,reinterpret_cast<uint64_t>(scene.data()));
    put(state.data(),0x10,reinterpret_cast<uint64_t>(&objectPointer));
    put(state.data(),0x68,reinterpret_cast<uint64_t>(&scaleOverride));
    put(state.data(),0x220,reinterpret_cast<uint64_t>(&singleLayer));
    put(scene.data(),8,reinterpret_cast<uint64_t>(view.data()));
    put(scene.data(),0x20,reinterpret_cast<uint64_t>(viewActor.data()));
    put(lodEntry.data(),0x78,reinterpret_cast<uint64_t>(fur.data()));
    nativeFurLod=image.va(0x2b49710);*reinterpret_cast<uint8_t*>(image.va(0x2b498c9))=0xc3;
    auto settings=tse::Msm2FurLodSettings::Defaults();
    const uint32_t globals[]{0x9f5c250,0x9f5c230,0x9f5c238,0x9f5c23c,0x9f5c700,0x9f5c334};
    float* const fields[]{&settings.value250,&settings.value230,&settings.value238,&settings.value23C,
                          &settings.value700,&settings.value334};
    size_t lodChecks=0,lodDifferences=0,forced=0;
    for(size_t i=0;i<std::size(globals);++i) {
        uint32_t actual;std::memcpy(&actual,reinterpret_cast<const void*>(image.va(globals[i])),4);
        ++lodChecks;lodDifferences+=actual!=std::bit_cast<uint32_t>(*fields[i]);
    }
    for(uint32_t n=0;n<200000;++n) {
        auto bits=[&] {return n<256?special[random()%std::size(special)]:uint32_t(random());};
        auto fill=[&](auto& data) {for(size_t at=0;at+4<=data.size();at+=4)put(data.data(),at,bits());};
        fill(sourceMaterial);fill(sourceSubset);fill(sourceObject);fill(viewActor);
        for(size_t i=0;i<3;++i)put(fur.data(),i*4,bits());
        put(view.data(),0x1b24,bits());put(view.data(),0x1b28,bits());
        for(size_t i=0;i<std::size(globals);++i) {
            *fields[i]=std::bit_cast<float>(bits());
            put(reinterpret_cast<void*>(image.va(globals[i])),0,*fields[i]);
        }
        settings.adaptive=n&1;put(reinterpret_cast<void*>(image.va(0x9f5c22c)),0,uint8_t(settings.adaptive));
        scaleOverride=std::bit_cast<float>(bits());singleLayer=n%11==0;forced+=singleLayer;
        if(n%3==0) { // finite, meaningful distance/scale transitions alongside raw float edges
            put(fur.data(),0,uint32_t(1+random()%128));put(fur.data(),4,.25f);
            put(sourceSubset.data(),0x18,1/32768.f);put(sourceSubset.data(),0x2c,40.f);
            sourceSubset[0x3f]=4;put(sourceObject.data(),0x30,0.f);put(sourceObject.data(),0x34,0.f);
            put(sourceObject.data(),0x38,float(random()%1000)/8.f);
            for(size_t offset:{0x70u,0x74u,0x78u})put(sourceObject.data(),offset,1.f);
            for(size_t offset:{0x20u,0x24u,0x30u,0x34u,0x38u})put(viewActor.data(),offset,0.f);
            put(viewActor.data(),0x28,1.f);put(view.data(),0x1b24,1.f);put(view.data(),0x1b28,1.f);
            settings=tse::Msm2FurLodSettings::Defaults();settings.value250=float(random()%4)/4.f;
            settings.value700=n%4?-1.f:float(random()%8)/4.f;
            for(size_t i=0;i<std::size(globals);++i)put(reinterpret_cast<void*>(image.va(globals[i])),0,*fields[i]);
            put(reinterpret_cast<void*>(image.va(0x9f5c22c)),0,uint8_t(settings.adaptive));scaleOverride=0;
        }
        runFurLod(state.data(),sourceMaterial.data(),sourceSubset.data(),lodEntry.data());
        const tse::Msm2FurLodInput input{fur,sourceSubset,sourceMaterial,sourceObject,view,viewActor,
                                      scaleOverride,bool(singleLayer),&settings};
        const auto expected=tse::msm2FurLod(input);
        for(size_t i=0;i<2;++i) {
            uint32_t actual;std::memcpy(&actual,lodEntry.data()+0x70+i*4,4);++lodChecks;
            if(actual!=expected[i]&&lodDifferences++<12)
                std::printf("LoD case%u word%zu native%08x port%08x\n",n,i,actual,expected[i]);
        }
    }
    std::printf("native fur LoD:200000 original producer blocks/%zu words/%zu differences,%zu single-layer\n%s\n",
                lodChecks,lodDifferences,forced,lodDifferences?"FAIL":"PASS");
    differences+=lodDifferences;
    const auto crt=pe::map(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    jump(image,0x506fc05,reinterpret_cast<void*>(crt.export_va("memset")));
    jump(image,0x506fbf9,reinterpret_cast<void*>(crt.export_va("memcpy")));
    jump(image,0x2af4490,reinterpret_cast<void*>(&allocate));
    jump(image,0x2af35f0,reinterpret_cast<void*>(&nothing));
    jump(image,0x2d98880,reinterpret_cast<void*>(&texture));
    *reinterpret_cast<uint8_t*>(image.va(0x2d9f01b))=0xc3;nativeFurMap=image.va(0x2d9ebd9);
    const uint32_t savedCsr=simd::getcsr();size_t textureChecks=0,textureDifferences=0;
    for(uint32_t mode:{0u,0x40u,0x8000u,0x8040u}) {
        simd::setcsr((savedCsr&~0x8040u)|mode);
        std::array<uint32_t,4> rng{};for(auto& word:rng)word=random();
        std::memcpy(reinterpret_cast<void*>(image.va(0xc149df8)),rng.data(),16);
        allocations.clear();created.clear();runFurMap();
        if(created.size()!=5)std::abort(); // fur array plus four native 8x8 default textures before RNG restoration
        const auto expected=tse::msm2FurLayerMap();const auto& actual=created.front();
        if(actual.data.size()!=expected.data.size())std::abort();
        for(size_t i=0;i<expected.data.size();++i){++textureChecks;textureDifferences+=actual.data[i]!=expected.data[i];}
        for(size_t i=0;i<4;++i) {
            uint32_t word;std::memcpy(&word,reinterpret_cast<const void*>(image.va(0xc149df8)+4*i),4);
            ++textureChecks;textureDifferences+=word!=rng[i];
        }
    }
    simd::setcsr(savedCsr);differences+=textureDifferences;
    std::printf("native FurLayerMap:4 FTZ/DAZ modes,32 layers/4 mips/%zu byte+retained-RNG checks/%zu differences\n%s\n",
                textureChecks,textureDifferences,textureDifferences?"FAIL":"PASS");
    return differences?1:0;
}

// GlobalWorldCB 0x2c62bc0 against MSM2's original. Adapt scene/atlas queries only; exposure, HDR, colour,
// default ray region, shadow selection, flags and every output/preserved word execute in the original.
#include <array>
#include <asm/prctl.h>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <stdexcept>
#include <sys/syscall.h>
#include <unistd.h>
#include "../math/pe.h"
#include "msm2_hero.h"
#define MSABI __attribute__((ms_abi))
// Place the original SkinSSSCBuffer numeric block's live registers. No instruction in that block is replaced;
// its following unrelated renderer work becomes RET. Native target-present is required by this pass.
extern "C" { uint64_t nativeSkinKernel=0; }
extern "C" __attribute__((naked,noinline)) void runSkinKernel(void*,const void*,const void*) {
    __asm__ volatile(
        "push %rbp\n push %rdi\n push %r14\n sub $0x60,%rsp\n mov %rsp,%rbp\n"
        "mov %rdx,0x20(%rbp)\n mov $1,%r14d\n mov $0x3f800000,%eax\n vmovd %eax,%xmm8\n"
        "mov %rdi,%rax\n lea 0x3340(%rsi),%rdi\n call *nativeSkinKernel(%rip)\n"
        "add $0x60,%rsp\n pop %r14\n pop %rdi\n pop %rbp\n ret\n");
}
namespace {
const tse::Msm2WorldGpuInput* current;
size_t cascadeCalls=0,volumeCalls=0,debugCalls=0;
std::array<uint8_t,0x110> volume;
const void* volumePtr=volume.data();
std::array<uint8_t,4096> threadData;
std::array<uint8_t,0x2000> teb;
MSABI uint64_t zero() { return 0; }
MSABI void nothing() {}
MSABI void* tlsGet(uint32_t) { return threadData.data(); }
std::array<uint8_t,512> defaultsAllocation;
MSABI void* allocate() { return defaultsAllocation.data(); }
MSABI uint64_t actorId(const void* actor) {
    if(actor!=current->view.data()+0x5a0)std::abort();
    return current->rippleBlockerId==UINT32_MAX?0:64;
}
MSABI const void* lookupVolume(const void* lookup,uint64_t index) {
    if(lookup!=current->lightLookup.data()+0x40||index!=1)std::abort();
    ++volumeCalls;return &volumePtr;
}
MSABI void cascade(const uint8_t* source,void* scale,void* bias,void* clamp) {
    const ptrdiff_t offset=source-current->shadow.data()-0x150;
    if(offset<0||offset%0x3c0||size_t(offset/0x3c0)>=current->cascades.size())std::abort();
    ++cascadeCalls;
    const auto& c=current->cascades[size_t(offset/0x3c0)];
    std::memcpy(scale,c.scale.data(),16);std::memcpy(bias,c.bias.data(),16);std::memcpy(clamp,c.clamp.data(),16);
}
MSABI void debugRegion(void* origin,void* colour,uint8_t mode) {
    if(mode!=1)std::abort();
    ++debugCalls;std::memcpy(origin,current->debugRayOrigin.data(),12);
    // The scene query returns a box's three half extents; equal extents exercise its writer's max operations.
    const float extents[]{current->debugRayExtent,current->debugRayExtent,current->debugRayExtent};
    std::memcpy(colour,extents,12);
}
void jump(const pe::Image& e,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(e.va(rva));
    p[0]=0x48,p[1]=0xb8;const auto address=reinterpret_cast<uint64_t>(target);
    std::memcpy(p+2,&address,8);p[10]=0xff,p[11]=0xe0;
}
template<class T> void put(void* p,size_t offset,T value) { std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value); }
template<class T> void global(const pe::Image& e,uint32_t rva,T value) { std::memcpy(reinterpret_cast<void*>(e.va(rva)),&value,sizeof value); }
}
int main() {
    const std::string games=std::string(std::getenv("HOME"))+"/Games/";
    const auto exe=pe::map(games+"MSM2/Spider-Man2.exe");
    const auto ucrt=pe::map(games+"prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    // Wine's real math overflow/domain paths use Win32 errno/thread storage, as in tests/math/oracle.cpp.
    pe::Image crt=ucrt;
    pe::bind_imports(crt,[](const std::string&,const std::string& name)->uint64_t {
        if(name=="GetLastError"||name=="__wine_dbg_get_channel_flags"||name=="IsBadStringPtrA")return reinterpret_cast<uint64_t>(&zero);
        if(name=="SetLastError")return reinterpret_cast<uint64_t>(&nothing);
        if(name=="TlsGetValue")return reinterpret_cast<uint64_t>(&tlsGet);
        return 0;
    });
    for(auto* p=reinterpret_cast<uint8_t*>(ucrt.base);p+8<reinterpret_cast<uint8_t*>(ucrt.base+ucrt.size);++p)
        if(p[0]==0xff&&!std::memcmp(p+1,"msvcrt",7))p[0]=0;
    uint64_t previousGs;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&previousGs))std::abort();
    put(teb.data(),0x30,reinterpret_cast<uint64_t>(teb.data()));
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()))std::abort();
    global(exe,0x529b860,ucrt.export_va("expf"));global(exe,0x529b810,ucrt.export_va("powf"));
    jump(exe,0x2cf6130,reinterpret_cast<void*>(&actorId));
    jump(exe,0x3093c70,reinterpret_cast<void*>(&lookupVolume));
    jump(exe,0x2a89f50,reinterpret_cast<void*>(&cascade));
    jump(exe,0x2c39170,reinterpret_cast<void*>(&debugRegion));
    const auto run=reinterpret_cast<void(MSABI*)(void*,const void*)>(exe.va(0x2c62bc0));
    std::array<uint8_t,0x1200> ctx;
    std::array<uint8_t,0x1e00> view;
    std::array<uint8_t,0x16820> targets;
    std::array<uint8_t,0x700> atmosphere;
    std::array<uint8_t,0x5100> shadow;
    std::array<uint8_t,0x180> cloud;
    std::array<uint8_t,0x80> lights;
    std::array<uint8_t,0x20> probes,wind;
    std::array<tse::Msm2WorldGpuInput::Cascade,8> cascades;
    tse::Msm2WorldGpuSettings cfg;
    tse::Msm2WorldGpuInput source;source.settings=&cfg;
    constexpr uint32_t special[]{0,0x80000000,1,0x80000001,0x007fffff,0x00800000,0x3f000000,0xbf000000,
        0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7f800001,0xffc12345};
    size_t failures=0,words=0,missingView=0,missingAtmo=0,activeShadow=0,missingShadow=0;
    // Only allocation/string/container setup is adapted for reflection defaults; all tested scalar stores
    // execute in the native initializers. These adapters are outside the world-buffer writer's call tree.
    jump(exe,0x30a47d0,reinterpret_cast<void*>(&allocate));
    for(uint32_t rva:{0x30c9440u,0x3046fb0u,0x3047930u})jump(exe,rva,reinterpret_cast<void*>(&nothing));
    using Init=uint8_t(MSABI*)(void*);
    reinterpret_cast<Init>(exe.va(0x2fec560))(reinterpret_cast<void*>(exe.va(0xc144400)));
    reinterpret_cast<Init>(exe.va(0x2fec590))(reinterpret_cast<void*>(exe.va(0xc144190)));
    const auto defaults=tse::Msm2WorldGpuSettings::Defaults();
    const std::array<std::pair<uint32_t,float>,12> baseline{{{0xc144638,defaults.value638},{0xc1444d0,defaults.value4D0},
        {0xc1446a8,defaults.value6A8},{0xc1441d8,defaults.glossInterval},{0xc1441dc,defaults.glossThreshold},
        {0xc1441ac,defaults.value1AC},{0xc1446b0,defaults.value6B0},{0xc1446a0,defaults.value6A0},{0xc1446a4,defaults.value6A4},
        {0xc14446c,defaults.value46C},{0xc144470,defaults.value470},{0xc144474,defaults.value474}}};
    for(auto [rva,value]:baseline)if(std::memcmp(reinterpret_cast<void*>(exe.va(rva)),&value,4)) {
        ++failures;std::printf("reflection default +%x differs\n",rva);
    }
    if(*reinterpret_cast<uint32_t*>(exe.va(0xc144674))!=defaults.terrainQuadsPerMeter)++failures;
    std::printf("native reflected world settings:13 fields/%zu differences\n",failures);
    std::array<size_t,296> offsets{};
    const uint32_t previousCsr=simd::getcsr();
    for(uint32_t mode:{0u,0x8040u}) {
        simd::setcsr((previousCsr&~0x8040u)|mode);
        std::mt19937 rng(105);
        for(size_t n=0;n<100000;++n) {
            // Place the full sources once, then vary all words at the writer's actual read offsets.
            auto value=[&]() { return n<4096?special[rng()%std::size(special)]:uint32_t(rng()); };
            auto floats=[&](auto& data,std::initializer_list<size_t> positions) { for(size_t off:positions)put(data.data(),off,value()); };
            // Read fields not randomized below are zero; pointer references are set explicitly below.
            ctx.fill(0);view.fill(0);atmosphere.fill(0);shadow.fill(0);cloud.fill(0);lights.fill(0);probes.fill(0);wind.fill(0);
            // Target-manager storage does not change between cases outside these five dimension reads.
            if(n==0)targets.fill(0);
            floats(ctx,{0xb4,0xb8,0x360,0x3b0,0x408,0x418,0x560,0x79c,0x7b0,
                0x7b8,0x7bc,0x7c0,0x7c4,0x7c8,0x7cc,0x7d0,0x7d4,0x7d8,0x7dc,
                0x7e0,0x7e4,0x7e8,0x7ec,0x7f0,0x7f4,0x7f8,0x7fc,0x800,0x804,0x808,0x80c,0x810,
                0x824,0x828,0x82c,0x830,0x834,0x838,0x83c,0x840,0x844,0x848,0x84c,0x850,0x854,0x858,
                0x85c,0x860,0x864,0x868,0x86c,0x870,0x874,0x878,0x888,0x88c,0x890,0x894,0x898,
                0x89c,0x8a0,0x8a4,0x8a8,0x8ac,0x8f0,0x8f4,0x8f8,0x8fc,0x900,0x918,0x978,0x980,0x984,0x988,0x98c});
            floats(view,{0x20,0x24,0x28,0x30,0x34,0x38,0x448,0x44c,0x1980,0x1984,
                0x1b50,0x1b58,0x1b5c,0x1b60,0x1b7c,0x1b80,0x1b84,0x1b94});
            floats(atmosphere,{0x38,0x5c,0x60,0x64,0x68,0x6c,0x70,0x74,0x78,0x7c,0xb4,0xb8,
                0x150,0x154,0x2a8,0x2ac,0x338,0x33c,0x340,0x344,0x3fc,0x404,0x6dc,0x6e0});
            floats(shadow,{0,4,8,0x10,0x14,0x18,0x1c,0x2c,0x80,0x84,0x88,0x8c,0x90,0x94,0x98,0x9c,0xa0,0xa4,0xa8,0xac,
                0xc0,0xc4,0xc8,0xcc,0xd0,0xd4,0xd8,0xdc,0xe0,0xe4,0xe8,0xec,0xf0,0xf4,0xf8,0xfc,0x100,0x104,0x108,0x10c,0x110,0x114,0x118,0x11c,0x5050});
            floats(lights,{0,8,0x18});floats(cloud,{0x168,0x170});floats(probes,{0xc,0x10,0x14});floats(wind,{0,4,8,0xc,0x10,0x14});
            for(size_t off:{0x251u,0x26fu,0x270u,0x365u,0x369u,0x36du,0x3f4u,0x4bbu,0x91cu,0x91eu})ctx[off]=uint8_t(rng()%2);
            for(size_t off=0x41d;off<=0x424;++off)ctx[off]=uint8_t(rng()%2);
            put(ctx.data(),0x360,uint32_t(rng()%11));put(ctx.data(),0x908,uint64_t(rng()%2));
            view[0x13fa]=uint8_t(rng()%2);put(view.data(),0x1db4,uint32_t(rng()%5));cloud[0x164]=uint8_t(rng()%2);lights[0xe]=uint8_t(rng()%2);
            put(atmosphere.data(),0x1c4,uint32_t(rng()%2));put(atmosphere.data(),0x1d0,uint64_t(rng()%2));
            shadow[0xd]=uint8_t(rng()%5);shadow[0xe]=uint8_t(rng()%4);
            put(shadow.data(),0x30,int16_t(rng()));put(shadow.data(),0x32,int16_t(rng()));put(shadow.data(),0x34,uint16_t(rng()));
            for(size_t off:{0x5f18u,0x5f1cu,0xad40u,0x16810u,0x16814u})put(targets.data(),off,uint32_t(1+rng()%8192));
            put(targets.data(),0x1680c,value());
            for(auto& c:cascades)for(auto* a:{&c.scale,&c.bias,&c.clamp})for(auto& v:*a)v=std::bit_cast<float>(value());
            auto setting=[&](uint32_t rva,float& field) { field=std::bit_cast<float>(value());global(exe,rva,field); };
            setting(0xc144638,cfg.value638);setting(0xc1444d0,cfg.value4D0);setting(0xc1446a8,cfg.value6A8);
            setting(0xc1441d8,cfg.glossInterval);setting(0xc1441dc,cfg.glossThreshold);setting(0xc1441ac,cfg.value1AC);
            setting(0xc1446b0,cfg.value6B0);setting(0xc1446a0,cfg.value6A0);setting(0xc1446a4,cfg.value6A4);
            setting(0xc14446c,cfg.value46C);setting(0xc144470,cfg.value470);setting(0xc144474,cfg.value474);
            setting(0xc0b2910,cfg.hdrValue2910);setting(0xc0b2918,cfg.hdrValue2918);
            cfg.frameIndex=rng();cfg.performanceMode=rng()%3;cfg.terrainQuadsPerMeter=rng();
            cfg.forceFastSsr=rng()%2;cfg.hdrEnabled=rng()%2;
            global(exe,0xc10e708,cfg.frameIndex);global(exe,0xc0b28e8,cfg.performanceMode);global(exe,0xc144674,cfg.terrainQuadsPerMeter);
            global(exe,0xc0b11c9,uint8_t(cfg.forceFastSsr));global(exe,0xc0b2905,uint8_t(cfg.hdrEnabled));
            auto optional=[&](size_t ptrOffset,auto& data) {
                const bool present=rng()%3!=0;
                put(ctx.data(),ptrOffset,present?reinterpret_cast<uint64_t>(data.data()):0);
                return present?std::span<const uint8_t>(data):std::span<const uint8_t>{};
            };
            source.context=ctx;source.view=optional(0x650,view);source.atmosphere=optional(0x658,atmosphere);
            source.shadow=optional(0x6b8,shadow);source.cloud=optional(0x968,cloud);source.lightLookup=optional(0x6a8,lights);
            source.rtProbes=optional(0x11d0,probes);source.wind=optional(0x11d8,wind);source.targets=targets;source.cascades=cascades;
            source.rippleBlockerId=source.lightLookup.empty()||rng()%3==0?UINT32_MAX:uint32_t(int32_t(int16_t(rng())));
            put(volume.data(),0x108,int16_t(source.rippleBlockerId));
            put(view.data(),0x18e0,reinterpret_cast<uint64_t>(targets.data()));put(view.data(),0x1190,reinterpret_cast<uint64_t>(view.data()));
            for(auto& v:source.debugRayOrigin)v=std::bit_cast<float>(value());source.debugRayExtent=std::bit_cast<float>(value());
            current=&source;
            missingView+=source.view.empty();missingAtmo+=source.atmosphere.empty();missingShadow+=source.shadow.empty();
            const size_t oldCascades=cascadeCalls;
            std::array<uint32_t,296> expected,result;
            for(auto& word:expected)word=rng();result=expected;
            run(expected.data(),ctx.data());tse::msm2WorldGpu(result,source);
            activeShadow+=cascadeCalls!=oldCascades;
            for(size_t w=0;w<expected.size();++w) {
                ++words;if(expected[w]==result[w])continue;
                ++offsets[w];
                if(failures++<40)std::printf("csr%x case%zu +%03zx: port%08x native%08x\n",mode,n,w*4,result[w],expected[w]);
            }
        }
    }
    nativeSkinKernel=exe.va(0x2ab739f);
    *reinterpret_cast<uint8_t*>(exe.va(0x2ab7414))=0xc3;
    std::array<uint8_t,0x3348> skinTargets{};
    std::array<uint8_t,0x428> skinView{};
    size_t kernelChecks=0,kernelDifferences=0;
    for(uint32_t mode:{0u,0x8040u}) {
        simd::setcsr((previousCsr&~0x8040u)|mode);
        std::mt19937 rng(115);
        for(size_t n=0;n<100000;++n) {
            const int32_t width=int32_t(rng()),height=int32_t(rng());
            std::array<float,2> projection;
            for(auto& v:projection)v=std::bit_cast<float>(n<4096?special[rng()%std::size(special)]:uint32_t(rng()));
            put(skinTargets.data(),0x3340,width);put(skinTargets.data(),0x3344,height);
            put(skinView.data(),0x420,projection[0]);put(skinView.data(),0x424,projection[1]);
            std::array<uint32_t,4> expected;
            runSkinKernel(expected.data(),skinTargets.data(),skinView.data());
            const auto actual=tse::msm2SkinKernel(width,height,projection);
            for(size_t word=0;word<4;++word) {
                ++kernelChecks;
                if(actual[word]==expected[word])continue;
                if(kernelDifferences++<12)std::printf("skin kernel csr%x case%zu word%zu: %08x/%08x\n",mode,n,word,actual[word],expected[word]);
            }
        }
    }
    failures+=kernelDifferences;
    std::printf("native skin kernel:200000 cases/both FTZ-DAZ modes,%zu words,%zu differences\n",kernelChecks,kernelDifferences);
    // Execute the whole native light writer with zero optional-volume capacity. The accepted source entries
    // request no volumes, so no clip/shadow/gobo adapters or shader-record instructions are replaced.
    const auto lightRun=reinterpret_cast<void(MSABI*)(void*,int32_t,void*,int32_t*,int32_t,void*,float)>(exe.va(0x2aae630));
    std::array<uint8_t,0x158> light;
    size_t lightWords=0,lightDifferences=0,lightTypes[3]{},negativeBulbs=0;
    for(uint32_t mode:{0u,0x8040u}) {
        simd::setcsr((previousCsr&~0x8040u)|mode);
        std::mt19937 rng(119);
        for(size_t n=0;n<100000;++n) {
            auto value=[&]() { return n<4096?special[rng()%std::size(special)]:uint32_t(rng()); };
            for(size_t p=0;p+4<=light.size();p+=4)put(light.data(),p,value());
            light[0x100]&=~1u;light[0x101]=uint8_t(n%3);put(light.data(),0x10a,uint16_t(0));
            put(light.data(),0xcc,-1.f);put(light.data(),0x138,uint64_t(0));put(light.data(),0x14c,uint16_t(0));
            const float zScale=std::bit_cast<float>(value());
            std::array<uint32_t,64> expected;
            for(auto& word:expected)word=rng();
            int32_t volumeCount=0;std::array<uint32_t,32> volumes;
            ++lightTypes[light[0x101]];
            float bulbRadius;std::memcpy(&bulbRadius,light.data()+0xf0,4);negativeBulbs+=bulbRadius<0;
            const auto actual=tse::msm2UnshadowedLightGpu(light,zScale);
            lightRun(expected.data(),1,volumes.data(),&volumeCount,0,light.data(),zScale);
            uint16_t index;std::memcpy(&index,light.data()+0x102,2);
            if(volumeCount!=0||index!=1)std::abort();
            for(size_t word=0;word<32;++word) {
                ++lightWords;
                if(actual[word]==expected[32+word])continue;
                if(lightDifferences++<20)std::printf("light csr%x case%zu +%zx: %08x/%08x\n",mode,n,word*4,actual[word],expected[32+word]);
            }
        }
    }
    failures+=lightDifferences;
    std::printf("native unshadowed lights:200000 cases/both FTZ-DAZ modes,%zu words,%zu differences; point%zu/spot%zu/capsule%zu,negative bulb%zu\n",
        lightWords,lightDifferences,lightTypes[0],lightTypes[1],lightTypes[2],negativeBulbs);
    size_t rejected=0;
    for(size_t kind=0;kind<7;++kind) {
        light.fill(0);put(light.data(),0xcc,-1.f);
        switch(kind) {
            case 0:light[0x101]=3;break;
            case 1:light[0x100]=1;break;
            case 2:put(light.data(),0x10a,uint16_t(1));break;
            case 3:put(light.data(),0xcc,1.f);break;
            case 4:put(light.data(),0x14c,uint16_t(1));break;
            case 5:put(light.data(),0x138,uint64_t(1));break;
            case 6:break;
        }
        try { tse::msm2UnshadowedLightGpu(kind==6?std::span<const uint8_t>(light).first(0x157):light,1); }
        catch(const std::runtime_error&) { ++rejected; }
    }
    if(rejected!=7)++failures;
    std::printf("native light unsupported-source guards:%zu/7 rejected\n",rejected);
    simd::setcsr(previousCsr);
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,previousGs))std::abort();
    for(size_t w=0;w<offsets.size();++w)if(offsets[w])std::printf("offset +%03zx: %zu differences\n",w*4,offsets[w]);
    std::printf("world:200000 cases/both FTZ-DAZ modes,%zu words,%zu mismatches; no view%zu/atmosphere%zu/shadow%zu, active shadow%zu; queries cascade%zu/volume%zu/debug%zu\n%s\n",
        words,failures,missingView,missingAtmo,missingShadow,activeShadow,cascadeCalls,volumeCalls,debugCalls,failures?"FAIL":"PASS");
    return failures?1:0;
}

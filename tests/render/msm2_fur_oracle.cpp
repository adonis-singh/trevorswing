// Whole native fur batch2b08850. Only terminal device/uniform/texture/program services are adapted;
// original b4/b2 writes, clamping, unordered VS selection and CVTT instance count execute in the PE.
#include "msm2_hero.h"
#include "../math/pe.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#define MSABI __attribute__((ms_abi))
// Enter the original LoD block with its actual source registers/frame locals.
// Its original 2c92540/2b4b370/2b597e0/2b596e0 helpers remain untouched.
// The following pass-queue append is replaced by RET; no LoD instruction is replaced.
extern "C" {uint64_t nativeFurLod=0;}
extern "C" {uint64_t nativeFurCollect=0;}
extern "C" {uint64_t nativeDrawPrefix=0;}
extern "C" void runDrawPrefixEnd();
// Source pointers and live scalar registers of the exact numeric packet slice.
struct DrawPrefixArgs {const void* state;const void* material;const void* subset;uint32_t flags;std::array<uint32_t,4> alpha;};
static_assert(offsetof(DrawPrefixArgs,alpha)==28);
extern "C" __attribute__((naked,noinline)) void runDrawPrefix(const DrawPrefixArgs*) {
    __asm__ volatile(
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n sub $0x208,%rsp\n"
        "lea 0x40(%rsp),%rbp\n mov (%rdi),%r15\n mov 8(%rdi),%r13\n"
        "mov 16(%rdi),%rax\n mov %rax,0x180(%rbp)\n mov 24(%rdi),%ebx\n"
        "vmovss 28(%rdi),%xmm10\n vmovss 32(%rdi),%xmm8\n"
        "vmovss 36(%rdi),%xmm11\n vmovss 40(%rdi),%xmm9\n"
        "xor %r12d,%r12d\n vxorps %xmm15,%xmm15,%xmm15\n jmp *nativeDrawPrefix(%rip)\n"
        ".globl runDrawPrefixEnd\n runDrawPrefixEnd:\n add $0x208,%rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
extern "C" void runFurCollectEnd();
// Enter only the resolved fur branch. A jump preserves its actual RSP0 home
// space for allocator/parameter/queue calls; the original block exits to our restore.
extern "C" __attribute__((naked,noinline)) void runFurCollect(const void*,const void*,const void*,uint64_t,const void*) {
    __asm__ volatile(
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n sub $0x408,%rsp\n"
        "mov %rdi,%r15\n mov %rsi,%r14\n mov %rcx,%rbx\n lea 0x80(%rsp),%rbp\n"
        "mov %rdx,0x180(%rbp)\n mov %r8,-0x28(%rbp)\n mov 0x60(%r14),%rcx\n"
        "movl $0x3f800000,-0x54(%rbp)\n vxorps %xmm15,%xmm15,%xmm15\n"
        "jmp *nativeFurCollect(%rip)\n"
        ".globl runFurCollectEnd\n runFurCollectEnd:\n add $0x408,%rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
extern "C" {uint64_t nativeFurMap=0;}
extern "C" {uint64_t nativeFurStates=0,nativeStateDevice=0;}
extern "C" {uint64_t nativeTextureSampler=0;}
extern "C" void runTextureSamplerEnd();
extern "C" __attribute__((naked,noinline)) void runTextureSampler(const void*,void*) {
    __asm__ volatile(
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n sub $0x300,%rsp\n"
        "mov %rdi,%r14\n mov %rsi,%rdi\n xor %ebx,%ebx\n lea 0x100(%rsp),%rbp\n"
        // A function-body slice uses its own caller home space. A CALL return here would be overwritten by 2d9ad70.
        "sub $8,%rsp\n jmp *nativeTextureSampler(%rip)\n"
        ".globl runTextureSamplerEnd\n runTextureSamplerEnd:\n add $8,%rsp\n add $0x300,%rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
// Original three state-creation loops; the unrelated following input-layout/TLS initialization is outside this slice.
extern "C" __attribute__((naked,noinline)) void runFurStates() {
    __asm__ volatile(
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n sub $0x300,%rsp\n"
        "lea 0x100(%rsp),%rbp\n mov nativeStateDevice(%rip),%r15\n mov %r15,0x6f(%rbp)\n"
        "call *nativeFurStates(%rip)\n add $0x300,%rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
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
struct Record {alignas(16) std::array<uint32_t,8> prefix;tse::Msm2FurGpu gpu;tse::Msm2FurState state{};uint32_t vertex=0,pixel=0;bool drawn=false;std::vector<uint32_t> order;};
std::vector<Record> records;
std::array<uint32_t,8> prefixPrior;
alignas(16) std::array<uint32_t,52> bindingExtra;
std::vector<std::array<uint32_t,4>> bindingOrder;
bool bindingActive=false;
std::array<uint8_t,0x400> collectorContext;
std::array<std::array<uint8_t,0x80>,2> collectorOverflow;
std::vector<std::array<uint64_t,4>> collectorOrder;
size_t collectorOverflowCalls=0,collectorNullAt=0;
uint64_t collectorQueueKey=0;
uint8_t* collectorEntry=nullptr;
uint64_t* collectorCursor=nullptr;
uint32_t collectorMutation=0;
bool collectorExtraTemplate=false;
MSABI void* collectOverflow(void* owner,uint64_t bytes) {
    if(owner!=collectorContext.data()+0x240||bytes!=128||collectorOverflowCalls>=2)std::abort();
    ++collectorOverflowCalls;
    const bool missing=collectorOverflowCalls==collectorNullAt;
    collectorOrder.push_back({1,bytes,collectorOverflowCalls,uint64_t(missing)});
    return missing?nullptr:collectorOverflow[collectorOverflowCalls-1].data();
}
MSABI void collectQueue(void* owner,uint32_t pass,uint64_t key,uint8_t* entry) {
    if(owner!=collectorContext.data()+0x140||pass!=0x25)std::abort();
    uint32_t flags;std::memcpy(&flags,collectorContext.data()+0x350,4);
    if(!(flags&8))std::abort();
    collectorOrder.push_back({2,pass,key,flags});collectorQueueKey=key;collectorEntry=entry;
    flags^=collectorMutation;std::memcpy(collectorContext.data()+0x350,&flags,4);
    if(collectorExtraTemplate)*collectorCursor+=0x70;
}
struct CollectorServices final:tse::Msm2FurCollectorServices {
    std::array<std::array<uint8_t,0x80>,2> overflowStorage;
    std::vector<std::array<uint64_t,4>> order;
    tse::Msm2FurCollectorFrame* frame=nullptr;
    size_t calls=0,nullAt=0;
    uint32_t mutation=0;
    bool extraTemplate=false;
    uint64_t key=0;
    std::span<uint8_t> entry;
    std::span<uint8_t> overflow(uint32_t bytes)override {
        if(bytes!=128||calls>=2)std::abort();++calls;const bool missing=calls==nullAt;
        order.push_back({1,bytes,calls,uint64_t(missing)});
        return missing?std::span<uint8_t>{}:std::span<uint8_t>{overflowStorage[calls-1]};
    }
    void enqueue(uint32_t pass,uint64_t sortKey,std::span<uint8_t> storage)override {
        order.push_back({2,pass,sortKey,frame->flags});key=sortKey;entry=storage;
        frame->flags^=mutation;if(extraTemplate)frame->templates=frame->templates.subspan(0x70);
    }
};
std::array<uint32_t,8> materialPrior;
uint64_t context,device;
bool aligned=false;
std::vector<std::vector<uint8_t>> allocations;
std::vector<msm2::assets::Texture> created;
std::vector<std::array<uint32_t,66>> blendStates;
std::vector<std::array<uint32_t,12>> rasterStates;
std::vector<std::array<uint32_t,13>> depthStates;
std::vector<std::array<uint32_t,13>> samplerStates,textureSamplers;
std::array<uint32_t,4> blendFactor;
uint64_t deviceReference;
std::array<uint8_t,0x900> samplerDevice;
std::array<uint8_t,0x60> samplerObject;
std::array<uint32_t,13> samplerPhysical,markerDescriptor;
uint64_t samplerCache=0;
std::vector<uint32_t> samplerOrder;
MSABI void* samplerLookup(void* owner,uint32_t) {
    if(owner!=samplerDevice.data()+8)std::abort();samplerOrder.push_back(1);return nullptr;
}
MSABI void* samplerAllocate(uint32_t bytes) {
    if(bytes!=samplerObject.size())std::abort();samplerOrder.push_back(2);return samplerObject.data();
}
MSABI void samplerDescriptor(void* owner,uint64_t* output) {
    if(owner!=samplerDevice.data()+0x850)std::abort();samplerOrder.push_back(3);*output=0x123456789abcdef0;
}
MSABI uint32_t samplerIndex(void* owner,uint64_t handle) {
    if(owner!=samplerDevice.data()+0x850||handle!=0x123456789abcdef0)std::abort();samplerOrder.push_back(4);return 0xaabbccdd;
}
uint64_t samplerGpuDevice;
MSABI void samplerGpuCreate(void* owner,const uint32_t* words,uint64_t handle) {
    if(reinterpret_cast<uint64_t>(owner)!=samplerGpuDevice||handle!=0x123456789abcdef0)std::abort();
    samplerOrder.push_back(5);std::memcpy(samplerPhysical.data(),words,sizeof samplerPhysical);
}
MSABI void* samplerInsert(void* owner,uint32_t) {
    if(owner==samplerDevice.data()+8){samplerOrder.push_back(6);return &samplerCache;}
    if(owner==samplerDevice.data()+0x38){samplerOrder.push_back(7);return markerDescriptor.data();}
    std::abort();
}
template<size_t N>MSABI int32_t createState(void* owner,const uint32_t* data,uint64_t* output,
                                         std::vector<std::array<uint32_t,N>>& states,uint64_t first) {
    if(reinterpret_cast<uint64_t>(owner)!=nativeStateDevice)std::abort();
    std::array<uint32_t,N> copy;std::memcpy(copy.data(),data,sizeof copy);states.push_back(copy);
    *output=first+states.size()-1;return 0;
}
MSABI int32_t createBlend(void* owner,const uint32_t* data,uint64_t* output) {
    return createState(owner,data,output,blendStates,1000);
}
MSABI int32_t createRaster(void* owner,const uint32_t* data,uint64_t* output) {
    return createState(owner,data,output,rasterStates,2000);
}
MSABI int32_t createDepth(void* owner,const uint32_t* data,uint64_t* output) {
    return createState(owner,data,output,depthStates,3000);
}
MSABI int32_t createSampler(void* owner,const uint32_t* data,uint64_t* output) {
    return createState(owner,data,output,samplerStates,4000);
}
MSABI void textureSampler(void* owner,const void* name,const uint32_t* data,uint64_t* output) {
    if(reinterpret_cast<uint64_t>(owner)!=deviceReference||name)std::abort();
    std::array<uint32_t,13> copy;std::memcpy(copy.data(),data,sizeof copy);textureSamplers.push_back(copy);
    *output=5000+textureSamplers.size();
}
MSABI void bindBlend(void* owner,uint64_t state,const void* factor,uint32_t mask) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state<1000||state>=1024||mask!=UINT32_MAX||
       std::memcmp(factor,blendFactor.data(),sizeof blendFactor))std::abort();
    records.back().state.blend=uint32_t(state-1000);records.back().order.push_back(35);
}
MSABI void bindRaster(void* owner,uint64_t state) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state<2000||state>=2025)std::abort();
    records.back().state.raster=uint32_t(state-2000);records.back().order.push_back(43);
}
MSABI void bindDepth(void* owner,uint64_t state,uint32_t reference) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state<3000||state>=3039)std::abort();
    records.back().state.depth=uint32_t(state-3000);records.back().state.stencilReference=reference;
    records.back().order.push_back(36);
}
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
MSABI uint8_t alignment() {
    if(bindingActive)bindingOrder.push_back({0,0,uint32_t(aligned),0});
    return aligned;
}
MSABI void* uniform(void* owner,uint32_t bytes,uint32_t slot,uint32_t align,uint32_t flags) {
    if(reinterpret_cast<uint64_t>(owner)!=device||flags!=2)std::abort();
    if(bindingActive && (slot==1||slot==11) && align==(aligned?1u:17u)) {
        bindingOrder.push_back({bytes,slot,align,flags});
        if(slot==11&&bytes==192)return bindingExtra.data();
        if(slot==1&&bytes==16) {
            records.emplace_back();records.back().prefix=prefixPrior;bindingActive=false;
            return records.back().prefix.data();
        }
        std::abort();
    }
    if(bytes!=32||records.empty())std::abort();
    if(slot==4&&align==1) {bindingActive=false;return records.back().gpu.model.data();}
    if(slot==2&&align==(aligned?1u:16u)) {records.back().gpu.material=materialPrior;return records.back().gpu.material.data();}
    std::abort();
}
struct PrefixServices final:tse::Msm2CasterServices {
    alignas(16) std::array<uint32_t,8> prefix;
    alignas(16) std::array<uint32_t,52> extra;
    std::vector<std::array<uint32_t,4>> order;
    void bindFx(std::span<uint8_t>,uint32_t)override {std::abort();}
    bool aligned()override {order.push_back({0,0,uint32_t(::aligned),0});return ::aligned;}
    std::span<uint8_t> uniform(uint32_t bytes,uint32_t slot,uint32_t flags,uint32_t stages)override {
        order.push_back({bytes,slot,flags,stages});
        if(slot==11&&bytes==192)return {reinterpret_cast<uint8_t*>(extra.data()),sizeof extra};
        if(slot==1&&bytes==16)return {reinterpret_cast<uint8_t*>(prefix.data()),sizeof prefix};
        std::abort();
    }
    void raster(uint32_t)override {std::abort();}
    void cacheBlend(uint32_t)override {std::abort();}
    void blend(uint32_t,const std::array<uint32_t,4>&,uint32_t)override {std::abort();}
};
MSABI uint64_t vertex(uint32_t id) {records.back().vertex=id;records.back().order.push_back(71);return 0x12340000ull+id;}
MSABI uint64_t pixel(uint32_t id) {records.back().pixel=id;records.back().order.push_back(97);return 0x56780000ull+id;}
MSABI void pipeline(void* owner,const void* data) {
    const uint64_t expected[]{0x12340000ull+records.back().vertex,0,0,0,uint64_t(4)<<32};
    if(reinterpret_cast<uint64_t>(owner)!=context||std::memcmp(data,expected,sizeof(expected)))std::abort();
}
MSABI void bindPixel(void* owner,uint64_t state,uint32_t a,uint32_t b) {
    if(reinterpret_cast<uint64_t>(owner)!=device||state!=0x56780000ull+records.back().pixel||a||b)std::abort();
}
MSABI void draw(void* owner,uint32_t indices,uint64_t instances,uint32_t firstIndex,int32_t baseVertex,uint32_t firstInstance) {
    if(reinterpret_cast<uint64_t>(owner)!=device||indices!=36||firstIndex!=7||baseVertex||firstInstance)std::abort();
    records.back().gpu.instances=std::bit_cast<int64_t>(instances);records.back().drawn=true;records.back().order.push_back(20);
}
void jump(const pe::Image& e,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(e.va(rva));p[0]=0x48,p[1]=0xb8;
    const auto address=reinterpret_cast<uint64_t>(target);std::memcpy(p+2,&address,8);p[10]=0xff,p[11]=0xe0;
}
template<class T>void put(void* p,size_t offset,T value) {std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof(value));}
}
int main() {
    const auto image=pe::map(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    for(uint32_t rva:{0x29f4a70u,0x2c654d0u,0x2cc5990u,0x2c65a60u,0x2c64680u,0x29785f0u})
        jump(image,rva,reinterpret_cast<void*>(&nothing));
    jump(image,0x2ccb440,reinterpret_cast<void*>(&alignment));
    jump(image,0x2cc0e60,reinterpret_cast<void*>(&uniform));
    jump(image,0x2caed70,reinterpret_cast<void*>(&vertex));jump(image,0x2caec90,reinterpret_cast<void*>(&pixel));
    jump(image,0x2c64e90,reinterpret_cast<void*>(&pipeline));
    std::array<uint64_t,48> vtable{};vtable.fill(reinterpret_cast<uint64_t>(&nothing));
    vtable[9]=reinterpret_cast<uint64_t>(&bindPixel);vtable[20]=reinterpret_cast<uint64_t>(&draw);
    vtable[35]=reinterpret_cast<uint64_t>(&bindBlend);vtable[43]=reinterpret_cast<uint64_t>(&bindRaster);
    vtable[36]=reinterpret_cast<uint64_t>(&bindDepth);
    const uint64_t object=reinterpret_cast<uint64_t>(vtable.data());device=reinterpret_cast<uint64_t>(&object);
    std::array<uint64_t,24> stateVtable{};stateVtable.fill(reinterpret_cast<uint64_t>(&nothing));
    stateVtable[20]=reinterpret_cast<uint64_t>(&createBlend);stateVtable[21]=reinterpret_cast<uint64_t>(&createDepth);
    stateVtable[23]=reinterpret_cast<uint64_t>(&createSampler);
    const uint64_t stateObject=reinterpret_cast<uint64_t>(stateVtable.data());nativeStateDevice=reinterpret_cast<uint64_t>(&stateObject);
    put(reinterpret_cast<void*>(image.va(0xc0afad0)),0,nativeStateDevice);
    jump(image,0x2cdbfb0,reinterpret_cast<void*>(&createRaster));
    jump(image,0x3085f70,reinterpret_cast<void*>(&nothing));jump(image,0x2c6c020,reinterpret_cast<void*>(&nothing));
    nativeFurStates=image.va(0x2c8867f);*reinterpret_cast<uint8_t*>(image.va(0x2c888ec))=0xc3;
    const tse::Msm2FixedStates fixed(std::string(std::getenv("HOME"))+"/Games/MSM2");
    size_t stateChecks=0,stateDifferences=0;
    for(uint32_t rva:{0x3134290u,0x31342b0u,0x31342d0u})jump(image,rva,reinterpret_cast<void*>(&nothing));
    reinterpret_cast<void(MSABI*)()>(image.va(0x2c884a0))();
    if(samplerStates.size()!=9)std::abort();
    for(size_t i=0;i<9;++i)for(size_t j=0;j<13;++j){++stateChecks;stateDifferences+=samplerStates[i][j]!=fixed.samplers[i][j];}
    for(uint8_t feature:{uint8_t(0),uint8_t(1)}) {
        put(reinterpret_cast<void*>(image.va(0xc0afc94)),0,feature);
        blendStates.clear();rasterStates.clear();depthStates.clear();runFurStates();
        if(blendStates.size()!=24||rasterStates.size()!=25||depthStates.size()!=39)std::abort();
        auto compare=[&](const auto& actual,const auto& expected) {
            for(size_t i=0;i<actual.size();++i){++stateChecks;stateDifferences+=actual[i]!=expected[i];}
        };
        const tse::Msm2FixedStates selected(std::string(std::getenv("HOME"))+"/Games/MSM2",feature);
        for(size_t i=0;i<selected.blend.size();++i)compare(blendStates[i],selected.blend[i]);
        for(size_t i=0;i<selected.raster.size();++i)compare(rasterStates[i],selected.raster[i]);
        for(size_t i=0;i<selected.depth.size();++i)compare(depthStates[i],selected.depth[i]);
        auto all=[&](const auto& states,uint32_t source,uint32_t output,uint64_t first) {
            for(size_t i=0;i<states.size();++i) {
                uint64_t handle;std::memcpy(&handle,reinterpret_cast<const void*>(image.va(output)+8*i),8);
                ++stateChecks;stateDifferences+=handle!=first+i;
                auto expected=states[i];std::memcpy(expected.data(),reinterpret_cast<const void*>(image.va(source)+i*sizeof expected),sizeof expected);
                if(source==0x9f5e080&&!feature)expected.back()=0;
                compare(states[i],expected);
            }
        };
        all(blendStates,0x9f5c7c0,0xc0b3940,1000);all(rasterStates,0x9f5e080,0xc0b3a00,2000);
        all(depthStates,0x9f5e530,0xc0b3ad0,3000);
    }
    std::memcpy(blendFactor.data(),reinterpret_cast<const void*>(image.va(0x52f80d0)),sizeof blendFactor);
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
    std::array<uint8_t,0xb0> graph{};
    put(material.data(),0x40,reinterpret_cast<uint64_t>(graph.data()));
    put(entry.data(),0x48,reinterpret_cast<uint64_t>(material.data()));put(entry.data(),0x78,reinterpret_cast<uint64_t>(fur.data()));
    for(size_t i=0;i<textures.size();++i)put(fur.data(),0x30+8*i,reinterpret_cast<uint64_t>(textures[i].data()));
    const uint64_t list[]{0,reinterpret_cast<uint64_t>(entry.data())};
    const auto run=reinterpret_cast<void(MSABI*)(const void*,int32_t)>(image.va(0x2b08850));
    std::mt19937 random(0x2b08850);size_t checks=0,differences=0,wind=0,preserved=0;
    size_t prefixChecks=0,prefixDifferences=0,extraClears=0,sourceFlags=0;
    constexpr uint32_t special[]{0,0x80000000,1,0x80000001,0x007fffff,0x00800000,0x3f000000,0x3f800000,
        0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345,0xffa12345};
    records.reserve(1);
    for(uint32_t n=0;n<200000;++n) {
        auto bits=[&] {return n<256?special[random()%std::size(special)]:uint32_t(random());};
        for(size_t offset=0;offset<0x2c;offset+=4)put(fur.data(),offset,bits());
        for(auto& word:materialPrior)word=random();
        for(auto& word:prefixPrior)word=random();
        for(auto& word:bindingExtra)word=random();
        for(size_t offset=0;offset<16;offset+=4)put(entry.data(),offset,uint32_t(random()));
        // The fixture's real subset registry contains only subset0. Keep the
        // packed material bits random; arbitrary missing subsets skip the draw.
        put(entry.data(),8,uint32_t(random())&0xfffc0000u);
        graph[0xa7]=uint8_t(n%8);
        auto expectedEntry=entry;
        PrefixServices prefix;prefix.prefix=prefixPrior;prefix.extra=bindingExtra;
        const std::span<uint8_t> entries[]{expectedEntry};
        const uint32_t layersBits=n%3?std::bit_cast<uint32_t>(1.f+float(random()%128)/3.f):bits();
        const float layers=std::bit_cast<float>(layersBits),viewWind=std::bit_cast<float>(bits());
        const uint32_t length=bits();put(entry.data(),0x70,layersBits);put(entry.data(),0x74,length);
        put(entry.data(),0x28,(uint64_t(random())<<32)|random());material[0x60]=uint8_t(random());
        entry[0x37]=uint8_t(random());
        const bool forceDoubleSided=n&2;put(reinterpret_cast<void*>(image.va(0xc0b15fe)),0,uint8_t(forceDoubleSided));
        put(view.data(),0x1b94,viewWind);aligned=n&1;
        // Whole original2aea040 now runs inside the batch. Its b1 uses the same
        // checked entryMode0/flags17 operation as2ae7db0, before b4/b2 writes.
        expectedEntry=entry;bindingOrder.clear();bindingActive=true;
        records.clear();run(list,1);
        tse::msm2BindCasterEntries(entries,expectedEntry,graph[0xa7],17,prefix,0);
        if(records.size()!=1||!records.front().drawn)std::abort();
        tse::Msm2FurGpu expected;expected.material=materialPrior;tse::msm2FurGpu(expected,fur,layers,length,viewWind);
        const auto& actual=records.front();
        for(size_t i=0;i<8;++i) {++prefixChecks;prefixDifferences+=actual.prefix[i]!=prefix.prefix[i];}
        for(size_t i=0;i<bindingExtra.size();++i) {++prefixChecks;prefixDifferences+=bindingExtra[i]!=prefix.extra[i];}
        ++prefixChecks;prefixDifferences+=std::memcmp(entry.data(),expectedEntry.data(),16)!=0;
        ++prefixChecks;prefixDifferences+=bindingOrder!=prefix.order;
        extraClears+=graph[0xa7]==2;sourceFlags+=graph[0xa7]==5;
        for(size_t i=0;i<8;++i) {
            checks+=2;differences+=actual.gpu.model[i]!=expected.model[i];differences+=actual.gpu.material[i]!=expected.material[i];
        }
        checks+=3;differences+=actual.gpu.instances!=expected.instances;
        differences+=actual.vertex!=(expected.windShader?83u:71u);differences+=actual.pixel!=97;
        const auto expectedState=tse::msm2FurState(entry,material,forceDoubleSided);
        const uint32_t actualWords[]{actual.state.blend,actual.state.raster,actual.state.depth,actual.state.stencilReference};
        const uint32_t expectedWords[]{expectedState.blend,expectedState.raster,expectedState.depth,expectedState.stencilReference};
        for(size_t i=0;i<4;++i){++stateChecks;stateDifferences+=actualWords[i]!=expectedWords[i];}
        ++stateChecks;stateDifferences+=actual.order!=std::vector<uint32_t>{35,43,36,71,97,20};
        wind+=expected.windShader;preserved+=actual.gpu.material[6]==materialPrior[6]&&actual.gpu.material[7]==materialPrior[7];
        if(differences&&n<12)std::printf("fur case%u accumulated%zu differences\n",n,differences);
    }
    records.clear();run(list,0);run(list,-1); // native empty/negative batches emit no draw records
    ++checks;differences+=!records.empty();
    bool guarded=false;try {tse::Msm2FurGpu out;tse::msm2FurGpu(out,{fur.data(),0x2b},1,0,0);}catch(const std::invalid_argument&){guarded=true;}
    differences+=!guarded;
    std::printf("native fur batch:200000 cases/%zu record/count/program checks/%zu differences,%zu wind,%zu preserved tails,guard%u\n%s\n",
                checks,differences,wind,preserved,unsigned(guarded),differences?"FAIL":"PASS");
    size_t stateGuards=0;
    for(size_t missing=0;missing<2;++missing) {
        try {tse::msm2FurState({entry.data(),missing==0?0x37u:entry.size()},
                              {material.data(),missing==1?0x60u:material.size()},false);}
        catch(const std::invalid_argument&){++stateGuards;}
    }
    stateDifferences+=stateGuards!=2;differences+=stateDifferences;
    std::printf("native fur fixed states:172 creations/200000 ordered draw states/%zu checks/%zu differences,guards%zu/2\n%s\n",
                stateChecks,stateDifferences,stateGuards,stateDifferences?"FAIL":"PASS");
    differences+=prefixDifferences;
    std::printf("native fur b1 composition:200000 whole-batch calls/%zu storage/source/order checks/%zu differences,%zu extra clears,%zu source flags\n%s\n",
                prefixChecks,prefixDifferences,extraClears,sourceFlags,prefixDifferences?"FAIL":"PASS");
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
    nativeFurLod=image.va(0x2b49710);
    const auto lodQueueStart=*reinterpret_cast<uint8_t*>(image.va(0x2b498c9));
    *reinterpret_cast<uint8_t*>(image.va(0x2b498c9))=0xc3;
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
    jump(image,0x2c6b2f0,reinterpret_cast<void*>(&textureSampler));
    deviceReference=image.va(0xc0afad0);nativeTextureSampler=image.va(0x2d984e5);
    jump(image,0x2d9859d,reinterpret_cast<void*>(&runTextureSamplerEnd));
    std::array<uint8_t,32> textureHeader{};std::array<uint8_t,0x100> textureObject{};
    size_t samplerChecks=0,samplerDifferences=0;
    for(uint32_t mode:{0u,0x40u,0x8000u,0x8040u}) {
        simd::setcsr((savedCsr&~0x8040u)|mode);
        for(size_t n=0;n<50000;++n) {
            for(auto& byte:textureHeader)byte=uint8_t(random());
            if(n%3)textureHeader[0x1c]=uint8_t(n%8);
            const auto raw=[&]{return n<256?special[random()%std::size(special)]:uint32_t(random());};
            put(textureHeader.data(),0x14,raw());
            textureObject.fill(0);textureObject[0xc4]=6;textureObject[0xc9]=(textureHeader[0x19]&8)?0:4;
            uint16_t type;std::memcpy(&type,textureHeader.data()+0x12,2);put(textureObject.data(),0x80,type);
            textureSamplers.clear();runTextureSampler(textureHeader.data(),textureObject.data());
            if(textureSamplers.size()!=5)std::abort();
            const auto expected=tse::msm2TextureSamplers(textureHeader);
            for(size_t descriptor=0;descriptor<expected.size();++descriptor)for(size_t word=0;word<13;++word) {
                ++samplerChecks;if(expected[descriptor][word]!=textureSamplers[descriptor][word]&&samplerDifferences++<12)
                    std::printf("sampler mode%x case%zu descriptor%zu word%zu native%08x port%08x\n",
                                mode,n,descriptor,word,textureSamplers[descriptor][word],expected[descriptor][word]);
            }
        }
    }
    simd::setcsr(savedCsr);differences+=samplerDifferences;
    bool samplerGuard=false;try {tse::msm2TextureSamplers({textureHeader.data(),31});}catch(const std::invalid_argument&){samplerGuard=true;}
    differences+=!samplerGuard;
    std::printf("native texture samplers:200000 original header+five-descriptor factory cases/%zu words/%zu differences,guard%u\n%s\n",
                samplerChecks,samplerDifferences,unsigned(samplerGuard),samplerDifferences?"FAIL":"PASS");
    // Whole original D3D11Device shim: retained GetDesc words and the descriptor actually sent to D3D12.
    // Only cache/heap/descriptor allocation and terminal device services are adapted; native CRC stays live.
    jump(image,0x3093b20,reinterpret_cast<void*>(&samplerLookup));
    jump(image,0x30f7460,reinterpret_cast<void*>(&samplerAllocate));
    jump(image,0x2cba9e0,reinterpret_cast<void*>(&samplerDescriptor));
    jump(image,0x2cbaf40,reinterpret_cast<void*>(&samplerIndex));
    jump(image,0x3093350,reinterpret_cast<void*>(&samplerInsert));
    std::array<uint64_t,23> samplerVtable{};samplerVtable[22]=reinterpret_cast<uint64_t>(&samplerGpuCreate);
    const uint64_t samplerGpuObject=reinterpret_cast<uint64_t>(samplerVtable.data());
    samplerGpuDevice=reinterpret_cast<uint64_t>(&samplerGpuObject);put(samplerDevice.data(),0x188,samplerGpuDevice);
    using NativeSampler=int32_t(MSABI *)(void*,const uint32_t*,uint64_t*);
    const auto nativeSampler=reinterpret_cast<NativeSampler>(image.va(0x2cd43e0));
    size_t deviceChecks=0,deviceDifferences=0,marked=0;
    for(uint32_t mode:{0u,0x40u,0x8000u,0x8040u}) {
        simd::setcsr((savedCsr&~0x8040u)|mode);
        for(uint32_t n=0;n<50000;++n) {
            std::array<uint32_t,13> raw;for(auto& word:raw)word=random();
            raw[4]=n<256?special[random()%std::size(special)]:uint32_t(random());
            if(n%8==0)raw[4]=std::bit_cast<uint32_t>(50.f+float(int(n%129)-64)/16.f);
            if(n%8==1)raw[4]=std::bit_cast<uint32_t>(25.f+float(int(n%3)-1)/65536.f);
            samplerObject.fill(0xa5);markerDescriptor.fill(0x12345678);samplerCache=0;samplerOrder.clear();
            uint64_t output=0;const auto result=nativeSampler(samplerDevice.data(),raw.data(),&output);
            if(result||output!=reinterpret_cast<uint64_t>(samplerObject.data())||samplerCache!=output||
               samplerOrder.size()<6||!std::equal(samplerOrder.begin(),samplerOrder.begin()+6,std::array<uint32_t,6>{1,2,3,4,5,6}.begin()))std::abort();
            const bool marker=samplerOrder.size()==7;marked+=marker;
            const auto physical=tse::msm2DeviceSampler(raw);
            for(size_t word=0;word<raw.size();++word) {
                uint32_t retained;std::memcpy(&retained,samplerObject.data()+0x18+word*4,4);
                deviceChecks+=2;
                if((physical[word]!=samplerPhysical[word]||raw[word]!=retained)&&deviceDifferences++<12)
                    std::printf("device sampler mode%x case%u word%zu physical%08x/%08x retained%08x/%08x\n",
                                mode,n,word,samplerPhysical[word],physical[word],retained,raw[word]);
                ++deviceChecks;deviceDifferences+=markerDescriptor[word]!=(marker?physical[word]:0x12345678);
            }
            uint32_t refs,index;uint64_t handle;
            std::memcpy(&refs,samplerObject.data()+0x10,4);std::memcpy(&index,samplerObject.data()+0x58,4);
            std::memcpy(&handle,samplerObject.data()+0x50,8);deviceChecks+=3;
            deviceDifferences+=refs!=2||index!=0xaabbccdd||handle!=0x123456789abcdef0;
        }
    }
    simd::setcsr(savedCsr);differences+=deviceDifferences;
    std::printf("native device sampler:200000 whole original shim cases/%zu retained+physical/cache/lifetime words/%zu differences,%zu marker paths\n%s\n",
                deviceChecks,deviceDifferences,marked,deviceDifferences?"FAIL":"PASS");
    // Original full2ae02d0 with initialized name guards/TLS. Actual307b620 hashes
    // the installed names; only cold CRT guard initialization is outside this proof.
    constexpr std::array<uint32_t,15> strings{0x5d43b50,0x5d43b60,0x5d43b78,0x5d43b88,0x5d43b98,
        0x5d43ba8,0x5d43bb8,0x5d43bd0,0x5d43be8,0x5d43bf8,0x5d43c10,0x5d43c28,0x5d43c38,0x5d43c48,0x5d43c58};
    std::array<uint32_t,15> ids;
    using Hash=uint32_t(MSABI*)(const char*,uint32_t);
    const auto hash=reinterpret_cast<Hash>(image.va(0x307b620));
    for(size_t field=0;field<ids.size();++field) {
        ids[field]=hash(reinterpret_cast<const char*>(image.va(strings[field])),0xedb88320);
        put(reinterpret_cast<void*>(image.va(0xbd511e8+uint32_t(field)*8)),0,ids[field]);
        put(reinterpret_cast<void*>(image.va(0xbd511ec+uint32_t(field)*8)),0,uint32_t(0));
    }
    std::array<uint8_t,0x100> teb{};std::array<uint8_t,0x180> tls{};
    const uint64_t tlsPointer=reinterpret_cast<uint64_t>(tls.data());
    put(teb.data(),0x58,reinterpret_cast<uint64_t>(&tlsPointer));put(tls.data(),0x160,uint32_t(INT32_MAX));
    put(reinterpret_cast<void*>(image.va(0xc349cf0)),0,uint32_t(0));
    uint64_t priorGs;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()))std::abort();
    using Parameters=void(MSABI*)(const void*,const void*,uint32_t,const void*,void*);
    const auto parameters=reinterpret_cast<Parameters>(image.va(0x2ae02d0));
    size_t parameterChecks=0,parameterDifferences=0,aliases=0,emptyBlocks=0,negativeCounts=0;
    constexpr std::array<size_t,7> outputOffsets{0,32,48,64,80,96,112};
    for(uint32_t mode:{0u,0x40u,0x8000u,0x8040u}) {
        simd::setcsr((savedCsr&~0x8040u)|mode);
        for(uint32_t n=0;n<50000;++n) {
            std::array<uint8_t,192> source;for(auto& byte:source)byte=uint8_t(random());
            auto port=source;
            const uint32_t subset=random()%5;
            std::array<std::array<uint8_t,0x340>,2> blocks;
            std::array<std::span<const uint8_t>,2> inputs;
            for(size_t b=0;b<blocks.size();++b) {
                auto& block=blocks[b];for(auto& byte:block)byte=uint8_t(random());
                const int16_t scalarCount=n%29==0?-3:int16_t(random()%17),textureCount=n%31==0?-2:int16_t(random()%9);
                put(block.data(),4,uint32_t(0x240));put(block.data(),8,scalarCount);put(block.data(),10,textureCount);
                negativeCounts+=scalarCount<0 || textureCount<0;
                for(int i=0;i<scalarCount;++i) {
                    const size_t e=0x20+size_t(i)*0x20;const uint32_t field=random()%17;
                    put(block.data(),e,uint32_t(random()%3==0?0:(random()%2?subset:subset+1)));
                    put(block.data(),e+4,field<15?ids[field]:uint32_t(random()));
                    uint32_t value=random();if(field==0 && n%3==0)value=special[random()%std::size(special)];
                    if(field==0 && n%3==1)value=std::bit_cast<uint32_t>(float(int(random()%65)-16)/2);
                    put(block.data(),e+16,value);
                }
                for(int i=0;i<textureCount;++i) {
                    const size_t e=0x240+size_t(i)*0x20;const uint32_t field=random()%6;
                    put(block.data(),e,uint32_t(random()%3==0?0:(random()%2?subset:subset+1)));
                    put(block.data(),e+4,field<4?ids[11+field]:uint32_t(random()));
                    put(block.data(),e+16,(uint64_t(random())<<32)|random());
                }
                if(n%(b?13:11))inputs[b]=block;else ++emptyBlocks;
            }
            const size_t output=outputOffsets[n%outputOffsets.size()];aliases+=output!=0;
            parameters(inputs[0].empty()?nullptr:inputs[0].data(),inputs[1].empty()?nullptr:inputs[1].data(),
                       subset,source.data()+64,source.data()+output);
            tse::msm2FurParameters({port.data()+output,0x50},{port.data()+64,0x50},inputs[0],inputs[1],subset);
            for(size_t word=0;word<source.size()/4;++word) {
                uint32_t a,e;std::memcpy(&a,source.data()+4*word,4);std::memcpy(&e,port.data()+4*word,4);++parameterChecks;
                if(a!=e && parameterDifferences++<12)
                    std::printf("fur parameter mode%x case%u offset%zu word%zu: %08x/%08x\n",mode,n,output,word,a,e);
            }
        }
    }
    simd::setcsr(savedCsr);
    size_t parameterGuards=0;
    for(size_t kind=0;kind<5;++kind) {
        std::array<uint8_t,0x50> base{},out{};std::array<uint8_t,12> block{};
        if(kind==3)put(block.data(),8,int16_t(1));
        if(kind==4)put(block.data(),10,int16_t(1)),put(block.data(),4,UINT32_MAX);
        try {tse::msm2FurParameters({out.data(),kind==0?0x4fu:out.size()},
                                  {base.data(),kind==1?0x4fu:base.size()},
                                  {block.data(),kind==2?11u:block.size()},{},0);}
        catch(const std::invalid_argument&){++parameterGuards;}
    }
    parameterDifferences+=parameterGuards!=5;differences+=parameterDifferences;
    std::printf("native fur parameters:200000 original retained cases/%zu words/%zu differences,%zu aliases/%zu null blocks/%zu negative counts,guards%zu/5\n%s\n",
                parameterChecks,parameterDifferences,aliases,emptyBlocks,negativeCounts,parameterGuards,parameterDifferences?"FAIL":"PASS");
    // Original complete resolved collector branch, with original parameter and
    // LoD bodies composed. Only arena overflow and pass queue are terminal services.
    nativeFurCollect=image.va(0x2b4961e);
    *reinterpret_cast<uint8_t*>(image.va(0x2b498c9))=lodQueueStart; // restore the exact original byte after the isolated LoD proof
    jump(image,0x2b49902,reinterpret_cast<void*>(&runFurCollectEnd));
    jump(image,0x2c66940,reinterpret_cast<void*>(&collectOverflow));
    jump(image,0x2c71da0,reinterpret_cast<void*>(&collectQueue));
    put(state.data(),0,reinterpret_cast<uint64_t>(collectorContext.data()));
    put(collectorContext.data(),8,reinterpret_cast<uint64_t>(view.data()));
    put(collectorContext.data(),0x20,reinterpret_cast<uint64_t>(viewActor.data()));
    size_t collectChecks=0,collectDifferences=0,queued=0,overflows=0,nullOverrides=0,templateAliases=0;
    const auto compare=[&](auto actual,auto expected) {
        ++collectChecks;if(actual!=expected && collectDifferences++<12)
            std::printf("fur collector mismatch check%zu: %llx/%llx\n",collectChecks,
                        static_cast<unsigned long long>(actual),static_cast<unsigned long long>(expected));
    };
    for(uint32_t mode:{0u,0x40u,0x8000u,0x8040u}) {
        simd::setcsr((savedCsr&~0x8040u)|mode);
        for(uint32_t n=0;n<12500;++n) {
            auto bits=[&] {return n<128?special[random()%std::size(special)]:uint32_t(random());};
            const auto fill=[&](auto& bytes) {for(size_t offset=0;offset+4<=bytes.size();offset+=4)put(bytes.data(),offset,bits());};
            std::array<uint8_t,0x400> nativeArena,nativeTemplates;
            fill(nativeArena);fill(nativeTemplates);auto portArena=nativeArena,portTemplates=nativeTemplates;
            for(auto& storage:collectorOverflow)fill(storage);
            CollectorServices services;services.overflowStorage=collectorOverflow;
            fill(fur);fill(sourceMaterial);fill(sourceSubset);fill(sourceObject);fill(viewActor);
            std::array<uint8_t,0x10> subsetDescriptor;fill(subsetDescriptor);
            const uint32_t subsetId=random()%5;put(subsetDescriptor.data(),8,subsetId);
            const bool enabled=n%8!=0;
            const uint64_t materialFlags=(uint64_t(random())<<32)|(random()&~(3u<<27))|(uint64_t(enabled)<<28);
            put(sourceMaterial.data(),0x60,materialFlags);
            put(sourceMaterial.data(),0x58,reinterpret_cast<uint64_t>(fur.data()));
            put(view.data(),0x1b24,bits());put(view.data(),0x1b28,bits());
            for(size_t i=0;i<std::size(globals);++i) {
                *fields[i]=std::bit_cast<float>(bits());put(reinterpret_cast<void*>(image.va(globals[i])),0,*fields[i]);
            }
            settings.adaptive=n&1;put(reinterpret_cast<void*>(image.va(0x9f5c22c)),0,uint8_t(settings.adaptive));
            scaleOverride=std::bit_cast<float>(bits());singleLayer=n%11==0;
            std::array<std::array<uint8_t,0xa0>,2> blocks;
            std::array<std::span<const uint8_t>,2> parametersInput;
            for(size_t b=0;b<blocks.size();++b) {
                auto& block=blocks[b];fill(block);
                put(block.data(),4,uint32_t(0x60));put(block.data(),8,int16_t(n%19==0?-1:2));
                put(block.data(),10,int16_t(n%23==0?-2:2));
                for(size_t j=0;j<4;++j) {
                    const size_t offset=0x20+j*0x20;
                    put(block.data(),offset,uint32_t(random()%3));
                    put(block.data(),offset+4,ids[(j<2?random()%11:11+random()%4)]);
                }
                if(n%(b?3:5))parametersInput[b]=block;
            }
            const uint64_t first=parametersInput[0].empty()?0:reinterpret_cast<uint64_t>(parametersInput[0].data());
            const uint64_t second=parametersInput[1].empty()?0:reinterpret_cast<uint64_t>(parametersInput[1].data());
            put(state.data(),0x88,reinterpret_cast<uint64_t>(&first));put(state.data(),0x80,reinterpret_cast<uint64_t>(&second));
            const size_t capacity=std::array<size_t,5>{0,127,128,255,256}[n%5];
            const bool alias=n%4==0;templateAliases+=alias;
            const size_t aliasOffset=n&16?16:64;
            const auto nativeStart=alias?nativeArena.data()+aliasOffset:nativeTemplates.data();
            const auto portStart=alias?portArena.data()+aliasOffset:portTemplates.data();
            uint64_t cursor=reinterpret_cast<uint64_t>(nativeStart);collectorCursor=&cursor;
            put(state.data(),0xf0,reinterpret_cast<uint64_t>(&cursor));
            put(collectorContext.data(),0x240,reinterpret_cast<uint64_t>(nativeArena.data()+32));
            put(collectorContext.data(),0x248,reinterpret_cast<uint64_t>(nativeArena.data()+32+capacity));
            const uint32_t flags=random();put(collectorContext.data(),0x350,flags);
            tse::Msm2FurCollectorFrame frame{{portArena.data()+32,capacity},{portStart,0x300},flags};
            services.frame=&frame;
            services.nullAt=collectorNullAt=n%17==0?(capacity<128?2:1):0;
            services.mutation=collectorMutation=n%7==0?0x80000008u:0;
            services.extraTemplate=collectorExtraTemplate=n%9==0;
            collectorOverflowCalls=0;collectorEntry=nullptr;collectorQueueKey=0;collectorOrder.clear();
            const uint64_t key=(uint64_t(random())<<32)|random();
            runFurCollect(state.data(),sourceMaterial.data(),sourceSubset.data(),key,subsetDescriptor.data());
            const tse::Msm2FurCollectorInput input{{fur,sourceSubset,sourceMaterial,sourceObject,view,viewActor,
                                                   scaleOverride,bool(singleLayer),&settings},
                                                  parametersInput[0],parametersInput[1],subsetId,key};
            const auto entry=tse::msm2CollectFur(frame,input,services);
            compare(collectorOverflowCalls,services.calls);overflows+=collectorOverflowCalls;
            ++collectChecks;collectDifferences+=collectorOrder!=services.order;
            compare(collectorQueueKey,services.key);compare(bool(collectorEntry),!entry.empty());queued+=bool(collectorEntry);
            uint32_t actualFlags;uint64_t head;
            std::memcpy(&actualFlags,collectorContext.data()+0x350,4);std::memcpy(&head,collectorContext.data()+0x240,8);
            compare(actualFlags,frame.flags);
            compare(head-reinterpret_cast<uint64_t>(nativeArena.data()),uint64_t(frame.arena.data()-portArena.data()));
            compare(cursor-reinterpret_cast<uint64_t>(nativeStart),uint64_t(frame.templates.data()-portStart));
            const auto location=[](const uint8_t* pointer,const auto& arena,const auto& overflow,const uint8_t* base) {
                const auto p=reinterpret_cast<uintptr_t>(pointer),a=reinterpret_cast<uintptr_t>(arena.data());
                if(pointer==base)return uint64_t(0x10000);
                if(p>=a&&p<a+arena.size())return uint64_t(p-a);
                for(size_t i=0;i<overflow.size();++i) {
                    const auto start=reinterpret_cast<uintptr_t>(overflow[i].data());
                    if(p>=start&&p<start+overflow[i].size())return uint64_t(0x1000+i*0x100+p-start);
                }
                if(!pointer)return uint64_t(UINT64_MAX);
                std::abort();
            };
            compare(location(collectorEntry,nativeArena,collectorOverflow,fur.data()),
                    location(entry.data(),portArena,services.overflowStorage,fur.data()));
            if(collectorEntry) {
                uint64_t actual,expected;std::memcpy(&actual,collectorEntry+0x78,8);std::memcpy(&expected,entry.data()+0x78,8);
                const auto nativeLocation=location(reinterpret_cast<const uint8_t*>(actual),nativeArena,collectorOverflow,fur.data());
                compare(nativeLocation,location(reinterpret_cast<const uint8_t*>(expected),portArena,services.overflowStorage,fur.data()));
                nullOverrides+=collectorNullAt&&collectorOverflowCalls>=collectorNullAt;
                // Pointer identity is checked above; normalize only that checked field
                // to compare every other written and unwritten arena/pool word.
                std::memcpy(collectorEntry+0x78,&nativeLocation,8);std::memcpy(entry.data()+0x78,&nativeLocation,8);
            }
            const auto words=[&](const auto& actual,const auto& expected) {
                for(size_t offset=0;offset<actual.size();offset+=4) {
                    uint32_t a,e;std::memcpy(&a,actual.data()+offset,4);std::memcpy(&e,expected.data()+offset,4);compare(a,e);
                }
            };
            words(nativeArena,portArena);words(nativeTemplates,portTemplates);
            for(size_t i=0;i<collectorOverflow.size();++i)words(collectorOverflow[i],services.overflowStorage[i]);
        }
    }
    simd::setcsr(savedCsr);if(syscall(SYS_arch_prctl,ARCH_SET_GS,priorGs))std::abort();
    differences+=collectDifferences;
    std::printf("native fur collector:50000 original resolved branches/%zu arena/cursor/queue/source checks/%zu differences,%zu queued/%zu overflows/%zu null overrides/%zu template aliases\n%s\n",
                collectChecks,collectDifferences,queued,overflows,nullOverrides,templateAliases,collectDifferences?"FAIL":"PASS");
    nativeDrawPrefix=image.va(0x2b4613d);
    jump(image,0x2b461f3,reinterpret_cast<void*>(&runDrawPrefixEnd));
    std::array<uint8_t,0x170> prefixState{};
    size_t packetChecks=0,packetDifferences=0,packetAliases=0,inherited=0;
    constexpr std::array<size_t,7> packetOffsets{0,64,144,164,172,176,400};
    // Shared portable SIMD explicitly supports nearest MXCSR only. Keep the
    // native directed-rounding extension separate; never bypass that contract.
#if TSE_SIMD_NATIVE
    constexpr std::array<uint32_t,4> roundingModes{0,0x2000,0x4000,0x6000};
#else
    constexpr std::array<uint32_t,1> roundingModes{0};
#endif
    for(uint32_t mode:{0u,0x40u,0x8000u,0x8040u})for(uint32_t rounding:roundingModes) {
        simd::setcsr((savedCsr&~0xe040u)|mode|rounding);
        for(uint32_t n=0;n<12500;++n) {
            const auto bits=[&] {return n<256?special[random()%std::size(special)]:uint32_t(random());};
            std::array<uint8_t,0x300> native;for(size_t offset=0;offset<native.size();offset+=4)put(native.data(),offset,bits());
            auto port=native;
            const size_t output=packetOffsets[n%packetOffsets.size()];packetAliases+=output!=0;
            uint64_t cursor=reinterpret_cast<uint64_t>(native.data()+output);
            const uint64_t object=reinterpret_cast<uint64_t>(native.data()+256);
            const uint32_t objectIndex=n%4?uint32_t(random()):UINT32_MAX;inherited+=objectIndex==UINT32_MAX;
            put(prefixState.data(),0xf0,reinterpret_cast<uint64_t>(&cursor));
            put(prefixState.data(),0x10,reinterpret_cast<uint64_t>(&object));
            put(prefixState.data(),0x168,reinterpret_cast<uint64_t>(&objectIndex));
            DrawPrefixArgs arguments{prefixState.data(),native.data()+64,native.data()+128,uint32_t(random()),{bits(),bits(),bits(),bits()}};
            std::array<float,4> alpha;for(size_t i=0;i<4;++i)alpha[i]=std::bit_cast<float>(arguments.alpha[i]);
            const tse::Msm2DrawPrefixInput input{{port.data()+64,0x80},{port.data()+128,0x80},
                                                {port.data()+256,0xa0},objectIndex,arguments.flags,alpha};
            runDrawPrefix(&arguments);tse::msm2DrawPrefix({port.data()+output,16},input);
            for(size_t offset=0;offset<native.size();offset+=4) {
                uint32_t a,e;std::memcpy(&a,native.data()+offset,4);std::memcpy(&e,port.data()+offset,4);++packetChecks;
                if(a!=e&&packetDifferences++<12)
                    std::printf("draw prefix mode%x round%x case%u out%zu word%zu: %08x/%08x\n",mode,rounding,n,output,offset/4,a,e);
            }
        }
    }
    simd::setcsr(savedCsr);
    size_t packetGuards=0;std::array<uint8_t,0xa0> packetGuard{};
    for(size_t missing=0;missing<4;++missing) {
        const tse::Msm2DrawPrefixInput input{{packetGuard.data(),missing==1?0x73u:packetGuard.size()},
            {packetGuard.data(),missing==2?0x13u:packetGuard.size()},
            {packetGuard.data(),missing==3?0x93u:packetGuard.size()},UINT32_MAX,0,{}};
        try {tse::msm2DrawPrefix({packetGuard.data(),missing==0?15u:16u},input);}
        catch(const std::invalid_argument&){++packetGuards;}
    }
    packetDifferences+=packetGuards!=4;differences+=packetDifferences;
    std::printf("native draw prefix:%zu original slices/%zu FTZ-DAZ-rounding modes/%zu storage words/%zu differences,%zu source aliases/%zu inherited objects,guards%zu/4\n%s\n",
                50000*roundingModes.size(),4*roundingModes.size(),packetChecks,packetDifferences,packetAliases,inherited,packetGuards,packetDifferences?"FAIL":"PASS");
    return differences?1:0;
}

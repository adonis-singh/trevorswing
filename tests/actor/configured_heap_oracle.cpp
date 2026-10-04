// Complete312c7b0→original312cb60/312d3b0 and MemoryBudget/CRC parents;
// actual backend, bookkeeping allocator and pool are explicit controlled services.
#include "msm2/settings.h"
#include "pe.h"
#include "tse/simd.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t rng=0x436f6e6669674865;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
Heap heap,tracking;
alignas(8) std::array<uint8_t,0x58> config;
alignas(8) std::array<uint8_t,0x100> pool,bookkeeping,memory;
alignas(8) std::array<uint8_t,16> percentage;
std::array<std::array<uint8_t,0x60>,5> types;
uint8_t** nativeTypes;uint64_t* page;uint32_t* limited;void* budgetArray;
unsigned trial;std::vector<uint64_t> calls;
const char* name="DynamicHeap";
uint64_t reserves,books,initializes,pools;
void Text(const char* text) {for(;;++text){calls.push_back(uint8_t(*text));if(!*text)break;}}
void* MSABI NativeBook(uint64_t,uint32_t,const char*);
bool MSABI NativeInitialize(Heap*,void*,uint64_t,void*,uint64_t,uint64_t);
uint64_t MSABI NativeReserve(void*);
void MSABI NativeSnapshot(Heap*,void*);
struct Env final : ConfiguredHeapEnv {
    uint64_t Budget(const char* n) override {return MemoryBudget(budgetArray,n);}
    uint64_t Reserve(void* callback,void* parent) override {
        calls.insert(calls.end(),{0,uintptr_t(callback),uintptr_t(parent)});++reserves;
        if(trial%3==0) {Write(config.data()+0x14,Read<uint32_t>(config.data()+0x14)^0x40);*limited^=1;}
        return trial%7==0?UINT64_MAX:uint64_t(trial)*313;
    }
    void CriticalSection(void* section,uint32_t spin,const char* n,bool tracked) override {calls.insert(calls.end(),{1,uintptr_t(section),spin,tracked});Text(n);}
    uint32_t ThreadId() override {calls.push_back(2);return trial*97+1;}
    bool Initialize(void* callback,Heap& h,void* m,uint64_t bytes,uint32_t flags,uint64_t reserve,uint64_t alignment) override {
        if(flags)std::abort();return InitializeBookkeeping(callback,h,m,bytes,nullptr,reserve,alignment);
    }
    bool InitializeBookkeeping(void* callback,Heap& h,void* m,uint64_t bytes,void* book,uint64_t reserve,uint64_t alignment) override {
        calls.insert(calls.end(),{3,uintptr_t(callback),uintptr_t(&h),uintptr_t(m),bytes,uintptr_t(book),reserve,alignment});++initializes;
        if(trial%5==0)Write<uint32_t>(config.data()+0x50,trial);
        Write<uint64_t>(h.b+0x80,bytes^0x13579bdf);
        return trial%11!=0;
    }
    void Snapshot(void* callback,Heap& h,std::span<uint8_t,72> out) override {
        calls.insert(calls.end(),{4,uintptr_t(callback),uintptr_t(&h)});
        Write(out.data(),memory.data());Write(out.data()+8,uint64_t(trial));
    }
    void* AllocateBookkeeping(void* callback,uint64_t bytes,uint32_t alignment,const char* n) override {
        calls.insert(calls.end(),{5,uintptr_t(callback),bytes,alignment});Text(n);++books;
        if(trial%4==0)Write<uint32_t>(config.data()+0x14,Read<uint32_t>(config.data()+0x14)^0x200);
        return trial%13==0?nullptr:bookkeeping.data();
    }
    void InitializePool(void* p,uint64_t bytes,const uint16_t* sizes,int64_t count,uint32_t exponent,const char* n,uint32_t flags) override {
        calls.insert(calls.end(),{6,uintptr_t(p),bytes,uintptr_t(sizes),uint64_t(count),exponent,flags});Text(n);++pools;
        for(int64_t i=0;i<count;++i)calls.push_back(Read<uint16_t>(reinterpret_cast<const uint8_t*>(sizes)+i*2));
        Write(static_cast<uint8_t*>(p)+0x20,uint64_t(1)<<(trial%16));
    }
} env;
void* MSABI NativeBook(uint64_t bytes,uint32_t alignment,const char* n) {return env.AllocateBookkeeping(reinterpret_cast<void*>(&NativeBook),bytes,alignment,n);}
bool MSABI NativeInitialize(Heap* h,void* m,uint64_t bytes,void* book,uint64_t reserve,uint64_t alignment) {return env.InitializeBookkeeping(reinterpret_cast<void*>(&NativeInitialize),*h,m,bytes,book,reserve,alignment);}
uint64_t MSABI NativeReserve(void* parent) {return env.Reserve(reinterpret_cast<void*>(&NativeReserve),parent);}
void MSABI NativeSnapshot(Heap* h,void* out) {env.Snapshot(reinterpret_cast<void*>(&NativeSnapshot),*h,std::span<uint8_t,72>(static_cast<uint8_t*>(out),72));}
void MSABI NativePool(void* p,uint64_t bytes,const uint16_t* sizes,int64_t count,uint32_t exponent,const char* n,uint32_t flags) {env.InitializePool(p,bytes,sizes,count,exponent,n,flags);}
void MSABI NativeCritical(void* section,uint32_t spin,const char* n,bool tracked) {env.CriticalSection(section,spin,n,tracked);}
uint32_t MSABI NativeThread() {return env.ThreadId();}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    exe.patch_jump(0x3083310,reinterpret_cast<void*>(&NativeCritical));exe.patch_jump(0x30836f0,reinterpret_cast<void*>(&NativeThread));
    exe.patch_jump(0x31323b0,reinterpret_cast<void*>(&NativePool));
    const auto configured=reinterpret_cast<bool(MSABI*)(Heap*,const char*,const void*,void*,Heap*,void*,const void*)>(exe.at(0x312c7b0));
    const auto body=reinterpret_cast<bool(MSABI*)(Heap*,void*,uint64_t,void*,uint64_t,const char*,uint32_t,uint64_t,int32_t)>(exe.at(0x312d3b0));
    nativeTypes=reinterpret_cast<uint8_t**>(exe.at(0x837c688));page=&exe.ref<uint64_t>(0x837c938);limited=&exe.ref<uint32_t>(0xa019448);
    for(unsigned i=0;i<types.size();++i) {
        Write(types[i].data(),reinterpret_cast<void*>(&NativeInitialize));Write(types[i].data()+0x48,reinterpret_cast<void*>(&NativeReserve));
        Write(types[i].data()+0x58,reinterpret_cast<void*>(&NativeSnapshot));nativeTypes[i]=types[i].data();
    }
    budgetArray=exe.at(0xc1c4858);auto* rows=exe.at(0xc1c4890);Write(budgetArray,rows);Write<int32_t>(static_cast<uint8_t*>(budgetArray)+8,1);
    Write(rows+0xc,NameHash(name));
    const HeapState state{const_cast<const uint8_t* const*>(nativeTypes),*limited};
    constexpr uint32_t fractions[]{0,0x80000000,0x3e800000,0x3f000000,0x3f800000,0xbf000000,0x7fc12345,0x7f800000,1,0x7f7fffff};
    constexpr uint64_t budgets[]{0,1,65535,65536,1048576,0x7fffffffffffffff,0x8000000000000000,UINT64_MAX};
    uint64_t checks=0,success=0,failure=0,percentageCases=0,bookBodies=0;
    for(trial=0;trial<100000;++trial) {
        simd::setcsr(trial%2?0x9fc0:0x1f80);Dirty(heap.b,sizeof heap.b);Dirty(tracking.b,sizeof tracking.b);
        Dirty(config.data(),config.size());Dirty(pool.data(),pool.size());Dirty(bookkeeping.data(),bookkeeping.size());Dirty(memory.data(),memory.size());
        const bool direct=trial>=60000;const int32_t mode=int32_t(trial%5);
        const uint32_t flags=(trial%3==0?0x18000:trial%3==1?0:0x8000)|(trial%2?0x40:0);
        Write(config.data()+0x10,mode);Write(config.data()+0x14,flags);Write<uint64_t>(config.data()+0x18,trial%7==0?UINT64_MAX:16);
        Write<uint32_t>(config.data()+0x28,uint32_t(Random()));Write(config.data()+0x2c,fractions[trial%std::size(fractions)]);
        const unsigned count=1+trial%16;for(unsigned i=0;i<16;++i)Write<uint16_t>(config.data()+0x30+i*2,i<count?uint16_t(1+Random()%65535):0);
        Write<uint32_t>(config.data()+0x50,trial%2);
        *page=trial%7==0?0:trial%7==1?3:trial%7==2?65536:4096;*limited=trial%2;
        const uint64_t budget=budgets[trial%std::size(budgets)];Write(rows+0x10,budget);
        Write(percentage.data(),name);Write<uint32_t>(percentage.data()+8,uint32_t(Random()));
        void* p=trial%5==0?nullptr:pool.data();Heap* track=trial%3==0?nullptr:&tracking;
        const void* percent=trial%2?percentage.data():nullptr;
        void* initial=trial%3==0?memory.data():nullptr;void* book=trial%2?bookkeeping.data():nullptr;
        const uint64_t reserve=Random(),alignment=trial%7==0?UINT64_MAX:trial%9;
        const Heap saved=heap;const auto savedConfig=config;const auto savedPool=pool;const uint32_t savedLimited=*limited;calls.clear();
        const bool expected=direct?body(&heap,initial,budget,book,reserve,name,flags,alignment,mode):
            configured(&heap,name,config.data(),p,track,reinterpret_cast<void*>(&NativeBook),percent);
        const Heap expectedHeap=heap;const auto expectedConfig=config;const auto expectedPool=pool;const auto expectedCalls=calls;const uint32_t expectedLimited=*limited;
        heap=saved;config=savedConfig;pool=savedPool;*limited=savedLimited;calls.clear();
        const bool result=direct?InitializeHeapWithBookkeeping(heap,initial,budget,book,reserve,name,flags,alignment,mode,state,env):
            InitializeConfiguredHeap(heap,name,config.data(),p,track,reinterpret_cast<void*>(&NativeBook),percent,*page,state,env);
        checks+=6;
        if(result!=expected||std::memcmp(heap.b,expectedHeap.b,sizeof heap.b)||config!=expectedConfig||pool!=expectedPool||calls!=expectedCalls||*limited!=expectedLimited) {
            std::printf("FAIL configured trial%u direct%d mode%d fraction%x page%llu result%d/%d heap%d cfg%d pool%d calls%zu/%zu limited%d\n",
                trial,direct,mode,fractions[trial%std::size(fractions)],(unsigned long long)*page,result,expected,
                std::memcmp(heap.b,expectedHeap.b,sizeof heap.b)!=0,config!=expectedConfig,pool!=expectedPool,calls.size(),expectedCalls.size(),*limited!=expectedLimited);
            for(size_t i=0;i<sizeof heap.b;++i)if(heap.b[i]!=expectedHeap.b[i])std::printf(" heap+%zx %02x/%02x\n",i,heap.b[i],expectedHeap.b[i]);return 1;
        }
        success+=result;failure+=!result;percentageCases+=!direct&&percent;bookBodies+=direct&&book;
    }
    if(!success||!failure||!percentageCases||!bookBodies||!reserves||!books||!initializes||!pools)return 1;
    std::printf("Configured heap original:60000 configured+40000 bookkeeping roots/%llu whole-state/order checks0;success%llu failure%llu percentage%llu book-body%llu reserve%llu book%llu init%llu pool%llu; actual backend/pool/allocator services controlled\n",
        (unsigned long long)checks,(unsigned long long)success,(unsigned long long)failure,(unsigned long long)percentageCases,(unsigned long long)bookBodies,
        (unsigned long long)(reserves/2),(unsigned long long)(books/2),(unsigned long long)(initializes/2),(unsigned long long)(pools/2));
}

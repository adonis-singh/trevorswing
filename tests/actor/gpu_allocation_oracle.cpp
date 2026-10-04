//Original31d26a0/31d34e0 intact; lower allocation/resource/lock responses are declared boundaries.
#include "msm2/gpu_allocation.h"
#include "pe.h"
#include <array>
#include <bit>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
using namespace msm2::graphics;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t offset=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v){std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Require(bool v,const char* what){if(!v)throw std::runtime_error(what);}
uint64_t rng=0x475055506f6f6c;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Dirty(std::array<uint8_t,N>& bytes){for(size_t i=0;i+8<=N;i+=8)Write(bytes.data(),i,Random());}
struct Fault{};
struct State {
    alignas(32) std::array<uint8_t,0x1b00> owner;
    alignas(32) std::array<std::array<uint8_t,0xe0>,8> pools;
    std::array<uint8_t,0x80> device,allocator,description;
    std::array<uint8_t,0x40> heap,clear;
    std::array<uint8_t,0xb0> allocation;
    std::array<uint64_t,2> info;
    bool operator==(const State&)const=default;
} state;
struct Event {
    unsigned kind;uintptr_t callback,object;std::array<uint64_t,5> args;
    std::array<uint8_t,20> heap{};std::array<uint8_t,0x38> description{};
    State observed;
    bool operator==(const Event&)const=default;
};
struct Env final:GpuAllocationServices {
    unsigned trial=0,checked=0;int32_t selected=0;std::vector<Event> events;
    uint64_t infoCalls=0,canCalls=0,tries=0,locks=0,unlocks=0,poolCalls=0,placed=0,committed=0,custom=0;
    void Start(unsigned t,int32_t c){trial=t;selected=c;checked=0;events.clear();}
    void Record(unsigned kind,void* callback,void* object,std::array<uint64_t,5> args={},const void* heap=nullptr,const void* desc=nullptr){
        Event e{kind,uintptr_t(callback),uintptr_t(object),args,{}, {},state};
        if(heap)std::memcpy(e.heap.data(),heap,20);if(desc)std::memcpy(e.description.data(),desc,0x38);events.push_back(e);
    }
    [[noreturn]] void DivisionFault()override{throw Fault{};}
    const void* AllocationInfo(void* callback,void* device,std::span<uint64_t,2> output,uint32_t mask,uint32_t count,const void* desc)override{
        ++infoCalls;Record(1,callback,device,{mask,count},nullptr,desc);
        output[0]=state.info[0];output[1]=state.info[1];
        if(trial%17==0)Write<uint64_t>(const_cast<void*>(desc),8,Read<uint64_t>(desc,8)^0x100);
        if(trial%19==0)Write<uint32_t>(const_cast<void*>(desc),0x30,Read<uint32_t>(desc,0x30)^1);
        //Consume returned storage, rather than assuming the passed sret pointer.
        if(trial%5==0){output[0]^=0x80;return state.info.data();}return output.data();
    }
    uint8_t CanAllocate(void* callback,void* allocator,uint64_t block,uint64_t quantum,uint64_t required,uint64_t align)override{
        ++canCalls;Record(2,callback,allocator,{block,quantum,required,align});++checked;
        state.owner[0x29]^=trial%13==0?1:0;
        if(trial%11==0&&checked==1)Write<uint32_t>(state.owner.data(),0xe00+selected*4,8);
        if(trial%23==0)Write<uint32_t>(state.description.data(),0x30,Read<uint32_t>(state.description.data(),0x30)^4);
        return trial%7==0?0:(trial%5==0&&checked==1?0:0x80);
    }
    int32_t TryLock(void* pool)override{++tries;Record(3,nullptr,pool);state.owner[0x2a]^=0x35;return trial%9==0?0:int32_t(0x80000000);}
    void Lock(void* pool)override{++locks;Record(4,nullptr,pool);state.owner[0x2b]^=0x59;}
    void Unlock(void* pool)override{++unlocks;Record(5,nullptr,pool);state.allocation[0x6a]^=trial%17==0?0x40:0;}
    void* AllocateFromPool(void* pool,const void* desc,uint32_t flags,const void* clear,int32_t category,uint32_t options)override{
        ++poolCalls;Record(6,nullptr,pool,{flags,uintptr_t(clear),uint32_t(category),options},nullptr,desc);
        state.allocation[0x69]^=0x54;return trial%10==0?nullptr:state.allocation.data();
    }
    void* CreatePlaced(void* owner,void* heap,uint32_t initial,void* desc,uint32_t flags,const void* clear,int32_t category,uint32_t options)override{
        ++placed;custom+=Read<uint32_t>(heap)==4;Record(7,nullptr,owner,{initial,flags,uintptr_t(clear),uint32_t(category),options},heap,desc);
        state.owner[0x2c]^=0x33;
        if(trial%3==0){Write<uint32_t>(heap,16,Read<uint32_t>(heap,16)^0x12);Write<uint64_t>(desc,0x10,Read<uint64_t>(desc,0x10)^0x1234);}
        return trial%4==0?state.allocation.data():nullptr;
    }
    void* CreateCommitted(void* owner,void* heap,uint32_t initial,void* desc,uint32_t flags,const void* clear,int32_t category,uint32_t options)override{
        ++committed;Record(8,nullptr,owner,{initial,flags,uintptr_t(clear),uint32_t(category),options},heap,desc);
        state.owner[0x2d]^=0x88;return trial%6==0?nullptr:state.allocation.data();
    }
} env;
const void* MSABI Info(void* object,uint64_t* output,uint32_t mask,uint32_t count,const void* desc){return env.AllocationInfo(reinterpret_cast<void*>(&Info),object,std::span<uint64_t,2>(output,2),mask,count,desc);}
uint8_t MSABI Can(void* object,uint64_t block,uint64_t quantum,uint64_t required,uint64_t align){return env.CanAllocate(reinterpret_cast<void*>(&Can),object,block,quantum,required,align);}
int32_t MSABI Try(void* pool){return env.TryLock(pool);}
void MSABI Lock(void* pool){env.Lock(pool);}
void MSABI Unlock(void* pool){env.Unlock(pool);}
void* MSABI Pooled(void* pool,const void* desc,uint32_t flags,const void* clear,int32_t category,uint32_t options){return env.AllocateFromPool(pool,desc,flags,clear,category,options);}
void* MSABI Placed(void* owner,void* heap,uint32_t initial,void* desc,uint32_t flags,const void* clear,int32_t category,uint32_t options){return env.CreatePlaced(owner,heap,initial,desc,flags,clear,category,options);}
void* MSABI Committed(void* owner,void* heap,uint32_t initial,void* desc,uint32_t flags,const void* clear,int32_t category,uint32_t options){return env.CreateCommitted(owner,heap,initial,desc,flags,clear,category,options);}
const std::array<void*,26> deviceTable=[] {std::array<void*,26> t{};t[25]=reinterpret_cast<void*>(&Info);return t;}();
const std::array<void*,3> allocatorTable{nullptr,nullptr,reinterpret_cast<void*>(&Can)};
sigjmp_buf divideContext;
void DivideSignal(int){siglongjmp(divideContext,1);}
}
int main(){
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    constexpr std::array<std::pair<uint32_t,uint32_t>,2> roots{{{0x31d26a0,0x41a},{0x31d34e0,0xe4}}};
    std::vector<std::vector<uint8_t>> source;for(auto [r,n]:roots)source.emplace_back(exe.at(r),exe.at(r)+n);
    exe.patch_jump(0x31cf450,reinterpret_cast<void*>(&Pooled));exe.patch_jump(0x31d1c90,reinterpret_cast<void*>(&Placed));exe.patch_jump(0x31d17a0,reinterpret_cast<void*>(&Committed));
    exe.ref<void*>(0x529a6a8)=reinterpret_cast<void*>(&Try);exe.ref<void*>(0x529a6c8)=reinterpret_cast<void*>(&Lock);exe.ref<void*>(0x529a6c0)=reinterpret_cast<void*>(&Unlock);
    const auto allocate=reinterpret_cast<void*(MSABI*)(void*,const void*,uint32_t,const void*,uint32_t,const void*,int32_t,uint32_t)>(exe.at(0x31d26a0));
    const auto select=reinterpret_cast<int32_t(MSABI*)(void*,const void*,const void*,int32_t)>(exe.at(0x31d34e0));
    std::signal(SIGFPE,DivideSignal);
    uint64_t calls=0,checks=0,bytes=0,faults=0,successful=0;
    for(unsigned trial=0;trial<16000;++trial){
        Dirty(state.description);Dirty(state.heap);Write<uint32_t>(state.description.data(),0,trial%7);
        Write<uint32_t>(state.description.data(),0x30,uint32_t(Random()));Write<uint32_t>(state.heap.data(),0,trial%6);
        const void* heap=trial%3==0?nullptr:state.heap.data();const int32_t category=trial%4==0?std::bit_cast<int32_t>(uint32_t(Random())):-1;
        const int32_t expected=select(state.owner.data(),heap,state.description.data(),category);
        Require(SelectPoolClass(heap,state.description.data(),category)==expected,"pool class differs");++calls;++checks;
    }
    for(unsigned trial=0;trial<24000;++trial){
        Dirty(state.owner);for(auto& p:state.pools)Dirty(p);Dirty(state.description);Dirty(state.heap);Dirty(state.clear);Dirty(state.allocation);Dirty(state.device);Dirty(state.allocator);
        Write(state.device.data(),0,deviceTable.data());Write(state.allocator.data(),0,allocatorTable.data());Write(state.owner.data(),0xd8,state.device.data());
        std::memset(state.owner.data()+0xe00,0,19*4);std::memset(state.owner.data()+0xe60,0,19*64);
        Write<uint32_t>(state.description.data(),0,1+trial%4);Write<uint64_t>(state.description.data(),8,trial%4==0?0:(uint64_t(1)<<(3+trial%14)));
        Write<uint64_t>(state.description.data(),0x10,trial%53==0?UINT64_MAX:uint64_t(1+trial%0x40000));Write<uint32_t>(state.description.data(),0x30,(trial/4)%16);
        Write<uint32_t>(state.heap.data(),0,1+trial%4);Write<uint32_t>(state.heap.data(),8,trial%5);
        const void* heap=trial%13==0?nullptr:state.heap.data();const void* clear=trial%11==0?state.clear.data():nullptr;
        const uint32_t initial=trial%40,flags=uint32_t(Random()),options=trial%8;
        if(trial%8==0){Write<uint32_t>(state.description.data(),0x30,0);state.owner[0x28]=1;state.owner[0x29]=1;Write<uint64_t>(state.owner.data(),0x790,0);Write<uint32_t>(state.heap.data(),0,1);}
        const int32_t explicitClass=trial%3==0?int32_t(trial%19):-1,category=select(state.owner.data(),heap,state.description.data(),explicitClass);
        state.info={trial%53==0?UINT64_MAX:uint64_t(trial%0x20000),trial%127==0?0:uint64_t(1)<<(8+trial%12)};
        const unsigned count=heap?trial%9:0;Write<uint32_t>(state.owner.data(),0xe00+category*4,count);
        for(unsigned i=0;i<8;++i){
            auto* p=state.pools[i].data();Write(state.owner.data(),0xe60+category*64+i*8,i==0&&trial%5==0?nullptr:p);
            Write<uint32_t>(p,0x38,i==0&&trial%7==0?2:(i+trial)%2);Write<int32_t>(p,0xbc,category);
            std::memcpy(p+0x58,state.heap.data(),20);Write<uint32_t>(p,0x78,initial);Write<uint32_t>(p,0xb8,flags);
            std::memcpy(p+0x80,state.description.data(),0x38);Write<uint64_t>(p,0x40,UINT64_MAX);Write<uint64_t>(p,0x48,Read<uint64_t>(state.description.data(),8));
            Write<uint8_t>(p,0xc0,uint8_t(trial%3==0?8:0));Write(p,0xc8,state.allocator.data());
            if((trial+i)%7==0)Write<uint64_t>(p,0x60,Read<uint64_t>(p,0x60)^0x10);
            if((trial+i)%11==0)Write<uint32_t>(p,0xbc,uint32_t(category+1));
            if((trial+i)%17==0)Write<uint64_t>(p,0x40,1);
            if((trial+i)%19==0)Write<uint64_t>(p,0x48,Read<uint64_t>(p,0x48)^0x100);
            if((trial+i)%23==0)Write<uint32_t>(p,0xb0,Read<uint32_t>(p,0xb0)^0x10);
            if((trial+i)%29==0)Write<uint32_t>(p,0x78,initial^8);
            if((trial+i)%31==0)Write<uint32_t>(p,0xb8,flags^1);
        }
        const State saved=state;env.Start(trial,category);void* expectedResult=nullptr;bool expectedFault=false;
        if(sigsetjmp(divideContext,1)==0)expectedResult=allocate(state.owner.data(),heap,initial,state.description.data(),flags,clear,explicitClass,options);else expectedFault=true;
        const State expected=state;const auto events=env.events;state=saved;env.Start(trial,category);void* actualResult=nullptr;bool actualFault=false;
        try{actualResult=AllocateGpuResource(state.owner.data(),heap,initial,state.description.data(),flags,clear,explicitClass,options,env);}catch(const Fault&){actualFault=true;}
        if(state!=expected||events!=env.events||expectedFault!=actualFault||expectedResult!=actualResult){
            std::fprintf(stderr,"GPU allocation differs trial%u state%d events%d faults%d/%d result%p/%p category%d count%u\n",trial,state!=expected,events!=env.events,expectedFault,actualFault,expectedResult,actualResult,category,count);return 1;
        }
        ++calls;checks+=8;bytes+=sizeof state;faults+=actualFault;successful+=actualResult!=nullptr;
    }
    for(size_t i=0;i<roots.size();++i)Require(std::memcmp(exe.at(roots[i].first),source[i].data(),source[i].size())==0,"original parent/selector changed");
    Require(env.infoCalls&&env.canCalls&&env.tries&&env.locks&&env.unlocks&&env.poolCalls&&env.placed&&env.committed&&env.custom&&faults,"coverage gap");
    std::printf("GPU allocation:%llu original roots/%llu state-payload-order-result-fault checks0/%llu bytes; success%llu DIV%llu info%llu can%llu try%llu lock%llu unlock%llu pool%llu placed%llu committed%llu custom%llu;2 full original bodies intact, required lower/resource/lock services controlled; no runtime/Actor claim\n",(unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)successful,(unsigned long long)faults,(unsigned long long)env.infoCalls,(unsigned long long)env.canCalls,(unsigned long long)env.tries,(unsigned long long)env.locks,(unsigned long long)env.unlocks,(unsigned long long)env.poolCalls,(unsigned long long)env.placed,(unsigned long long)env.committed,(unsigned long long)env.custom);
}

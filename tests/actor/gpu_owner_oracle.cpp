// Original owner parents/array constructors/budget clocks intact; physical services controlled.
#include "msm2/gpu_owner.h"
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
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void Require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
uint64_t rng=0x4770754f776e6572;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n){auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
struct Fault{};
struct State {
    alignas(32) std::array<uint8_t,0x1ad0> owner;
    alignas(32) std::array<uint8_t,0x700> budget;
    std::array<std::array<uint8_t,16>,5> devices;
    std::array<uint8_t,16> logger,fence;
} state;
std::vector<uint8_t> events;
template<class T>void Log(T value){const auto* p=reinterpret_cast<const uint8_t*>(&value);events.insert(events.end(),p,p+sizeof value);}
void Bytes(const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);events.insert(events.end(),b,b+n);}
void Text(const char* p){Bytes(p,std::strlen(p)+1);}
struct Services final:msm2::graphics::GpuOwnerServices {
    unsigned trial=0,counterCalls=0,locks=0;int64_t frequency=10000000,counter=0;
    bool nullAllocation=false,invalid=false;
    uint64_t queries=0,budgets=0,warnings=0,fences=0,allocations=0;
    void Record(uint32_t id){Log(id);Bytes(&state,sizeof state);}
    void Start(){events.clear();counterCalls=locks=0;queries=budgets=warnings=fences=allocations=0;}
    void* AllocateObject(uint64_t size)override{++allocations;Record(1);Log(size);Require(size==0x1ab8,"owner allocation extent");return nullAllocation?nullptr:state.owner.data();}
    int64_t PerformanceFrequency()override{Record(2);Log(frequency);return frequency;}
    int64_t PerformanceCounter()override{Record(3);Log(counterCalls);return std::bit_cast<int64_t>(uint64_t(counter)+uint64_t(counterCalls++)*97);}
    [[noreturn]] void DivisionFault()override{throw Fault{};}
    int32_t QueryInterface(void* object,uint32_t iid,void** output)override{
        ++queries;Record(4);Log(object);Log(iid);Log(*output);
        *output=iid==0x8393c28&&trial%5==0?nullptr:state.devices[2+(iid==0x8393c28)].data();
        if(trial%7==0&&iid==0x8393c08)Write(state.owner.data()+0xd8,state.devices[1].data());
        if(trial%11==0&&iid==0x8393c18)Write(state.owner.data()+0xf0,state.devices[4].data());
        return trial%3==0?-int32_t(0x725):int32_t(trial%2);
    }
    int32_t Architecture(void* device,uint32_t feature,std::span<uint8_t,16> output)override{
        Record(5);Log(device);Log(feature);Bytes(output.data(),16);Require(feature==1,"owner architecture feature");
        Write<uint32_t>(output.data()+8,trial%4==0?0:trial%4);
        if(trial%13==0)state.owner[0x28]^=0x80;
        return trial%6==0?-int32_t(0x631):int32_t(trial%2);
    }
    void Warning(const char* domain,const char* message)override{
        ++warnings;Record(6);Text(domain);Text(message);
        if(trial%17==0)state.owner[0x28]^=0x44;
    }
    void InitializeCriticalSection(void* section)override{
        Record(7);Log(section);++locks;
        auto* at=static_cast<uint8_t*>(section);for(unsigned i=0;i<40;++i)at[i]=uint8_t(13*i+locks+trial);
        if(invalid&&locks==4)Write<uint32_t>(state.owner.data()+0x1988+40*(trial%6),0x718);
        if(trial%19==0&&locks==5)Write(state.owner.data()+0xd8,state.devices[1].data());
    }
    [[noreturn]] void InvalidParameter()override{Record(8);throw Fault{};}
    int32_t MemoryBudget(void* adapter,uint32_t node,uint32_t segment,std::span<uint8_t,32> output)override{
        ++budgets;Record(9);Log(adapter);Log(node);Log(segment);Bytes(output.data(),32);
        for(unsigned i=0;i<32;++i)output[i]=uint8_t(trial*7+segment*89+i*19);
        if(trial%23==0)state.owner[0x29]^=0x28;
        return trial%4==0?-int32_t(0x759):int32_t(trial%3);
    }
    int32_t CreateFence(void* device,uint64_t value,uint32_t flags,uint32_t iid,void** output)override{
        ++fences;Record(10);Log(device);Log(value);Log(flags);Log(iid);Log(*output);
        *output=trial%3?state.fence.data():nullptr;
        return trial%3==0?-int32_t(0x481):int32_t(trial%2);
    }
    auto Counts()const{return std::array<uint64_t,7>{counterCalls,locks,queries,budgets,warnings,fences,allocations};}
} services;
std::array<void*,37> deviceTable{};
std::array<void*,15> adapterTable{};
std::array<void*,10> loggerTable{};
uintptr_t imageBase;
int32_t MSABI Query(void* object,const void* iid,void** output){return services.QueryInterface(object,uint32_t(uintptr_t(iid)-imageBase),output);}
int32_t MSABI Architecture(void* device,uint32_t feature,uint8_t* output,uint32_t bytes){Require(bytes==16,"architecture size");return services.Architecture(device,feature,std::span<uint8_t,16>(output,16));}
int32_t MSABI Budget(void* adapter,uint32_t node,uint32_t segment,uint8_t* output){return services.MemoryBudget(adapter,node,segment,std::span<uint8_t,32>(output,32));}
int32_t MSABI Fence(void* device,uint64_t value,uint32_t flags,const void* iid,void** output){return services.CreateFence(device,value,flags,uint32_t(uintptr_t(iid)-imageBase),output);}
void* MSABI Logger(){return state.logger.data();}
void MSABI Warning(void*,const char* domain,const char* message){services.Warning(domain,message);}
void MSABI Critical(void* section){services.InitializeCriticalSection(section);}
void* MSABI Allocate(uint64_t bytes){return services.AllocateObject(bytes);}
int64_t MSABI Frequency(){return services.PerformanceFrequency();}
int64_t MSABI Counter(){return services.PerformanceCounter();}
sigjmp_buf faultContext;
void FaultSignal(int){siglongjmp(faultContext,1);}
void MSABI Invalid(){services.Record(8);std::raise(SIGUSR1);std::abort();}
struct Guard {uint32_t rva;std::vector<uint8_t> bytes;};
void Reset(unsigned trial){
    services.trial=trial;services.invalid=false;services.nullAllocation=false;
    const std::array<int64_t,6> frequencies{10000000,1000000000,3579545,1,-10000000,-3579545};
    services.frequency=frequencies[trial%frequencies.size()];services.counter=std::bit_cast<int64_t>(Random());
    Dirty(&state,sizeof state);
    for(unsigned i=0;i<state.devices.size();++i)Write(state.devices[i].data(),i==3||i==4?static_cast<void*>(adapterTable.data()):static_cast<void*>(deviceTable.data()));
    Write(state.logger.data(),loggerTable.data());services.Start();
}
void Same(const State& expected,const std::vector<uint8_t>& expectedEvents,const std::array<uint64_t,7>& counts,unsigned trial,const char* mode){
    if(std::memcmp(&state,&expected,sizeof state)||events!=expectedEvents||services.Counts()!=counts){
        size_t offset=0;const auto* a=reinterpret_cast<const uint8_t*>(&state);const auto* b=reinterpret_cast<const uint8_t*>(&expected);
        while(offset<sizeof state&&a[offset]==b[offset])++offset;
        std::fprintf(stderr,"gpu-owner %s trial%u first%zx events%d counts%d\n",mode,trial,offset,events!=expectedEvents,services.Counts()!=counts);
        throw std::runtime_error("owner state/order differs");
    }
}
}
int main()try{
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");imageBase=exe.base;
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    deviceTable[0]=reinterpret_cast<void*>(&Query);deviceTable[13]=reinterpret_cast<void*>(&Architecture);deviceTable[36]=reinterpret_cast<void*>(&Fence);
    adapterTable[0]=reinterpret_cast<void*>(&Query);adapterTable[14]=reinterpret_cast<void*>(&Budget);loggerTable[9]=reinterpret_cast<void*>(&Warning);
    exe.patch_jump(0x30f7460,reinterpret_cast<void*>(&Allocate));exe.patch_jump(0x3175fd0,reinterpret_cast<void*>(&Logger));
    exe.ref<void*>(0x529a480)=reinterpret_cast<void*>(&Critical);exe.ref<void*>(0x529b9b0)=reinterpret_cast<void*>(&Invalid);
    exe.ref<void*>(0x529a998)=reinterpret_cast<void*>(&Counter);exe.ref<void*>(0x529a9a0)=reinterpret_cast<void*>(&Frequency);
    std::signal(SIGUSR1,FaultSignal);std::signal(SIGFPE,FaultSignal);
    std::vector<Guard> guards;
    for(auto [r,n]:std::array<std::pair<uint32_t,uint32_t>,9>{{{0x31d2320,0x44},{0x31cd810,0x45d},{0x31dcbe0,0x4ba},{0x31dba20,0x317},{0x2a4ee20,0x67},{0x31cd730,0x11},{0x31cd750,0x11},{0x31cdce0,0x24},{0x50678d0,0x70}}})guards.push_back({r,{exe.at(r),exe.at(r)+n}});
    const auto create=reinterpret_cast<void*(MSABI*)()>(exe.at(0x31d2320));
    const auto construct=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x31cd810));
    const auto initialize=reinterpret_cast<int32_t(MSABI*)(void*,void*,void*)>(exe.at(0x31dcbe0));
    const auto budget=reinterpret_cast<void(MSABI*)(void*,void*,uint32_t,uint32_t)>(exe.at(0x31dba20));
    const auto clock=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2a4ee20));
    uint64_t checks=0,roots=0,queries=0,budgets=0,warnings=0,fences=0,invalids=0,nulls=0,divides=0;
    for(unsigned trial=0;trial<10000;++trial){
        Reset(trial);services.nullAllocation=trial%5==0;const auto saved=state;
        const void* expectedResult=trial%2?create():construct(state.owner.data());
        const auto expected=state;const auto expectedEvents=events;const auto counts=services.Counts();state=saved;services.Start();
        const void* result=trial%2?msm2::graphics::CreateGpuOwner(services):msm2::graphics::ConstructGpuOwner(state.owner.data(),services);
        Require(result==expectedResult,"owner constructor return");Same(expected,expectedEvents,counts,trial,"construct");checks+=4;++roots;nulls+=trial%2&&services.nullAllocation;
    }
    for(unsigned trial=0;trial<6000;++trial){
        Reset(trial);construct(state.owner.data());services.Start();services.invalid=trial%17==0;
        const auto saved=state;int32_t expectedResult=0;bool expectedFault=false;
        if(sigsetjmp(faultContext,1)==0)expectedResult=initialize(state.owner.data(),state.devices[0].data(),state.devices[4].data());else expectedFault=true;
        const auto expected=state;const auto expectedEvents=events;const auto counts=services.Counts();state=saved;services.Start();
        int32_t result=0;bool fault=false;try{result=msm2::graphics::InitializeGpuOwner(state.owner.data(),state.devices[0].data(),state.devices[4].data(),services);}catch(const Fault&){fault=true;}
        Require(fault==expectedFault&&(fault||result==expectedResult),"owner initialization result/fault");Same(expected,expectedEvents,counts,trial,"initialize");
        checks+=4;++roots;queries+=services.queries;budgets+=services.budgets;warnings+=services.warnings;fences+=services.fences;invalids+=fault;
    }
    for(unsigned trial=0;trial<4000;++trial){
        Reset(trial);void* adapter=trial%5?state.devices[4].data():nullptr;const auto saved=state;
        budget(state.budget.data(),adapter,trial%3,trial%7);const auto expected=state;const auto expectedEvents=events;const auto counts=services.Counts();state=saved;services.Start();
        msm2::graphics::InitializeGpuBudget(state.budget.data(),adapter,trial%3,trial%7,services);Same(expected,expectedEvents,counts,trial,"budget");checks+=3;++roots;budgets+=services.budgets;
    }
    for(unsigned trial=0;trial<2000;++trial){
        Reset(trial);if(trial%5==0)services.frequency=0;if(trial%7==0){services.frequency=-1;services.counter=INT64_MIN;}
        const auto saved=state;bool expectedFault=false;uint64_t expectedResult=0;
        if(sigsetjmp(faultContext,1)==0){clock(state.budget.data());expectedResult=Read<uint64_t>(state.budget.data());}else expectedFault=true;
        const auto expected=state;const auto expectedEvents=events;const auto counts=services.Counts();state=saved;services.Start();
        bool fault=false;try{Write(state.budget.data(),msm2::graphics::GpuCounterNanoseconds(services));}catch(const Fault&){fault=true;}
        Require(fault==expectedFault&&(fault||Read<uint64_t>(state.budget.data())==expectedResult),"counter result/fault");Same(expected,expectedEvents,counts,trial,"clock");checks+=4;++roots;divides+=fault;
    }
    for(const auto& guard:guards)Require(std::memcmp(exe.at(guard.rva),guard.bytes.data(),guard.bytes.size())==0,"original owner parent/clock/array changed");
    Require(queries&&budgets&&warnings&&fences&&invalids&&nulls&&divides,"owner branch coverage missing");
    std::printf("Gpu owner:%llu original roots/%llu whole-arena/result/order/fault checks0;query%llu/budget%llu/warning%llu/fence%llu/invalid%llu/null%llu/DIV%llu;9 original parents intact, physical services controlled\n",
        (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)queries,(unsigned long long)budgets,(unsigned long long)warnings,(unsigned long long)fences,(unsigned long long)invalids,(unsigned long long)nulls,(unsigned long long)divides);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_owner_oracle:%s\n",error.what());return 1;}

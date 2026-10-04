// Installed KernelBase83e40/311c0, intact parents with required NT leaves bound.
#include "boot.h"
#include "host.h"
#include "../math/pe.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <latch>
#include <random>
#include <thread>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
alignas(16) std::array<uint8_t,128> teb{};
struct Event {
    uint32_t operation;
    uint64_t first,second;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
bool original=false;
uint32_t nextStatus,leafError,outputError;
std::array<uint8_t,1232> payload{};
uint32_t leafWrites;
uint32_t nativeError() {uint32_t value;std::memcpy(&value,teb.data()+0x68,4);return value;}
void setNativeError(uint32_t value){std::memcpy(teb.data()+0x68,&value,4);}
uint32_t contextLeaf(uint64_t handle,uint64_t address) {
    events.push_back({0,handle,address});
    // Required leaf fixture includes writes on both success and failure. The
    // wrapper must retain them, not manufacture/mask any CONTEXT field.
    if(address)for(unsigned i=0;i<leafWrites;++i)
        reinterpret_cast<uint8_t*>(address)[(i*37+nextStatus)%payload.size()]=payload[i];
    if(original)setNativeError(leafError);
    else tse::boot::host::hostSetLastError(leafError);
    return nextStatus;
}
uint32_t mapLeaf(uint32_t status) {
    events.push_back({1,status,0});
    // Exercise the parent's final LastError store independently of the mapper.
    if(original)setNativeError(~outputError);
    else tse::boot::host::hostSetLastError(~outputError);
    return outputError;
}
__attribute__((ms_abi)) uint32_t nativeContext(uint64_t handle,uint64_t context){return contextLeaf(handle,context);}
__attribute__((ms_abi)) uint32_t nativeMap(uint32_t status){return mapLeaf(status);}
}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1],0x5d0000000000);
    auto imports=image;
    pe::bind_imports(imports,[](const auto&,const std::string& name)->uint64_t {
        if(name=="NtGetContextThread")return (uint64_t)&nativeContext;
        if(name=="RtlNtStatusToDosError")return (uint64_t)&nativeMap;
        return 0;
    });
    using GetContext=uint32_t(__attribute__((ms_abi))*)(uint64_t,void*);
    using GetThread=uint64_t(__attribute__((ms_abi))*)();
    const auto getContext=(GetContext)image.export_va("GetThreadContext");
    const auto getThread=(GetThread)image.export_va("GetCurrentThread");
    uint64_t oldGs=0,self=(uint64_t)teb.data();std::memcpy(teb.data()+0x30,&self,8);
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,self))return 3;
    uint64_t checks=0,bad=0,mapped=0;auto check=[&](bool ok){++checks;if(!ok)++bad;};
    tse::boot::ThreadContextServices services{contextLeaf,mapLeaf};
    tse::boot::setThreadContextServices(&services);
    alignas(16)std::array<uint8_t,4096> stack{};
    const auto rsp=(uint64_t)stack.data()+stack.size()-256+8;
    const auto savedStack=stack;
    auto imported=[&](uint64_t slot,uint64_t first,uint64_t second) {
        tse::boot::CallbackRegisters r{};
        for(unsigned i=0;i<r.gpr.size();++i)r.gpr[i]=0x51abcdef00000000ull+i;
        for(unsigned i=0;i<r.xmm.size();++i)r.xmm[i].fill(0x7f123456+i);
        r.gpr[1]=first;r.gpr[2]=second;r.gpr[4]=rsp;
        auto before=r;tse::boot::runImportCallback(rsp,slot,r);
        before.gpr[0]=r.gpr[0];
        check(before.gpr==r.gpr&&before.xmm==r.xmm);
        return r.gpr[0];
    };
    std::mt19937_64 rng(0x311c0);
    constexpr uint32_t statuses[]={0,1,0x40000001,0x80000001,0xc0000008,0xc000000d,0xffffffff};
    alignas(16)std::array<uint8_t,1360> context{};
    constexpr unsigned cases=100000;
    for(unsigned trial=0;trial<cases;++trial) {
        for(auto& byte:payload)byte=rng();
        if(trial%4==0)for(auto& byte:context)byte=rng(); // Retain prior output otherwise.
        uint32_t flags=trial%2?0x100010:uint32_t(rng());std::memcpy(context.data()+64+48,&flags,4);
        nextStatus=statuses[trial%std::size(statuses)];leafError=rng();outputError=rng();leafWrites=trial%65;
        const auto handle=trial%7==0?uint64_t(-2):rng();
        const auto address=trial%31==0?0:(uint64_t)context.data()+64;
        const auto before=context;const auto oldTeb=teb;const uint32_t initialError=rng();
        original=true;events.clear();setNativeError(initialError);
        const auto expected=getContext(handle,(void*)address);
        const auto expectedError=nativeError();const auto expectedBytes=context;const auto expectedTeb=teb;
        const auto expectedEvents=events;
        context=before;teb=oldTeb;events.clear();original=false;
        tse::boot::host::hostSetLastError(initialError);
        const auto actual=imported(0x5122974,handle,address);
        check(actual==expected);check(tse::boot::host::hostGetLastError()==expectedError);
        check(context==expectedBytes);check(events==expectedEvents);
        auto restoredTeb=expectedTeb;std::memcpy(restoredTeb.data()+0x68,oldTeb.data()+0x68,4);
        check(restoredTeb==oldTeb);check(stack==savedStack);
        check(expected==uint32_t(nextStatus==0));
        check(expectedError==(nextStatus?outputError:leafError));
        if(nextStatus)++mapped;
        const auto previous=tse::boot::host::hostGetLastError();
        check(imported(0x5121404,0,0)==getThread());
        check(tse::boot::host::hostGetLastError()==previous);
        if(trial%997==0)std::this_thread::yield();
    }
    tse::boot::setThreadContextServices(nullptr);
    bool rejected=false;try{tse::boot::host::hostGetThreadContext(-2,0);}
    catch(const std::logic_error&){rejected=true;}check(rejected);
    for(unsigned missing=0;missing<2;++missing) {
        auto incomplete=services;
        if(missing)incomplete.getContext={};else incomplete.statusToError={};
        rejected=false;try{tse::boot::setThreadContextServices(&incomplete);}
        catch(const std::invalid_argument&){rejected=true;}check(rejected);
    }
    std::latch entered(1),release(1);
    tse::boot::ThreadContextServices held{
        [&](uint64_t h,uint64_t c){entered.count_down();release.wait();return uint32_t((h!=uint64_t(-2))||c);},mapLeaf};
    tse::boot::setThreadContextServices(&held);
    uint32_t workerResult=1;
    std::thread worker([&]{workerResult=tse::boot::host::hostGetThreadContext(-2,0);});
    entered.wait();rejected=false;try{tse::boot::setThreadContextServices(nullptr);}
    catch(const std::logic_error&){rejected=true;}check(rejected);
    release.count_down();worker.join();check(workerResult==1);
    tse::boot::setThreadContextServices(nullptr);
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))return 4;
    std::printf("thread_context: %u retained parents/%llu mapped statuses/%llu state+buffer+order+import+lifetime checks/%llu differences; NT leaves controlled, original parents intact\n",
        cases,(unsigned long long)mapped,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}

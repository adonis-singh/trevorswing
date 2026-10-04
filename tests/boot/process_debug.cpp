// Intact installed ntdll.so query parent; only required server/NtClose leaves bound.
#include "boot.h"
#include "host.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <latch>
#include <random>
#include <thread>
#include <vector>

namespace {
struct Event {
    unsigned operation;
    uint64_t handle;
    bool operator==(const Event&)const=default;
};
tse::boot::ProcessDebugReply reply{};
uint32_t closeStatus;
unsigned closeOffset;
uint8_t closeValue;
std::array<uint8_t,64> output{};
std::vector<Event> events;
uint64_t requestChecks=0;
tse::boot::ProcessDebugReply information(uint32_t handle) {
    events.push_back({0,handle});return reply;
}
uint32_t closeObject(uint64_t handle) {
    events.push_back({1,handle});output[closeOffset]=closeValue;return closeStatus;
}
uint32_t nativeServer(void* request) {
    auto* bytes=static_cast<uint8_t*>(request);
    uint32_t code,handle;std::memcpy(&code,bytes,4);std::memcpy(&handle,bytes+12,4);
    if(code!=10)throw std::runtime_error("unexpected native process server operation");
    ++requestChecks;
    // The original initializes all request bytes through+67 except its handle.
    for(unsigned i=4;i<68;++i)if(i<12||i>=16) {
        ++requestChecks;if(bytes[i])throw std::runtime_error("native process request padding");
    }
    const auto result=information(handle);
    std::memcpy(bytes+8,&result.debugObject,4);std::memcpy(bytes+12,&result.debugFlags,4);
    return result.status;
}
// Test-only leaf adapter, never the original parent/call site. SysV ABI is the
// installed Unix NT implementation's ABI; Win64 context lives in runExportCallback.
void bindLeaf(NativeElf& image,const char* name,uint64_t target) {
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
}

int main(int argc,char** argv)try {
    if(argc!=2)return 2;
    NativeElf image(argv[1]);
    if(image.symbol("NtQueryInformationProcess")!=0x3a160)
        throw std::runtime_error("native process query source changed");
    bindLeaf(image,"wine_server_call",(uint64_t)&nativeServer);
    bindLeaf(image,"NtClose",(uint64_t)&closeObject);
    // Required fixture policy matches the isolated SDK's WINEDEBUG=-all.
    // The original parent, switch and all output/call instructions stay intact.
    image.memory[image.symbol("__wine_dbch_process")]=0;
    using Query=uint32_t(*)(uint64_t,uint32_t,void*,uint32_t,uint32_t*);
    const auto native=reinterpret_cast<Query>(image.memory+image.symbol("NtQueryInformationProcess"));
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    tse::boot::ProcessDebugServices services{information,closeObject};
    tse::boot::setProcessDebugServices(&services);
    const char moduleName[]="ntdll.dll",exportName[]="NtQueryInformationProcess";
    tse::boot::host::hostSetLastError(0xdeadbeef);
    const auto module=tse::boot::host::hostLoadLibraryA((uint64_t)moduleName);
    const auto target=tse::boot::host::hostGetProcAddress(module,(uint64_t)exportName);
    uint64_t checks=0,bad=0,serverCalls=0,closeCalls=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    check(module==0x6fffffef0000&&target-module==0xed20);
    check(tse::boot::host::hostGetLastError()==0xdeadbeef);
    alignas(16)std::array<uint8_t,4096> stack{};
    const auto rsp=(uint64_t)stack.data()+stack.size()-256+8;
    std::mt19937_64 rng(0x3a16031);
    const uint32_t statuses[]={0,1,0x40000001,0x80000001,0xc0000008,0xc0000024,0xc0000353,0xffffffff};
    const uint64_t handles[]={uint64_t(-1),uint64_t(-2),0,0x7fffffff,0x80000000,uint64_t(int64_t(INT32_MIN)),0x100000001};
    const uint32_t sizes[]={0,3,4,4,4,8,0xffffffff};
    constexpr unsigned cases=100000;
    for(unsigned trial=0;trial<cases;++trial) {
        if(trial%4==0)for(auto& byte:output)byte=rng();
        reply={statuses[trial%std::size(statuses)],uint32_t(rng()),uint32_t(rng())};
        closeStatus=rng();closeOffset=rng()%output.size();closeValue=rng();
        const auto handle=trial%3?handles[trial%std::size(handles)]:rng();
        const auto size=sizes[trial%std::size(sizes)];
        const auto address=trial%13==0?0:(uint64_t)output.data()+16;
        // Include null, overlapping and unaligned output/returnLength storage.
        const auto length=trial%5==0?0:(uint64_t)output.data()+(trial%5==1?16:trial%5==2?18:trial%5==3?28:48);
        const auto initial=output;events.clear();
        const auto expected=native(handle,31,(void*)address,size,(uint32_t*)length);
        const auto expectedBytes=output;const auto expectedEvents=events;
        output=initial;events.clear();
        std::memcpy((void*)(rsp+0x28),&length,8);const auto savedStack=stack;
        tse::boot::CallbackRegisters registers{};
        for(unsigned i=0;i<16;++i) {
            registers.gpr[i]=rng();for(auto& lane:registers.xmm[i])lane=rng();
        }
        registers.gpr[1]=handle;registers.gpr[2]=(rng()<<32)|31;
        registers.gpr[8]=address;registers.gpr[9]=(rng()<<32)|size;registers.gpr[4]=rsp;
        auto expectedRegisters=registers;expectedRegisters.gpr[0]=expected;
        const auto initialError=uint32_t(rng());tse::boot::host::hostSetLastError(initialError);
        tse::boot::runExportCallback(rsp,target,registers);
        check(registers.gpr==expectedRegisters.gpr&&registers.xmm==expectedRegisters.xmm);
        check(output==expectedBytes);check(events==expectedEvents);check(stack==savedStack);
        check(tse::boot::host::hostGetLastError()==initialError);
        check(std::memcmp(image.memory,savedImage.data(),image.extent)==0);
        for(const auto& event:expectedEvents)event.operation?++closeCalls:++serverCalls;
    }
    tse::boot::setProcessDebugServices(nullptr);
    bool rejected=false;try{tse::boot::host::hostNtQueryInformationProcess(-2,31,0,4,0);}
    catch(const std::logic_error&){rejected=true;}check(rejected);
    for(unsigned missing=0;missing<2;++missing) {
        auto incomplete=services;if(missing)incomplete.information={};else incomplete.close={};
        rejected=false;try{tse::boot::setProcessDebugServices(&incomplete);}
        catch(const std::invalid_argument&){rejected=true;}check(rejected);
    }
    rejected=false;try{tse::boot::queryProcessDebug(-2,7,0,4,0,services);}
    catch(const std::invalid_argument&){rejected=true;}check(rejected);
    for(unsigned gate=0;gate<2;++gate) {
        tse::boot::CallbackRegisters r{};const auto before=r;
        rejected=false;try{tse::boot::runExportCallback(gate?rsp:rsp-8,gate?target+1:target,r);}
        catch(const std::exception&){rejected=true;}check(rejected);check(before.gpr==r.gpr&&before.xmm==r.xmm);
    }
    std::latch entered(1),release(1);
    tse::boot::ProcessDebugServices held{
        [&](uint32_t){entered.count_down();release.wait();return tse::boot::ProcessDebugReply{0xc0000024,0,0xabc123};},closeObject};
    tse::boot::setProcessDebugServices(&held);uint32_t workerStatus=0,workerOutput=0;
    std::thread worker([&]{workerStatus=tse::boot::host::hostNtQueryInformationProcess(-2,31,(uint64_t)&workerOutput,4,0);});
    entered.wait();rejected=false;try{tse::boot::setProcessDebugServices(nullptr);}
    catch(const std::logic_error&){rejected=true;}check(rejected);
    release.count_down();worker.join();check(workerStatus==0xc0000024&&workerOutput==0xabc123);
    tse::boot::setProcessDebugServices(nullptr);
    std::printf("process_debug: %u retained original parents/%llu required server calls/%llu closes/%llu request fields/%llu image+buffer+order+callback+lifetime checks/%llu differences; kernel providers controlled\n",
        cases,(unsigned long long)serverCalls,(unsigned long long)closeCalls,(unsigned long long)requestChecks,
        (unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"process_debug: %s\n",error.what());return 2;}

// Native d8c8c0 guard until its real5906b63 controller: only hardware reads controlled.
#include "protection.h"
#include "../math/pe.h"
#include "../math/site.h"
#include "protection_clock.h"
#include "protection_imports.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#include <stdexcept>
#include <memory>
using namespace protection_test;
// Test input only: initial nonarithmetic flags of the native oracle's processor.
static uint64_t nativeProcessorFlags() {
    uint64_t value;asm volatile("pushfq; pop %0":"=r"(value));return value;
}
static int flagsOracle(uint64_t base) {
    // Link the original CMP directly to original PUSHFQ without changing flags or
    // registers. This tests those two instructions, not the intervening zone work.
    constexpr uint32_t compare=0x53df036,branch=0x53df038,push=0x59629f9;
    const auto at=reinterpret_cast<uint8_t*>(base+branch);
    const std::array<uint8_t,6> expectedBranch{0x0f,0x86,0xa1,0x39,0x58,0x00};
    if(*reinterpret_cast<const uint16_t*>(base+compare)!=0xc23b||
       *reinterpret_cast<const uint8_t*>(base+push)!=0x9c||
       std::memcmp(at,expectedBranch.data(),expectedBranch.size()))return 2;
    std::array<uint8_t,6> saved;std::memcpy(saved.data(),at,saved.size());
    struct Restore {uint8_t* at;std::array<uint8_t,6> saved;~Restore(){std::memcpy(at,saved.data(),saved.size());}} restore{at,saved};
    at[0]=0xe9;const int32_t relative=int32_t(push-(branch+5));
    std::memcpy(at+1,&relative,4);at[5]=0x90;
    site::Patch finish(base+push+1);
    alignas(16)std::array<uint8_t,256> stack{};
    std::mt19937_64 random(0x53df03659629f9ull);
    uint64_t checks=0,carries=0,auxiliaries=0,overflows=0,equalities=0;
    constexpr uint32_t special[]={0,1,15,16,0x7fffffff,0x80000000,0xfffffff0,0xffffffff};
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& byte:stack)byte=uint8_t(random());
        site::Ctx input{},expected{};
        for(auto& x:input.xmm)for(auto& value:x){const uint32_t bits=uint32_t(random());std::memcpy(&value,&bits,4);}
        for(auto& g:input.gpr)g=random();
        if(trial<64) {input.gpr[site::RAX]=(input.gpr[site::RAX]&0xffffffff00000000ull)|special[trial/8];
            input.gpr[site::RDX]=(input.gpr[site::RDX]&0xffffffff00000000ull)|special[trial%8];}
        if(trial%11==0)input.gpr[site::RDX]=(input.gpr[site::RDX]&0xffffffff00000000ull)|uint32_t(input.gpr[site::RAX]);
        input.gpr[site::RSP]=reinterpret_cast<uint64_t>(stack.data()+128);
        const auto before=stack;const auto initialFlags=nativeProcessorFlags();
        site::run(base+compare,input,expected);const auto expectedStack=stack;stack=before;
        tse::boot::ZoneProtectionFlags flags(initialFlags);
        flags.compare32(uint32_t(input.gpr[site::RAX]),uint32_t(input.gpr[site::RDX]));
        auto actual=input;flags.push(actual.gpr[site::RSP]);
        uint64_t pushed;std::memcpy(&pushed,expectedStack.data()+120,8);
        checks+=3;
        if(std::memcmp(&actual,&expected,sizeof actual)||stack!=expectedStack||flags.value()!=pushed) {
            std::fprintf(stderr,"zone flags trial%u flags%llx/%llx cpu%d stack%d\n",trial,
                (unsigned long long)flags.value(),(unsigned long long)pushed,
                std::memcmp(&actual,&expected,sizeof actual)==0,stack==expectedStack);return 1;
        }
        carries+=bool(pushed&1);auxiliaries+=bool(pushed&0x10);overflows+=bool(pushed&0x800);equalities+=bool(pushed&0x40);
    }
    if(!carries||!auxiliaries||!overflows||!equalities)return 2;
    std::printf("zone CMP/PUSHFQ:100000 native instruction pairs/%llu fullCPU-stack-flags checks/0;CF%llu AF%llu OF%llu EQ%llu;initial processor flags supplied\n",
        (unsigned long long)checks,(unsigned long long)carries,(unsigned long long)auxiliaries,
        (unsigned long long)overflows,(unsigned long long)equalities);return 0;
}
int main(int argc,char** argv)try {
    const bool zone=argc==3&&!std::strcmp(argv[2],"zone");
    const bool flags=argc==3&&!std::strcmp(argv[2],"flags");
    if(argc!=2&&!zone&&!flags)return 2;
    const auto image=pe::map(argv[1]);nativeBase=image.base;
    if(flags)return flagsOracle(image.base);
    ClockSignals signal;
    std::array<uint8_t,64> peb{};
    std::unique_ptr<NativeZoneImports> imports;
    if(zone)imports=std::make_unique<NativeZoneImports>(image.base,peb.data());
    // Boundary is the actual guard-selected controller, before its first instruction.
    // The guard entry and every return rewrite/decode instruction remain unpatched.
    const uint32_t root=zone?0xd90a30:0xd8c8c0,target=zone?0x1a6db12:0x5906b63;
    site::Patch finish(image.va(target));
    std::vector<uint8_t> cold(image.size),before(image.size),wanted(image.size);
    std::memcpy(cold.data(),reinterpret_cast<void*>(image.base),image.size);
    alignas(16)std::array<uint8_t,16384> stack{};
    std::mt19937_64 random(zone?0xd90a30:0xd8c8c0);
    unsigned checks=0,retained=0,ticks=0,shared=0,continuations=0;
    unsigned actualTicks=0,actualShared=0,actualContinuation=0;
    tse::boot::ProtectionServices services;
    services.timestampCounter=[&]{return stamp+uint64_t(actualTicks++)*tickDelta;};
    services.systemTimeLow=[&]{++actualShared;return low;};
    services.continuation=[&](uint32_t target,tse::boot::CallbackRegisters&) {
        if(target!=(zone?0x1a6db12:0x5906b63))throw std::runtime_error("wrong guard continuation");
        ++actualContinuation;
    };
    if(zone) {
        services.processEnvironmentBlock=[&]{return reinterpret_cast<uint64_t>(peb.data());};
        services.processorFlags=nativeProcessorFlags;
    }
    for(unsigned trial=0;trial<256;++trial) {
        if(trial%4==0)std::memcpy(reinterpret_cast<void*>(image.base),cold.data(),image.size);
        else ++retained;
        low=uint32_t(1735044880u+trial*160000u);stamp=0x1800030000000000ull+trial*50000000ull;
        tickDelta=zone?std::array<uint64_t,3>{0,1,1000}[(trial/4)%3]:0;
        for(auto& byte:stack)byte=uint8_t(random());
        // Zone entry MOVAPS saves require the real Windows CALL alignment; cycle has no outer save.
        const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-2048)+(zone||trial%2?8:0);
        site::Ctx input{},expected{};
        for(auto& x:input.xmm)for(auto& value:x){const uint32_t bits=uint32_t(random());std::memcpy(&value,&bits,4);}
        for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=zone?std::array<uint32_t,4>{2,4,8,1}[trial%4]:(trial&2?4:8);
        // Caller return and shadow area are preserved, even when RSP alignment changes.
        const auto initialStack=stack;
        std::memcpy(before.data(),reinterpret_cast<void*>(image.base),image.size);
        nativeTicks=nativeShared=0;
        if(imports)imports->events.clear();
        signal.run([&]{site::run(image.va(root),input,expected);});
        const auto expectedEvents=imports?imports->events:std::vector<NativeZoneImports::Event>{};
        const auto expectedStack=stack;
        std::memcpy(wanted.data(),reinterpret_cast<void*>(image.base),image.size);
        std::memcpy(reinterpret_cast<void*>(image.base),before.data(),image.size);stack=initialStack;
        tse::boot::CallbackRegisters actual;
        static_assert(sizeof actual==sizeof input);std::memcpy(&actual,&input,sizeof actual);
        actualTicks=actualShared=actualContinuation=0;
        if(imports)imports->events.clear();
        if(zone)tse::boot::populationZoneEntry(actual,services);else tse::boot::populationCycleEntry(actual,services);
        checks+=zone?7:6;
        if(std::memcmp(&actual,&expected,sizeof actual)||stack!=expectedStack||
           std::memcmp(reinterpret_cast<void*>(image.base),wanted.data(),image.size)||
           actualTicks!=nativeTicks||actualShared!=nativeShared||actualContinuation!=1||
           (imports&&imports->events!=expectedEvents)) {
            std::fprintf(stderr,"guard trial%u cpu%d stack%d image%d ticks%u/%u shared%u/%u continuation%u\n",trial,
                std::memcmp(&actual,&expected,sizeof actual)==0,stack==expectedStack,
                std::memcmp(reinterpret_cast<void*>(image.base),wanted.data(),image.size)==0,
                actualTicks,nativeTicks,actualShared,nativeShared,actualContinuation);
            for(unsigned k=0;k<16;++k)if(actual.gpr[k]!=expected.gpr[k])
                std::fprintf(stderr,"gpr%u %llx/%llx\n",k,(unsigned long long)actual.gpr[k],(unsigned long long)expected.gpr[k]);
            for(size_t k=0;k<stack.size();++k)if(stack[k]!=expectedStack[k]){
                std::fprintf(stderr,"stack offset%lld %02x/%02x\n",(long long)(reinterpret_cast<uint64_t>(stack.data()+k)-rsp),stack[k],expectedStack[k]);break;}
            return 1;
        }
        ticks+=actualTicks;shared+=actualShared;continuations+=actualContinuation;
    }
    for(unsigned missing=0;missing<(zone?5:3);++missing) {
        auto absent=services;
        if(!missing)absent.timestampCounter={};else if(missing==1)absent.systemTimeLow={};else if(missing==2)absent.continuation={};else if(missing==3)absent.processEnvironmentBlock={};else absent.processorFlags={};
        tse::boot::CallbackRegisters registers{};bool rejected=false;
        try{if(zone)tse::boot::populationZoneEntry(registers,absent);else tse::boot::populationCycleEntry(registers,absent);}catch(const std::logic_error&){rejected=true;}
        ++checks;if(!rejected)throw std::runtime_error("unbound hardware/controller accepted");
    }
    std::printf("protection %s:256 native entries/%u retained/%u wholeCPU-16KiBStack-wholeImage-clock-continuation checks/0; %u RDTSC/%u shared-time/%u actual-target calls;%u required-provider guards\n",
        zone?"zone":"cycle",retained,checks,ticks,shared,continuations,zone?5:3);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"protection oracle: %s\n",error.what());return 1;}

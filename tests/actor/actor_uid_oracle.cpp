//Original3094670/3095570/3096df0/3096e80; installed UCRT memset, no patched UID bodies.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <bit>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t randomState=0x4163746f72554944;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t bytes) {auto* b=static_cast<uint8_t*>(p);while(bytes>=8){Write(b,Random());b+=8;bytes-=8;}while(bytes--)*b++=uint8_t(Random());}
sigjmp_buf nativeFault;
void Division(int) {siglongjmp(nativeFault,1);}
struct Fault {};
struct Services final : msm2::actor::UidMapServices {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
} services;
}
int main() {
    struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
    if(sigaction(SIGFPE,&handler,nullptr))return 1;
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    const auto size=reinterpret_cast<uint64_t(MSABI*)(int32_t,uint64_t)>(exe.at(0x3094670));
    const auto initialize=reinterpret_cast<bool(MSABI*)(void*,void*,uint64_t,uint64_t)>(exe.at(0x3095570));
    const auto clear=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x3096df0));
    const auto unused=reinterpret_cast<void(MSABI*)(void*,uint64_t)>(exe.at(0x3096e80));
    std::array<uint8_t,16384> memory,saved,expected;
    alignas(8) std::array<uint8_t,64> header,savedHeader,expectedHeader;
    uint64_t checks=0,aliases=0,faults=0,failures=0,zeroGates=0;
    constexpr uint64_t strides[]{0,1,2,4,8,16,32,64};
    constexpr int32_t capacities[]{0,1,6,7,8,9,63,64,65,112640,-1,INT32_MIN,INT32_MAX};
    for(unsigned c=0;c<60000;++c) {
        const int32_t capacity=c<std::size(capacities)?capacities[c]:std::bit_cast<int32_t>(uint32_t(Random()));
        const uint64_t stride=c<std::size(strides)?strides[c]:Random();
        const uint64_t wanted=size(capacity,stride),actual=msm2::actor::UidStorageBytes(capacity,stride);
        if(actual!=wanted) {std::printf("FAIL UID size%u cap%d stride%llx %llx/%llx\n",c,capacity,(unsigned long long)stride,(unsigned long long)actual,(unsigned long long)wanted);return 1;}
        ++checks;
    }
    for(unsigned c=0;c<100000;++c) {
        const unsigned family=c%3;
        Dirty(memory.data(),memory.size());Dirty(header.data(),header.size());
        const uint32_t slots=8+uint32_t(Random()%120);
        const uint64_t stride=strides[(c/3)%std::size(strides)];
        void* storage=memory.data()+256;
        uint8_t* map=header.data();
        if(c%5==0 && stride>=8)map=memory.data()+256+uint64_t(slots)*8;  //map in rows: header cleared by second native fill
        if(family==1 && c%7==0)map=memory.data()+272;  //map in keys: row pointer reread sees actual first-fill mutation
        aliases+=map!=header.data();
        uint64_t bytes=uint64_t(slots)*(stride+8)+(c%5);
        uint64_t initializationStride=stride;
        if(family==0) {
            if(c%13==0)initializationStride=UINT64_MAX-7;  //native DIV0, retained state exact
            else if(c%11==0)bytes=7*(stride+8);
            else if(c%17==0) {bytes=uint64_t(0x80000008)*(stride+8);map=header.data();}
        } else if(family==1) {
            Write(map,c%11==0?nullptr:storage);Write(map+8,c%13==0?nullptr:memory.data()+8192);
            Write<uint32_t>(map+0x10,(c/3)%9==0?0:1+uint32_t(Random()));
            Write<uint32_t>(map+0x14,slots);Write<uint32_t>(map+0x20,uint32_t(stride));
            if(c%19==0) {Write<uint32_t>(map+0x14,8);Write<uint32_t>(map+0x20,0x40000001);}  //native32-bit byte multiplication wraps to8
            zeroGates+=Read<uint32_t>(map+0x10)==0;
        }
        const uint64_t marker=Random();
        saved=memory;std::memcpy(savedHeader.data(),map,savedHeader.size());
        volatile bool expectedResult=true,expectedFault=false;
        if(sigsetjmp(nativeFault,1))expectedFault=true;
        else if(family==0)expectedResult=initialize(map,storage,bytes,initializationStride);
        else if(family==1)clear(map);
        else unused(map,marker);
        expected=memory;std::memcpy(expectedHeader.data(),map,expectedHeader.size());
        memory=saved;std::memcpy(map,savedHeader.data(),savedHeader.size());
        bool actualResult=true,actualFault=false;
        try {
            if(family==0)actualResult=msm2::actor::InitializeUidMap(map,storage,bytes,initializationStride,services);
            else if(family==1)msm2::actor::ClearUidMap(map);
            else msm2::actor::SetUidUnused(map,marker);
        } catch(const Fault&) {actualFault=true;}
        checks+=4;
        if(actualResult!=expectedResult || actualFault!=expectedFault || memory!=expected || std::memcmp(map,expectedHeader.data(),expectedHeader.size())) {
            std::printf("FAIL UID case%u family%u alias%d result%d/%d fault%d/%d memory%d header%d\n",c,family,map!=header.data(),actualResult,bool(expectedResult),actualFault,bool(expectedFault),memory!=expected,std::memcmp(map,expectedHeader.data(),expectedHeader.size())!=0);return 1;
        }
        faults+=actualFault;failures+=family==0&&!actualResult;
    }
    if(!aliases || !faults || !failures || !zeroGates) {
        std::printf("FAIL UID fixture coverage aliases%llu DIV%llu failedsetups%llu count0%llu\n",
            (unsigned long long)aliases,(unsigned long long)faults,(unsigned long long)failures,(unsigned long long)zeroGates);return 1;
    }
    std::printf("actor UID original: 60000 size/100000 retained setup-clear-marker roots/%llu whole-state-result-fault checks0;aliases%llu DIV%llu failedsetups%llu count0%llu\n",
        (unsigned long long)checks,(unsigned long long)aliases,(unsigned long long)faults,(unsigned long long)failures,(unsigned long long)zeroGates);
}

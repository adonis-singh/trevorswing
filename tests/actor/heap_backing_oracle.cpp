// Original312bfa0/312c3e0→3133e00/3134090 stay intact; only OS imports/diagnostics are controlled.
#include "msm2/settings.h"
#include "pe.h"
#include <array>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
uint64_t rng=0x4261636b696e6750;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
sigjmp_buf faultJump;
void Divide(int) {siglongjmp(faultJump,1);}
struct Fault {};
struct Call {unsigned kind;uint64_t first,second,third,fourth;std::string text;bool operator==(const Call&)const=default;};
std::vector<Call> calls;
uint64_t* smallPage;uint64_t* largePage;uint64_t image;
unsigned trial;
uint32_t error;
std::array<char,32> name;
alignas(8) std::array<uint8_t,24> outputs;
void* reserved;void* committed;int32_t freeResult;
uint64_t allocs,frees,errors,reserveFailures,releaseFailures;
struct Env : HeapPageEnv {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    void* AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) override {
        calls.push_back({0,uintptr_t(address),bytes,type,protection,{}});++allocs;
        error^=trial*31+type;
        if(trial%3==0)name[0]^=4;
        if(trial%5==0) {*smallPage^=0x400;*largePage^=0x800;}
        if(trial%7==0)Write<uint64_t>(outputs.data()+8,Read<uint64_t>(outputs.data()+8)^0x77);
        return type==0x2000?reserved:committed;
    }
    int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t type) override {
        calls.push_back({1,uintptr_t(address),bytes,type,0,{}});++frees;error^=trial+13;return freeResult;
    }
    uint32_t LastError() override {calls.push_back({2,error,0,0,0,{}});++errors;return error;}
    void ReserveFailure(uint32_t bytes,const char* text,uint32_t e) override {
        calls.push_back({3,bytes,e,0,0,text});++reserveFailures;
    }
    void DecommitFailure(void*,uint32_t,uint32_t) override {std::abort();}
    void ReleaseFailure(void* address,uint32_t e) override {calls.push_back({4,uintptr_t(address),e,0,0,{}});++releaseFailures;}
} env;
void* MSABI Allocate(void* address,uint64_t bytes,uint32_t type,uint32_t protection) {return env.AllocateVirtual(address,bytes,type,protection);}
int32_t MSABI Free(void* address,uint64_t bytes,uint32_t type) {return env.FreeVirtual(address,bytes,type);}
uint32_t MSABI LastError() {return env.LastError();}
void MSABI Diagnostic(const char* format,uint64_t first,uint64_t second,uint64_t third) {
    const uintptr_t rva=uintptr_t(format)-image;
    if(rva==0x837c950)env.ReserveFailure(uint32_t(first),reinterpret_cast<const char*>(second),uint32_t(third));
    else if(rva==0x837c998)env.ReleaseFailure(reinterpret_cast<void*>(first),uint32_t(second));
    else std::abort();
}
}
int main() {
    struct sigaction handler{};handler.sa_handler=Divide;sigemptyset(&handler.sa_mask);if(sigaction(SIGFPE,&handler,nullptr))return 1;
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");image=exe.base;
    unsigned imports=0;
    for(const auto& [symbol,slot]:exe.iat) {
        if(slot==exe.base+0x529a4b0){exe.set_import(symbol,reinterpret_cast<void*>(&Allocate));++imports;}
        if(slot==exe.base+0x529a4a0){exe.set_import(symbol,reinterpret_cast<void*>(&Free));++imports;}
        if(slot==exe.base+0x529a7b8){exe.set_import(symbol,reinterpret_cast<void*>(&LastError));++imports;}
    }
    if(imports!=3)return 1;exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Diagnostic));
    smallPage=&exe.ref<uint64_t>(0x837c948);largePage=&exe.ref<uint64_t>(0x837c938);
    const LinearHeapState state{*smallPage,*largePage,nullptr};
    const auto allocate=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint32_t,const char*)>(exe.at(0x3133e00));
    const auto backing=reinterpret_cast<bool(MSABI*)(void*,uint32_t,void**,uint64_t*,uint64_t,const char*)>(exe.at(0x312bfa0));
    const auto release=reinterpret_cast<bool(MSABI*)(uint32_t,void*)>(exe.at(0x312c3e0));
    const auto freePages=reinterpret_cast<bool(MSABI*)(void*,uint64_t,const char*)>(exe.at(0x3134090));
    constexpr uint64_t pages[]{0,1,3,4096,65536,0x8000000000000000,UINT64_MAX};
    constexpr int32_t freeResults[]{0,1,-1,INT32_MIN};
    uint64_t checks=0,success=0,failed=0,faults=0,aliases=0,rollbacks=0;
    for(trial=0;trial<160000;++trial) {
        const unsigned family=trial%4;
        for(size_t i=0;i<outputs.size();i+=8)Write(outputs.data()+i,Random());
        std::strcpy(name.data(),"Live backing diagnostic");error=uint32_t(Random());
        *smallPage=pages[(trial/4)%std::size(pages)];*largePage=pages[(trial/28+3)%std::size(pages)];
        const uint64_t page=*smallPage,count=Random(),request=Random();
        const uint32_t flags=family==0?uint32_t((trial/4)%8):uint32_t(Random());
        reserved=(trial/4)%3==0?nullptr:reinterpret_cast<void*>(uintptr_t(0x40000000+trial*16));
        committed=(trial/12)%3==0?reserved:(trial/12)%3==1?nullptr:reinterpret_cast<void*>(uintptr_t(0x70000000+trial*32));
        freeResult=freeResults[(trial/36)%std::size(freeResults)];
        void* memory=trial%11==0?nullptr:reinterpret_cast<void*>(uintptr_t(Random()));
        const char* text=trial%13==0?nullptr:name.data();
        const bool alias=family==1&&trial%5==0;auto** outMemory=reinterpret_cast<void**>(outputs.data());
        auto* outBytes=reinterpret_cast<uint64_t*>(outputs.data()+(alias?0:8));
        const auto saved=outputs;const auto savedName=name;const auto savedSmall=*smallPage,savedLarge=*largePage;const auto savedError=error;
        calls.clear();uint64_t expected=0;bool expectedFault=false;
        if(sigsetjmp(faultJump,1))expectedFault=true;
        else if(family==0)expected=uintptr_t(allocate(page,count,flags,text));
        else if(family==1)expected=backing(nullptr,flags,outMemory,outBytes,request,text);
        else if(family==2)expected=release(flags,memory);
        else expected=freePages(memory,page,text);
        const auto expectedOutputs=outputs;const auto expectedName=name;const auto expectedSmall=*smallPage,expectedLarge=*largePage;const auto expectedError=error;const auto expectedCalls=calls;
        rollbacks+=family<2&&expectedCalls.size()>=3&&expectedCalls[2].kind==1;
        outputs=saved;name=savedName;*smallPage=savedSmall;*largePage=savedLarge;error=savedError;calls.clear();
        uint64_t actual=0;bool actualFault=false;
        try {
            if(family==0)actual=uintptr_t(AllocateMemoryPages(page,count,flags,text,env));
            else if(family==1)actual=AllocateHeapBacking(flags,*outMemory,*outBytes,request,text,state,env);
            else if(family==2)actual=FreeHeapBacking(flags,memory,state,env);
            else actual=ReleaseMemoryPages(memory,env);
        } catch(const Fault&) {actualFault=true;}
        checks+=6;
        if(actual!=expected||actualFault!=expectedFault||outputs!=expectedOutputs||name!=expectedName||*smallPage!=expectedSmall||*largePage!=expectedLarge||error!=expectedError||calls!=expectedCalls) {
            std::printf("FAIL backing trial%u family%u result%llx/%llx fault%d/%d calls%zu/%zu\n",trial,family,(unsigned long long)actual,(unsigned long long)expected,actualFault,expectedFault,calls.size(),expectedCalls.size());return 1;
        }
        success+=actual!=0;failed+=actual==0&&!actualFault;faults+=actualFault;aliases+=alias;
    }
    if(!success||!failed||!faults||!aliases||!rollbacks||!reserveFailures||!releaseFailures)return 1;
    std::printf("Heap backing original:160000 retained roots/%llu whole-output/page/error/order checks0;success%llu failure%llu DIV%llu aliases%llu rollback%llu reserve-fail%llu release-fail%llu; all backing/platform parents intact\n",
        (unsigned long long)checks,(unsigned long long)success,(unsigned long long)failed,(unsigned long long)faults,(unsigned long long)aliases,(unsigned long long)rollbacks,(unsigned long long)reserveFailures,(unsigned long long)releaseFailures);
}

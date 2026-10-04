// Intact3083b80/30838d0 -> scope/allocator parents, owned GS/TLS and actual native counter inputs.
#include "msm2/scratch.h"
#include "pe.h"
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace msm2::scratch;
#define MSABI __attribute__((ms_abi))
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Require(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
uint64_t randomState=0x4d61696e54687264;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
template<class T> void Dirty(T& value) {
    for(auto& byte:std::span<uint8_t>(reinterpret_cast<uint8_t*>(&value),sizeof value))byte=uint8_t(Random()>>24);
}
alignas(16) std::array<uint8_t,0x180> tls;
alignas(16) std::array<uint8_t,0x100> teb;
alignas(4096) std::array<uint8_t,0x1000> backing;
Header* mainHeader;
Header worker;
std::array<Scope,2> scopes;
uint32_t *nextIndex,*mainIndex,*currentIndex;
uint64_t pageSize;
std::vector<unsigned> callbacks;
struct Services final : Env,SelectionServices {
    MainThreadState State() {return {*nextIndex,*mainIndex,*currentIndex};}
    bool IsMainThread() override {auto s=State();return msm2::scratch::IsMainThread(s);}
    Header* WorkerScratch() override {callbacks.push_back(1);return &worker;}
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unreached thread-selector DIV");}
    void* AllocateVirtual(void*,uint64_t,uint32_t,uint32_t) override {throw std::runtime_error("unreached thread-selector commit");}
    int32_t FreeVirtual(void*,uint64_t,uint32_t) override {throw std::runtime_error("unreached thread-selector decommit");}
    uint32_t LastError() override {throw std::runtime_error("unreached thread-selector error");}
    void ReserveFailure(uint32_t,const char*,uint32_t) override {throw std::runtime_error("unreached reserve diagnostic");}
    void DecommitFailure(void*,uint32_t,uint32_t) override {throw std::runtime_error("unreached decommit diagnostic");}
    void ReleaseFailure(void*,uint32_t) override {throw std::runtime_error("unreached release diagnostic");}
} services;
Header* MSABI WorkerScratch() {return services.WorkerScratch();}
struct State {
    std::array<uint8_t,0x180> tls;
    std::array<uint8_t,0x100> teb;
    std::array<uint8_t,8> globals;
    Header main,worker;
    std::array<Scope,2> scopes;
    std::array<uint8_t,0x1000> backing;
};
State Save() {
    State result{tls,teb,{},*mainHeader,worker,scopes,backing};std::memcpy(result.globals.data(),nextIndex,8);return result;
}
void Restore(const State& s) {
    tls=s.tls;teb=s.teb;std::memcpy(nextIndex,s.globals.data(),8);
    *mainHeader=s.main;worker=s.worker;scopes=s.scopes;backing=s.backing;
}
uint64_t checks=0,bytes=0,roots=0;
void Same(const char* kind,const void* original,const void* actual,size_t count,unsigned trial) {
    if(std::memcmp(original,actual,count))throw std::runtime_error(std::string(kind)+" trial="+std::to_string(trial));
    ++checks;bytes+=count;
}
void Compare(const State& s,const std::vector<unsigned>& order,unsigned trial) {
    Same("whole TLS",s.tls.data(),tls.data(),tls.size(),trial);Same("whole TEB",s.teb.data(),teb.data(),teb.size(),trial);
    Same("counter/main state",s.globals.data(),nextIndex,8,trial);
    Same("main scratch",s.main.b,mainHeader->b,sizeof mainHeader->b,trial);
    Same("worker scratch",s.worker.b,worker.b,sizeof worker.b,trial);
    Same("scope bytes",s.scopes.data(),scopes.data(),sizeof scopes,trial);
    Same("backing",s.backing.data(),backing.data(),backing.size(),trial);
    Require(order==callbacks,"worker-provider call order differs");++checks;++roots;
}
}
int main() {
    try {
        auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
        const uint32_t tlsSlot=exe.ref<uint32_t>(0xc349cf0);
        nextIndex=&exe.ref<uint32_t>(0xa018c94);mainIndex=&exe.ref<uint32_t>(0xa018c98);
        const uint32_t coldCounter=*nextIndex,coldMain=*mainIndex;
        const uint32_t coldTls=exe.ref<uint32_t>(exe.ref<uint64_t>(0x8ce1380)-exe.base+0xb0);
        mainHeader=reinterpret_cast<Header*>(exe.at(0xbd539a8));pageSize=exe.ref<uint64_t>(0x837c948);
        std::vector<void*> tlsTable(tlsSlot+1,nullptr);tlsTable[tlsSlot]=tls.data();Write(teb.data(),0x58,tlsTable.data());
        currentIndex=reinterpret_cast<uint32_t*>(tls.data()+0xb0);
        uintptr_t priorGs=0;Require(!syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs),"read actual GS");
        Require(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()),"set owned GS/TLS fixture");
        struct RestoreGs {uintptr_t gs;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,gs))std::abort();}} restoreGs{priorGs};
        struct Root {uint32_t rva,bytes;};
        constexpr Root originals[]{{0x3083b80,0x36},{0x30838d0,0x25},{0x2af35f0,0x38},
            {0x2af3660,0x39},{0x2af4490,0x4f},{0x3132ba0,0x17d},{0x3132ed0,0x7b}};
        std::vector<std::vector<uint8_t>> source;
        for(auto root:originals)source.emplace_back(exe.at(root.rva),exe.at(root.rva)+root.bytes);
        exe.patch_jump(0x2a6c730,reinterpret_cast<void*>(&WorkerScratch));
        const auto registerMain=reinterpret_cast<uint32_t(MSABI*)()>(exe.at(0x3083b80));
        const auto query=reinterpret_cast<bool(MSABI*)()>(exe.at(0x30838d0));
        const auto initialize=reinterpret_cast<void(MSABI*)(Header*,void*,uint32_t,uint32_t,uint32_t,const char*,void*,uint32_t)>(exe.at(0x3132ed0));
        const auto begin=reinterpret_cast<Scope*(MSABI*)(Scope*)>(exe.at(0x2af35f0));
        const auto end=reinterpret_cast<void(MSABI*)(Scope*)>(exe.at(0x2af3660));
        const auto allocate=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint64_t)>(exe.at(0x2af4490));
        constexpr uint32_t values[]{0,1,2,17,0x7fffffff,0x80000000,0xfffffffe,0xffffffff};
        uint64_t registrations=0,reused=0,mainQueries=0,workerQueries=0,wraps=0;
        for(unsigned trial=0;trial<30000;++trial) {
            currentIndex=reinterpret_cast<uint32_t*>(tls.data()+0xb0);tlsTable[tlsSlot]=tls.data();
            Dirty(tls);Dirty(teb);Dirty(*mainHeader);Dirty(worker);Dirty(scopes);Dirty(backing);
            Write(teb.data(),0x58,tlsTable.data());tlsTable[tlsSlot]=tls.data();
            *nextIndex=trial%11?values[trial%std::size(values)]:uint32_t(Random());
            *mainIndex=trial%13?values[(trial/3)%std::size(values)]:uint32_t(Random());
            *currentIndex=trial%3==0?0:values[(trial/7)%std::size(values)];
            //First case uses installed cold counter/main/TLS, rather than runtime defaults chosen by the fixture.
            if(!trial) {*nextIndex=coldCounter;*mainIndex=coldMain;*currentIndex=coldTls;}
            if(trial%17==0)tlsTable[tlsSlot]=reinterpret_cast<void*>(uintptr_t(nextIndex)-0xb0);
            if(trial%19==0)tlsTable[tlsSlot]=reinterpret_cast<void*>(uintptr_t(mainIndex)-0xb0);
            currentIndex=reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(tlsTable[tlsSlot])+0xb0);
            //Restore the current pointer for nonalias trials after an earlier alias case.
            if(trial%17 && trial%19)currentIndex=reinterpret_cast<uint32_t*>(tls.data()+0xb0);
            const auto before=Save();callbacks.clear();const bool originalBefore=query();
            const uint32_t result=registerMain();const bool originalAfter=query();
            const auto expected=Save();const auto order=callbacks;Restore(before);callbacks.clear();
            auto s=services.State();Require(msm2::scratch::IsMainThread(s)==originalBefore,"before registration query differs");++checks;
            const uint32_t actual=RegisterMainThread(s);Require(actual==result,"registration result differs");++checks;
            Require(msm2::scratch::IsMainThread(s)==originalAfter,"after registration query differs");++checks;
            Compare(expected,order,trial);
            registrations+=Read<uint32_t>(before.tls.data(),0xb0)==0;
            reused+=Read<uint32_t>(before.tls.data(),0xb0)!=0;
            mainQueries+=originalBefore;workerQueries+=!originalBefore;
            wraps+=Read<uint32_t>(before.globals.data())==UINT32_MAX && Read<uint32_t>(expected.globals.data())==0;
            //Repeated registration preserves nonzero TLS; native counter0 can produce TLS0 and allocate again.
            const auto prior=Save();callbacks.clear();const uint32_t second=registerMain();
            const auto secondState=Save();Restore(prior);auto secondServices=services.State();
            Require(RegisterMainThread(secondServices)==second,"repeated registration differs");++checks;Compare(secondState,{},trial);
        }
        currentIndex=reinterpret_cast<uint32_t*>(tls.data()+0xb0);tlsTable[tlsSlot]=tls.data();
        for(unsigned trial=0;trial<1024;++trial) {
            Dirty(tls);Dirty(teb);Dirty(*mainHeader);Dirty(worker);Dirty(scopes);Dirty(backing);
            Write(teb.data(),0x58,tlsTable.data());*nextIndex=coldCounter;*mainIndex=coldMain;*currentIndex=coldTls;
            initialize(mainHeader,backing.data(),2048,8,0,"Scratch Stack",nullptr,0);
            initialize(&worker,backing.data()+2048,2048,16,0,"Worker Scratch",nullptr,0);
            const auto before=Save();callbacks.clear();registerMain();begin(&scopes[0]);
            void* result=allocate(79,32,7);
            *currentIndex+=1;begin(&scopes[1]);void* workerResult=allocate(41,16,9);
            end(&scopes[1]);*currentIndex-=1;end(&scopes[0]);
            const auto expected=Save();const auto order=callbacks;Restore(before);callbacks.clear();auto s=services.State();
            RegisterMainThread(s);BeginScope(scopes[0],*mainHeader,services);
            Require(AllocateCurrent(79,32,7,*mainHeader,services,pageSize,services)==result,"native main selection allocation differs");++checks;
            *currentIndex+=1;BeginScope(scopes[1],*mainHeader,services);
            Require(AllocateCurrent(41,16,9,*mainHeader,services,pageSize,services)==workerResult,"native worker selection allocation differs");++checks;
            EndScope(scopes[1],pageSize);*currentIndex-=1;EndScope(scopes[0],pageSize);Compare(expected,order,trial);
        }
        for(size_t i=0;i<std::size(originals);++i)Same("intact original body",source[i].data(),exe.at(originals[i].rva),originals[i].bytes,unsigned(i));
        std::printf("scratch thread %llu roots/%llu whole-state-order-result checks/%llu bytes:0; cold=%u/%u/%u; register=%llu reuse=%llu main=%llu worker=%llu wrap=%llu; 7 original bodies intact\n",
            static_cast<unsigned long long>(roots),static_cast<unsigned long long>(checks),static_cast<unsigned long long>(bytes),coldCounter,coldMain,coldTls,
            static_cast<unsigned long long>(registrations),static_cast<unsigned long long>(reused),static_cast<unsigned long long>(mainQueries),
            static_cast<unsigned long long>(workerQueries),static_cast<unsigned long long>(wraps));
        return 0;
    } catch(const std::exception& error) {std::fprintf(stderr,"scratch thread oracle: %s\n",error.what());return 1;}
}

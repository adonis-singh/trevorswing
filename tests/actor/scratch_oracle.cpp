// Intact borrowed-scratch/scope/page parents; declared thread selection and OS page responses.
#include "msm2/scratch.h"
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

namespace {
using namespace msm2::scratch;
#define MSABI __attribute__((ms_abi))
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
uint64_t randomState=0x5363726174636841;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
template<class T> void Dirty(T& value) {
    for(auto& byte:std::span<uint8_t>(reinterpret_cast<uint8_t*>(&value),sizeof value))byte=uint8_t(Random()>>24);
}
Header* mainHeader;
Header worker;
std::array<Scope,3> scopes;
alignas(4096) std::array<uint8_t,0x10000> backing;
uint64_t* pageSize;
const char* decommitFormat;
struct State {
    Header main,worker;
    std::array<Scope,3> scopes;
    std::array<uint8_t,0x10000> payload;
    uint64_t page;
};
State Save() {return {*mainHeader,worker,scopes,backing,*pageSize};}
void Restore(const State& state) {*mainHeader=state.main;worker=state.worker;scopes=state.scopes;backing=state.payload;*pageSize=state.page;}
struct Event {
    unsigned kind;uintptr_t address;uint64_t bytes;uint32_t first,second;
    std::array<uint8_t,0x38> main,worker;
    uint64_t page;
    bool operator==(const Event&)const=default;
};
sigjmp_buf faultJump;
void Division(int) {siglongjmp(faultJump,1);}
struct Fault {};
struct Services final : Env,SelectionServices {
    unsigned trial=0,calls=0;
    Header* active=nullptr;
    std::vector<Event> events;
    void Start(unsigned input,Header* h) {trial=input;calls=0;active=h;events.clear();}
    void Record(unsigned kind,void* address,uint64_t bytes,uint32_t first=0,uint32_t second=0) {
        Event event{kind,uintptr_t(address),bytes,first,second,{},{},*pageSize};
        std::memcpy(event.main.data(),mainHeader->b,sizeof mainHeader->b);
        std::memcpy(event.worker.data(),worker.b,sizeof worker.b);events.push_back(event);++calls;
    }
    void Payload(void* address,uint8_t tag) {
        const uintptr_t p=uintptr_t(address),base=uintptr_t(backing.data());
        if(p>=base && p<base+backing.size())backing[p-base]^=tag;
    }
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    bool IsMainThread() override {
        Record(0,nullptr,0);
        if(trial%7==0)Write(mainHeader->b,0xc,Read<uint32_t>(mainHeader->b,0xc)+3);
        return trial%2==0;
    }
    Header* WorkerScratch() override {
        Record(1,&worker,0);
        if(trial%11==0)Write(worker.b,0x28,Read<uint32_t>(worker.b,0x28)+1);
        return &worker;
    }
    int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t type) override {
        Require(type==0x4000,"scratch decommit operation changed");Record(2,address,bytes,type);
        Payload(address,0x37);
        if(trial%13==0)Write(active->b,0xc,Read<uint32_t>(active->b,0xc)+17);
        if(trial%17==0)*pageSize*=2; //Original second page call must reread the live global.
        if(trial%19==0)Write(active->b,0,uintptr_t(backing.data()+32));
        return trial%5==0?0:1;
    }
    uint32_t LastError() override {Record(3,nullptr,0);return 0x45000000u+trial;}
    void DecommitFailure(void* address,uint32_t bytes,uint32_t error) override {
        Record(4,address,bytes,error);
        if(trial%23==0)Write(active->b,0x14,uint32_t(128));
    }
    void* AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) override {
        Require(type==0x1000 && protection==4,"scratch commit operation changed");
        Record(5,address,bytes,type,protection);Payload(address,0x62);
        if(trial%29==0)Write(active->b,0xc,Read<uint32_t>(active->b,0xc)+31);
        if(trial%31==0)Write(active->b,0x18,Read<uint32_t>(active->b,0x18)^0x80);
        return trial%3==0?nullptr:trial%3==1?address:reinterpret_cast<void*>(uintptr_t(address)+16);
    }
    void ReserveFailure(uint32_t,const char*,uint32_t) override {throw std::runtime_error("unreached reserve failure");}
    void ReleaseFailure(void*,uint32_t) override {throw std::runtime_error("unreached release failure");}
} services;
bool MSABI IsMainThread() {return services.IsMainThread();}
Header* MSABI WorkerScratch() {return services.WorkerScratch();}
int32_t MSABI FreeVirtual(void* p,uint64_t bytes,uint32_t type) {return services.FreeVirtual(p,bytes,type);}
void* MSABI AllocateVirtual(void* p,uint64_t bytes,uint32_t type,uint32_t protection) {return services.AllocateVirtual(p,bytes,type,protection);}
uint32_t MSABI LastError() {return services.LastError();}
void MSABI Diagnostic(const char* format,void* address,uint32_t bytes,uint32_t error) {
    Require(format==decommitFormat,"unexpected native diagnostic identity");
    services.DecommitFailure(address,bytes,error);
}
uint64_t checks=0,bytesCompared=0,roots=0,faults=0,decommits=0,selectorCalls=0,rejections=0;
void Same(const char* label,const void* expected,const void* result,size_t count,unsigned trial) {
    if(std::memcmp(expected,result,count)) {
        const auto* a=static_cast<const uint8_t*>(expected);const auto* b=static_cast<const uint8_t*>(result);
        size_t i=0;while(i<count&&a[i]==b[i])++i;
        throw std::runtime_error(std::string(label)+" trial="+std::to_string(trial)+" byte="+std::to_string(i)+
            " original="+std::to_string(a[i])+" port="+std::to_string(b[i]));
    }
    ++checks;bytesCompared+=count;
}
void Compare(const State& expected,const std::vector<Event>& events,unsigned trial) {
    Same("main header",expected.main.b,mainHeader->b,sizeof mainHeader->b,trial);
    Same("worker header",expected.worker.b,worker.b,sizeof worker.b,trial);
    Same("scope storage",expected.scopes.data(),scopes.data(),sizeof scopes,trial);
    Same("payload",expected.payload.data(),backing.data(),backing.size(),trial);
    Require(expected.page==*pageSize,"page provider state differs");++checks;
    Require(events==services.events,"provider order/header snapshots differ");++checks;
    for(const auto& event:events) {decommits+=event.kind==2;selectorCalls+=event.kind<2;}
    ++roots;
}
void FillHeader(Header& h,unsigned trial) {
    Dirty(h);
    Write(h.b,0,uintptr_t(backing.data()+trial%97));
    Write(h.b,8,trial%5==0?UINT32_MAX:uint32_t(backing.size()/2+trial%1024));
    Write(h.b,0xc,trial%17==0?UINT32_MAX:uint32_t(Random()%32768));
    Write(h.b,0x10,uint32_t(Random()%32768));
    Write(h.b,0x14,uint32_t(1u<<(trial%10)));
    constexpr uint32_t flags[]{0,1,2,3,8,0x10,0x18,0x20,0x28,0x38,0x82,0x80000000};
    Write(h.b,0x18,flags[trial%std::size(flags)]);
    Write(h.b,0x30,"actual scratch fixture");
}
}
int main() {
    try {
        struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
        Require(!sigaction(SIGFPE,&handler,nullptr),"scratch SIGFPE handler");
        auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
        mainHeader=reinterpret_cast<Header*>(exe.at(0xbd539a8));pageSize=&exe.ref<uint64_t>(0x837c948);
        decommitFormat=reinterpret_cast<const char*>(exe.at(0x837c9d8));
        struct Root {uint32_t rva,bytes;};
        constexpr Root originals[]{{0x3132ed0,0x7b},{0x3132ba0,0x17d},{0x3132eb0,0x1a},
            {0x2af35f0,0x38},{0x2af3660,0x39},{0x2af4490,0x4f},{0x3134020,0x6e},{0x3133f50,0x5e}};
        std::vector<std::vector<uint8_t>> source;
        for(auto root:originals)source.emplace_back(exe.at(root.rva),exe.at(root.rva)+root.bytes);
        exe.patch_jump(0x30838d0,reinterpret_cast<void*>(static_cast<bool(MSABI*)()>(&IsMainThread)));
        exe.patch_jump(0x2a6c730,reinterpret_cast<void*>(&WorkerScratch));
        exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Diagnostic));
        exe.set_import("kernel32.dll!VirtualAlloc",reinterpret_cast<void*>(&AllocateVirtual));
        exe.set_import("kernel32.dll!VirtualFree",reinterpret_cast<void*>(&FreeVirtual));
        exe.set_import("kernel32.dll!GetLastError",reinterpret_cast<void*>(&LastError));
        const auto construct=reinterpret_cast<void(MSABI*)(Header*)>(exe.at(0x3132eb0));
        const auto initialize=reinterpret_cast<void(MSABI*)(Header*,void*,uint32_t,uint32_t,uint32_t,const char*,void*,uint32_t)>(exe.at(0x3132ed0));
        const auto allocate=reinterpret_cast<void*(MSABI*)(Header*,uint64_t,uint64_t,uint64_t)>(exe.at(0x3132ba0));
        const auto begin=reinterpret_cast<Scope*(MSABI*)(Scope*)>(exe.at(0x2af35f0));
        const auto end=reinterpret_cast<void(MSABI*)(Scope*)>(exe.at(0x2af3660));
        const auto current=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint64_t)>(exe.at(0x2af4490));
        const std::array<uint64_t,16> requests{0,1,2,7,16,255,4095,4096,4097,0x7fffffff,0x80000000,
            0x100000000,0x100000001,0x7fffffffffffffff,0x8000000000000000,UINT64_MAX};
        const std::array<uint64_t,12> alignments{0,1,2,3,7,16,32,4096,0x80000000,0x100000000,0x8000000000000000,UINT64_MAX};
        //Retained, dirty initialization: NULL fallback is normalized only after comparing the actual string.
        for(unsigned trial=0;trial<20000;++trial) {
            Dirty(*mainHeader);Dirty(worker);Dirty(scopes);Dirty(backing);*pageSize=4096;
            auto before=Save();services.Start(trial,mainHeader);construct(mainHeader);
            auto expected=Save();auto events=services.events;Restore(before);services.Start(trial,mainHeader);
            Construct(*mainHeader);Compare(expected,events,trial);
            before=Save();void* memory=trial%7?backing.data()+trial%128:nullptr;
            const uint32_t capacity=uint32_t(Random()),alignment=uint32_t(alignments[trial%alignments.size()]);
            const uint32_t flags=uint32_t(Random()),count=uint32_t(Random());
            const char* name=trial%3?"Scratch Stack":nullptr;void* extra=trial%5?&worker:nullptr;
            services.Start(trial,mainHeader);initialize(mainHeader,memory,capacity,alignment,flags,name,extra,count);
            expected=Save();events=services.events;Restore(before);services.Start(trial,mainHeader);
            Initialize(*mainHeader,memory,capacity,alignment,flags,name,extra,count);
            if(!name) {
                Require(!std::strcmp(Read<const char*>(expected.main.b,0x30),Read<const char*>(mainHeader->b,0x30)),"installed scratch fallback differs");
                Write(expected.main.b,0x30,Read<const char*>(mainHeader->b,0x30));++checks;
            }
            Compare(expected,events,trial);
        }
        for(unsigned operation=0;operation<2;++operation)for(unsigned trial=0;trial<24000;++trial) {
            FillHeader(*mainHeader,trial);FillHeader(worker,trial+5);Dirty(scopes);Dirty(backing);
            *pageSize=trial%41==0?0:trial%43==0?3:trial%47==0?uint64_t(0x100000000):4096;
            Header* selected=operation==0?mainHeader:trial%2==0?mainHeader:&worker;
            const auto before=Save();const uint64_t bytes=trial%3?requests[trial%requests.size()]:Random();
            const uint64_t alignment=alignments[(trial/3)%alignments.size()],flags=Random();
            services.Start(trial,selected);void* result=nullptr;bool originalFault=false;
            if(sigsetjmp(faultJump,1))originalFault=true;
            else result=operation==0?allocate(mainHeader,bytes,alignment,flags):current(bytes,alignment,flags);
            const auto expected=Save();const auto events=services.events;Restore(before);services.Start(trial,selected);
            void* actual=nullptr;bool portFault=false;
            try {actual=operation==0?Allocate(*mainHeader,bytes,alignment,*pageSize,services):
                AllocateCurrent(bytes,alignment,flags,*mainHeader,services,*pageSize,services);}
            catch(const Fault&) {portFault=true;}
            Require(originalFault==portFault,"scratch division fault differs");++checks;faults+=originalFault;
            if(!originalFault) {Require(result==actual,"scratch allocation pointer differs");++checks;rejections+=result==nullptr;}
            Compare(expected,events,trial);
        }
        //Scope storage can alias its header. Native store/read order, including End's header reread, is retained.
        for(unsigned trial=0;trial<16000;++trial) {
            FillHeader(*mainHeader,trial);FillHeader(worker,trial+9);Dirty(scopes);Dirty(backing);*pageSize=trial%29?4096:0;
            Header* selected=trial%2?&worker:mainHeader;
            Scope* scope=trial%5==0?reinterpret_cast<Scope*>(selected->b):
                trial%7==0?reinterpret_cast<Scope*>(selected->b+0x18):&scopes[0];
            auto before=Save();services.Start(trial,selected);Require(begin(scope)==scope,"native scope return differs");
            auto expected=Save();auto events=services.events;Restore(before);services.Start(trial,selected);
            Require(BeginScope(*scope,*mainHeader,services)==scope,"port scope return differs");++checks;Compare(expected,events,trial);
            //Change the active state between native Begin and End; restore uses the original saved scope words.
            if(scope==&scopes[0]) {
                Write(selected->b,0xc,Read<uint32_t>(selected->b,0xc)+37);
                Write(selected->b,0x28,Read<uint32_t>(selected->b,0x28)+11);
            }
            before=Save();services.Start(trial,selected);end(scope);expected=Save();events=services.events;
            Restore(before);services.Start(trial,selected);EndScope(*scope,*pageSize);Compare(expected,events,trial);
        }
        //One intact Initialize -> Begin -> current allocation -> End chain, with nested scopes and dirty payload.
        for(unsigned trial=0;trial<256;++trial) {
            Dirty(*mainHeader);Dirty(worker);Dirty(scopes);Dirty(backing);*pageSize=4096;
            initialize(mainHeader,backing.data(),uint32_t(backing.size()/2),8,trial%3==0?2:0,"Scratch Stack",nullptr,0);
            initialize(&worker,backing.data()+backing.size()/2,uint32_t(backing.size()/2),16,0,"Worker Scratch",nullptr,0);
            const auto before=Save();services.Start(trial,trial%2?&worker:mainHeader);
            begin(&scopes[0]);current(23,16,7);begin(&scopes[1]);current(79,32,5);end(&scopes[1]);current(32,8,3);end(&scopes[0]);
            const auto expected=Save();const auto events=services.events;Restore(before);services.Start(trial,trial%2?&worker:mainHeader);
            BeginScope(scopes[0],*mainHeader,services);AllocateCurrent(23,16,7,*mainHeader,services,*pageSize,services);
            BeginScope(scopes[1],*mainHeader,services);AllocateCurrent(79,32,5,*mainHeader,services,*pageSize,services);
            EndScope(scopes[1],*pageSize);AllocateCurrent(32,8,3,*mainHeader,services,*pageSize,services);EndScope(scopes[0],*pageSize);
            Compare(expected,events,trial);
        }
        for(size_t i=0;i<std::size(originals);++i)
            Same("intact original body",source[i].data(),exe.at(originals[i].rva),originals[i].bytes,unsigned(i));
        std::printf("scratch %llu roots/%llu state-payload-order-result-fault checks/%llu bytes:0; pagecalls=%llu selectors=%llu rejects=%llu DIV=%llu; 8 original bodies intact\n",
            static_cast<unsigned long long>(roots),static_cast<unsigned long long>(checks),static_cast<unsigned long long>(bytesCompared),
            static_cast<unsigned long long>(decommits),static_cast<unsigned long long>(selectorCalls),
            static_cast<unsigned long long>(rejections),static_cast<unsigned long long>(faults));
        return 0;
    } catch(const std::exception& error) {std::fprintf(stderr,"scratch oracle: %s\n",error.what());return 1;}
}

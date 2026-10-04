// Original heap/platform parents call the runtime's actual owned OS backing.
#include "msm2_memory.h"
#include "msm2_permanent.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
struct Failure {unsigned kind;uint32_t bytes,error;std::string name;bool operator==(const Failure&)const=default;};
struct Diagnostics : tse::Msm2MemoryDiagnostics {
    std::vector<Failure> failures;
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unexpected native division fault");}
    void AllocationFailure(void*,LinearHeap&,const char*,uint64_t) override {throw std::runtime_error("unexpected allocator callback");}
    void LogExhausted(const char*) override {throw std::runtime_error("unexpected heap log exhaustion");}
    void ReserveFailure(uint32_t bytes,const char* name,uint32_t error) override {failures.push_back({0,bytes,error,name});}
    void DecommitFailure(void*,uint32_t bytes,uint32_t error) override {failures.push_back({1,bytes,error,{}});}
    void ReleaseFailure(void*,uint32_t error) override {failures.push_back({2,0,error,{}});}
    void ArenaDiagnostic(const char*,uint64_t,uint64_t) override {throw std::runtime_error("unexpected native arena diagnostic");}
};
tse::Msm2Memory* backing;uint64_t image;uint64_t nativeAllocations,nativeFrees,nativeErrors;
void* MSABI Allocate(void* address,uint64_t bytes,uint32_t type,uint32_t protection) {++nativeAllocations;return backing->AllocateVirtual(address,bytes,type,protection);}
int32_t MSABI Free(void* address,uint64_t bytes,uint32_t type) {++nativeFrees;return backing->FreeVirtual(address,bytes,type);}
uint32_t MSABI LastError() {++nativeErrors;return backing->LastError();}
void MSABI Report(const char* format,uint64_t first,uint64_t second,uint64_t third) {
    const auto rva=uintptr_t(format)-image;
    if(rva==0x837c950)backing->ReserveFailure(uint32_t(first),reinterpret_cast<const char*>(second),uint32_t(third));
    else if(rva==0x837c9d8)backing->DecommitFailure(reinterpret_cast<void*>(first),uint32_t(second),uint32_t(third));
    else if(rva==0x837c998)backing->ReleaseFailure(reinterpret_cast<void*>(first),uint32_t(second));
    else throw std::runtime_error("unexpected native memory diagnostic");
}
void SameHeap(const LinearHeap& native,const LinearHeap& port,uint64_t& checks) {
    auto a=native,b=port;
    // Independent real reservations have different bases. Normalize only that
    // owned pointer; all other retained bytes and allocation offsets are exact.
    Write<void*>(a.b+8,nullptr);Write<void*>(b.b+8,nullptr);
    Require(std::memcmp(a.b,b.b,sizeof a.b)==0,"native heap fields differ");++checks;
}
void SameTlsfHeap(const Heap& native,const Heap& port,uintptr_t nativeBase,uintptr_t portBase,uint64_t& checks) {
    auto a=native,b=port;
    for(unsigned offset:{0xd8u,0xe0u,0xe8u}) {
        const uintptr_t pa=Read<uintptr_t>(a.b+offset),pb=Read<uintptr_t>(b.b+offset);
        if(pa)Write(a.b+offset,pa-nativeBase);
        if(pb)Write(b.b+offset,pb-portBase);
    }
    Require(std::memcmp(a.b,b.b,sizeof a.b)==0,"physical TLSF heap fields differ");++checks;
}
}
int main() {
    Diagnostics diagnostics;tse::PlatformMemory host;
    const uint64_t page=host.pageSize();tse::Msm2Memory memory(page,page,diagnostics);backing=&memory;
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");image=exe.base;
    unsigned imports=0;
    for(const auto& [name,slot]:exe.iat) {
        if(slot==exe.base+0x529a4b0) {exe.set_import(name,reinterpret_cast<void*>(&Allocate));++imports;}
        if(slot==exe.base+0x529a4a0) {exe.set_import(name,reinterpret_cast<void*>(&Free));++imports;}
        if(slot==exe.base+0x529a7b8) {exe.set_import(name,reinterpret_cast<void*>(&LastError));++imports;}
    }
    Require(imports==3,"missing original OS imports");exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Report));
    const auto installedPermanent=*reinterpret_cast<const LinearHeap*>(exe.at(0x9f162e0));
    auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    auto& small=exe.ref<uint64_t>(0x837c948);auto& large=exe.ref<uint64_t>(0x837c938);small=large=page;
    const LinearHeapState state{small,large,reinterpret_cast<const char*>(exe.at(0x5d29e38))};
    const auto initialize=reinterpret_cast<bool(MSABI*)(LinearHeap*,uint64_t,uint64_t,uint64_t,uint64_t,const char*,void*,int32_t,uint8_t)>(exe.at(0x3131ab0));
    const auto allocate=reinterpret_cast<void*(MSABI*)(LinearHeap*,uint64_t,uint64_t,const char*)>(exe.at(0x3131670));
    const auto destroy=reinterpret_cast<void(MSABI*)(LinearHeap*)>(exe.at(0x3131960));
    const auto reserve=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint32_t,const char*)>(exe.at(0x31341e0));
    const auto decommit=reinterpret_cast<bool(MSABI*)(void*,uint64_t,uint64_t,const char*)>(exe.at(0x3134020));
    uint64_t checks=0,payloads=0;
    constexpr const char* purpose="InitAllocator";
    constexpr uint64_t reserved=0x7fc00000; // actual first2af3fa0→3131ab0 call arguments
    for(unsigned trial=0;trial<64;++trial) {
        LinearHeap native,port;std::memset(&native,0x79,sizeof native);Write<void*>(native.b+0x40,nullptr);port=native;
        tse::Msm2Permanent permanent(port,state,memory);
        Require(initialize(&native,reserved,0,0,8,purpose,nullptr,0,1),"original real-backed heap init failed");
        Require(permanent.Initialize(purpose),"runtime permanent heap init failed");checks+=2;
        SameHeap(native,port,checks);
        const uintptr_t nativeBase=Read<uintptr_t>(native.b+8),portBase=Read<uintptr_t>(port.b+8);
        Require(nativeBase&&portBase&&nativeBase!=portBase,"independent original/runtime reservations missing");++checks;
        for(unsigned step=0;step<32;++step) {
            const uint64_t bytes=1+(trial*53+step*113)%8192,alignment=uint64_t(1)<<(step%9);
            auto* a=static_cast<uint8_t*>(allocate(&native,bytes,alignment,"Actor startup allocation"));
            auto* b=static_cast<uint8_t*>(permanent.Allocate(bytes,alignment,"Actor startup allocation"));
            Require(a&&b&&uintptr_t(a)-nativeBase==uintptr_t(b)-portBase,"native physical allocation offset differs");++checks;
            SameHeap(native,port,checks);
            for(uint64_t i=0;i<bytes;++i) {Require(a[i]==0&&b[i]==0,"fresh physical allocation is not zero");a[i]=b[i]=uint8_t(i+step+trial);++checks;++payloads;}
            Require(std::memcmp(a,b,bytes)==0,"original/runtime physical payload differs");++checks;
        }
        Require(!allocate(&native,reserved+1,8,purpose)&&!permanent.Allocate(reserved+1,8,purpose),"native capacity failure bypassed");++checks;
        SameHeap(native,port,checks);destroy(&native);permanent.Destroy();SameHeap(native,port,checks);
    }
    // Original 2af4460 keeps its real global header and calls 3131670 unchanged.
    // The runtime binding retains the same installed starting header and startup tuple.
    const auto permanentAllocate=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,const char*)>(exe.at(0x2af4460));
    auto& nativePermanent=*reinterpret_cast<LinearHeap*>(exe.at(0x9f162e0));
    uint64_t permanentChecks=0,permanentPayloads=0;
    for(unsigned trial=0;trial<2;++trial) {
        nativePermanent=installedPermanent;LinearHeap port=installedPermanent;
        const auto* installedName=reinterpret_cast<const char*>(exe.at(0x52f5450));
        Require(initialize(&nativePermanent,reserved,0,0,8,installedName,nullptr,0,1),"original permanent global initialization failed");
        {
            tse::Msm2Permanent permanent(port,state,memory);
            Require(permanent.Initialize(installedName),"runtime permanent binding initialization failed");
            SameHeap(nativePermanent,port,permanentChecks);
            const auto nativeBase=Read<uintptr_t>(nativePermanent.b+8),portBase=Read<uintptr_t>(port.b+8);
            for(unsigned step=0;step<32;++step) {
                const uint64_t bytes=1+(step*113+trial*53)%8192,alignment=uint64_t(1)<<(step%9);
                auto* a=static_cast<uint8_t*>(permanentAllocate(bytes,alignment,"ActorPool/ActorAsset manager"));
                auto* b=static_cast<uint8_t*>(permanent.Allocate(bytes,alignment,"ActorPool/ActorAsset manager"));
                Require(a&&b&&uintptr_t(a)-nativeBase==uintptr_t(b)-portBase,"original permanent parent offsets differ");++permanentChecks;
                SameHeap(nativePermanent,port,permanentChecks);
                for(uint64_t i=0;i<bytes;++i) {Require(a[i]==0&&b[i]==0,"permanent OS backing is not fresh");a[i]=b[i]=uint8_t(i+step+trial);++permanentChecks;++permanentPayloads;}
                Require(std::memcmp(a,b,bytes)==0,"permanent manager payload differs");++permanentChecks;
            }
            Require(!permanentAllocate(reserved+1,8,nullptr)&&!permanent.Allocate(reserved+1,8,nullptr),"permanent parent capacity failure differs");++permanentChecks;
            SameHeap(nativePermanent,port,permanentChecks);
            destroy(&nativePermanent);
            if(trial==0)permanent.Destroy(); // The second chain exercises actual binding teardown at scope exit.
        }
        SameHeap(nativePermanent,port,permanentChecks);
    }
    // Actual full mode1 backend→backing→reserve/commit→OS; only OS imports
    // are replaced. Independent reservations normalize its three pointer fields.
    const auto tlsfInit=reinterpret_cast<bool(MSABI*)(Heap*,void*,uint64_t)>(exe.at(0x31310e0));
    const auto tlsfAllocate=reinterpret_cast<void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t)>(exe.at(0x3131210));
    const auto tlsfFree=reinterpret_cast<void(MSABI*)(Heap*,void*)>(exe.at(0x3131260));
    const auto tlsfDestroy=reinterpret_cast<void(MSABI*)(Heap*)>(exe.at(0x3131190));
    const auto tlsfSize=reinterpret_cast<uint64_t(MSABI*)(const void*)>(exe.at(0x3135cd0));
    uint64_t tlsfChecks=0,tlsfPayloads=0,tlsfReuse=0;
    for(unsigned trial=0;trial<64;++trial) {
        Heap native,port;std::memset(&native,0x53,sizeof native);
        Write(native.b+0x64,uint32_t(trial%2?0x400:0));Write(native.b+0x38,purpose);port=native;
        const uint64_t requested=65536+trial*123;
        Require(tlsfInit(&native,nullptr,requested)&&InitializeTlsfHeap(port,nullptr,requested,memory),"real-backed TLSF initialization failed");tlsfChecks+=2;
        const auto nativeBase=Read<uintptr_t>(native.b+0xe0),portBase=Read<uintptr_t>(port.b+0xe0);
        Require(nativeBase&&portBase&&nativeBase!=portBase,"independent physical TLSF backings missing");++tlsfChecks;
        SameTlsfHeap(native,port,nativeBase,portBase,tlsfChecks);
        std::vector<std::pair<void*,void*>> live;
        for(unsigned step=0;step<32;++step) {
            const uint64_t bytes=1+(trial*53+step*113)%1536,alignment=uint64_t(1)<<(step%8);
            auto* a=static_cast<uint8_t*>(tlsfAllocate(&native,bytes,purpose,alignment));
            auto* b=static_cast<uint8_t*>(AllocateTlsfHeap(port,bytes,alignment));
            Require(a&&b&&uintptr_t(a)-nativeBase==uintptr_t(b)-portBase,"physical TLSF allocation offsets differ");++tlsfChecks;
            Require(tlsfSize(a)==ArenaSize(b),"physical TLSF allocation sizes differ");++tlsfChecks;
            for(uint64_t i=0;i<bytes;++i) {a[i]=b[i]=uint8_t(i+step+trial);++tlsfPayloads;}
            Require(std::memcmp(a,b,bytes)==0,"physical TLSF payload differs");++tlsfChecks;
            SameTlsfHeap(native,port,nativeBase,portBase,tlsfChecks);
            if(step%3==0) {tlsfFree(&native,a);FreeTlsfHeap(port,b);++tlsfReuse;SameTlsfHeap(native,port,nativeBase,portBase,tlsfChecks);}
            else live.emplace_back(a,b);
        }
        for(const auto& [a,b]:live) {tlsfFree(&native,a);FreeTlsfHeap(port,b);SameTlsfHeap(native,port,nativeBase,portBase,tlsfChecks);}
        tlsfDestroy(&native);DestroyTlsfHeap(port,memory);SameTlsfHeap(native,port,nativeBase,portBase,tlsfChecks);
    }
    Require(tlsfReuse&&tlsfPayloads,"physical TLSF reuse coverage missing");
    Require(diagnostics.failures.empty(),"unexpected real heap platform failures");
    // Original wrapper diagnostics compare actual failed OS operations. No
    // precomputed error code or successful pointer answer is supplied.
    for(uint32_t flags=0;flags<8;++flags) {
        diagnostics.failures.clear();void* a=reserve(page,2,flags,"Protection check");const auto nativeFailures=diagnostics.failures;
        diagnostics.failures.clear();void* b=ReserveMemoryPages(page,2,flags,"Protection check",memory);
        Require(bool(a)==bool(b)&&nativeFailures==diagnostics.failures,"original protection/error contract differs");++checks;
        if(a)Require(ReleaseMemoryPages(a,memory),"original protection reservation release failed");
        if(b)Require(ReleaseMemoryPages(b,memory),"runtime protection reservation release failed");
    }
    diagnostics.failures.clear();Require(!reserve(page,0,0,nullptr),"original zero reservation succeeded");
    const auto nativeFailures=diagnostics.failures;diagnostics.failures.clear();Require(!ReserveMemoryPages(page,0,0,nullptr,memory),"runtime zero reservation succeeded");
    Require(nativeFailures==diagnostics.failures&&nativeFailures.size()==1&&nativeFailures[0].name=="(unnamed)","original fallback diagnostic differs");checks+=3;
    const auto oldError=tse::Msm2Memory::hostError();Require(bool(oldError),"actual error category missing");++checks;
    void* p=memory.Reserve(page,2,0,purpose);Require(p&&memory.Commit(p,page,2,0,purpose),"actual range commit failed");checks+=2;
    Require(memory.AllocateVirtual(static_cast<uint8_t*>(p)+1,1,0x1000,4)==p,"unaligned commit returned wrong native base");++checks;
    Require(!memory.Commit(static_cast<uint8_t*>(p)+1,page,1,0,purpose),"native exact-address commit check bypassed");++checks;
    Require(memory.hostError()==oldError,"successful calls discarded actual last error");++checks;
    std::memset(p,0xa5,page*2);Require(memory.Decommit(p,page,2,purpose)&&memory.Commit(p,page,2,0,purpose),"actual decommit/recommit failed");++checks;
    for(uint64_t i=0;i<page*2;++i) {Require(static_cast<uint8_t*>(p)[i]==0,"real recommit did not discard data");++checks;}
    std::memset(p,0x31,page*2);
    Require(decommit(p,page,0,reinterpret_cast<const char*>(1))&&memory.Commit(p,page,2,0,purpose),"original whole-reservation decommit failed");++checks;
    for(uint64_t i=0;i<page*2;++i) {Require(static_cast<uint8_t*>(p)[i]==0,"original whole-reservation recommit not zero");++checks;}
    std::memset(p,0x42,page*2);
    Require(memory.Decommit(p,page,0,purpose)&&memory.Commit(p,page,2,0,purpose),"runtime whole-reservation decommit failed");++checks;
    for(uint64_t i=0;i<page*2;++i) {Require(static_cast<uint8_t*>(p)[i]==0,"runtime whole-reservation recommit not zero");++checks;}
    Require(!memory.FreeVirtual(static_cast<uint8_t*>(p)+page,0,0x4000),"interior whole-reservation decommit accepted");++checks;
    const auto afterInteriorError=memory.hostError();
    memory.Release(p,page,purpose);
    bool threadClean=false;std::thread worker([&] {threadClean=!memory.hostError();Require(!memory.AllocateVirtual(nullptr,0,0x2000,4),"worker zero reservation succeeded");Require(bool(memory.hostError()),"worker actual error missing");});worker.join();
    Require(threadClean&&memory.hostError()==afterInteriorError,"platform error leaked across threads");++checks;
    Require(nativeAllocations&&nativeFrees&&nativeErrors,"original OS service paths missing");++checks;
    std::printf("MSM2 real memory:64 original/runtime InitAllocator chains/%llu field-offset-payload/error checks0, %llu actual payload bytes; nativeOS alloc%llu free%llu error%llu; base-only normalization, actual host page%llu\n",
        (unsigned long long)checks,(unsigned long long)payloads,(unsigned long long)nativeAllocations,
        (unsigned long long)nativeFrees,(unsigned long long)nativeErrors,(unsigned long long)page);
    std::printf("MSM2 real TLSF:64 original/runtime backend→page→OS chains/%llu whole-heap/offset/size/payload checks0,%llu actual payload bytes/%llu reuse frees;only three owned heap pointers normalized\n",
        (unsigned long long)tlsfChecks,(unsigned long long)tlsfPayloads,(unsigned long long)tlsfReuse);
    std::printf("MSM2 permanent binding:2 original2af4460/runtime→page→OS chains/%llu state-offset-payload checks0,%llu actual payload bytes;explicit+scope teardown, native capacity failure retained\n",
        (unsigned long long)permanentChecks,(unsigned long long)permanentPayloads);
}

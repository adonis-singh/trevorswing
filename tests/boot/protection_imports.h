// Original zone-guard CALLs, with test-only full-CPU boundaries for its imports.
// No guard instruction is replaced and no installed DLL executes in this fixture.
#pragma once
#include "boot.h"
#include "host.h"
#include "../../engine/src/core/lifted/teb.h"
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <unistd.h>
#include <array>
#include <vector>
#include <cstring>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>

extern "C" {
alignas(16) tse::boot::CallbackRegisters protectionImportCpu{};
uint64_t protectionImportHostTop=0,protectionImportFlags=0;
void protectionNativeImport();
void protectionNativeImportBody();
}
asm(R"ASM(
.text
.global protectionNativeImport
protectionNativeImport:
.irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
movdqu %xmm\i,protectionImportCpu+16*\i(%rip)
.endr
.set protectionSaveIndex,0
.irp r,rax,rcx,rdx,rbx,rsp,rbp,rsi,rdi,r8,r9,r10,r11,r12,r13,r14,r15
mov %\r,protectionImportCpu+256+8*protectionSaveIndex(%rip)
.set protectionSaveIndex,protectionSaveIndex+1
.endr
mov protectionImportHostTop(%rip),%rsp
pushfq
pop protectionImportFlags(%rip)
call protectionNativeImportBody
push protectionImportFlags(%rip)
popfq
.irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
movdqu protectionImportCpu+16*\i(%rip),%xmm\i
.endr
mov protectionImportCpu+256(%rip),%rax
mov protectionImportCpu+264(%rip),%rcx
mov protectionImportCpu+272(%rip),%rdx
mov protectionImportCpu+280(%rip),%rbx
mov protectionImportCpu+296(%rip),%rbp
mov protectionImportCpu+304(%rip),%rsi
mov protectionImportCpu+312(%rip),%rdi
mov protectionImportCpu+320(%rip),%r8
mov protectionImportCpu+328(%rip),%r9
mov protectionImportCpu+336(%rip),%r10
mov protectionImportCpu+344(%rip),%r11
mov protectionImportCpu+352(%rip),%r12
mov protectionImportCpu+360(%rip),%r13
mov protectionImportCpu+368(%rip),%r14
mov protectionImportCpu+376(%rip),%r15
mov protectionImportCpu+288(%rip),%rsp
ret
)ASM");

class NativeZoneImports {
public:
    struct Event {
        uint32_t operation;uint64_t first,second;
        bool operator==(const Event&)const=default;
    };
    std::vector<Event> events;
    NativeZoneImports(uint64_t imageBase,const uint8_t* peb):base_(imageBase),actualTeb_(teb_.data()) {
        try {
        if(active_)throw std::runtime_error("native zone import fixture already active");
        static_assert(sizeof protectionImportCpu==384);
        const auto pointer=reinterpret_cast<uint64_t>(peb);
        std::memcpy(teb_.data()+0x60,&pointer,8);
        if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs_)||
           syscall(SYS_arch_prctl,ARCH_SET_GS,teb_.data()))
            throw std::runtime_error("native zone GS setup failed");
        gsInstalled_=true;previousHostTop_=protectionImportHostTop;
        protectionImportHostTop=reinterpret_cast<uint64_t>(hostStack_.data()+hostStack_.size());
        const char moduleName[]="ntdll.dll",exportName[]="NtQueryInformationProcess";
        const auto module=tse::boot::host::hostLoadLibraryA(reinterpret_cast<uint64_t>(moduleName));
        export_=tse::boot::host::hostGetProcAddress(module,reinterpret_cast<uint64_t>(exportName));
        if(module!=0x6fffffef0000ull||export_-module!=0xed20)
            throw std::runtime_error("native zone export metadata changed");
        page_=mmap(reinterpret_cast<void*>(export_&~uint64_t(4095)),4096,
                   PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
        if(page_==MAP_FAILED)throw std::runtime_error("native zone export boundary map failed");
        const uint8_t jump[6]={0xff,0x25,0,0,0,0};
        std::memcpy(reinterpret_cast<void*>(export_),jump,6);
        const auto bridge=reinterpret_cast<uint64_t>(&protectionNativeImport);
        std::memcpy(reinterpret_cast<void*>(export_+6),&bridge,8);
        for(unsigned i=0;i<slots_.size();++i) {
            std::memcpy(&saved_[i],reinterpret_cast<void*>(base_+slots_[i]),8);
            std::memcpy(reinterpret_cast<void*>(base_+slots_[i]),&bridge,8);
            ++patched_;
        }
        context_.getContext=[this](uint64_t handle,uint64_t context) {
            uint32_t flags;std::memcpy(&flags,reinterpret_cast<void*>(context+0x30),4);
            if(handle!=uint64_t(-2)||flags!=0x100010)
                throw std::runtime_error("unexpected native zone context inputs");
            events.push_back({0,handle,context});
            // Explicit controlled debug-register input, matching both boundaries.
            std::memset(reinterpret_cast<void*>(context+0x48),0,48);return uint32_t(0);
        };
        context_.statusToError=[](uint32_t)->uint32_t {
            throw std::runtime_error("unexpected zone context error mapper");
        };
        debug_.information=[this](uint32_t handle) {
            if(handle!=0xffffffffu)throw std::runtime_error("zone query requires actual process pseudohandle");
            events.push_back({1,handle,0});
            // Controlled kernel reply, never a production debugger/PEB provider.
            return tse::boot::ProcessDebugReply{0xc0000353,0,1};
        };
        debug_.close=[](uint64_t)->uint32_t {
            throw std::runtime_error("unexpected close for controlled PORT_NOT_SET reply");
        };
        tse::boot::setThreadContextServices(&context_);
        contextBound_=true;
        tse::boot::setProcessDebugServices(&debug_);
        debugBound_=true;
        active_=this;
        }catch(...){cleanup();throw;}
    }
    ~NativeZoneImports() {cleanup();}
    // Fixture-only: bind the caller-owned native TLS slots for composed registry parents.
    void setTlsSlots(uint64_t slots) {std::memcpy(teb_.data()+0x58,&slots,8);}
    static void invoke() {
        if(!active_)std::abort();
        auto& cpu=protectionImportCpu;uint64_t after;
        std::memcpy(&after,reinterpret_cast<void*>(cpu.gpr[4]),8);after-=active_->base_;
        uint32_t slot;
        switch(after) {
        case 0x523dfbe:slot=0x5121404;break;
        case 0x53221af:slot=0x5122974;break;
        case 0x5963950:slot=0x51215b4;break;
        case 0x565d8a5:slot=0x51214b4;break;
        case 0x55833f1:slot=0x51213f4;break;
        case 0x53e24f0:slot=0x51213dc;break;
        case 0x5973683:
            tse::boot::runExportCallback(cpu.gpr[4],cpu.gpr[0],cpu);return;
        default:throw std::runtime_error("unexpected native zone import return slot");
        }
        tse::boot::runImportCallback(cpu.gpr[4],slot,cpu);
    }
private:
    void cleanup() {
        if(active_==this)active_=nullptr;
        if(debugBound_)tse::boot::setProcessDebugServices(nullptr);
        if(contextBound_)tse::boot::setThreadContextServices(nullptr);
        for(unsigned i=0;i<patched_;++i)
            std::memcpy(reinterpret_cast<void*>(base_+slots_[i]),&saved_[i],8);
        if(page_!=MAP_FAILED&&munmap(page_,4096))std::abort();
        if(gsInstalled_) {
            protectionImportHostTop=previousHostTop_;
            if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs_))std::abort();
        }
    }
    uint64_t base_,oldGs_=0,export_=0;void* page_=MAP_FAILED;
    uint64_t previousHostTop_=0;unsigned patched_=0;
    bool gsInstalled_=false,contextBound_=false,debugBound_=false;
    static constexpr std::array<uint32_t,6> slots_{0x5121404,0x51213f4,0x5122974,0x51215b4,0x51214b4,0x51213dc};
    std::array<uint64_t,6> saved_{};
    alignas(16)std::array<uint8_t,128> teb_{};
    alignas(16)std::array<uint8_t,65536> hostStack_{};
    tse::NativeTebScope actualTeb_;
    tse::boot::ThreadContextServices context_;
    tse::boot::ProcessDebugServices debug_;
    static inline NativeZoneImports* active_=nullptr;
};
extern "C" void protectionNativeImportBody()try {NativeZoneImports::invoke();}
catch(const std::exception& error){std::fprintf(stderr,"native zone import: %s\n",error.what());std::abort();}

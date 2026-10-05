// Actual configured Scratch startup and module TLS versus intact installed roots.
#include "msm2_actor_scratch.h"
#include "msm2_actor_heaps.h"
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2_heap.h"
#include "msm2/component_source.h"
#include "msm2/installed_image.h"
#include "msm2/strings.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <pthread.h>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
uint64_t checks=0,backingCalls=0;
void Require(bool value,const char* message) {++checks;if(!value)throw std::runtime_error(message);}
tse::Msm2SettingsHost* runtime;
void* MSABI AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) {
    ++backingCalls;return runtime->memory().AllocateVirtual(address,bytes,type,protection);
}
int32_t MSABI FreeVirtual(void* address,uint64_t bytes,uint32_t type) {return runtime->memory().FreeVirtual(address,bytes,type);}
uint32_t MSABI LastError() {return runtime->memory().LastError();}
uint32_t MSABI ThreadId() {return runtime->heap().ThreadId();}
struct OriginalThread {
    alignas(16) std::array<uint8_t,0x100> teb{};
    std::vector<uint8_t> tls;
    std::array<void*,32> slots{};
    uintptr_t previous=0;
    explicit OriginalThread(const ts::PeImage& exe) {
        const auto bounds=Read<std::array<uint64_t,2>>(exe.at(0x8ce1380));
        Require(bounds[1]>=bounds[0]&&bounds[1]-bounds[0]>=0xb4,"original installed TLS extent");
        const auto* begin=reinterpret_cast<const uint8_t*>(bounds[0]);
        tls.assign(begin,begin+(bounds[1]-bounds[0]));
        const uint32_t index=Read<uint32_t>(exe.at(0xc349cf0));
        Require(index<slots.size(),"original module TLS table extent");slots[index]=tls.data();
        Write(teb.data()+0x58,slots.data());
        pthread_attr_t attributes;void* base=nullptr;size_t bytes=0;
        Require(!pthread_getattr_np(pthread_self(),&attributes),"actual thread stack attributes");
        Require(!pthread_attr_getstack(&attributes,&base,&bytes),"actual thread stack bounds");
        pthread_attr_destroy(&attributes);
        Write(teb.data()+8,static_cast<uint8_t*>(base)+bytes);Write(teb.data()+0x10,base);
        Require(!syscall(SYS_arch_prctl,ARCH_GET_GS,&previous),"original GS read");
        Require(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()),"original GS bind");
    }
    ~OriginalThread() {if(syscall(SYS_arch_prctl,ARCH_SET_GS,previous))std::terminate();}
};
void SameHeader(const msm2::scratch::Header& original,const msm2::scratch::Header& actual) {
    auto copy=original;
    const char* a=Read<const char*>(copy.b+0x30),*b=Read<const char*>(actual.b+0x30);
    Require(a&&b&&std::strcmp(a,b)==0,"actual installed Scratch name");
    Write(copy.b,Read<void*>(actual.b));Write(copy.b+0x30,b);
    Require(std::memcmp(copy.b,actual.b,sizeof copy.b)==0,"whole retained Scratch header differs");
}
}
int main() {
    try {
        const char* home=std::getenv("HOME");Require(home,"installed test HOME");
        const std::string gameDir=std::string(home)+"/Games/MSM2";
        tse::Msm2SettingsHost host(gameDir);runtime=&host;
        Require(host.initializeSettings(),host.settings().parseFailure().c_str());
        auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");
        auto crt=ts::PeImage::load(std::string(home)+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* name:{"memset","memcpy"})
            exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        unsigned imports=0;
        for(const auto& [name,slot]:exe.iat) {
            if(slot==exe.base+0x529a4b0){exe.set_import(name,reinterpret_cast<void*>(&AllocateVirtual));++imports;}
            if(slot==exe.base+0x529a4a0){exe.set_import(name,reinterpret_cast<void*>(&FreeVirtual));++imports;}
            if(slot==exe.base+0x529a7b8){exe.set_import(name,reinterpret_cast<void*>(&LastError));++imports;}
        }
        Require(imports==3,"original physical backing imports");
        exe.patch_jump(0x30836f0,reinterpret_cast<void*>(&ThreadId));
        auto* memory=exe.at(0xc1c4858);
        std::memcpy(memory,&host.settings().memory(),sizeof(msm2::settings::SystemMemorySettings));
        Write(memory,msm2::RelativeData(host.settings().memory().b));
        std::memcpy(exe.at(0xc142c60),&host.settings().allocator(),sizeof(msm2::settings::EngineAllocatorSettings));
        std::memcpy(exe.at(0xc142b40),&host.settings().engine(),sizeof(msm2::settings::EngineSettings));
        exe.ref<uint32_t>(0xa019448)=host.heap().limitedMode();
        reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x312bc80))(exe.at(0xbd523b0));
        //Select only the reached InitAllocator/DynamicHeap→Scratch stages.
        //Component/DDL/asset heaps are separate producers, not used by Scratch.
        constexpr std::array<uint8_t,7> first{0x83,0x3d,0x6d,0x53,0x52,0x07,0x00};
        constexpr std::array<uint8_t,7> last{0x48,0x89,0x1d,0x6b,0xd6,0x25,0x09};
        Require(!std::memcmp(exe.at(0x2af40d4),first.data(),first.size()),"original stage entry source");
        Require(!std::memcmp(exe.at(0x2af4356),last.data(),last.size()),"original stage return source");
        *exe.at(0x2af40d4)=0xe9;Write(exe.at(0x2af40d5),int32_t(0x2af41ca-0x2af40d9));
        const uint8_t result[]{0xb8,1,0,0,0,0xe9};
        std::memcpy(exe.at(0x2af4356),result,sizeof result);
        Write(exe.at(0x2af435c),int32_t(0x2af4436-0x2af4360));
        Require(reinterpret_cast<bool(MSABI*)()>(exe.at(0x2af3fa0))(),"original configured Scratch stage");
        tse::Msm2ActorHeaps heaps(host);Require(heaps.initialize(),"actual Actor heap startup");
        OriginalThread originalThread(exe);
        const auto nativeMain=reinterpret_cast<bool(MSABI*)()>(exe.at(0x30838d0));
        const auto nativeRegister=reinterpret_cast<uint32_t(MSABI*)()>(exe.at(0x3083b80));
        Require(!host.isMainThread()&&!nativeMain(),"cold main query must not register");
        Require(host.registerMainThread()==nativeRegister(),"actual module thread registration");
        Require(host.isMainThread()&&nativeMain(),"registered native main query");
        Require(host.registerMainThread()==nativeRegister(),"repeated main registration");
        bool workerMain=true;
        std::thread worker([&]{host.process().attach();workerMain=host.isMainThread();host.process().detach();});worker.join();
        Require(!workerMain&&host.isMainThread(),"actual host TLS isolation");
        tse::Msm2ActorScratch scratch(host,heaps);Require(scratch.initialize(),"actual configured Scratch startup");
        auto& nativeHeader=exe.ref<msm2::scratch::Header>(0xbd539a8);
        auto& nativePersistent=exe.ref<msm2::scratch::Header>(0xbd539e0);
        Require(Read<void*>(nativeHeader.b)!=Read<void*>(scratch.header().b),"independent real backing");
        SameHeader(nativeHeader,scratch.header());SameHeader(nativePersistent,scratch.persistentHeader());
        const auto nativeBegin=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2af35f0));
        const auto nativeEnd=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2af3660));
        const auto nativeAllocate=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint64_t)>(exe.at(0x2af4490));
        const auto* aBase=Read<const uint8_t*>(nativeHeader.b);
        const auto* bBase=Read<const uint8_t*>(scratch.header().b);
        msm2::scratch::Scope outer;
        nativeBegin(&outer);scratch.BeginScratch();
        constexpr std::array<uint64_t,8> requests{1,17,4096,8193,65536,3,129,8192};
        for(size_t i=0;i<requests.size();++i) {
            const uint32_t align=uint32_t(1)<<(3+i%5);
            void* a=nativeAllocate(requests[i],align,0);
            void* b=scratch.AllocateScratch(requests[i],align,0);
            Require(a&&b&&static_cast<uint8_t*>(a)-aBase==static_cast<uint8_t*>(b)-bBase,"native allocation offset");
            std::memset(a,int(i+1),requests[i]);std::memset(b,int(i+1),requests[i]);
            Require(!std::memcmp(a,b,requests[i]),"actual Scratch payload");SameHeader(nativeHeader,scratch.header());
        }
        msm2::scratch::Scope inner;
        nativeBegin(&inner);scratch.BeginScratch();
        const uint64_t tooLarge=uint64_t(Read<uint32_t>(nativeHeader.b+8))+1;
        Require(!nativeAllocate(tooLarge,16,0)&&!scratch.AllocateScratch(tooLarge,16,0),"native capacity failure");
        SameHeader(nativeHeader,scratch.header());
        nativeEnd(&inner);scratch.EndScratch();SameHeader(nativeHeader,scratch.header());
        nativeEnd(&outer);scratch.EndScratch();SameHeader(nativeHeader,scratch.header());
        Require(Read<uint32_t>(scratch.header().b+0xc)==0,"actual caller scope restoration");
        {
            tse::Msm2ComponentRegistry registry(host,heaps,scratch);
            Require(registry.initialize(),"real configured Scratch→component registry");
            const msm2::components::InstalledComponentTypes declarations(host.image());
            Require(registry.types().size()==declarations.classes().size(),"actual authored class count");
            for(const auto& declaration:declarations.classes())
                Require(registry.lookup(msm2::settings::NameHash(std::string(declaration.name).c_str()))!=nullptr,"actual registered class lookup");
            Require(Read<uint32_t>(scratch.header().b+0xc)==0,"registry actual scope restoration");
        }
        //Original storage owners release their independent real mappings too.
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x312c1b0))(exe.at(0xbd523b0));
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x3131960))(exe.at(0x9f162e0));
        Require(backingCalls>0,"original stage missed actual physical backing");
        std::printf("Actual Scratch/module TLS/registry startup: %llu checks, 0 differences; original stages intact, authored backing, nested scopes and native capacity failure\n",(unsigned long long)checks);
        return 0;
    } catch(const std::exception& error) {
        std::fprintf(stderr,"actual Scratch startup: %s\n",error.what());return 1;
    }
}

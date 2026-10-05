// Intact installed Bootstrap/InitSystem/parser and heap roots versus the actual runtime owner.
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2_heap.h"
#include "msm2/settings_source.h"
#include "msm2/assets.h"
#include "msm2/installed_image.h"
#include "msm2/strings.h"
#include "msm2/object_allocation.h"
#include "msm2/asset_queue_identity.h"
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "pe.h"
#include "tse/platform_sync.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
#define MSABI __attribute__((ms_abi))
tse::PlatformSync* nativeSync;
void* nativeModuleImage;
void* MSABI ModuleImage(const char* name) {Require(!name,"statistics module source must be NULL");return nativeModuleImage;}
std::string moduleFilename;
std::array<uint8_t,32> localeInfo;
uint64_t notices,lockInitializations,locks,unlocks,threadQueries;
int32_t MSABI InitializeSection(void* section,uint32_t spin) {
    ++lockInitializations;return !nativeSync->initialize(section,spin);
}
void MSABI Lock(void* section) {++locks;nativeSync->lock(section);}
void MSABI Unlock(void* section) {++unlocks;nativeSync->unlock(section);}
void MSABI DeleteSection(void* section) {nativeSync->destroy(section);}
uint32_t MSABI ThreadId() {++threadQueries;return tse::PlatformSync::threadId();}
uint32_t MSABI ModuleFilename(void* module,char* destination,uint32_t capacity) {
    Require(!module && capacity==256 && moduleFilename.size()<capacity,"original module source contract changed");
    std::memcpy(destination,moduleFilename.c_str(),moduleFilename.size()+1);return uint32_t(moduleFilename.size());
}
void* MSABI Locale() {return localeInfo.data();}
void MSABI Warning(void*,const char*,uint64_t,void*) {++notices;}
[[noreturn]] void MSABI Fatal(void*,const char* text,uint32_t,const char*) {
    std::fprintf(stderr,"original settings fatal: %s\n",text);std::abort();
}
//322e066..322e0ea is the original installed decoder/bootstrap caller. Only its return boundary changes.
__attribute__((noinline)) int32_t OriginalEmbeddedBootstrap(uint64_t entry,const char* profile) {
    int32_t result;
    asm volatile("mov %%rdi,%%r12\n\tmov %%rsi,%%r14\n\tmov %%rsp,%%r13\n\t"
        "and $-16,%%rsp\n\tsub $0x90,%%rsp\n\txor %%esi,%%esi\n\t"
        "lea 1f(%%rip),%%r15\n\tjmp *%%r12\n\t1: mov %%r13,%%rsp"
        : "=a"(result),"+D"(entry),"+S"(profile) :
        : "rbx","rcx","rdx","r8","r9","r10","r11","r12","r13","r14","r15",
          "xmm0","xmm1","xmm2","xmm3","xmm4","xmm5","memory","cc");
    return result;
}
struct Comparison {
    uint64_t checks=0,bytes=0,strings=0;
    const void* expectedHeap;
    const void* actualHeap;
    void Same(const char* name,const void* expected,const void* actual,size_t count) {
        const auto* a=static_cast<const uint8_t*>(expected);
        const auto* b=static_cast<const uint8_t*>(actual);
        for(size_t i=0;i<count;++i)if(a[i]!=b[i])
            throw std::runtime_error(std::string(name)+" differs at byte "+std::to_string(i)+
                " original="+std::to_string(a[i])+" runtime="+std::to_string(b[i]));
        ++checks;bytes+=count;
    }
    void Context(uint8_t* expected,const uint8_t* actual,size_t offset) {
        Require(Read<const void*>(expected+offset)==expectedHeap,"original object did not retain its actual SettingsHeap");
        Require(Read<const void*>(actual+offset)==actualHeap,"runtime object did not retain its actual SettingsHeap");
        Write(expected+offset,actualHeap);checks+=2;
    }
    void String(uint8_t* expected,const uint8_t* actual,size_t offset,const void* nativeObject) {
        const auto* a=static_cast<const char*>(msm2::RelativeData(static_cast<const uint8_t*>(nativeObject)+offset));
        const auto* b=static_cast<const char*>(msm2::RelativeData(actual+offset));
        Require(bool(a)==bool(b),"owned string nullness differs");++checks;
        if(a) {Require(std::strlen(a)==std::strlen(b),"owned string length differs");++checks;Same("owned string",a,b,std::strlen(a)+1);}
        Write(expected+offset,Read<uint64_t>(actual+offset));++strings;
    }
};
}
int main() {
    try {
        const std::string gameDir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        tse::Msm2SettingsHost host(gameDir);
        Require(host.initializeSettings(),host.settings().parseFailure().c_str());
        auto& actual=host.settings();
        msm2::assets::SettingsSource source(host.image());
        auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");
        const std::string prefix=std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/";
        auto crt=ts::PeImage::load(prefix+"ucrtbase.dll");
        auto ntdll=ts::PeImage::load(prefix+"ntdll.dll");
        tse::PlatformSync synchronization;nativeSync=&synchronization;moduleFilename=gameDir+"/Spider-Man2.exe";
        nativeModuleImage=exe.at(0);exe.ref<void*>(0x529a798)=reinterpret_cast<void*>(&ModuleImage);
        for(const auto& [name,callback]:std::array<std::pair<const char*,const void*>,6>{{
            {"InitializeCriticalSectionAndSpinCount",reinterpret_cast<void*>(&InitializeSection)},
            {"EnterCriticalSection",reinterpret_cast<void*>(&Lock)},
            {"LeaveCriticalSection",reinterpret_cast<void*>(&Unlock)},
            {"DeleteCriticalSection",reinterpret_cast<void*>(&DeleteSection)},
            {"GetCurrentThreadId",reinterpret_cast<void*>(&ThreadId)},
            {"GetModuleFileNameA",reinterpret_cast<void*>(&ModuleFilename)}}})
            exe.set_import(std::string("kernel32.dll!")+name,callback);
        // Wine's initial C locale is a source SDK boundary, shared by the intact CRT classifiers/lowercase.
        Write(localeInfo.data(),reinterpret_cast<const uint16_t*>(crt.export_va("_wctype"))+1);
        Write<uint32_t>(localeInfo.data()+8,1);crt.patch_jump(0x59660,reinterpret_cast<void*>(&Locale));
        for(const char* name:{"isspace","isdigit","tolower"})
            exe.set_import(std::string("api-ms-win-crt-string-l1-1-0.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        for(const char* name:{"memcmp","memcpy","memmove","memchr","memset"})
            exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        exe.set_import("vcruntime140.dll!__intrinsic_setjmp",reinterpret_cast<void*>(ntdll.export_va("_setjmp")));
        exe.set_import("vcruntime140.dll!longjmp",reinterpret_cast<void*>(ntdll.export_va("longjmp")));
        exe.patch_jump(0x314fc00,reinterpret_cast<void*>(&Warning));
        exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&Fatal));
        auto* nativeHeap=reinterpret_cast<msm2::settings::Heap*>(exe.at(0xc1b3870));
        reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x312bc80))(nativeHeap);
        const std::array<uint32_t,9> descriptors{0xa0031d8,0x9ffcba8,0x9ffc078,0xa025f88,0x9ffc058,0xa002608,0x9ffba18,0x9ffc098,0x9fff288};
        const std::array<uint32_t,9> constructors{0x2ff7490,0x2fdfe50,0x2fdb0c0,0x316aa90,0x2fdae50,0x2fece80,0x2fda7a0,0x2fdac90,0x2fea4e0};
        std::array<msm2::settings::Container*,9> containers;
        // EngineDebug's 2fdda10 keeps the clearinghouse path hash in a function-local static (c142fa0 under guard
        // c142fa8, epoch gs:[58][_tls_index]+160): give this thread a TEB past the guard with the static's value set.
        static std::array<uint8_t,0x200> tlsBlock{};static std::array<uint64_t,8> tlsArray{};static std::array<uint8_t,0x100> teb{};
        tlsArray[exe.ref<uint32_t>(0xc349cf0)]=uintptr_t(tlsBlock.data());Write<int32_t>(tlsBlock.data()+0x160,0x7fffffff);
        Write(teb.data()+0x58,tlsArray.data());
        Require(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()),"arch_prctl gs");
        {uint64_t hash;msm2::assets::PathIdentity(&hash,"configs\\system\\system_error_clearinghouse.config");
         exe.ref<uint64_t>(0xc142fa0)=hash;exe.ref<int32_t>(0xc142fa8)=1;}
        for(size_t i=0;i<containers.size();++i) {
            containers[i]=reinterpret_cast<msm2::settings::Container*>(exe.at(descriptors[i]));
            reinterpret_cast<void*(MSABI*)(void*)>(exe.at(constructors[i]))(containers[i]->object);
        }
        for(uint32_t rva:{0xa003090,0x9ffca60,0x9ffc910,0x9ffbdc0,0xa024ee0,0xa025c30,0xa025ae0,0x9ffbc70,0x9ffbb20,0xa000690,0xa00ba90,0xa00bd30,0x9ffb8b0,0x9ffbf10,0x9ffeff0})
            reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x30bc4c0))(nullptr,exe.at(rva));
        for(auto* container:containers)
            reinterpret_cast<void(MSABI*)(msm2::settings::Container*)>(exe.at(0x3154750))(container);
        Require(*exe.at(0x322e0ea)==0x48,"embedded caller return source changed");
        constexpr uint8_t returnBoundary[]{0x41,0xff,0xe7}; //jmp r15 after the original Bootstrap call.
        std::memcpy(exe.at(0x322e0ea),returnBoundary,sizeof returnBoundary);
        Require(OriginalEmbeddedBootstrap(exe.base+0x322e066,source.projectProfile().c_str())==0,"original full bootstrap/parser failed");
        Require(exe.ref<uint8_t>(0xc1b3d58)==1 && exe.ref<uint8_t>(0xc1b10a4)==1,"original startup did not finish");
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x30f7670))(exe.at(0x2a6bcc0));
        // Pointers into the module are relocated in the host's image (its base) and not in the exe's (preferred base).
        for(size_t i=0;i<sizeof host.objectStatistics().b;i+=8) {
            const uint64_t native=Read<uint64_t>(exe.at(0xc1b0e40)+i),runtime=Read<uint64_t>(host.objectStatistics().b+i);
            const bool inImage=native>=exe.base&&native-exe.base<host.image().imageBytes();
            Require(runtime==(inImage?native-exe.base+host.image().imageBase():native),"original statistics startup differs");
        }
        Require(exe.ref<int32_t>(0xc1c3d60)==int32_t(containers.size()) && exe.ref<int32_t>(0xc1c3f78)==7,"original registered startup counts differ");
        Require(lockInitializations==1 && locks && locks==unlocks && threadQueries,"original startup missed real OS services");
        Comparison comparison{.expectedHeap=nativeHeap,.actualHeap=Read<const void*>(actual.memory().b+0x30)};
        Require(comparison.actualHeap && comparison.actualHeap!=nativeHeap,"runtime/native heap contexts are not independent");
        comparison.Same("decoded installed settings",exe.at(0xa0282f0),source.text().data(),source.text().size());
        comparison.Same("Scene",containers[0]->object,&actual.scene(),sizeof actual.scene());
        auto expectedAssets=Read<msm2::settings::AssetManagerSettings>(containers[1]->object);
        comparison.String(expectedAssets.b,actual.assetManager().b,0x148,containers[1]->object);
        comparison.String(expectedAssets.b,actual.assetManager().b,0x158,containers[1]->object);
        comparison.Context(expectedAssets.b,actual.assetManager().b,0x168);
        comparison.Same("AssetManager",expectedAssets.b,actual.assetManager().b,sizeof expectedAssets);
        auto expectedAllocator=Read<msm2::settings::EngineAllocatorSettings>(containers[2]->object);
        for(unsigned i=0;i<7;++i) {
            comparison.String(expectedAllocator.b,actual.allocator().b,i*0x60,containers[2]->object);
            comparison.Context(expectedAllocator.b,actual.allocator().b,i*0x60+0x58);
        }
        comparison.Context(expectedAllocator.b,actual.allocator().b,0x2d0);
        comparison.Same("EngineAllocator",expectedAllocator.b,actual.allocator().b,sizeof expectedAllocator);
        auto expectedMemory=Read<msm2::settings::SystemMemorySettings>(containers[3]->object);
        const uint32_t rows=Read<uint32_t>(expectedMemory.b+8);
        Require(rows==Read<uint32_t>(actual.memory().b+8),"Limits row count differs");++comparison.checks;
        const auto* nativeRows=static_cast<const uint8_t*>(msm2::RelativeData(expectedMemory.b));
        const auto* runtimeRows=static_cast<const uint8_t*>(msm2::RelativeData(actual.memory().b));
        Require(rows && nativeRows && runtimeRows && nativeRows!=runtimeRows,"Limits storage is not independently produced");
        for(unsigned i=0;i<rows;++i) {
            auto row=Read<msm2::settings::AllocationLimit>(nativeRows+i*0x20);
            comparison.String(row.b,runtimeRows+i*0x20,0,nativeRows+i*0x20);
            comparison.Context(row.b,runtimeRows+i*0x20,0x18);
            comparison.Same("AllocationLimit",row.b,runtimeRows+i*0x20,sizeof row);
        }
        Write(expectedMemory.b,Read<uint64_t>(actual.memory().b));
        comparison.Context(expectedMemory.b,actual.memory().b,0x30);
        comparison.Same("SystemMemory",expectedMemory.b,actual.memory().b,sizeof expectedMemory);
        auto expectedEngine=Read<msm2::settings::EngineSettings>(containers[4]->object);
        for(unsigned offset:{0x58u,0x68u,0x80u,0xc0u,0xf0u})
            comparison.String(expectedEngine.b,actual.engine().b,offset,containers[4]->object);
        comparison.Context(expectedEngine.b,actual.engine().b,0x110);
        comparison.Same("Engine",expectedEngine.b,actual.engine().b,sizeof expectedEngine);
        auto expectedRender=Read<msm2::settings::RenderSettings>(containers[5]->object);
        comparison.String(expectedRender.b,actual.render().b,0x158,containers[5]->object);
        comparison.Context(expectedRender.b,actual.render().b,0x2d0);
        comparison.Same("Render",expectedRender.b,actual.render().b,sizeof expectedRender);
        Require(actual.renderEnable()==Read<uint8_t>(static_cast<uint8_t*>(containers[5]->object)),"actual Render enabled input differs");
        Require(actual.modelSubsetGpuRegistrySize()==Read<int32_t>(static_cast<uint8_t*>(containers[5]->object)+0x20),"actual Model subset input differs");
        comparison.checks+=2;
        comparison.Same("EngineAmortization",containers[6]->object,&actual.amortization(),sizeof actual.amortization());
        auto expectedDebug=Read<msm2::settings::EngineDebugSettings>(containers[7]->object);
        {const auto* a=Read<const char*>(expectedDebug.b+0x18);const auto* b=Read<const char*>(actual.debug().b+0x18);
         Require(a && b && a!=b && !std::strcmp(a,b),"EngineDebug clearinghouse path text differs");++comparison.checks;
         Write(expectedDebug.b+0x18,b);}
        comparison.Context(expectedDebug.b,actual.debug().b,0x58);
        comparison.Same("EngineDebug",expectedDebug.b,actual.debug().b,sizeof expectedDebug);
        comparison.Same("Physics",containers[8]->object,&actual.physics(),sizeof actual.physics());
        Require(notices==actual.warningCount(),"full startup warning count differs");++comparison.checks;
        const std::array<const char*,7> fields{"DynamicHeapTemplate","DDLHeapTemplate","AssetHeapTemplate","PhysicsHeapTemplate",
            "ComponentHeapTemplate","SoundBanksHeapTemplate","SoundHeapTemplate"};
        uint64_t budgets=0;
        for(const auto* field:fields) {
            const auto* heap=source.allocatorHeapTemplate(actual.allocator(),field);
            const auto* name=static_cast<const char*>(msm2::RelativeData(heap));
            const auto expected=reinterpret_cast<uint64_t(MSABI*)(const char*)>(exe.at(0x30f7cc0))(name);
            Require(expected==actual.budget(name),"actual configured budget differs");++comparison.checks;budgets+=expected!=0;
        }
        Require(actual.actorCapacity()>0 && actual.actorAssetCapacity()>0 && budgets,"actual Actor settings contain no usable capacities/budgets");
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2fed0f0))(containers[5]->object);
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2fdc620))(containers[4]->object);
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x316cab0))(containers[3]->object);
        for(unsigned i=0;i<7;++i)
            reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x316a080))(static_cast<uint8_t*>(containers[2]->object)+i*0x60);
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x312c1b0))(nativeHeap);
        std::printf("Actual Actor settings startup: full%zuB/capacities%d,%d/Limits%d/nonzero budgets%llu/notices%llu; original decoder/bootstrap/InitializeSystem/parser + real independent TLSF heaps/OS locks/thread, %llu whole-state/string/budget checks/%llu bytes/%llu strings0; scope teardown retained,no Actor/Game claim\n",
            source.text().size(),actual.actorCapacity(),actual.actorAssetCapacity(),Read<int32_t>(actual.memory().b+8),
            (unsigned long long)budgets,(unsigned long long)actual.warningCount(),
            (unsigned long long)comparison.checks,(unsigned long long)comparison.bytes,(unsigned long long)comparison.strings);
    } catch(const std::exception& error) {
        std::fprintf(stderr,"settings startup failure: %s\n",error.what());return 1;
    }
}

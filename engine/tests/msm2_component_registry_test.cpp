// Real Settings/Actor heaps and installed BODY declarations versus original
// registry/metadata/placement parents. Scratch selection is an oracle service;
// its intact native allocator/scopes consume independently owned OS backing.
#include "msm2_component_registry.h"
#include "msm2_actor_heaps.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/component_source.h"
#include "msm2/ddl_source.h"
#include "msm2/assets.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <pthread.h>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
tse::Msm2ActorHeaps* actorHeaps;
uint64_t permanentCalls,allocationCalls,freeCalls,noticeCalls;
bool MSABI MainThread() {return true;} // Declared selector service, not a runtime thread default.
void* MSABI Permanent(uint64_t bytes,uint32_t alignment,const char* label) {
    ++permanentCalls;return actorHeaps->permanent().Allocate(bytes,alignment,label);
}
void* MSABI Allocate(uint64_t bytes,const char* label,uint32_t alignment) {
    ++allocationCalls;return actorHeaps->allocate(bytes,label,alignment);
}
void MSABI Free(void* allocation) {++freeCalls;actorHeaps->release(allocation);}
void MSABI Notice(const char*,...) {++noticeCalls;}
struct OriginalScratch final : tse::Msm2ComponentScratch {
    const ts::PeImage& image;
    alignas(16) std::array<uint8_t,16> scope{};
    bool active=false;
    uint64_t begins=0,ends=0,allocations=0;
    explicit OriginalScratch(const ts::PeImage& source):image(source) {}
    void BeginScratch() override {
        Require(!active,"nested test scratch scope");active=true;++begins;
        reinterpret_cast<void*(MSABI*)(void*)>(image.at(0x2af35f0))(scope.data());
    }
    void EndScratch() override {
        Require(active,"test scratch scope absent");++ends;
        reinterpret_cast<void(MSABI*)(void*)>(image.at(0x2af3660))(scope.data());active=false;
    }
    void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) override {
        Require(active,"allocation outside test scratch scope");++allocations;
        return reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint64_t)>(image.at(0x2af4490))(bytes,alignment,flags);
    }
};
struct References final : msm2::components::ReferenceServices {
    void DeleteObject(void*,void*) override {throw std::runtime_error("unconstructed BODY list contains live object");}
    void FreeReference(void*) override {throw std::runtime_error("unconstructed BODY list contains live reference");}
};
struct StackLimit {
    alignas(16) std::array<uint8_t,0x100> teb{};
    uintptr_t previous=0;
    StackLimit() {
        pthread_attr_t attributes;void* base=nullptr;size_t bytes=0;
        Require(!pthread_getattr_np(pthread_self(),&attributes),"actual pthread stack attributes unavailable");
        Require(!pthread_attr_getstack(&attributes,&base,&bytes),"actual pthread stack bounds unavailable");
        pthread_attr_destroy(&attributes);Write(teb.data()+8,static_cast<uint8_t*>(base)+bytes);Write(teb.data()+0x10,base);
        Require(!syscall(SYS_arch_prctl,ARCH_GET_GS,&previous),"cannot read test GS");
        Require(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()),"cannot set original StackLimit");
    }
    ~StackLimit() {if(syscall(SYS_arch_prctl,ARCH_SET_GS,previous))std::terminate();}
};
}
int main() {
    try {
        const std::string home=std::getenv("HOME"),gameDir=home+"/Games/MSM2";
        tse::Msm2SettingsHost host(gameDir);Require(host.initializeSettings(),host.settings().parseFailure().c_str());
        tse::Msm2ActorHeaps heaps(host);Require(heaps.initialize(),"actual Actor heaps failed");actorHeaps=&heaps;
        auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* name:{"memcpy","memset"})exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        exe.patch_jump(0x30838d0,reinterpret_cast<void*>(&MainThread));
        exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Permanent));
        exe.patch_jump(0x2af3e10,reinterpret_cast<void*>(&Allocate));
        exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&Free));
        exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Notice));
        StackLimit stack;
        constexpr uint64_t scratchBytes=1<<20;
        void* scratchBacking=host.memory().AllocateVirtual(nullptr,scratchBytes,0x2000,4);
        Require(scratchBacking,"real test scratch backing allocation failed");
        Require(host.memory().AllocateVirtual(scratchBacking,scratchBytes,0x1000,4)==scratchBacking,"real test scratch backing commitment failed");
        reinterpret_cast<void(MSABI*)(void*,void*,uint64_t,uint32_t,uint32_t,const char*,void*,uint32_t)>(exe.at(0x3132ed0))(
            exe.at(0xbd539a8),scratchBacking,scratchBytes,8,0,"ComponentRegistry oracle",nullptr,0);
        OriginalScratch scratch(exe);
        msm2::components::InstalledComponentTypes declarations(host.image());
        msm2::assets::DdlSource metadata(host.image());
        metadata.load(msm2::settings::NameHash("SceneSettings"));
        for(const auto& type:declarations.classes()) {
            const std::string name=std::string(type.name)+"Prius";metadata.load(msm2::settings::NameHash(name.c_str()));
        }
        // Actual CRT metadata leaves, class writers, builder and map remain intact.
        for(const auto& type:metadata.types())reinterpret_cast<void(MSABI*)()>(exe.at(type.initializerRva))();
        for(const auto& type:declarations.classes())reinterpret_cast<void(MSABI*)()>(exe.at(type.initializerRva))();
        std::memcpy(exe.at(0xc144bc0),host.settings().scene().b,sizeof(msm2::settings::SceneSettings));
        Require(reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x29bfcc0))(exe.at(0xbae4948)),"original actual class registry failed");
        Require(exe.ref<uint32_t>(0xbd539a8+0xc)==0,"original scratch cursor not restored");
        uint64_t checks=0,placedRows=0,payloadBytes=0,absent=0;
        void* retainedAnimMetadata=nullptr;
        {
            tse::Msm2ComponentRegistry registry(host,heaps,scratch);
            Require(registry.initialize(),"runtime actual class registry failed");
            Require(scratch.begins==1&&scratch.ends==1&&scratch.allocations>=5&&!scratch.active,"runtime scratch service order differs");
            Require(exe.ref<uint32_t>(0xbd539a8+0xc)==0,"runtime scratch cursor not restored");checks+=2;
            const auto actualTypes=registry.types();
            Require(actualTypes.size()==size_t(exe.ref<int32_t>(0xbae4938)),"actual class count differs");++checks;
            const auto* originalTypes=exe.ref<void**>(0xbae4930);
            auto normalizeClass=[&](const void* native)->void* {
                if(!native)return nullptr;
                for(const auto& type:declarations.classes())if(native==exe.at(type.recordRva))return registry.lookup(msm2::settings::NameHash(std::string(type.name).c_str()));
                throw std::runtime_error("unmapped original class pointer");
            };
            for(size_t i=0;i<actualTypes.size();++i) {
                auto* original=static_cast<const uint8_t*>(originalTypes[i]);auto* actual=static_cast<const uint8_t*>(actualTypes[i]);
                std::array<uint8_t,0xe8> copy;std::memcpy(copy.data(),original,copy.size());
                Require(normalizeClass(original)==actualTypes[i],"actual registry order differs");
                const auto* name=Read<const char*>(original+0x60);
                Require(!std::strcmp(name,Read<const char*>(actual+0x60)),"actual class name differs");Write(copy.data()+0x60,Read<const void*>(actual+0x60));
                for(uint32_t offset=0x80;offset<0xc8;offset+=8)Write(copy.data()+offset,normalizeClass(Read<const void*>(original+offset)));
                const void* expectedMetadata=Read<const void*>(original+0xc8);const void* actualMetadata=Read<const void*>(actual+0xc8);
                Require(bool(expectedMetadata)==bool(actualMetadata),"actual Prius fallback presence differs");
                if(expectedMetadata) {
                    const uint32_t hash=Read<uint32_t>(static_cast<const uint8_t*>(expectedMetadata)+8);
                    Require(actualMetadata==host.settings().lookupType(hash),"actual Prius registry identity differs");
                }
                Write(copy.data()+0xc8,actualMetadata);
                ts::Rebase(copy.data(),copy.size(),exe.base,host.image().imageBase(),host.image().imageBytes());
                Require(!std::memcmp(copy.data(),actual,copy.size()),"actual complete ClassInfo differs");checks+=4;
            }
            const auto nativeLookup=reinterpret_cast<void*(MSABI*)(void*,uint32_t)>(exe.at(0x29bfbe0));
            for(uint32_t hash:{0u,0xffffffffu,0xdeadbeefu,msm2::settings::NameHash("SimpleEnterVolume")}) {
                Require(!nativeLookup(exe.at(0xbae4948),hash)&&!registry.lookup(hash),"absent component class fabricated");++absent;++checks;
            }
            References references;
            msm2::assets::Archives archives(gameDir);
            for(const char* path:{"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor","actors/HRM_BDY_firstHero/Hero_MilesMorales.actor"}) {
                auto data=archives.Extract(path);const auto before=data;const msm2::assets::Dat1 dat1(data);
                const auto entries=dat1.Section(0x135832c8);Require(entries.size()%32==0,"installed BODY entry extent differs");
                alignas(16) std::array<uint8_t,24> originalList{},actualList{};
                Require(reinterpret_cast<bool(MSABI*)(void*,const void*,int32_t,const void*)>(exe.at(0x29bf5a0))(
                    originalList.data(),entries.data(),int32_t(entries.size()/32),dat1.base),"original BODY placement failed");
                Require(registry.place(actualList.data(),entries.data(),int32_t(entries.size()/32),dat1.base),"runtime BODY placement failed");
                auto header=originalList;Write(header.data()+8,Read<const void*>(actualList.data()+8));
                Require(header==actualList,"actual BODY list header differs");++checks;
                const uint16_t count=Read<uint16_t>(actualList.data()+0x10);
                const auto* original=Read<const uint8_t*>(originalList.data()+8);const auto* actual=Read<const uint8_t*>(actualList.data()+8);
                for(uint16_t i=0;i<count;++i) {
                    std::array<uint8_t,32> row;std::memcpy(row.data(),original+i*32,row.size());Write(row.data()+8,normalizeClass(Read<const void*>(row.data()+8)));
                    Require(!std::memcmp(row.data(),actual+i*32,row.size()),"actual BODY class row differs");++checks;++placedRows;
                    const uint16_t offset=Read<uint16_t>(row.data()+0x10),bytes=Read<uint16_t>(row.data()+0x12);
                    if(bytes)Require(!std::memcmp(original+offset,actual+offset,bytes),"actual BODY Prius payload differs");
                    payloadBytes+=bytes;++checks;
                }
                Require(data==before,"BODY source changed during placement");++checks;
                reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29bf510))(originalList.data());
                registry.destroy(actualList.data(),references);Require(originalList==actualList,"actual BODY teardown differs");++checks;
            }
            retainedAnimMetadata=host.settings().lookupType(msm2::settings::NameHash("AnimControllerComponentPrius"));
            Require(retainedAnimMetadata,"registered actual AnimController Prius missing");
        }
        // Settings retained the owner, not just the registered raw pointer.
        Require(host.settings().lookupType(msm2::settings::NameHash("AnimControllerComponentPrius"))==retainedAnimMetadata,"DDL owner did not survive component registry");
        Require(!std::strcmp(Read<const char*>(retainedAnimMetadata),"AnimControllerComponentPrius"),"retained DDL string invalid");checks+=2;
        Require(permanentCalls>=2&&allocationCalls==2&&freeCalls==2&&placedRows>30&&payloadBytes>5000,"integrated service/placement coverage absent");
        Require(host.memory().FreeVirtual(scratchBacking,0,0x8000)!=0,"test scratch backing release failed");
        std::printf("Installed ComponentRegistry original→real Settings/Actor heaps:%llu state/order/lookup/payload checks0,29 fullClassInfo records,%llu BODY rows/%llu payload bytes,%llu absent classes;native scratch scopes/allocator intact,required selector controlled;metadata survives registry\n",
            (unsigned long long)checks,(unsigned long long)placedRows,(unsigned long long)payloadBytes,(unsigned long long)absent);
        return 0;
    } catch(const std::exception& error) {std::fprintf(stderr,"FAIL component registry runtime: %s\n",error.what());return 1;}
}

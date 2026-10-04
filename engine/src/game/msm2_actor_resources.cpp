#include "msm2_actor_resources.h"
#include "msm2_actor_heaps.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/actor.h"
#include "msm2/installed_image.h"
#include <array>
#include <bit>
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
std::string InstalledName(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,256);
    const auto* end=static_cast<const uint8_t*>(std::memchr(bytes.data(),0,bytes.size()));
    if(!end)throw std::runtime_error("MSM2 Actor resource default name is unterminated");
    return {reinterpret_cast<const char*>(bytes.data()),size_t(end-bytes.data())};
}
[[noreturn]] void Required(const char* service) {throw std::logic_error(std::string("MSM2 Actor resource requires ")+service);}
}
struct Msm2ActorResources::Impl final : msm2::actor::ActorAssetManagerServices,
                                      msm2::actor::ActorAssetManagerStaticServices,
                                      msm2::actor::AssetManagerRegistrationServices,
                                      msm2::actor::AssetManagerLifecycleServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& heaps;
    alignas(16) std::array<uint8_t,0x140> owner;
    alignas(16) std::array<uint8_t,0x90> defaultRecord;
    std::array<uint8_t,25*32> entries;
    std::array<uint8_t,25*12> descriptions;
    std::array<void*,25> registered;
    std::array<uint8_t,0xd8> vtable;
    std::string defaultName;
    uint64_t initializerSlot=0;
    uint32_t actorMask=0;
    bool attempted=false,ready=false;
    struct Registration {void* callback;void* manager;};
    std::vector<Registration> destructors;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation)
        :host(settings),heaps(allocation),
         owner(Installed<decltype(owner)>(host.image(),0x9efbfa0)),
         defaultRecord(Installed<decltype(defaultRecord)>(host.image(),0xba9c820)),
         entries(Installed<decltype(entries)>(host.image(),0x9efd0a0)),
         descriptions(Installed<decltype(descriptions)>(host.image(),0x5d28df0)),
         registered(Installed<decltype(registered)>(host.image(),0xbaa0dd0)),
         vtable(Installed<decltype(vtable)>(host.image(),0x5d20f70)),
         defaultName(InstalledName(host.image(),0x5d20f50)) {
        host.settings().assetManager(); //Parsed native storage must already exist.
        for(auto* manager:registered)if(manager)Required("live existing resource manager producer");
        //Only the Actor descriptor is selected. Every other installed descriptor
        //is retained, and its opaque unbound manager/config address is not read.
        unsigned found=0;
        for(size_t i=0;i<25;++i) {
            auto* entry=entries.data()+i*32;
            if(Read<uint64_t>(entry+8)!=host.image().imageBase()+0x9efbfa0)continue;
            const int8_t kind=Read<int8_t>(entry);
            if(kind<0||kind>=25)Required("installed Actor descriptor kind");
            const uint32_t configRva=host.image().rva(Read<uint64_t>(entry+0x10));
            if(configRva<0xc143090||uint64_t(configRva-0xc143090)+8>sizeof(msm2::settings::AssetManagerSettings))
                Required("installed Actor capacity inside AssetManager settings");
            const auto* config=host.settings().assetManager().b+(configRva-0xc143090);
            if(Read<int32_t>(config)!=host.settings().actorAssetCapacity())Required("authored Actor descriptor capacity");
            Write(entry+8,owner.data());Write(entry+0x10,config);
            actorMask=uint32_t(1)<<uint8_t(kind);++found;
        }
        if(found!=1)Required("one installed Actor resource descriptor");
    }
    ~Impl() {
        if(attempted)msm2::actor::ShutdownActorAssetManager(owner.data(),*this);
        for(auto i=destructors.rbegin();i!=destructors.rend();++i) {
            if(i->callback!=reinterpret_cast<void*>(host.image().imageBase()+0x528f9f0)||i->manager!=owner.data())
                std::terminate();
            msm2::actor::DestroyAssetManagerBase(owner.data(),reinterpret_cast<void*>(host.image().imageBase()+0x5d21080));
        }
    }
    int32_t RegisterDestructor(void* callback,void* manager) override {
        //An actual owned runtime registration, executed at this manager's end of
        //life. The installed callback is an identity routed to checked C++ code.
        try {destructors.push_back({callback,manager});return 0;}
        catch(const std::bad_alloc&) {return -1;}
    }
    bool Initialize(void* callback,void* manager,int32_t capacity) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x28a7220)||manager!=owner.data())
            Required("checked Actor resource vf0 callback");
        //28a7220 never reads physicsComponent; placement later needs its actual
        //registered/rebased component metadata, not this opaque installed ID.
        const msm2::actor::ActorAssetConstants constants{defaultName.c_str(),reinterpret_cast<void*>(host.image().imageBase()+0xbae5410)};
        return msm2::actor::InitializeActorAssetManager(manager,capacity,defaultRecord.data(),constants,*this);
    }
    void* AllocateAssetStorage(uint64_t bytes,uint32_t alignment,const char* purpose) override {
        return heaps.permanent().Allocate(bytes,alignment,purpose);
    }
    void* AllocateReplacement(uint64_t bytes,const char* purpose,uint32_t alignment) override {return heaps.allocate(bytes,purpose,alignment);}
    void DeleteName(void* allocation) override {heaps.release(allocation);}
    void* AllocateUid(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        if(heap!=&heaps.dynamic())Required("actual owned UID heap");
        return heaps.allocate(bytes,purpose,alignment);
    }
    void FreeUid(void* heap,void* allocation) override {
        if(heap!=&heaps.dynamic())Required("actual owned UID heap");
        heaps.release(allocation);
    }
    [[noreturn]] void DivisionFault() override {Required("valid native Actor resource map division");}
    void Cancel(void*,void*,uint8_t) override {Required("active record cancellation29619e0");}
    void Remove(void*,void*,uint8_t) override {Required("active record removal295fc40");}
};
Msm2ActorResources::Msm2ActorResources(Msm2SettingsHost& host,Msm2ActorHeaps& heaps)
    :impl_(std::make_unique<Impl>(host,heaps)) {}
Msm2ActorResources::~Msm2ActorResources()=default;
bool Msm2ActorResources::initialize() {
    if(impl_->attempted)throw std::logic_error("MSM2 Actor resource startup already attempted");
    const auto base=impl_->host.image().imageBase();
    const msm2::actor::ActorAssetManagerStatic source{impl_->vtable.data(),reinterpret_cast<void*>(base+0x28a74a0),
        reinterpret_cast<void*>(base+0x528f9f0),&impl_->initializerSlot};
    if(msm2::actor::ConstructActorAssetManager(impl_->owner.data(),source,*impl_)!=0)
        throw std::runtime_error("MSM2 Actor resource destructor registration failed");
    impl_->attempted=true;
    const int32_t failed=msm2::actor::InitializeAssetManagerEntries(impl_->entries.data(),impl_->registered.data(),
        impl_->descriptions.data(),impl_->actorMask,*impl_);
    if(failed!=-1)return false;
    msm2::actor::ApplyAssetManagerKeepLoaded(impl_->entries.data(),impl_->registered.data(),impl_->actorMask);
    impl_->ready=true;return true;
}
void* Msm2ActorResources::manager() {
    if(!impl_->ready)throw std::logic_error("MSM2 Actor resource manager is not initialized");
    return impl_->owner.data();
}
} //namespace tse

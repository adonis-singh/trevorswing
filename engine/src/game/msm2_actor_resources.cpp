#include "msm2_actor_resources.h"
#include "msm2_actor_heaps.h"
#include "msm2_actor_scratch.h"
#include "msm2_permanent.h"
#include "msm2_heap.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/actor.h"
#include "msm2/asset_queue.h"
#include "msm2/asset_queue_identity.h"
#include "msm2/assets.h"
#include "msm2/bitmap.h"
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
struct RuntimeProfiles {
    std::string defaultName,defaultPurpose;
    const char *name,*purpose;
    explicit RuntimeProfiles(msm2::assets::InstalledImage& image) {
        //Installed PE TLS directory8ce1380 supplies the module's real initial
        //thread data. 3134290/2b0 read+c8/+c0; no zero/default TLS answers.
        const auto directory=Installed<std::array<uint64_t,5>>(image,0x8ce1380);
        if(directory[1]<directory[0]||directory[1]-directory[0]<0xd0)
            Required("installed module TLS profile extent");
        const auto fields=Installed<std::array<uint64_t,2>>(image,image.rva(directory[0])+0xc0);
        defaultName=InstalledName(image,image.rva(fields[1]));
        defaultPurpose=InstalledName(image,image.rva(fields[0]));
        if(defaultName!=InstalledName(image,0x5d470f4)||defaultPurpose!=InstalledName(image,0x52fa863))
            Required("native TLS profile null-substitution strings");
        name=defaultName.c_str();purpose=defaultPurpose.c_str();
    }
    void set(const char* nextName,const char* nextPurpose) {
        //31342d0 replaces each null independently with its installed string.
        name=nextName?nextName:defaultName.c_str();
        purpose=nextPurpose?nextPurpose:defaultPurpose.c_str();
    }
};
RuntimeProfiles& Profiles(msm2::assets::InstalledImage& image) {
    //One module profile state per actual host thread, as the PE TLS loader
    //provides; the installed default strings outlive individual resource owners.
    thread_local std::unique_ptr<RuntimeProfiles> profiles;
    if(!profiles)profiles=std::make_unique<RuntimeProfiles>(image);
    return *profiles;
}
}
struct Msm2ActorResources::Impl final : msm2::actor::ActorAssetManagerServices,
                                      msm2::actor::ActorAssetManagerStaticServices,
                                      msm2::actor::AssetManagerRegistrationServices,
                                      msm2::actor::AssetManagerLifecycleServices,
                                      msm2::actor::AssetCreateServices,
                                      msm2::actor::AssetNameAllocationServices,
                                      msm2::actor::AssetRecordLifecycleServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& heaps;
    msm2::assets::AssetQueueIdentities identities;
    alignas(16) std::array<uint8_t,0x140> owner;
    alignas(16) std::array<uint8_t,0x90> defaultRecord;
    std::array<uint8_t,25*32> entries;
    std::array<uint8_t,25*12> descriptions;
    std::array<void*,25> registered;
    std::array<uint8_t,0xd8> vtable;
    std::string defaultName;
    uint64_t initializerSlot=0;
    uint32_t actorMask=0;
    uint32_t catalogueCount;
    const void* catalogueKeys;
    const uint32_t* catalogueOffsets;
    const char* catalogueStrings;
    void* createdCallback;
    void* acquireFilter;
    uint32_t acquireSequence;
    uint8_t loadAdmission;
    bool attempted=false,ready=false;
    struct Registration {void* callback;void* manager;};
    std::vector<Registration> destructors;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation)
        :host(settings),heaps(allocation),identities(settings.image()),
         owner(Installed<decltype(owner)>(host.image(),0x9efbfa0)),
         defaultRecord(Installed<decltype(defaultRecord)>(host.image(),0xba9c820)),
         entries(Installed<decltype(entries)>(host.image(),0x9efd0a0)),
         descriptions(Installed<decltype(descriptions)>(host.image(),0x5d28df0)),
         registered(Installed<decltype(registered)>(host.image(),0xbaa0dd0)),
         vtable(Installed<decltype(vtable)>(host.image(),0x5d20f70)),
         defaultName(InstalledName(host.image(),0x5d20f50)),
         catalogueCount(Installed<uint32_t>(host.image(),0xbadd160)),
         catalogueKeys(Installed<const void*>(host.image(),0xbadd168)),
         catalogueOffsets(Installed<const uint32_t*>(host.image(),0xbadd190)),
         catalogueStrings(Installed<const char*>(host.image(),0xbadd198)),
         createdCallback(Installed<void*>(host.image(),0xbaa0ed8)),
         acquireFilter(Installed<void*>(host.image(),0xbaa0ec8)),
         acquireSequence(Installed<uint32_t>(host.image(),0xbaa0ed0)),
         loadAdmission(Installed<uint8_t>(host.image(),0xbaa0ee4)) {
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
    const char* Name(uint64_t id) override {
        //The installed cold catalogue legitimately has no entries. A loaded
        //catalogue must come from its real producer, not dereferenced PE VAs.
        if(catalogueCount)Required("live name catalogue producer29673b0");
        const msm2::actor::AssetCatalogue catalogue{catalogueCount,catalogueKeys,catalogueOffsets,catalogueStrings};
        return msm2::actor::CatalogueAssetName(catalogue,id,static_cast<msm2::actor::UidInsertServices&>(*this));
    }
    int32_t FreeSlot(void* bitmap) override {return std::bit_cast<int32_t>(msm2::bitmap::Allocate(bitmap));}
    char* CopyName(const char* name,const char* purpose) override {
        return msm2::actor::CopyAssetName(name,purpose,&heaps.dynamic(),*this);
    }
    void FormatId(std::span<char,64>,uint64_t) override {Required("native AssetId formatter3085f70 after name allocation failure");}
    bool Immediate(void* callback,void*,void*) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x28a74a0))Required("actual Actor immediate callback");
        return msm2::actor::ActorAssetImmediate();
    }
    void* Insert(void* map,uint64_t id) override {return msm2::actor::InsertUidMap(map,id,*this);}
    void Created(void*,void*) override {Required("live asset-created callback");}
    void* AllocateName(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        if(heap!=&heaps.dynamic())Required("actual owned asset-name heap");
        return heaps.allocate(bytes,purpose,alignment);
    }
    void FreeName(void* heap,void* allocation) override {
        if(heap!=&heaps.dynamic())Required("actual owned asset-name heap");
        heaps.release(allocation);
    }
    void* AllocateUid(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        if(heap!=&heaps.dynamic())Required("actual owned UID heap");
        return heaps.allocate(bytes,purpose,alignment);
    }
    void FreeUid(void* heap,void* allocation) override {
        if(heap!=&heaps.dynamic())Required("actual owned UID heap");
        heaps.release(allocation);
    }
    [[noreturn]] void DivisionFault() override {Required("valid native Actor resource map division");}
    void Cancel(void* manager,void* record,uint8_t) override {msm2::actor::CancelAssetRecord(manager,record,*this);}
    void Remove(void* manager,void* record,uint8_t) override {msm2::actor::RemoveAssetRecord(manager,record,*this);}
    void FinishRelease(void*,void*) override {Required("loaded record deferred release295f610");}
    void CancelVirtual(void* callback,void*,void*) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x295fe00))
            Required("Actor resource cancel vf25");
        //295fe00 is a complete RET0; Actor's vf25 does no record work.
    }
    void RemoveVirtual(void*,void*,void*,uint32_t) override {Required("loaded Actor resource vf24/unload");}
    void FreeBaseVirtual(void* callback,void*,uint64_t allocation) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x2960070))
            Required("Actor resource vf6 allocation release");
        //2960070→2af3820 delegates selection to the actual owned asset heaps.
        //Its null path requires no initialized backing, preserving pending teardown.
        heaps.releaseAsset(reinterpret_cast<void*>(allocation));
    }
    const char* ProfileName() override {return Profiles(host.image()).name;}
    const char* ProfilePurpose() override {return Profiles(host.image()).purpose;}
    void SetProfile(const char* name,const char* purpose) override {Profiles(host.image()).set(name,purpose);}
    struct AcquireServices final : msm2::actor::AssetAcquireServices,msm2::assets::ArchiveLookupServices {
        Impl& resources;
        const msm2::assets::Archives& archives;
        const msm2::assets::ArchiveLanguageState& languages;
        AcquireServices(Impl& owner,const msm2::assets::Archives& files,const msm2::assets::ArchiveLanguageState& locale)
            :resources(owner),archives(files),languages(locale) {}
        [[noreturn]] void DivisionFault() override {resources.DivisionFault();}
        bool Filter(void*,uint64_t) override {Required("live asset filter callback");}
        void* Manager(uint8_t kind) override {
            if(kind>=resources.registered.size())Required("valid registered parent resource class");
            return resources.registered[kind];
        }
        void Activate(void* manager,void*,uint8_t) override {
            //Actual Actor vf23(+b8)29616e0 is a complete RET0.
            const auto* table=Read<const uint8_t*>(manager);
            if(manager!=resources.owner.data() || Read<void*>(table+0xb8)!=
               reinterpret_cast<void*>(resources.host.image().imageBase()+0x29616e0))
                Required("actual Actor activation callback");
        }
        void* Create(void* manager,uint64_t id,const char* description,void* parent,void* origin,int32_t) override {
            msm2::actor::AssetResult result;
            msm2::actor::CreateAssetRecord(manager,result,id,description,parent,origin,resources.createdCallback,resources);
            return Read<void*>(result.b);
        }
        bool CanLoad(uint64_t id,uint32_t flags) override {
            return archives.CanLoad(id,std::bit_cast<int32_t>(flags),languages,*this);
        }
        void Missing(uint64_t,const char*,const char*) override {Required("actual missing-asset diagnostic307e3b0");}
        void LoadFailure(void*,void*,uint32_t,uint32_t) override {Required("actual asset failure2960500 provider");}
        void QueueLoad(void* manager,void* record) override {msm2::actor::QueueAssetRecord(manager,record,*this);}
    };
    struct UpdateServices final : msm2::actor::AssetUpdateServices {
        Impl& resources;
        Msm2ActorScratch& scratch;
        msm2::actor::AssetSubmissionServices& loader;
        UpdateServices(Impl& owner,Msm2ActorScratch& temporary,msm2::actor::AssetSubmissionServices& consumer)
            :resources(owner),scratch(temporary),loader(consumer) {}
        void* EventBankIdentity(void* output) override {return resources.identities.eventBankIdentity(output);}
        void* LocalizationIdentity(void* output) override {return resources.identities.localizationIdentity(output);}
        void BeginScratch(msm2::scratch::Scope& scope) override {scratch.BeginScratch(scope);}
        void EndScratch(msm2::scratch::Scope& scope) override {scratch.EndScratch(scope);}
        void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) override {
            return scratch.AllocateScratch(bytes,alignment,flags);
        }
        void SubmitLoads(const void* request) override {loader.SubmitLoads(request);}
    };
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
void* Msm2ActorResources::create(uint64_t id,const char* description) {
    msm2::actor::AssetResult result;
    msm2::actor::CreateAssetRecord(manager(),result,id,description,nullptr,nullptr,impl_->createdCallback,*impl_);
    return Read<void*>(result.b);
}
void* Msm2ActorResources::acquire(uint64_t id,const char* description,const msm2::assets::Archives& archives,
                                const msm2::assets::ArchiveLanguageState& languages) {
    Impl::AcquireServices services(*impl_,archives,languages);
    //Native2961000 reads the live parsed warning flag, not installed cold data.
    msm2::actor::AssetAcquireState state{impl_->acquireFilter,impl_->acquireSequence,
        impl_->host.settings().assetManager().b[0xc1431c1-0xc143090]};
    return msm2::actor::AcquireAssetRecord(manager(),id,nullptr,description,nullptr,nullptr,0,state,services);
}
void* Msm2ActorResources::record(uint64_t id) {
    return msm2::actor::LookupAssetRecord(manager(),id,static_cast<msm2::actor::UidInsertServices&>(*impl_));
}
bool Msm2ActorResources::discard(uint64_t id) {
    auto* resource=record(id);
    if(!resource)return false;
    impl_->Cancel(manager(),resource,1);impl_->Remove(manager(),resource,1);
    return true;
}
void Msm2ActorResources::update(Msm2ActorScratch& scratch,msm2::actor::AssetSubmissionServices& loader) {
    manager(); //Normal successful registration is required before frame updates.
    Impl::UpdateServices services(*impl_,scratch,loader);
    msm2::actor::UpdateAssetManagers(impl_->registered,{impl_->loadAdmission,impl_->acquireSequence},services);
}
} //namespace tse

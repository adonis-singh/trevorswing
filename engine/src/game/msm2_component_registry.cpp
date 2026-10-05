#include "msm2_component_registry.h"
#include "msm2_actor_heaps.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/component_source.h"
#include "msm2/ddl_source.h"
#include "msm2/installed_image.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
[[noreturn]] void Required(const char* service) {
    throw std::logic_error(std::string("MSM2 component registry requires ")+service);
}
}
template<class T> T& Module(Msm2SettingsHost& host,uint32_t rva) {return *reinterpret_cast<T*>(host.moduleData(rva,sizeof(T)));}
struct Msm2ComponentRegistry::Impl final : msm2::components::RegistryServices,
                                          msm2::components::TypeBuildServices,
                                          msm2::components::StaticTypeServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& heaps;
    Msm2ComponentScratch& scratch;
    std::shared_ptr<msm2::assets::DdlSource> ddl;
    msm2::components::InstalledComponentTypes declarations;
    // Registry statics in the module image.
    void*& table;  //bae4930
    int32_t& count;  //bae4938
    void*& dependencies;  //bae4940
    uint8_t& enabled;  //9f017b8
    uint8_t& initialized;  //bae4928
    uint16_t& propertySequence;  //bae4924
    uint32_t& baseUid;  //bae48ac
    int32_t allocationLimit;
    msm2::settings::HashMap& map;  //bae4948
    msm2::settings::Reader reader{};
    bool attempted=false,ready=false;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation,Msm2ComponentScratch& required)
        :host(settings),heaps(allocation),scratch(required),ddl(std::make_shared<msm2::assets::DdlSource>(host.image())),declarations(host.image()),
         table(Module<void*>(host,0xbae4930)),count(Module<int32_t>(host,0xbae4938)),
         dependencies(Module<void*>(host,0xbae4940)),enabled(Module<uint8_t>(host,0x9f017b8)),
         initialized(Module<uint8_t>(host,0xbae4928)),propertySequence(Module<uint16_t>(host,0xbae4924)),
         baseUid(Module<uint32_t>(host,0xbae48ac)),allocationLimit(0),
         map(Module<msm2::settings::HashMap>(host,0xbae4948)) {
        host.settings().scene();heaps.permanent(); // Both actual startup owners must be ready.
        if(table||count||dependencies||initialized)Required("cold component registration state");
        // C144C08 is the registered Scene object's ComponentBlockSizeMax field,
        // not an installed zero or a literal capacity.
        void* scene=ddl->load(msm2::settings::NameHash("SceneSettings"));
        if(!scene)Required("installed Scene DDL declaration");
        const int32_t field=msm2::settings::FieldIndex(scene,msm2::settings::NameHash("ComponentBlockSizeMax"));
        if(field<0)Required("authored ComponentBlockSizeMax selector");
        allocationLimit=Read<int32_t>(msm2::settings::FieldAddress(scene,uint32_t(field),
            const_cast<msm2::settings::SceneSettings*>(&host.settings().scene())));
    }
    void requireReady() const {if(!ready)Required("successful component registry startup");}
    bool BuildTypes() override {
        msm2::components::TypeBuildState state{table,count,dependencies,allocationLimit};
        return msm2::components::BuildTypes(state,*this);
    }
    void BeginScratch() override {scratch.BeginScratch();}
    void EndScratch() override {scratch.EndScratch();}
    void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) override {
        return scratch.AllocateScratch(bytes,alignment,flags);
    }
    void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* purpose) override {
        return heaps.permanent().Allocate(bytes,alignment,purpose);
    }
    void InitializeType(void* type) override {
        msm2::components::InitializeType(type,{&host.settings().typeRegistry(),baseUid},reader,*this);
    }
    void ReducedCapacity(const char* name,uint32_t size,int32_t limit,uint32_t wanted,uint32_t allowed) override {
        std::fprintf(stderr,"MSM2 component %s capacity %u reduced to %u (size %u, limit %d)\n",name,wanted,allowed,size,limit);
    }
    void DuplicateClass(const char* previous) override {
        std::fprintf(stderr,"MSM2 duplicate component class: %s\n",previous);
    }
    void DuplicateType(const char* previous,const char* current) override {
        std::fprintf(stderr,"MSM2 duplicate component types: %s / %s\n",previous,current);
    }
    void* Allocate(void* context,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        if(context!=&heaps.dynamic())Required("owned component map allocation context");
        return heaps.allocate(bytes,purpose,alignment);
    }
    void Free(void* context,void* allocation) override {
        if(context!=&heaps.dynamic())Required("owned component map free context");
        heaps.release(allocation);
    }
    [[noreturn]] void DivisionFault() override {Required("valid native component division");}
    [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {DivisionFault();}
    [[noreturn]] void Fatal(msm2::settings::Reader&,const char* message) override {Required(message);}
    struct Placement final : msm2::components::Services {
        Impl& owner;
        msm2::components::ReferenceServices* references;
        Placement(Impl& registry,msm2::components::ReferenceServices* required=nullptr):owner(registry),references(required) {}
        void* LookupType(uint32_t hash) override {
            return msm2::components::LookupType(owner.map,reinterpret_cast<void* const* const&>(owner.table),hash,owner.reader,owner);
        }
        void* Allocate(uint64_t bytes,const char* label,uint32_t alignment) override {return owner.heaps.allocate(bytes,label,alignment);}
        void ReleaseReference(void* reference) override {
            if(!references)Required("actual component reference destructor provider");
            msm2::components::ReleaseReference(reference,*references);
        }
        void Free(void* allocation) override {owner.heaps.release(allocation);}
    };
};
Msm2ComponentRegistry::Msm2ComponentRegistry(Msm2SettingsHost& host,Msm2ActorHeaps& heaps,Msm2ComponentScratch& scratch)
    :impl_(std::make_unique<Impl>(host,heaps,scratch)) {}
Msm2ComponentRegistry::~Msm2ComponentRegistry()=default;
bool Msm2ComponentRegistry::initialize() {
    if(impl_->attempted)Required("a single component registry startup attempt");
    impl_->attempted=true;
    msm2::components::TypeRegistrationState registration{impl_->table,impl_->count,impl_->dependencies,impl_->enabled,&impl_->propertySequence};
    impl_->declarations.initialize(registration,*impl_);
    if(void* base=impl_->declarations.find(msm2::settings::NameHash("Component")))
        impl_->baseUid=Read<uint32_t>(static_cast<uint8_t*>(base)+0x7c);
    for(const auto& type:impl_->declarations.classes()) {
        const std::string name=std::string(type.name)+"Prius";
        impl_->ddl->load(msm2::settings::NameHash(name.c_str())); // Missing own schema retains native ancestor fallback.
    }
    impl_->host.settings().retainTypeSource(impl_->ddl);
    for(const auto& type:impl_->ddl->types())impl_->host.settings().registerType(type.metadata);
    const msm2::components::RegistryState state{reinterpret_cast<void* const* const&>(impl_->table),impl_->count,impl_->initialized};
    impl_->ready=msm2::components::InitializeRegistry(impl_->map,state,impl_->reader,*impl_);
    return impl_->ready;
}
void* Msm2ComponentRegistry::lookup(uint32_t hash) {impl_->requireReady();Impl::Placement services(*impl_);return services.LookupType(hash);}
std::span<void* const> Msm2ComponentRegistry::types() const {
    impl_->requireReady();return {static_cast<void**>(impl_->table),size_t(impl_->count)};
}
bool Msm2ComponentRegistry::place(void* list,const void* entries,int32_t count,const void* backing) {
    impl_->requireReady();Impl::Placement services(*impl_);return msm2::components::Init(list,entries,count,backing,services);
}
bool Msm2ComponentRegistry::placePointers(void* list,const void* entries,const void* const* payloads,int32_t count,const void* backing) {
    impl_->requireReady();Impl::Placement services(*impl_);return msm2::components::InitPointers(list,entries,payloads,count,backing,services);
}
void Msm2ComponentRegistry::destroy(void* list,msm2::components::ReferenceServices& references) {
    impl_->requireReady();Impl::Placement services(*impl_,&references);msm2::components::Destroy(list,services);
}
} //namespace tse

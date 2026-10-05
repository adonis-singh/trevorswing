#include "msm2/settings_source.h"
#include "msm2/installed_image.h"
#include "msm2/ddl_source.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace msm2::assets {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
[[noreturn]] void Schema() {throw std::runtime_error("MSM2 installed Settings: unsupported selector schema");}
// Settings retains its checked field-layout policy while sharing the owned DDL
// tables with BODY components. Callback identities stay in DdlMetadata.
struct Selector final : DdlMetadata {
    Selector(InstalledImage& source,uint32_t rva,uint32_t bytes,bool nested):DdlMetadata(source,rva) {
        const auto* header=static_cast<const uint8_t*>(metadata());
        const uint16_t fields=Read<uint16_t>(header+0x18);
        if(Read<uint32_t>(header+0x14)!=bytes || !fields)Schema();
        const auto* kinds=Read<const uint8_t*>(header+0x68);
        const auto* groups=Read<const uint8_t*>(header+0x70);
        const auto* counts=Read<const uint8_t*>(header+0x80);
        const auto* offsets=Read<const uint8_t*>(header+0x88);
        const auto* typeHashes=Read<const uint8_t*>(header+0x90);
        constexpr uint8_t widths[]{1,2,4,8,1,2,4,8,4,8,16,4,4,8,0,1,0x18};  //16: scalar file set 30c8730
        for(uint32_t i=0;i<fields;++i) {
            const uint8_t kind=kinds[i];
            if(groups[i]>2 || kind>=std::size(widths) || !widths[kind] ||
               (!nested && (kind==10 || kind==11 || kind==12 || kind==13)))Schema();
            uint64_t width=widths[kind];
            if(kind==13) {
                const uint32_t hash=Read<uint32_t>(typeHashes+i*4);
                if(hash==0xc48959d2)width=sizeof(settings::AssetTypeSettings);
                else if(hash==0x7234d044)width=sizeof(settings::HeapTemplate);
                else if(hash==0xe5d717d8)width=sizeof(settings::AllocationLimit);
                else if(hash==0xd25568d4)width=sizeof(settings::EngineEventSettings);
                else if(hash==0xa95aa937)width=0x28;  //DDLVector2 header+two floats
                else if(hash==0xde5d99a1)width=0x30;  //DDLVector3 header+three floats
                else Schema();
            }
            if(groups[i]==1)width*=Read<uint32_t>(counts+i*4);
            if(groups[i]==2) {if(kind!=13)Schema();width=16;}
            if(uint64_t(Read<uint32_t>(offsets+i*4))+width>bytes)Schema();
        }
    }
};
}
struct SettingsSource::Impl {
    std::vector<uint8_t> text;
    std::string profile;
    Selector scene,assetManager,assetType,allocator,heapTemplate,systemMemory,allocationLimit,engine,engineEvent,render,renderVector2,renderVector3,
             engineAmortization,engineDebug,physics;
    std::array<char,4> toc;
    std::array<char,9> temporaryDir;
    std::array<char,29> windowTitle;
    int32_t renderIndex=-1,modelSubsetIndex=-1;
    int32_t scratchIndex=-1,persistentScratchIndex=-1;
    int32_t actorIndex=-1,actorAssetIndex=-1,maxCountIndex=-1;

    explicit Impl(InstalledImage& source):scene(source,0xa003090,sizeof(settings::SceneSettings),false),
        assetManager(source,0x9ffca60,sizeof(settings::AssetManagerSettings),true),
        assetType(source,0x9ffc910,sizeof(settings::AssetTypeSettings),false),
        allocator(source,0x9ffbdc0,sizeof(settings::EngineAllocatorSettings),true),
        heapTemplate(source,0xa024ee0,sizeof(settings::HeapTemplate),true),
        systemMemory(source,0xa025c30,sizeof(settings::SystemMemorySettings),true),
        allocationLimit(source,0xa025ae0,sizeof(settings::AllocationLimit),true),
        engine(source,0x9ffbc70,sizeof(settings::EngineSettings),true),
        engineEvent(source,0x9ffbb20,sizeof(settings::EngineEventSettings),false),
        render(source,0xa000690,sizeof(settings::RenderSettings),true),
        renderVector2(source,0xa00ba90,0x28,false),renderVector3(source,0xa00bd30,0x30,false),
        engineAmortization(source,0x9ffb8b0,sizeof(settings::EngineAmortizationSettings),false),
        engineDebug(source,0x9ffbf10,sizeof(settings::EngineDebugSettings),false),
        physics(source,0x9ffeff0,sizeof(settings::PhysicsSettings),false) {
        //2ff28c0 source operand, shared by2ff3c8f;28 bytes plus terminator.
        const auto titleBytes=source.bytes(0x8363550,windowTitle.size());
        std::memcpy(windowTitle.data(),titleBytes.data(),windowTitle.size());
        if(windowTitle.back())Schema();
        renderIndex=render.field("RenderEnable",15);modelSubsetIndex=render.field("ModelSubsetGpuRegistrySize",6);
        //2fdca25/2fdca56 source operands and lengths, shared by direct2fdce20 defaults.
        const auto tocBytes=source.bytes(0x83530dc,toc.size());
        const auto temporaryBytes=source.bytes(0x83530e0,temporaryDir.size());
        std::memcpy(toc.data(),tocBytes.data(),toc.size());std::memcpy(temporaryDir.data(),temporaryBytes.data(),temporaryDir.size());
        if(toc.back() || temporaryDir.back())Schema();
        scratchIndex=engine.field("ScratchSize",3);persistentScratchIndex=engine.field("ScratchSizePersistent",3);
        //322e066 caller: encrypted text a0282f0/0x16481 and mutable32-byte key a0282d0.
        text=source.bytes(0xa0282f0,0x16481);
        std::array<uint8_t,32> key;
        const auto keySource=source.bytes(0xa0282d0,key.size());
        std::memcpy(key.data(),keySource.data(),key.size());
        settings::DecodeEmbedded(text,key);
        //37329f LEA supplies the project's extra profile to the embedded bootstrap.
        const auto call=source.bytes(0x37329f,7);
        constexpr uint8_t lea[]{0x48,0x8d,0x0d};
        if(std::memcmp(call.data(),lea,sizeof lea))
            throw std::runtime_error("MSM2 installed Settings: profile source instruction changed");
        const int32_t displacement=Read<int32_t>(call.data()+3);
        const uint64_t address=source.imageBase()+0x3732a6+int64_t(displacement);
        const auto name=source.bytes(source.rva(address),128);
        const auto end=std::find(name.begin(),name.end(),uint8_t(0));
        if(end==name.end())throw std::runtime_error("MSM2 installed Settings: unterminated project profile");
        profile.assign(reinterpret_cast<const char*>(name.data()),size_t(end-name.begin()));

        actorIndex=scene.field("ActorMax",6);
        actorAssetIndex=assetManager.field("Actor",13);maxCountIndex=assetType.field("MaxCount",6);
    }
};
SettingsSource::SettingsSource(InstalledImage& source):impl_(std::make_unique<Impl>(source)) {}
SettingsSource::~SettingsSource()=default;
SettingsSource::SettingsSource(SettingsSource&&) noexcept=default;
SettingsSource& SettingsSource::operator=(SettingsSource&&) noexcept=default;
std::span<const uint8_t> SettingsSource::text() const {return impl_->text;}
const std::string& SettingsSource::projectProfile() const {return impl_->profile;}
const void* SettingsSource::sceneSelectorMetadata() const {return impl_->scene.metadata();}
const void* SettingsSource::engineSelectorMetadata() const {return impl_->engine.metadata();}
const void* SettingsSource::engineEventSelectorMetadata() const {return impl_->engineEvent.metadata();}
const void* SettingsSource::engineAmortizationSelectorMetadata() const {return impl_->engineAmortization.metadata();}
const void* SettingsSource::engineDebugSelectorMetadata() const {return impl_->engineDebug.metadata();}
const void* SettingsSource::physicsSelectorMetadata() const {return impl_->physics.metadata();}
settings::EngineSettingsDefaults SettingsSource::engineDefaults() const {return {impl_->toc.data(),impl_->temporaryDir.data()};}
uint64_t SettingsSource::engineScratchBytes(const settings::EngineSettings& engine,bool persistent) const {
    const auto index=persistent?impl_->persistentScratchIndex:impl_->scratchIndex;
    return Read<uint64_t>(settings::FieldAddress(impl_->engine.metadata(),uint32_t(index),const_cast<uint8_t*>(engine.b)));
}
const void* SettingsSource::renderSelectorMetadata() const {return impl_->render.metadata();}
const void* SettingsSource::renderVector2SelectorMetadata() const {return impl_->renderVector2.metadata();}
const void* SettingsSource::renderVector3SelectorMetadata() const {return impl_->renderVector3.metadata();}
settings::RenderSettingsDefaults SettingsSource::renderDefaults() const {return {impl_->windowTitle.data()};}
uint8_t SettingsSource::renderEnable(const settings::RenderSettings& render) const {
    return Read<uint8_t>(settings::FieldAddress(impl_->render.metadata(),uint32_t(impl_->renderIndex),const_cast<uint8_t*>(render.b)));
}
int32_t SettingsSource::modelSubsetGpuRegistrySize(const settings::RenderSettings& render) const {
    return Read<int32_t>(settings::FieldAddress(impl_->render.metadata(),uint32_t(impl_->modelSubsetIndex),const_cast<uint8_t*>(render.b)));
}
int32_t SettingsSource::actorMax(const settings::SceneSettings& scene) const {
    const auto* field=settings::FieldAddress(impl_->scene.metadata(),uint32_t(impl_->actorIndex),const_cast<uint8_t*>(scene.b));
    return Read<int32_t>(field);
}
const void* SettingsSource::assetManagerSelectorMetadata() const {return impl_->assetManager.metadata();}
const void* SettingsSource::assetTypeSelectorMetadata() const {return impl_->assetType.metadata();}
const void* SettingsSource::engineAllocatorSelectorMetadata() const {return impl_->allocator.metadata();}
const void* SettingsSource::heapTemplateSelectorMetadata() const {return impl_->heapTemplate.metadata();}
const void* SettingsSource::systemMemorySelectorMetadata() const {return impl_->systemMemory.metadata();}
const void* SettingsSource::allocationLimitSelectorMetadata() const {return impl_->allocationLimit.metadata();}
const void* SettingsSource::allocatorHeapTemplate(const settings::EngineAllocatorSettings& settings,const char* fieldName) const {
    const int32_t index=impl_->allocator.field(fieldName,13);
    return settings::FieldAddress(impl_->allocator.metadata(),uint32_t(index),const_cast<uint8_t*>(settings.b));
}
int32_t SettingsSource::actorAssetMax(const settings::AssetManagerSettings& settings) const {
    void* actor=settings::FieldAddress(impl_->assetManager.metadata(),uint32_t(impl_->actorAssetIndex),const_cast<uint8_t*>(settings.b));
    return Read<int32_t>(settings::FieldAddress(impl_->assetType.metadata(),uint32_t(impl_->maxCountIndex),actor));
}
void SettingsSource::bootstrap(settings::BootstrapState& state,settings::BootstrapEnv& env) const {
    const char* profiles[]{"game",impl_->profile.c_str()};
    settings::Bootstrap(profiles,2,reinterpret_cast<const char*>(impl_->text.data()),impl_->text.size(),state,env);
}
}  //namespace msm2::assets

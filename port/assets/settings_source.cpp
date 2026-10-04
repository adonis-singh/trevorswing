#include "msm2/settings_source.h"
#include "msm2/installed_image.h"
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
// Owned selector data only: preserve native field layouts, and rebase every table the selector reads.
struct Selector {
    alignas(8) std::array<uint8_t,0x108> header{};
    std::vector<uint8_t> hashes,kinds,groups,counts,offsets,typeHashes,descriptors;
    struct Select {
        alignas(8) std::array<uint8_t,0x28> header{};
        std::vector<uint8_t> hashes;
        const void* pointer=nullptr;
    };
    std::vector<std::unique_ptr<Select>> selects;
    struct Mask {
        alignas(8) std::array<uint8_t,0x30> header{};
        std::vector<uint8_t> hashes,values;
    };
    std::vector<std::unique_ptr<Mask>> masks;
    Selector(InstalledImage& source,uint32_t rva,uint32_t bytes,bool nested) {
        const auto metadata=source.bytes(rva,header.size());
        const uint16_t fields=Read<uint16_t>(metadata.data()+0x18);
        if(Read<uint32_t>(metadata.data()+0x14)!=bytes || !fields)Schema();
        std::memcpy(header.data()+8,metadata.data()+8,0x18);
        std::memcpy(header.data()+0x48,metadata.data()+0x48,8);
        //InitializeSystem reads+100 or+d8. Installed callback VAs are identities for a checked C++ dispatcher.
        std::memcpy(header.data()+0xc0,metadata.data()+0xc0,0x48);
        auto table=[&](uint32_t field,uint32_t stride,std::vector<uint8_t>& out) {
            out=source.bytes(source.rva(Read<uint64_t>(metadata.data()+field)),uint32_t(fields)*stride);
            Write(header.data()+field,out.data());
        };
        table(0x58,4,hashes);table(0x68,1,kinds);table(0x70,1,groups);
        table(0x80,4,counts);table(0x88,4,offsets);
        if(nested) {table(0x90,4,typeHashes);descriptors.resize(size_t(fields)*8);Write(header.data()+0x50,descriptors.data());}
        constexpr uint8_t widths[]{1,2,4,8,1,2,4,8,4,8,16,4,4,8,0,1};
        for(uint32_t i=0;i<fields;++i) {
            const uint8_t kind=kinds[i];
            if(groups[i]>2 || kind>=std::size(widths) || !widths[kind] ||
               (!nested && (kind==10 || kind==11 || kind==12 || kind==13)))Schema();
            uint64_t width=widths[kind];
            if(kind==13) {
                const uint32_t hash=Read<uint32_t>(typeHashes.data()+i*4);
                if(hash==0xc48959d2)width=sizeof(settings::AssetTypeSettings);
                else if(hash==0x7234d044)width=sizeof(settings::HeapTemplate);
                else if(hash==0xe5d717d8)width=sizeof(settings::AllocationLimit);
                else Schema();
            }
            if(groups[i]==1)width*=Read<uint32_t>(counts.data()+i*4);
            if(groups[i]==2) {if(kind!=13)Schema();width=16;}
            if(uint64_t(Read<uint32_t>(offsets.data()+i*4))+width>bytes)Schema();
            if(kind!=11 && kind!=12)continue;
            const uint32_t pointers=source.rva(Read<uint64_t>(metadata.data()+0x50));
            const auto wrapper=source.bytes(pointers+i*8,8);
            if(kind==12) {
                auto mask=std::make_unique<Mask>();
                const auto original=source.bytes(source.rva(Read<uint64_t>(wrapper.data())),mask->header.size());
                const uint32_t count=Read<uint32_t>(original.data());if(count>65536)Schema();
                Write(mask->header.data(),count);
                mask->values=source.bytes(source.rva(Read<uint64_t>(original.data()+0x18)),count*4);
                mask->hashes=source.bytes(source.rva(Read<uint64_t>(original.data()+0x28)),count*4);
                Write(mask->header.data()+0x18,mask->values.data());Write(mask->header.data()+0x28,mask->hashes.data());
                Write(descriptors.data()+i*8,mask->header.data());masks.push_back(std::move(mask));continue;
            }
            const auto pointer=source.bytes(source.rva(Read<uint64_t>(wrapper.data())),8);
            const auto original=source.bytes(source.rva(Read<uint64_t>(pointer.data())),0x28);
            const int32_t count=Read<int32_t>(original.data()+0xc);
            if(count<0 || count>65536)Schema();
            auto select=std::make_unique<Select>();
            std::memcpy(select->header.data()+8,original.data()+8,8);
            select->hashes=source.bytes(source.rva(Read<uint64_t>(original.data()+0x20)),uint32_t(count)*4);
            Write(select->header.data()+0x20,select->hashes.data());
            select->pointer=select->header.data();
            Write(descriptors.data()+i*8,&select->pointer);
            selects.push_back(std::move(select));
        }
    }
    int32_t field(const char* name,uint8_t kind) const {
        const int32_t index=settings::FieldIndex(header.data(),settings::NameHash(name));
        if(index<0 || kinds[uint32_t(index)]!=kind)Schema();return index;
    }
};
}
struct SettingsSource::Impl {
    std::vector<uint8_t> text;
    std::string profile;
    Selector scene,assetManager,assetType,allocator,heapTemplate,systemMemory,allocationLimit;
    int32_t actorIndex=-1,actorAssetIndex=-1,maxCountIndex=-1;

    explicit Impl(InstalledImage& source):scene(source,0xa003090,sizeof(settings::SceneSettings),false),
        assetManager(source,0x9ffca60,sizeof(settings::AssetManagerSettings),true),
        assetType(source,0x9ffc910,sizeof(settings::AssetTypeSettings),false),
        allocator(source,0x9ffbdc0,sizeof(settings::EngineAllocatorSettings),true),
        heapTemplate(source,0xa024ee0,sizeof(settings::HeapTemplate),true),
        systemMemory(source,0xa025c30,sizeof(settings::SystemMemorySettings),true),
        allocationLimit(source,0xa025ae0,sizeof(settings::AllocationLimit),true) {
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
const void* SettingsSource::sceneSelectorMetadata() const {return impl_->scene.header.data();}
int32_t SettingsSource::actorMax(const settings::SceneSettings& scene) const {
    const auto* field=settings::FieldAddress(impl_->scene.header.data(),uint32_t(impl_->actorIndex),const_cast<uint8_t*>(scene.b));
    return Read<int32_t>(field);
}
const void* SettingsSource::assetManagerSelectorMetadata() const {return impl_->assetManager.header.data();}
const void* SettingsSource::assetTypeSelectorMetadata() const {return impl_->assetType.header.data();}
const void* SettingsSource::engineAllocatorSelectorMetadata() const {return impl_->allocator.header.data();}
const void* SettingsSource::heapTemplateSelectorMetadata() const {return impl_->heapTemplate.header.data();}
const void* SettingsSource::systemMemorySelectorMetadata() const {return impl_->systemMemory.header.data();}
const void* SettingsSource::allocationLimitSelectorMetadata() const {return impl_->allocationLimit.header.data();}
const void* SettingsSource::allocatorHeapTemplate(const settings::EngineAllocatorSettings& settings,const char* fieldName) const {
    const int32_t index=impl_->allocator.field(fieldName,13);
    return settings::FieldAddress(impl_->allocator.header.data(),uint32_t(index),const_cast<uint8_t*>(settings.b));
}
int32_t SettingsSource::actorAssetMax(const settings::AssetManagerSettings& settings) const {
    void* actor=settings::FieldAddress(impl_->assetManager.header.data(),uint32_t(impl_->actorAssetIndex),const_cast<uint8_t*>(settings.b));
    return Read<int32_t>(settings::FieldAddress(impl_->assetType.header.data(),uint32_t(impl_->maxCountIndex),actor));
}
void SettingsSource::bootstrap(settings::BootstrapState& state,settings::BootstrapEnv& env) const {
    const char* profiles[]{"game",impl_->profile.c_str()};
    settings::Bootstrap(profiles,2,reinterpret_cast<const char*>(impl_->text.data()),impl_->text.size(),state,env);
}
}  //namespace msm2::assets

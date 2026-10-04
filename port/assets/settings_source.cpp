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
[[noreturn]] void Schema() {throw std::runtime_error("MSM2 installed Settings: unsupported Scene scalar schema");}
}
struct SettingsSource::Impl {
    std::vector<uint8_t> text,hashes,kinds,groups,counts,offsets;
    std::string profile;
    alignas(8) std::array<uint8_t,0x90> selector{};
    int32_t actorIndex=-1;

    explicit Impl(InstalledImage& source) {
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

        //a003090 Scene DDL: keep only scalar selector fields, with owned table pointers.
        const auto metadata=source.bytes(0xa003090,0x90);
        const uint16_t fields=Read<uint16_t>(metadata.data()+0x18);
        if(Read<uint32_t>(metadata.data()+0x14)!=sizeof(settings::SceneSettings) || !fields)Schema();
        std::memcpy(selector.data()+8,metadata.data()+8,0x18);
        std::memcpy(selector.data()+0x48,metadata.data()+0x48,8);
        auto table=[&](uint32_t field,uint32_t stride,std::vector<uint8_t>& out) {
            out=source.bytes(source.rva(Read<uint64_t>(metadata.data()+field)),uint32_t(fields)*stride);
            Write(selector.data()+field,out.data());
        };
        table(0x58,4,hashes);table(0x68,1,kinds);table(0x70,1,groups);
        table(0x80,4,counts);table(0x88,4,offsets);
        constexpr uint8_t widths[]{1,2,4,8,1,2,4,8,4,8,0,0,0,0,0,1};
        for(uint32_t i=0;i<fields;++i) {
            const uint8_t kind=kinds[i];
            if(groups[i] || kind>=std::size(widths) || !widths[kind] ||
               uint64_t(Read<uint32_t>(offsets.data()+i*4))+widths[kind]>sizeof(settings::SceneSettings))Schema();
        }
        actorIndex=settings::FieldIndex(selector.data(),settings::NameHash("ActorMax"));
        if(actorIndex<0 || kinds[uint32_t(actorIndex)]!=6)Schema();
    }
};
SettingsSource::SettingsSource(InstalledImage& source):impl_(std::make_unique<Impl>(source)) {}
SettingsSource::~SettingsSource()=default;
SettingsSource::SettingsSource(SettingsSource&&) noexcept=default;
SettingsSource& SettingsSource::operator=(SettingsSource&&) noexcept=default;
std::span<const uint8_t> SettingsSource::text() const {return impl_->text;}
const std::string& SettingsSource::projectProfile() const {return impl_->profile;}
const void* SettingsSource::sceneSelectorMetadata() const {return impl_->selector.data();}
int32_t SettingsSource::actorMax(const settings::SceneSettings& scene) const {
    const auto* field=settings::FieldAddress(impl_->selector.data(),uint32_t(impl_->actorIndex),const_cast<uint8_t*>(scene.b));
    return Read<int32_t>(field);
}
void SettingsSource::bootstrap(settings::BootstrapState& state,settings::BootstrapEnv& env) const {
    const char* profiles[]{"game",impl_->profile.c_str()};
    settings::Bootstrap(profiles,2,reinterpret_cast<const char*>(impl_->text.data()),impl_->text.size(),state,env);
}
}  //namespace msm2::assets

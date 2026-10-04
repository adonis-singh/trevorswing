#pragma once
#include "msm2/settings.h"
#include <memory>
#include <span>
#include <string>

namespace msm2::assets {
class InstalledImage;
//Owned installed input for322e066 and Scene scalar selection; not a full placed DDL type or resource record.
class SettingsSource {
public:
    explicit SettingsSource(InstalledImage&);
    ~SettingsSource();
    SettingsSource(SettingsSource&&) noexcept;
    SettingsSource& operator=(SettingsSource&&) noexcept;
    SettingsSource(const SettingsSource&)=delete;
    SettingsSource& operator=(const SettingsSource&)=delete;
    std::span<const uint8_t> text() const;
    const std::string& projectProfile() const;
    const void* sceneSelectorMetadata() const;  //owned0x90 prefix; primitive group0 fields only, no callable DDL
    int32_t actorMax(const settings::SceneSettings&) const;  //native metadata field lookup, no chosen capacity
    void bootstrap(settings::BootstrapState&,settings::BootstrapEnv&) const;  //actual platform/registry/parser providers required
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  //namespace msm2::assets

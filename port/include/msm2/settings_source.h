#pragma once
#include "msm2/settings.h"
#include <memory>
#include <span>
#include <string>

namespace msm2::assets {
class InstalledImage;
//Owned installed bootstrap input and checked settings selector tables; callbacks are opaque dispatcher identities.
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
    const void* sceneSelectorMetadata() const;  //owned selector prefix; primitive group0 fields, opaque DDL callbacks
    const void* engineSelectorMetadata() const;  //9ffbc70; authored Engine fields and actual Event child
    const void* engineEventSelectorMetadata() const;  //9ffbb20; register in the same native DDL registry
    const void* engineAmortizationSelectorMetadata() const;  //9ffb8b0; Reset 2fda660, no initializer
    const void* physicsSelectorMetadata() const;  //9ffeff0; Reset 2fea5e0, no initializer
    const void* engineDebugSelectorMetadata() const;  //9ffbf10; Initialize 2fdafb0, scalar file set +18
    settings::EngineSettingsDefaults engineDefaults() const;  //owned installed default strings, not chosen settings
    uint64_t engineScratchBytes(const settings::EngineSettings&,bool persistent) const;
    const void* renderSelectorMetadata() const;  //a000690; actual string/enum/vector selectors
    const void* renderVector2SelectorMetadata() const;  //a00ba90; required native child registry
    const void* renderVector3SelectorMetadata() const;  //a00bd30
    settings::RenderSettingsDefaults renderDefaults() const;
    uint8_t renderEnable(const settings::RenderSettings&) const;
    int32_t modelSubsetGpuRegistrySize(const settings::RenderSettings&) const;
    int32_t actorMax(const settings::SceneSettings&) const;  //native metadata field lookup, no chosen capacity
    const void* assetManagerSelectorMetadata() const;  //owned nested/enum selector tables; not a runtime DDL registry
    const void* assetTypeSelectorMetadata() const;
    const void* engineAllocatorSelectorMetadata() const;  //9ffbdc0; opaque native Init/Reset callback identities retained
    const void* heapTemplateSelectorMetadata() const;  //a024ee0; actual enum/bitmask/fixed-array tables owned
    const void* systemMemorySelectorMetadata() const;  //a025c30; actual Limits dynamic-struct selector
    const void* allocationLimitSelectorMetadata() const;  //a025ae0; native name/size/context row
    const void* allocatorHeapTemplate(const settings::EngineAllocatorSettings&,const char* fieldName) const;
    int32_t actorAssetMax(const settings::AssetManagerSettings&) const;  //Actor.MaxCount from both native metadata fields
    void bootstrap(settings::BootstrapState&,settings::BootstrapEnv&) const;  //actual platform/registry/parser providers required
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  //namespace msm2::assets

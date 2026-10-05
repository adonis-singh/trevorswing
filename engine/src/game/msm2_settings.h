// Installed Actor settings startup; registered containers use actual heap/DDL services.
#pragma once
#include "msm2/settings_source.h"
#include <memory>
#include <span>
#include <string>

namespace msm2::assets {class DdlSource;}
namespace tse {
class Msm2Heap;
struct Msm2SettingsServices {
    virtual ~Msm2SettingsServices()=default;
    // The installed data executable supplies the module profile. Contexts are
    // the live native DDL context state, including its valid cold state.
    virtual uint32_t ModuleFilename(std::span<char,256>)=0;
    virtual int32_t LowerCase(int32_t)=0;
    virtual msm2::settings::ContextState Contexts()=0;
    virtual void* AllocateAlias(void*,uint64_t,uint32_t,uint32_t)=0;
    virtual void CopyStruct(void*,void*,const void*)=0;
    virtual void DestroyHeap(msm2::settings::Heap&)=0;
    virtual uint8_t* ModuleData(uint32_t rva,uint32_t bytes)=0;  // the module image's storage at rva
};
class Msm2Settings {
public:
    // Borrowed image, heap dispatch and services outlive this owner. This is the
    // registered startup needed by Actor creation, not all engine settings.
    Msm2Settings(msm2::assets::InstalledImage&,Msm2Heap&,Msm2SettingsServices&);
    ~Msm2Settings();
    Msm2Settings(const Msm2Settings&)=delete;
    Msm2Settings& operator=(const Msm2Settings&)=delete;
    bool initialize();
    const msm2::settings::SceneSettings& scene() const;
    const msm2::settings::AssetManagerSettings& assetManager() const;
    msm2::settings::AssetManagerSettings& assetManager(); //Live object the game's runtime writes (3507b20 languages).
    const msm2::settings::EngineAllocatorSettings& allocator() const;
    const msm2::settings::SystemMemorySettings& memory() const;
    const msm2::settings::SystemMemorySettings& memoryState() const; //Borrow actual c1c4858 during pre-parse statistics startup too.
    const msm2::settings::EngineSettings& engine() const; //Actual ScratchSize/stream settings container.
    const msm2::settings::RenderSettings& render() const; //Actual Model GPU startup settings.
    const msm2::settings::EngineAmortizationSettings& amortization() const; //c142958, the asset frame's budgets.
    const msm2::settings::PhysicsSettings& physics() const; //c143be0, the job system's PhysicsEnable and serial loads.
    const msm2::settings::EngineDebugSettings& debug() const; //c142f40, 29606f0's forced failures.
    uint8_t renderEnable() const;
    int32_t modelSubsetGpuRegistrySize() const;
    int32_t actorCapacity() const;
    int32_t actorAssetCapacity() const;
    uint64_t budget(const char*) const;
    void* lookupType(uint32_t hash);
    const msm2::settings::TypeRegistry& typeRegistry() const;
    void retainTypeSource(std::shared_ptr<msm2::assets::DdlSource>); // Registered metadata survives every borrower.
    void registerType(void* metadata); // Borrowed owned DDL must outlive the registry.
    uint64_t warningCount() const;
    const std::string& parseFailure() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse

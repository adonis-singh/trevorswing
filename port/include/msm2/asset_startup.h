// AssetManager startup 295dae0 (registration by mask, Config/VFX hooks, KeepLoaded, the one-time loader setup:
// completion list 2965950, load-job rings 295d0b0, FileSystem load callback 2a42130, scratch extent) and the
// LocalizationAssetManager's static constructor 264c80 and vf0 2adbf50.
#pragma once
#include <cstdint>
#include "msm2/actor.h"
#include "msm2/ring.h"
#include "msm2/scratch.h"

namespace msm2::actor {
// .data baa0c78..baa0dc0: language byte+0 (295bc60), "Asset Loader Temp Allocator" ring+8 (baa0c80), "Asset
// Loader Ready Queue" ring+0x70 (baa0ce8), producer section+0xd8 (baa0d50), +0x118 (baa0d90), producer thread
// +0x120 (baa0d98), +0x128 (baa0da0), loader started+0x13c (baa0db4).
struct alignas(16) AssetLoaderData { uint8_t b[0x148]{}; };
constexpr uint32_t kAssetLoaderRva=0xbaa0c78;
// .data baa0f00: 0x3c000-byte completion list, count+0x3c000, section+0x3c008.
struct alignas(16) AssetCompletions { uint8_t b[0x3c030]{}; };
constexpr uint32_t kAssetCompletionsRva=0xbaa0f00;
struct AssetStartupState {
    void* entries;void* registered;void* descriptions;  // 9efd0a0 / baa0dd0 / 5d28df0
    AssetLoaderData& loader;
    AssetCompletions& completions;
    uint32_t& started;        // baa0ea0
    uint64_t& configHandle;   // baa0ea8
    uint8_t* assetManager;    // live AssetManager settings c143090 (+0xe8 language byte, +0x145 config, +0x114 temp ring)
    const uint8_t& renderEnable;  // c144400
    scratch::Header& scratch;     // this thread's scratch (2af4760; main thread bd539a8)
};
struct AssetStartupServices : AssetManagerRegistrationServices,ring::Services {
    virtual void ApplyLanguages(const uint8_t* assetManager)=0;  //30750c0(+0x128) 3075110(+0x12c)
    virtual void RegistrationFailed(int32_t kind)=0;              //307e3b0 5d29b48
    virtual void* AllocatePermanent(uint64_t bytes,uint64_t alignment,const char* name)=0;  //3131670 on 9f162e0
    virtual uint64_t CurrentThreadId()=0;                         //30836f0
    virtual void SetLoadCallback(uint64_t callback,void* context)=0;  //2a42130 -> bd0efe8/bd0eff0
    virtual uint64_t PageSize()=0;                                //837c948
    virtual void* WorkerScratchProbe(scratch::Header&)=0;         //2a41f30 -> ArchiveFileSystem vf6 2a44500
};
// Returns 295dae0's result byte.
bool StartAssetManagers(uint32_t mask,AssetStartupState&,AssetStartupServices&,uint64_t imageBase);

// LocalizationAssetManager (vtable 5d42ef0): records+0x120 (0x78 each), capacity+0x128, +0x12c, default record
// +0x130, its flag byte +0x133, current localization record +0x118.
constexpr uint64_t kLocalizationBytes=0x1b0;
struct LocalizationServices {
    virtual ~LocalizationServices()=default;
    virtual void* AllocatePermanent(uint64_t bytes,uint64_t alignment,const char* name)=0;  //2af4460
    virtual const char* LocalizationPath()=0;  //2adc210
    // 2960f80 -> 2961000 for the path's AssetId: consumer, description=path, parent, origin, policy.
    virtual void* Acquire(void* manager,const char* path,void* consumer,void* parent,const char* origin,int32_t policy)=0;
};
int32_t ConstructLocalizationManager(void* manager,const ActorAssetManagerStatic&,ActorAssetManagerStaticServices&);  //264c80
bool InitializeLocalizationManager(void* manager,int32_t capacity,LocalizationServices&,AssetStorageServices&,
                                   AssetNameServices&);  //vf0 2adbf50
// LocalizationAssetManager vf22 2adc0f0 -> 2adbb50: a DAT1 of type 97f26013 whose nine sections must all exist; the
// record keeps section d540a903's leading dword (+30) and the other eight sections' addresses (+38..+70).
uint8_t PlaceLocalizationAsset(void* record,const void* data);
void* AcquireAssetByPath(void* manager,const char* path,void* consumer,void* parent,const char* origin,int32_t policy,
                         uint64_t& assetId,const AssetAcquireState&,AssetAcquireServices&);  //2960f80
}  // namespace msm2::actor

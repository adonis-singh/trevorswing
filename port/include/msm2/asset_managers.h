// The asset managers 295dae0(0x1ff7fff) registers besides Actor (24ec80) and Localization (264c80): their CRT static
// constructors and atexit destructors over each manager's .data image, and their vf0 initializers.
#pragma once
#include <array>
#include <cstdint>
#include "msm2/actor.h"

namespace msm2::actor {
// One static asset manager: descriptor kind (9efd0a0 index), image rva, static initializer, the constructor it
// reaches (equal to the initializer unless it calls one), vtable, atexit destructor, and the bitmap the destructor
// clears before 295f230 (0 = none; the destructors' other calls, 3093310/3093330/3093340, are RETs).
struct AssetManagerStatic {
    int32_t kind;
    uint32_t rva,initializer,constructor,vtable,destructor,clearedBitmap;
};
// CRT order (initializer address); excludes Actor 24ec80, Localization 264c80 and Zone 283b00 (ported in their own
// files).
extern const std::array<AssetManagerStatic,22> kAssetManagerStatics;
const AssetManagerStatic& AssetManagerStaticFor(uint32_t rva);
// The constructor's writes over the image at `manager`; `source` carries the vtable, the 28a74a0 identity, the
// destructor identity and the initializer slot (the original stores its caller's stack slot). Returns the atexit
// registration's result.
// Installed inputs the constructors copy: Model's 16 bytes 5336fb0 (+160) and c108d70's sub-object vtable 82b66e0
// (+1030), an identity.
struct AssetManagerConstants {std::array<uint8_t,16> modelDefaults;const void* c108d70SubVtable;};
int32_t ConstructAssetManager(const AssetManagerStatic&,void* manager,const ActorAssetManagerStatic& source,
                              const AssetManagerConstants&,ActorAssetManagerStaticServices&);
void DestroyAssetManager(const AssetManagerStatic&,void* manager,const void* baseVtable);

// vf0 initializers. Installed strings and native identities come by rva; Acquire is 2961000.
struct AssetManagerInitServices : AssetStorageServices,AssetNameServices {
    virtual const char* Text(uint32_t rva)=0;                 // installed string
    virtual void* Identity(uint32_t rva)=0;                   // native code/vtable identity stored, not called here
    virtual uint8_t* Global(uint32_t rva,uint32_t bytes)=0;   // the module's static storage
    virtual void* Acquire(void* manager,uint64_t assetId,void* consumer,const char* description,void* parent,
                          const char* origin,int32_t policy)=0;  //2961000
    virtual bool InitializeSection(void* section,uint32_t spinCount)=0;  //3083310
    virtual void FreeHeap(void* first,void* second)=0;                   //312c2f0(rcx, rdx)
};
// Open-addressing map storage (3094630 sizes it, 30954b0 lays it over caller memory).
uint64_t HashMapBytes(int32_t count,uint64_t valueBytes);  //3094630
bool InitializeHashMap(void* map,void* memory,uint64_t bytes,uint64_t valueBytes);  //30954b0
uint64_t NextRuntimeAssetId(uint32_t& counter);  //30754a0 over a0160e4
void ClearAssetName(void* record,const char* empty,AssetNameServices&);  //295bae0 (empty = 52fa863)
// The vf0 of the manager whose image is at `manager` (its static's vf0 rva); false where the original returns 0.
bool InitializeAssetManager(uint32_t vf0,void* manager,int32_t capacity,AssetManagerInitServices&);
}  // namespace msm2::actor

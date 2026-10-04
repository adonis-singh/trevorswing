// Native emitter/listener geometry 0x4db82a0, spherical angles 0x4dba790 and built-ins 0x4df7d60.
#pragma once
#include <array>
#include <optional>

#include "msm2/wwise_attenuation.h"
#include "msm2/wwise_command.h"

namespace msm2::wwise {

// AkTransform: float front/up followed by double world position; copied into ray +0..+0x2f.
struct SoundPosition {
  std::array<float, 3> front{}, up{};
  std::array<double, 3> position{};
};
static_assert(sizeof(SoundPosition) == 0x30);
struct AudioListener {
  std::array<double, 3> position{};  // native +0x78
  std::array<float, 3> front{};     // native +0x60, emitter/listener angle
  std::array<std::array<float, 3>, 3> basis{};  // native +0x3c/+0x48/+0x54, azimuth/elevation
  float scaling = 1;              // native +0x90
  // Native +0x98 distance probe; present even if its position array is empty (fallback to listener).
  bool spatialized = true;        // native +0x94
  bool distanceProbe = false;
  std::optional<std::array<double, 3>> probePosition;
};

// Listener transform setter0x4dbbbf0; copies front/up and forms up-cross-front without normalization.
void SetListenerPosition(AudioListener& listener, const SoundPosition& position);

// Actual object registry/components, not SourceRecord ActorID or an invented listener key.
struct AudioObjectPositionEnv {
  virtual uint8_t* AcquireEmitter(uint8_t* object) = 0;   // 0x4dda470, native lazy component
  virtual uint8_t* AcquireListener(uint8_t* object) = 0;  // 0x4dda510
  virtual uint8_t* AllocatePositions(uint64_t bytes) = 0;  // native pool5
  virtual void FreePositions(uint8_t* positions) = 0;
  virtual void RefreshEmitter(uint8_t* subscriptions) = 0;  // 0x4defb10, component+0x50
  virtual void RefreshListener(uint64_t object) = 0;        // 0x4d869d0, actual owner+0x58
  virtual ~AudioObjectPositionEnv() = default;
};
// Native +0x20 position pointer/+0x38 u16 count; 56B rows contain transform+channel mask.
// Allocation failure still updates type bits, subscription refresh and the dirty flag.
void UpdateEmitterPositions(std::span<uint8_t, 0x80> emitter, const uint8_t* positions,
                            uint32_t count, uint8_t type, AudioObjectPositionEnv& env);
// Native 0x4dbbb40/0x4dbbbf0; retains raw transform copy order, including overlapping input.
uint32_t UpdateListenerPosition(std::span<uint8_t, 0xa0> listener, const SoundPosition* position,
                                AudioObjectPositionEnv& env);
// Native 0x4ddc440, registry buckets+0x28/count+0x30. Flags1 emitter,2 listener,4 acquire.
uint32_t UpdateAudioObjectPositions(std::span<uint8_t, 0x38> registry, uint64_t object,
                                   const uint8_t* positions, uint32_t count, uint8_t type,
                                   uint8_t flags, AudioObjectPositionEnv& env);

// Actual c2ea560 dirty-object keys and emitter+50 subscriptions: inline key0/data10/count18/cap1c.
using AudioPositionDirtyKeys=std::span<uint8_t,0x20>;
struct AudioPositionDirtyEnv {
  virtual uint8_t* AllocateDirtyKeys(uint64_t bytes)=0; //native pool4/16B alignment
  virtual uint8_t* ReallocateDirtyKeys(uint8_t* current,uint64_t bytes)=0;
  virtual void FreeDirtyKeys(uint8_t* current)=0;
  virtual ~AudioPositionDirtyEnv()=default;
};
uint64_t* FindAudioPositionDirtyKey(AudioPositionDirtyKeys,uint64_t object,bool& found); //4d7ee20
bool GrowAudioPositionDirtyKeys(AudioPositionDirtyKeys,uint32_t additional,AudioPositionDirtyEnv&); //4d80980
uint64_t* MarkAudioListenerPositionDirty(AudioPositionDirtyKeys,uint64_t object,bool& found,
                                        AudioPositionDirtyEnv&); //4d869d0
bool MergeAudioEmitterPositionDirtyKeys(AudioPositionDirtyKeys,std::span<const uint8_t,0x20> subscriptions,
                                        AudioPositionDirtyEnv&); //4defb10

struct AudioPositionComponentEnv {
  virtual uint8_t* AllocateComponent(uint64_t bytes) = 0;  // native pool4, emitter128/listener160
  virtual uint8_t* ConstructComponent(uint8_t* allocation, bool listener) = 0;
  virtual uint32_t InitializeComponent(uint8_t* component, uint64_t object) = 0;  // actual vf1
  virtual void DestroyComponent(uint8_t* component) = 0;  // actual vf0(component,0)
  virtual void FreeComponent(uint8_t* component) = 0;
  virtual ~AudioPositionComponentEnv() = default;
};
// Native 0x4dda470/0x4dda510: borrow actual owner+8/+0x20 cached component and key+0x58.
uint8_t* AcquireEmitterComponent(std::span<uint8_t, 0x60> owner, AudioPositionComponentEnv& env);
uint8_t* AcquireListenerComponent(std::span<uint8_t, 0x60> owner, AudioPositionComponentEnv& env);

// Actual native class-list roots: count+0/tail+8/head+0x10 and supplied class metadata.
// Vtable identities come from the runtime's class provider; these constructors do not load an exe.
struct AudioPositionComponentClass {
  std::span<uint8_t, 0x18> list;
  const void* baseVtable;
  const void* vtable;
};
uint8_t* ConstructEmitterComponent(std::span<uint8_t, 0x80> component,
                                   AudioPositionComponentClass context);  // 0x4defcb0
uint8_t* ConstructListenerComponent(std::span<uint8_t, 0xa0> component,
                                    AudioPositionComponentClass context);  // 0x4db7240
// Listener vf1 0x4dbae20: cached emitter, first position+scale and two live owner-key refreshes.
// Emitter vf1 0x4d67990 is the native unconditional status1 leaf.
uint32_t InitializeListenerComponent(std::span<uint8_t, 0xa0> component, AudioObjectPositionEnv& env);

struct AudioPositionLifetimeEnv : AudioVoiceContextReleaseEnv {
  virtual void FreePositionResource(uint32_t pool, uint8_t* resource) = 0;
  virtual void RemoveDistanceProbe(uint8_t* probeOwner, uint64_t listener) = 0;  // 0x4df0620
  virtual void RefreshRemovedListener(uint64_t listener) = 0;                  // 0x4d869d0
  virtual void DeleteListenerAllocation(uint8_t* listener, uint64_t bytes) = 0; // actual sized C++ delete
};
void ResetEmitterPositionStorage(std::span<uint8_t, 0x20> positions, AudioPositionLifetimeEnv& env); //0x4defe90
void DestroyEmitterPositionComponent(std::span<uint8_t, 0x80> component, AudioPositionComponentClass context,
                                     const void* destroyedVtable, AudioPositionLifetimeEnv& env); //0x4deff30
uint8_t* DestroyListenerPositionComponent(std::span<uint8_t, 0xa0> component, uint32_t flags,
                                         AudioPositionComponentClass context, const void* destroyedVtable,
                                         AudioPositionLifetimeEnv& env); //0x4db7710, bit1 sized delete
struct AudioEmitterAllocationEnv : AudioPositionLifetimeEnv {
  virtual void DeleteEmitterAllocation(uint8_t* allocation,uint64_t bytes,bool array) = 0; //actual sized scalar/array C++ delete
};
//Complete4df03c0: flags2 borrows the real16B preheader/count at components−16, destroys backwards.
//Flags1 deletes with a live header-count reread; returns the preheader for arrays, component otherwise.
uint8_t* DestroyEmitterPositionAllocation(uint8_t* components,uint32_t flags,AudioPositionComponentClass,
                                          const void* destroyedVtable,AudioEmitterAllocationEnv&);

// Native leaf4ddaea0, no reference-count mutation. Actual object slots may contain NULL.
uint8_t* FindAudioObject(std::span<const uint8_t,0x38> registry,uint64_t object);
// Native4d692e0, sorted listener-key array+10/count18 at actual audio context+c0.
const uint64_t* FindAudioListenerKey(std::span<const uint8_t,0x20> keys,uint64_t object);
using AudioObjectRegistry=std::span<uint8_t,0x40>; //buckets28/count30/cap34/live38
struct AudioObjectBucketEnv {
  virtual uint8_t* AllocateObjectBuckets(uint64_t bytes) = 0; //pool0/flags0
  virtual void FreeObjectResource(uint32_t pool,uint8_t* resource) = 0;
  virtual ~AudioObjectBucketEnv() = default;
};
struct AudioObjectRegistryEnv : AudioObjectPositionEnv,AudioObjectBucketEnv {
  virtual uint8_t* AllocateObject(uint32_t bytes) = 0; //pool4,120B
  virtual uint8_t* AllocateObjectNode() = 0;           //pool0,24B
  virtual void DestroyObject(uint8_t* object) = 0; //complete4df0340 still required
  virtual bool UsesListener(uint8_t* actualContextKeys,uint64_t object) = 0; //4d692e0
};
struct AudioObjectRegistrationContext {
  AudioObjectRegistry registry;
  const void* voiceVtable;const void* objectVtable;
  std::span<uint8_t,0x38> defaultPosition; //actualmutablec2ea070; nativepadding34 is preserved
  uint8_t*& audioContexts;              //actualc2e8d28 list, next10
};
uint32_t GrowAudioObjectRegistry(std::span<uint8_t,0x10> buckets,uint32_t minimum,AudioObjectBucketEnv& env); //4ddb760
uint32_t RegisterAudioObject(AudioObjectRegistrationContext&,uint64_t object,AudioObjectRegistryEnv& env); //4ddb2d0
struct AudioObjectLifetimeEnv : AudioObserverDrainEnv,AudioVoiceContextDestroyEnv {
  virtual void FreeObjectObserverList(uint8_t*) = 0; //pool0
};
//Complete4df0340: actual descriptor/drain, live observer storage, then shared base teardown.
void DestroyAudioObject(std::span<uint8_t,0x78>,const void* objectVtable,const void* voiceVtable,
                         const void*& actualObserverManager,AudioObjectLifetimeEnv&);
struct AudioObjectRemovalEnv : AudioVoiceContextReleaseEnv {
  virtual void FreeObjectNode(uint8_t*) = 0; //pool0
  virtual bool UsesListener(uint8_t* actualContextKeys,uint64_t object) = 0; //4d692e0
};
void RemoveAudioObject(AudioObjectRegistry,uint64_t object,AudioObjectRemovalEnv&); //4ddcad0
//4ddc900: retain key−2 and optional actual sorted listener keys; no invented hero/listener IDs.
void RemoveUnretainedAudioObjects(AudioObjectRegistry,uint8_t* actualContextKeys,AudioObjectRemovalEnv&);
struct AudioObjectRetainEnv {
  virtual void ReviveVoiceContext(uint8_t*) = 0; //4d8ba20→4ddb5c0, actual active-emitter registry required
  virtual ~AudioObjectRetainEnv() = default;
};
uint8_t* RetainAudioObject(std::span<const uint8_t,0x38>,uint64_t object,AudioObjectRetainEnv&); //4ddaef0
//Actual c2ea998 ptr0/count8/capc/live10; native low32 ADDRESS hash and component next70.
using ActiveAudioEmitterRegistry=std::span<uint8_t,0x18>;
uint32_t GrowActiveAudioEmitterRegistry(std::span<uint8_t,0x10>,uint32_t minimum,AudioObjectBucketEnv&); //4ddb8c0
uint32_t AddActiveAudioEmitter(ActiveAudioEmitterRegistry,std::span<const uint8_t,0x20> context,AudioObjectBucketEnv&); //4ddb5c0
void RetireActiveAudioEmitter(ActiveAudioEmitterRegistry,std::span<const uint8_t,0x20> context); //4ddcb80

// Changes only distance/+0x30, emitter angle/+0x34, listener angle/+0x38 and scale/+0x60.
// Object identity comparison selects whether emitter scaling contributes; it is not a numeric-id guess.
float PositionRay(const AudioListener& listener, float emitterScaling, bool sameObject, AttenuationRay& ray);
std::array<float, 2> ListenerAngles(const AudioListener& listener, const AttenuationRay& ray);

struct SpatialFrame {
  std::array<float, 3> front{0, 0, 1}, up{0, 1, 0}, position{};
  float spread = 1, focus = 1, minimum = 1;
  uint32_t channelMask = 0xffff;
};
static_assert(sizeof(SpatialFrame) == 0x34);
// 0x4db7870: type0 listener-relative,1 position-only,2 position+orientation. Curves share native cursors.
void PrepareRayFrames(const SpatialFrame& base, std::span<const AttenuationRay* const> rays,
                      bool transform, uint8_t type, const AudioListener& listener,
                      RayCurve* spread, RayCurve* focus, std::span<SpatialFrame> out);

struct RayMix {
  const AttenuationRay* ray;
  float gain;
};
struct RaySelection {
  std::vector<RayMix> rays;
  float minimum = 1;  // smallest nonnegative ray+0x64; retained native selection metadata
  uint32_t minimumIndex = UINT32_MAX;
};
// 0x4dbaa70: filter by listener key+0x80; normalize dry/game/user aux for routes0/1/2.
RaySelection SelectListenerRays(std::span<const AttenuationRay> rays, uint64_t listener,
                               uint32_t route, float referenceGain, float minimumGain);
// 0x4db85c0: per-ray spread+0x8c/focus+0x90 relative to the context's spread/focus.
void NormalizeRaySpread(float spread, float focus, std::span<RayMix> rays);

struct BuiltinParameterEnv {
  virtual void Set(uint64_t object, uint32_t builtin, float value) = 0;
};
// Native registration mask +0x48/+0x49, object +8. Queries only requested angles, preserves call order.
void PositionParameters(uint64_t object, uint16_t mask, const AudioListener& listener,
                        const AttenuationRay& ray, float speed, float extra, BuiltinParameterEnv& env);

}  // namespace msm2::wwise

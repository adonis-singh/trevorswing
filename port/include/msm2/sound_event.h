// Native SoundComponent event policy2d331e0; authored rows come from the loaded sound metadata.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>
#include "msm2/sound_source.h"
#include "msm2/source_pool.h"
#include "msm2/wwise_command.h"

namespace msm2::assets { struct AnimEvent; }

namespace msm2::audio {
struct EventPolicyRow {
  uint32_t event;
  uint16_t resourceOffset, flags;
  float maxDistance;
  uint32_t reserved;
};
static_assert(sizeof(EventPolicyRow) == 16);
struct EventPlayPolicy {
  const std::byte* resource;
  uint8_t kind;
  std::array<uint8_t, 3> reserved;
  uint32_t flags;
  float maxDistance;
  uint8_t distanceFlags, sourceType;
  std::array<uint8_t, 2> tail;
};
static_assert(sizeof(EventPlayPolicy) == 24);
// Missing rows preserve the entire output; a disabled matching row writes only resource and flags.
bool ReadEventPlayPolicy(std::span<const EventPolicyRow>, const std::byte* resources,
                         uint32_t event, EventPlayPolicy& out);

//Native FootstepEvent record; borrowed type chain+130, sender+2c and authored fields retain their storage.
//The type id and local hero id are the actual runtime c13e3d8->u16 and99c92c0 values, not asset ids.
using FootstepEventRecord = std::span<std::byte,0x1d8>;
void InitializeFootstepAudioFields(FootstepEventRecord); //2f5f3d0; only Footstep's fields/dirty masks
void PrepareFootstepAudioEvent(FootstepEventRecord,const uint16_t& footstepTypeId,
                              const uint32_t& localHeroActor); //c40a20; before GroundEvent collision processing

//GroundMaterialLoudnessTracker78B: actual sound/ground handles48/4c, resolved config50, cached material70.
using GroundMaterialLoudnessRecord = std::span<std::byte,0x78>;
struct GroundMaterialLoudnessEnv {
  virtual std::byte* ResolveComponent(std::span<std::byte,4> handle) = 0; //29bd7b0, actual registry
  virtual const std::byte* MaterialRows(std::span<const std::byte,16> configField) = 0; //3098730(config+30)
  virtual void Parameter(std::byte* source,uint32_t hash,float value,const char* name,
                         const char* context,float time,uint32_t curve) = 0; //existing2d38870 SetParameter
};
void ApplyGroundMaterialLoudness(GroundMaterialLoudnessRecord,GroundMaterialLoudnessEnv&); //3c9a20
void UpdateGroundMaterialLoudness(GroundMaterialLoudnessRecord,GroundMaterialLoudnessEnv&); //3c94d0
void UpdateGroundMaterialLoudnessBatch(std::span<std::byte*> records,GroundMaterialLoudnessEnv&); //3c96d0

//Native ConduitComponent and WWiseResponseEvent; selectors/overrides have already populated this event.
using ConduitComponentRecord = std::span<std::byte,0x268>;
using ConduitWwiseResponseRecord = std::span<std::byte,0x198>;
using ConduitSoundPrius = std::span<std::byte,0x60>;
struct ConduitSourceCacheEnv {
  virtual std::byte* ResolveComponent(std::span<std::byte,4> handle) = 0; //29bd7b0, actual generation registry
  virtual const std::byte* ComponentClass(std::byte* component) = 0; //component vf9
  virtual bool IsSoundSourceClass(const std::byte* info) = 0; //29ba530(info,actual c0db720)
  virtual std::byte* ActorSoundComponent(std::byte* actor,bool indexed) = 0; //29bd860/29bea20
  virtual void ConstructPrius(ConduitSoundPrius) = 0; //2f2b630, actual DDL storage/allocator
  virtual void InitializePrius(ConduitSoundPrius) = 0; //2f2ff50, actual authored metadata/defaults
  virtual std::byte* CreateSoundComponent(std::byte* actor,ConduitSoundPrius) = 0; //28a42c0(actual c0db720)
  virtual void ReleasePrius(ConduitSoundPrius) = 0; //2f2ebb0, actual scoped DDL storage release
  virtual void DestroyPrius(ConduitSoundPrius) = 0; //2f2b830, actual scoped DDL vtable
  virtual void AcquireLocator(std::byte* component,uint32_t locator,const char* name) = 0; //checked2d370d0
};
//Complete29cd3f0; borrows actual component/actor/config and caches only a live native generation handle.
std::byte* FindConduitSoundComponent(ConduitComponentRecord,ConduitSourceCacheEnv&);
struct ConduitAudioEnv {
  virtual std::byte* ResolveActor(uint32_t actor) = 0; //28a8970, actual actor registry
  virtual std::byte* ConduitSoundComponent(ConduitComponentRecord) = 0; //29cd3f0, actual lookup/create/cache
  virtual std::byte* ActorSoundComponent(std::byte* actor,bool indexed) = 0; //29bd860(actor+80)/29bea20(actor+58)
  virtual const char* String(std::span<const std::byte,16> field) = 0; //3098730, actual borrowed DDL string
  virtual void Switch(uint32_t source,uint32_t group,uint32_t value,const char* groupName,
                      const char* valueName,const char* context) = 0; //2d536a0
};
struct ConduitWwiseResponseEnv : ConduitAudioEnv {
  virtual bool HasField(ConduitWwiseResponseRecord,uint32_t bit) = 0; //event vf15; dynamic switch value bit18
  virtual void Parameter(uint32_t source,uint32_t hash,float value,const char* name,
                         const char* context,float time,uint32_t curve) = 0; //2d53300
  virtual void State(uint32_t group,uint32_t value,const char* groupName,
                     const char* valueName,const char* context) = 0; //2d53550
  virtual void Trigger(uint32_t source,uint32_t hash,const char* name,const char* context) = 0; //2d53810
};
//Complete29cc5b0. Kind0 calls native2d53110's no-op; unknown kinds preserve all state.
//Missing actors use native global source8004 for parameters/triggers. Switches require the component's actor ID.
void DispatchConduitWwiseResponse(ConduitComponentRecord,ConduitWwiseResponseRecord,
                                 const char* context,ConduitWwiseResponseEnv&);

enum class SourceEventKind : uint8_t { Other, Sound, Dialog };
struct SourceSoundEvent {
  SourceEventKind kind = SourceEventKind::Sound;
  uint32_t action = 0, id = 0, locator = 0;
  const char* initiator = "";
  const char* locatorName = "";
  bool useNpcVersion = false;
};
//Native DDL30c91f0/309f690 +Sound action descriptor832d5b0. Borrows strings from the authored payload.
//Returns no view for other types; missing values retain native defaults and unknown action hashes resolve to-1.
std::optional<SourceSoundEvent> BindAuthoredSoundEvent(const assets::AnimEvent&);
struct SourceEventMetadata { uint64_t asset; int32_t npcIndex; uint8_t flags; };
struct SourceNpcEvent { uint32_t id; const SourceEventMetadata* metadata; };
struct SourceEventAsset {
  uint64_t identity; // actual resolved metadata identity passed to2d51bf0
  std::span<const EventPolicyRow> rows;
  const std::byte* resources;
};
// Only status/token are defined on native fallback paths; its final two padding bytes are uninitialized stack.
struct SourceEventResult { uint32_t status = 1; uint16_t token = 0xffff; };
//2d51bf0 owns callback rows48B and borrows the actual global pools; ActorID is not the Wwise object key.
struct SourcePostCallback { alignas(8) std::array<uint8_t,48> bytes; };
struct SourceDelayedEvent {
  const std::byte* bank;uint32_t event,source;uint64_t callback,user;
  uint16_t instance;uint16_t reserved;uint32_t flags; //native+22 padding is undefined
};
static_assert(sizeof(SourceDelayedEvent)==40);
struct SourcePostContext {
  SourcePool& sources;
  SourceInstanceContext& instances;
  SourceInstanceRecord*& instanceRows;const uint32_t& instanceCapacity; //actual c0de388/c0de380
  SourcePostCallback*& callbacks;uint64_t*& callbackMask;uint32_t& callbackCount;const uint32_t& callbackCapacity;
  const uint32_t& flags; //actual9f6a5c0
  const uint32_t& externalEvent;const uint32_t& externalCodec; //actual9f6aae8/aaec
  const uint64_t& pauseFrame;const uint64_t& frame; //actual9f6ab08/bae7c78
  std::span<const char* const> kindNames; //actual9f6af68
  uint64_t instanceCallback; //actual native callback2d52560 implementation, bound lifetime
  wwise::AudioEventPostContext& audio;
};
enum class SourcePostNotice {
  MissingName,InvalidSource,NoInstance,InvalidExternalEvent,NullBank,BankError,Delayed,
  InvalidEvent,NoCallback,Suppressed,Posting,PostingExternal,FailedPost,NegativeDistance,Pause
};
struct SourcePostDiagnostic {
  SourcePostNotice kind;uint32_t line;const char* context;const char* eventName;
  const char* sourceName=nullptr;const char* bankName=nullptr;const char* assetStatus=nullptr;
  const char* wwiseStatus=nullptr;const char* kindName=nullptr;
  uint32_t event=0,source=0;float distance=0;bool external=false,disabled=false;
};
struct SourcePostEnv {
  virtual void Diagnostic(const SourcePostDiagnostic&) = 0; //actual2d2d430/2d2f1a0
  virtual bool ExternalPolicy(uint32_t event,EventPlayPolicy&) = 0; //2d2bc80, actual external metadata
  virtual bool Delay(const SourceDelayedEvent&) = 0; //3097bf0(actual9f6a5d0), copies40B, undefined padding excluded
  virtual const char* AssetLoadStatus(uint8_t) = 0; //295bbf0
  virtual const char* WwiseLoadStatus(uint8_t) = 0; //2d53ef0
  virtual bool DialogPlaying(uint32_t event) = 0; //2d426e0(actualc0dd150)
  virtual void RegisterDialog(uint32_t event,const char* name,bool playing) = 0; //2d430c0
  virtual void Callback(uint64_t callback,const std::byte* bank,uint32_t event,uint32_t source,
                        uint16_t instance,uint64_t user,uint32_t type,uint16_t data) = 0;
  virtual void Track(uint32_t source,const char* bank,const char* name,float distance,uint8_t flags) = 0; //2d396e0
  virtual bool Pause(uint32_t source,uint32_t event,const char* name,const char* context,
                     uint32_t flags,float time,uint16_t instance) = 0; //2d50640
};
//Complete2d51bf0: writes defined status/token only; actual source address feeds checked Wwise post.
void PostSourceEvent(SourceEventResult&,uint32_t source,const std::byte* bank,uint32_t event,
                     const char* eventName,const char* context,uint64_t callback,uint64_t user,
                     uint16_t instance,uint32_t flags,SourcePostContext&,SourcePostEnv&,
                     SourceInstanceEnv&,wwise::AudioEventPostEnv&,wwise::ExternalAudioCookieEnv&);
struct SourceActionContext {
  SourcePool& sources;SourceInstanceContext& instances;
  const std::byte*& eventLookup;const uint32_t& externalEvent; //actual9f740e8/9f6aae8
  std::span<const char* const> operationNames; //actual9f73fa0, Pausing/Resuming/Stopping
  uint8_t*& eventRegistry;wwise::AudioCommandState& commands;
};
struct SourceActionDiagnostic {
  uint32_t line;const char* context;const char* operation;const char* eventName;
  uint32_t value; //event at37a, source handle at385, Wwise status at3b2; line0 is notice
};
struct SourceActionEnv {
  virtual void Diagnostic(const SourceActionDiagnostic&) = 0; //actual2d2d430/2d2f1a0
};
//Complete2d50640: type0 pauses/type1 resumes/type2 stops; actual instance token/source address/registry required.
bool ControlSourceEvent(uint32_t source,uint32_t event,const char* eventName,const char* context,
                        uint32_t type,float seconds,uint16_t instance,SourceActionContext&,
                        SourceActionEnv&,wwise::AudioEventRegistryEnv&);
struct SourceInstanceCallbackContext { uint64_t*& callbackMask; }; //actual9f6a608,high-bit-first
struct SourceInstanceCallbackEnv {
  virtual uint16_t EncodeDuration(float) = 0; //canonical3079ae0 RNE half conversion, existing webmesh helper
  virtual void QueueCallback(const std::array<uint16_t,2>&) = 0; //3097bf0(actual9f6a620),exact4B borrowed until copied
  virtual void DialogCallback(uint32_t type,std::span<const uint8_t> payload) = 0; //2d42930(actualc0dd150)
};
bool IsSourceDialogCallback(uint32_t type); //complete2d42d00 enum gate, not a bitmask
//Complete2d52560: queue occupied instance callback index; no synchronous source/instance teardown.
void DispatchSourceInstanceCallback(uint32_t type,std::span<const uint8_t> payload,
                                    SourceInstanceCallbackContext&,SourceInstanceCallbackEnv&);

struct SourceCompletionRecord { std::array<uint8_t,8> bytes; }; //actual9f6a690,count9f6a69c,first matching index+0 cleared
struct SourceCallbackConsumerContext {
  SourcePostContext& post;
  SourceCompletionRecord*& completions;const uint32_t& completionCount;
};
struct SourceCallbackConsumerEnv {
  virtual const std::array<uint16_t,2>* PeekCallback() = 0; //3097930(actual9f6a620,4)
  virtual void ConsumeCallback() = 0; //3097b80(actual9f6a620,4); message copied before consumption
};
//Complete2d51090: completion/reload/duration handling; real queue+source/post/dialog services required.
void DrainSourceInstanceCallbacks(SourceCallbackConsumerContext&,SourceCallbackConsumerEnv&,SourcePostEnv&,
                                  SourceInstanceEnv&,wwise::AudioEventPostEnv&,wwise::ExternalAudioCookieEnv&);

struct SourceDelayedConsumerContext {
  SourcePostContext& post;wwise::SourceMessageQueue& queue; //actual9f6a5d0, initialized storage required
  uint32_t*& pauseEvents;uint32_t*& pauseSources;uint32_t& pauseCount;const uint32_t& pauseCapacity; //9f6a678/680/688/68c
  const char* emptyName; //native stable empty resource52fa863
};
const char* WwiseBankStatusName(uint8_t); //complete2d53ef0; also inlined at2d51566
//Complete2d51340: ready posts/error cleanup then drain; first still-loading request rotates once and returns.
void DrainSourceDelayedEvents(SourceDelayedConsumerContext&,SourcePostEnv&,SourceInstanceEnv&,
                              wwise::AudioEventPostEnv&,wwise::ExternalAudioCookieEnv&);

using ConduitSoundResponseRecord = std::span<std::byte,0x190>;
struct ConduitSoundResponseContext {
  const std::byte*& eventLookup; //actual9f740e8 runtime object, byte0==4, ID table30/count48/36B rows40
  std::span<const std::byte,64> identity; //actual initialized a019980, borrowed when actor has no root
};
struct ConduitSoundResponseEnv : ConduitAudioEnv {
  virtual uint64_t ActorKey(std::byte* actor) = 0; //28a5390; actual c0c4d20 actor-key table
  virtual bool HasPosition(std::span<const std::byte> field,uint32_t index) = 0; //30461a0(response+48,0)
  virtual const std::byte* ActorPosition(std::byte* actor) = 0; //378800, actual transform/TLS fallback
  virtual void SetActorPosition(std::byte* root,std::span<const std::byte,12>) = 0; //2cf6a30
  virtual uint32_t FindLocator(std::byte* component,uint32_t locator) = 0; //2d36dd0, actual source lifecycle
  virtual uint32_t AcquireLocator(std::byte* component,uint32_t locator,const char* name) = 0; //2d370d0
  virtual SourceRecord* Source(uint32_t handle) = 0; //checked FindPoolSource2d4c6e0, actual live allocation
  virtual void QueuePosition(uint32_t key,const std::array<float,4>& info) = 0; //3158560(c0de098,...)
  virtual const std::byte* ResolveEventBank(uint64_t identity) = 0; //3093c20 +actual9f6ae00/08 bank storage
  virtual SourceEventResult PostEvent(uint32_t source,uint64_t bank,uint32_t event,const char* eventName,
                                     const char* context,uint64_t callback,uint64_t user,
                                     uint16_t token,uint32_t flags) = 0; //2d51bf0
};
//Complete29cc9a0, after native Conduit selectors/overrides have populated the response.
void DispatchConduitSoundResponse(ConduitComponentRecord,std::span<const std::byte> sourceEvent,
                                 ConduitSoundResponseRecord,const char* context,
                                 ConduitSoundResponseContext&,ConduitSoundResponseEnv&);
struct SourceEventContext {
  SourceLocators& locators;
  uint16_t flags;
  int32_t& sharedSlot;  // component+18c, cleared to-1 when rejected source removal empties rows
  bool metadataReady;       // actual9f740e8 object exists and byte0==4
  std::array<float, 3> listenerPosition; // actualc0dbe3c
};
struct SourceEventEnv {
  virtual uint32_t ActorId() = 0; //29ba730
  virtual bool IsHero(uint32_t actor) = 0; //2ceb930
  virtual const SourceEventMetadata* FindEventMetadata(uint32_t event) = 0; //2d54400
  virtual SourceNpcEvent NpcVersion(int32_t index) = 0; //ready metadata's ID+row tables
  virtual void NpcUnavailable(uint32_t event, const char* initiator, bool missingRow) = 0;
  virtual const SourceEventAsset* ResolveEventAsset(uint64_t asset) = 0; //3093c20 +resolved asset table
  virtual uint32_t AcquireEventSource(uint32_t locator, const char* name) = 0; //2d360f0, updates context's same locator storage
  virtual const std::array<float, 3>* SourcePosition(uint32_t source) = 0; //2d4c6e0
  virtual void ClearSourceSwitches(uint32_t source) = 0; //2d38220
  virtual void DestroySource(uint32_t source) = 0; //2d4eff0
  virtual bool ControlEvent(uint32_t action, uint32_t source, uint32_t event, const char* eventName,
                            const char* initiator, float time, uint16_t token) = 0;
  virtual SourceEventResult PostEvent(uint32_t source, uint64_t metadata, uint32_t event, const char* eventName,
                                     const char* initiator, uint64_t callback, uint64_t user,
                                     uint16_t token, uint32_t flags) = 0; //2d51bf0
};
//2d37b10: actual Sound/Dialog type gate, NPC mapping, locator selection, actions, distance rejection and cleanup.
SourceEventResult DispatchSourceEvent(SourceEventContext&, const SourceSoundEvent&, uint64_t callback,
                                      uint64_t user, uint8_t postFlag, SourceEventEnv&);
}  // namespace msm2::audio

// Native SoundComponent event policy2d331e0; authored rows come from the loaded sound metadata.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>
#include "msm2/sound_source.h"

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
  virtual bool ControlEvent(uint32_t action, uint32_t source, uint32_t event, uint8_t& flag,
                            const char* initiator, float time, uint16_t token) = 0;
  virtual SourceEventResult PostEvent(uint32_t source, uint64_t metadata, uint32_t event, uint8_t& flag,
                                     const char* initiator, uint64_t callback, uint64_t user,
                                     uint16_t token, uint32_t flags) = 0; //2d51bf0
};
//2d37b10: actual Sound/Dialog type gate, NPC mapping, locator selection, actions, distance rejection and cleanup.
SourceEventResult DispatchSourceEvent(SourceEventContext&, const SourceSoundEvent&, uint64_t callback,
                                      uint64_t user, uint8_t postFlag, SourceEventEnv&);
}  // namespace msm2::audio

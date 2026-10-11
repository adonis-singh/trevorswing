// Shared parts of the SyncedAnimManager replays: the recorded manager images (hooks sam_solve, sam_update, ...: 'mgr'
// before and after one call, 0xcb0 bytes) run through the port, with the engine answering from what the recording
// holds. Pointers inside the images point into the game process; the port only moves them, except the owner entity
// (+0x10), which a replay substitutes with a zeroed entity record and puts back before comparing.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/synced_anim.h"
#include "recording.h"

namespace samreplay {

using namespace msm2;
using namespace msm2::syncanim;

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// The engine as the recording shows it for one call: the sync joint matrix lookup succeeds when the post image's cache
// moved to a new participant (and then holds the engine's answer); there are no anchor modifiers.
struct ReplayEnv : SyncedEnv {
  Mat4 joint = kIdentity;
  bool lookupOk = false;
  alignas(16) uint8_t graphOwner[0x440] = {};
  alignas(16) uint8_t component[0x100] = {};
  uint64_t engineCalls = 0;

  void* Resolve(const uint32_t*) override { return component; }
  uint32_t GraphHandle(void*, int) override { return 0; }
  const uint8_t* LookupOwner(uint32_t) override { return lookupOk ? graphOwner : nullptr; }
  uint32_t InstanceHandle(void*, uint32_t) override { return 0; }
  void SetGraphTag(void*, uint32_t, uint32_t) override {}
  Mat4 JointMatrix(const uint8_t*, const void*, float, uint32_t) override {
    ++engineCalls;
    return joint;
  }
  void SetSyncFlag(void*, uint32_t) override {}
  float LayerDuration(void*, int) override { return 0.0f; }
  float LayerRate(void*, int) override { return 1.0f; }
  void SetLayerTime(void*, float) override {}
  void SetComponentTag(void*, uint32_t, uint32_t) override {}
  void* ComponentFromList(const void*, uint32_t) override { return nullptr; }
  void* ComponentFromTable(const void*, uint32_t) override { return nullptr; }
  bool QueryTag(void*, uint32_t) override { return false; }
  Mat4 ActorMatrix(const uint8_t*) override { return kIdentity; }
  bool PlatformQuery(Vec3*) override { return false; }
  Vec3 PlatformPoint(void*, const Vec3& p) override { return p; }
  Vec3 PlatformDir(void*, const Vec3&, const Vec3& d) override { return d; }
  float ConfigRange(const uint8_t*, const uint8_t*, uint32_t) override { return -1.0f; }
  void RootDelta(void*, uint8_t*, float, float) override {}
  const uint8_t* CurrentInstance(void*, uint32_t) override { return nullptr; }
  void SetClipRate(void*, float) override {}
  void ReleaseGraph(void*, uint8_t) override {}
  const uint8_t* Entity(const uint32_t*) override { return nullptr; }
  float LayerTime(void*, int) override { return 0.0f; }
  EventList ConfigBegin(const uint8_t*, const uint8_t*, float) override { return {}; }
  uint32_t EventsOfType(const uint8_t*, const uint8_t**, const uint8_t*, float, uint32_t) override { return 0; }
  const uint8_t* EventBegin(EventClass, const uint8_t*) override { return nullptr; }
  void EventEnd(EventClass, const uint8_t*) override {}
  void SamplePose(const uint8_t*, float, uint8_t*) override {}
  uint8_t* AppendEntry(void*) override { return nullptr; }
  void OrientationHints(SyncedAnimManager&) override {}
  float StateDt(const SyncedAnimManager&) override { return 0.0f; }
  Vec3 ActorPosition(const SyncedAnimManager&) override { return {}; }
  void* ComponentFromListB(const void*, uint32_t) override { return nullptr; }
  bool Faa950(void*, float*) override { return false; }
  float E28a5370(const uint8_t*) override { return 0.0f; }
  Vec3 Afa230(void*, float, const Vec3& in) override { return in; }
  Vec3 E9d9a60(void*) override { return {}; }
  void* E3f6410() override { return nullptr; }
  void* E3675360() override { return nullptr; }
  void* E3675a90(void*, void*) override { return nullptr; }
  const uint8_t* E3f68c0() override { return nullptr; }
  const uint8_t* E3f5ba0() override { return nullptr; }
  bool E3674f80(void*, uint32_t) override { return false; }
  Vec3 E8a2e70(void*) override { return {}; }
  uint64_t E354cbb0(void*) override { return 0; }
  Vec3 E3f8490(const Vec3&, const Vec3&, uint64_t, uint32_t) override { return {}; }
  const uint8_t* GuestEntry(const void*, uint32_t) override { return nullptr; }
  void LocationJoint(uint8_t*, const uint8_t*, uint32_t) override {}
  void AddHandler(uint32_t, uint32_t, uint32_t) override {}
  bool EventIgnored(const uint8_t*) override { return false; }
  void IterBegin(const void*, ComponentIter* it, uint32_t) override { *it = {}; }
  void IterNext(ComponentIter*) override {}
  void ModifierInit(void*, const SyncedAnimManager*, const Mat4*, void*) override {}
  const Mat4* ModifierSolve(void*, float, const SyncedAnimManager*, const Mat4*, void*) override { return nullptr; }
};

// A copy of a recorded image the port can run on: aligned, with the owner pointer replaced.
struct Image {
  alignas(16) uint8_t bytes[0xcb0];
  alignas(16) uint8_t owner[0x100] = {};
  uint64_t recordedOwner = 0;
  explicit Image(std::span<const uint8_t> src) {
    std::memcpy(bytes, src.data(), sizeof bytes);
    std::memcpy(&recordedOwner, bytes + 0x10, 8);
    const uint8_t* o = owner;
    std::memcpy(bytes + 0x10, &o, 8);
  }
  SyncedAnimManager& m() { return *reinterpret_cast<SyncedAnimManager*>(bytes); }
  // The bytes with the recorded owner pointer back, for comparing with the recorded post image.
  std::vector<uint8_t> result() const {
    std::vector<uint8_t> r(bytes, bytes + sizeof bytes);
    std::memcpy(r.data() + 0x10, &recordedOwner, 8);
    return r;
  }
};

}  // namespace samreplay

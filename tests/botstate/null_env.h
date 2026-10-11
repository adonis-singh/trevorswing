// A WallEnterEnv whose every answer is "nothing there" (null, false, zero) and that counts the calls it was not given an answer for: the base of the replays, which override what their take recorded.
#pragma once
#include "msm2/wall_stuck.h"

namespace botstate_test {
struct NullEnv : msm2::botstate::WallEnterEnv {
  using Vec3 = msm2::Vec3;
  using NotifyBlock = msm2::botstate::NotifyBlock;
  using BusPost = msm2::botstate::BusPost;
  using WarpArgs = msm2::botstate::WarpArgs;
  int unanswered = 0;
  alignas(16) uint8_t scratchEvent[0x200] = {};

  const uint8_t* ResolveEntity(const uint64_t*) override { return ++unanswered, nullptr; }
  const uint8_t* ResolveActor32(const uint32_t*) override { return ++unanswered, nullptr; }
  void* AnimGraph() override { static uint8_t graph[0x200]; return graph; }
  void AnimGraphRequest(void*, uint32_t, uint32_t, float, uint64_t) override { ++unanswered; }
  void AnimGraphBlend(void*, float, uint32_t) override { ++unanswered; }
  void WarpQuery(void*, Vec3*, Vec3*, uint64_t, const WarpArgs&) override { ++unanswered; }
  float WarpTime(void*, uint32_t) override { return ++unanswered, 0.0f; }
  bool WarpDone(void*, float, uint32_t) override { return ++unanswered, false; }
  void MoveBody(const Vec3*, const Vec3*, const Vec3*, float) override { ++unanswered; }
  bool ReleaseClip(uint32_t, uint32_t, float) override { return ++unanswered, true; }
  void* Mover() override { static uint8_t mover[16]; return mover; }
  const uint32_t* HandleOf(const void*, void*) override { static uint32_t handle; return &handle; }
  uint8_t* PostBus(const BusPost&) override { return scratchEvent; }
  void* EventBuilder() override { return ++unanswered, nullptr; }
  void FillContactEvent(void*, uint8_t*, const Vec3*, const Vec3*, const Vec3*, uint32_t) override { ++unanswered; }
  void SetTracked(uint8_t* variable, uint8_t value) override { variable[0] = value; }
  const uint8_t* Component(const uint32_t*) override { return nullptr; }
  const uint8_t* CollResult(const uint8_t*) override { return ++unanswered, nullptr; }
  bool CollValid(const uint8_t*) override { return ++unanswered, false; }
  const Vec3* CollHitPosition(const uint8_t*, uint32_t) override { return ++unanswered, nullptr; }
  const uint32_t* CollHitId(const uint8_t*, uint32_t) override { return ++unanswered, nullptr; }
  int32_t CollHitCount(const uint8_t*) override { return ++unanswered, 0; }
  const uint8_t* CollHitActor(const uint8_t*, uint32_t) override { return ++unanswered, nullptr; }
  const uint8_t* ComponentByTable(const uint8_t*, uint64_t) override { return nullptr; }
  const uint8_t* ComponentByList(const uint8_t*, uint64_t) override { return nullptr; }
  void FilterInit(uint8_t*, uint32_t) override { ++unanswered; }
  uint64_t FilterGroupOf(const uint8_t*) override { return ++unanswered, 0; }
  void FilterAddGroup(uint8_t*, uint64_t) override { ++unanswered; }
  void FilterIgnoreActor(uint8_t*, const uint8_t*) override { ++unanswered; }
  void FilterSetMode(uint8_t*, uint32_t) override { ++unanswered; }
  void FilterIgnoreHandle(uint8_t*, uint32_t) override { ++unanswered; }
  void FilterRelease(uint8_t*) override { ++unanswered; }
  const uint8_t* CastRay(uint8_t*, const uint8_t*, const Vec3*, float, uint8_t, const char*) override { return ++unanswered, nullptr; }
  const uint8_t* CastSweep(uint8_t*, const uint8_t*, const Vec3*, const Vec3*, float, uint8_t, const char*) override { return ++unanswered, nullptr; }
  const msm2::Mat4* AnimJointMatrix(const uint8_t*, uint8_t*, uint32_t) override { return ++unanswered, nullptr; }
  uint8_t* CreateWebPatch(uint32_t, uint32_t, const float*, const Vec3*, uint32_t, uint32_t, uint32_t, uint8_t) override { return ++unanswered, nullptr; }
  void AttachObject(const uint8_t*, bool, uint32_t) override { ++unanswered; }
  void Vf29bd730(uint32_t*) override { ++unanswered; }
  void LeaveState(msm2::botstate::WallStuck*) override { ++unanswered; }
  void BaseOnLeave(uint64_t, uint64_t) override {}
  const void* PositionSource(const uint8_t*) override { return nullptr; }
  const Vec3* PositionOf(const void*, Vec3* buffer, const Vec3*, Vec3*) override { *buffer = {}; return buffer; }
  void BaseOnEnter(const uint8_t*) override {}
  const uint8_t* JointRecord(const uint8_t*, int32_t) override { return nullptr; }
  const void* ComponentVf48(const uint8_t*) override { return nullptr; }
  bool IsA(const void*, uint64_t) override { return false; }
  uint32_t HitReactQuery(const uint8_t*) override { return 0; }
  void HitReactSet(const uint8_t*, uint32_t, uint8_t) override {}
  void HitReactDirection(const uint8_t*, const Vec3*, uint32_t) override {}
  void GraphSetTag(void*, uint32_t, uint32_t) override {}
  uint32_t GraphTag(const uint8_t*, uint32_t) override { return ++unanswered, 0; }
  const uint32_t* GraphClipKey(void*, void*, uint32_t, uint8_t) override { static uint32_t key; return &key; }
  const uint8_t* RegistryLookup(uint64_t, uint32_t) override { return nullptr; }
  const uint8_t* ConfigFind(const uint8_t*, const uint8_t*, uint32_t) override { return nullptr; }
  float OffsetEvent(const uint8_t*) override { return ++unanswered, 0.0f; }
  const Vec3* MoverPosition(uint8_t*, Vec3* buffer, uint8_t) override { *buffer = {}; return buffer; }
  uint8_t* AllocEvent(uint64_t, const uint32_t*) override { return scratchEvent; }
  void EventSetField(uint8_t*, uint32_t, const uint8_t*, uint32_t) override {}
  void EventCustomCause(uint8_t*) override {}
  void EventAddOriginalCause(uint8_t*, uint32_t) override {}
  const Vec3* BodyAnchor() override { static Vec3 anchor{}; return &anchor; }
  void NotifyOwnerSlot(const uint8_t*, uint32_t) override {}
  const uint8_t* OwnerSlotQuery(const uint8_t*, uint32_t) override { return nullptr; }
  uint64_t ReadGlobal(uint64_t) override { return 0; }
  void NotifyMoverA(void*, uint64_t, const NotifyBlock&, uint32_t) override {}
  void NotifyMoverB(void*, uint64_t, const NotifyBlock&, uint32_t) override {}
  void NotifyMoverC(void*, uint64_t, const NotifyBlock&, const uint32_t*, uint32_t) override {}
  void Vf3387bd0(uint64_t, uint32_t) override {}
  float ConfigFloat(const uint8_t*, uint32_t, uint32_t) override { return ++unanswered, 0.0f; }
  void HandleGet(void*, uint32_t* out) override { *out = 0; }
};
}  // namespace botstate_test

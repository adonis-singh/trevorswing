// RopeManager::UpdateEndCone 0xab39a0, its frame/length helper 0xab3520 and hit/filter helpers
// 0xaaddb0 / 0xab30f0. Model joints and collision service are supplied by the runtime.
#pragma once
#include "msm2/webline.h"

namespace msm2::webline {

inline constexpr uint32_t ConeBaseJoint = 0x5a9bd765, ConeTipJoint = 0x0b11bab9;
// Model leg hash table at exe+0x9939dd0, in the order of the four leg rays.
inline constexpr uint32_t ConeLegJoints[4] = {0xb3c90897, 0x0a4e820a, 0x5ed973bb, 0x7d25d4b2};

struct ConeHit {
  uint32_t entity = 0, reference = 0, shape = 0;
  int32_t joint = -1;
  Vec3 point{}, normal{}, local{};
  bool excluded = false;  // entity has component type exe+0xad6ec60 (mode 2 skips it)
};

struct ConeQuery {
  uint32_t entities[3]{};  // 0x2bd6bc0 entity list, in insertion order
  uint8_t count = 0;
  bool flag1 = false;  // query +0x14 bit 0; mode 1 with a resolving far entity
  bool enabled = true;  // query +8; false when rope flags bit 4
  bool mask8 = false;  // 0x2bce250(query, 8), mode 2
};

struct ConeCalls {
  virtual const RopeConfig& Config(uint64_t cfg) = 0;
  virtual Vec3 FarEnd(const Rope& r) = 0;  // 0xaad4c0 (the rope runtime)
  virtual bool Model(uint32_t splat) = 0;  // 0x2cf61a0
  virtual const Mat4& ModelFrame(uint32_t splat) = 0;
  virtual uint32_t ModelFlags(uint32_t splat) = 0;  // model +0x5c
  virtual Mat4 Joint(uint32_t splat, uint32_t hash) = 0;  // 0x2b15dc0, model-space matrix
  virtual void JointFrame(uint32_t splat, uint32_t hash, const Mat4& world) = 0;  // 0x2b1aaa0
  virtual void Place(uint32_t splat, const Mat4& world) = 0;  // 0x2cf66b0, retains model scales
  virtual void Move(uint32_t splat, const Vec3& p) = 0;  // 0x2cf6a30
  virtual void Freeze(uint32_t splat) = 0;  // 0x2cf5b80
  virtual void Submit(uint32_t splat) = 0;  // 0x292c210 -> 0x2cf6450 (bounds/pose publication)
  virtual uint32_t Owner(const RopeManager& m) = 0;  // manager +0x10 entity slot
  virtual bool Entity(uint32_t handle) = 0;  // 0x28a8970 != 0 (a slot, even without an object)
  virtual Mat4 EntityFrame(uint32_t handle) = 0;  // 0x60df50 or identity without the object
  virtual Vec3 EntityForward(uint32_t handle) = 0;  // object row 2 divided by +0x78, or (0,0,1)
  // Joint * object frame: false without a kind-0 object or when the joint is out of bounds.
  virtual bool EntityJoint(uint32_t handle, int32_t joint, Mat4* world) = 0;
  virtual void Retain(RopeManager& m, uint32_t entity) = 0;  // 0x28a7af0(manager+0x60, &entity, 1)
  virtual bool Ready(uint32_t query) = 0;  // 0x2beead0
  virtual uint64_t Result(uint32_t* query) = 0;  // 0x2beea10, consumes the handle
  virtual int32_t HitCount(uint64_t result) = 0;
  // index -1 is read by the original normal getter on a non-null result with no selected hit.
  virtual ConeHit Hit(uint64_t result, int32_t index) = 0;
  virtual uint32_t Sweep(const ConeQuery& q, const Vec3& a, const Vec3& b, float radius) = 0;
  virtual uint32_t Ray(const ConeQuery& q, const Vec3& a, const Vec3& b) = 0;
  // A hit entity's joint (a collision result's joint index) as a model matrix: 0x2b15e60(object, &m, 0x2afca60(object
  // +0x80, joint)) on the entity's kind-0 object (0xaaea70).
  virtual Mat4 HitJoint(uint32_t entity, int32_t joint) = 0;
  virtual uint32_t Random() = 0;  // shared Xorshift128 0x307ec20
  // 0xae47a594 impact message(s), with spread, far entity and hit shape; 0x480fa649 for a far entity.
  virtual void Impact(const RopeManager& m, const Rope& r, const Mat4& frame) = 0;
};

ConeQuery EndConeQuery(const RopeManager& m, const Rope& r, ConeCalls& c);
int32_t EndConeHit(const Rope& r, uint64_t result, ConeCalls& c);
// 0x99edb0: normalize each basis row to its requested scale (a degenerate row becomes (scale,0,0)),
// preserving translation and homogeneous words.
Mat4 EndConeScale(const Mat4& frame, const Vec3& scale);
// 0x2b1aaa0: right-multiply this joint and its contiguous descendants by the world-frame delta.
// joint points at the selected matrix in the model's joint array, followed by descendants matrices.
void EndConeJointFrame(Mat4* joint, uint16_t descendants, const Mat4& model, const Mat4& world);
void EndConeFrame(const RopeManager& m, Rope& r, ConeCalls& c);  // 0xab3520
void UpdateEndCone(RopeManager& m, Rope& r, ConeCalls& c);  // 0xab39a0 (dt is unused)
// 0xaaea70 up to its rope update 0xaafef0 (port/webline/manager.cpp): a kind-7 rope (HeroRopeAttachEvent) not released
// and not yet captured (splat state 0 / 1) aims its far end at the slot's web end (manager +0x414, the igLoc_*_webEnd
// locator) and casts a ray from the slot's web start to half a metre past it; a hit (EndConeHit, not an entity with
// the target component) captures the far end there (splat state 3, the cone's), on the hit entity when there is one.
void TrackEventRope(RopeManager& m, Rope& r, RopeCalls& c, ConeCalls& cc);

}  // namespace msm2::webline

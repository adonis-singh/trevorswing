// MSM2 WallCrawlCustomIKTargets (ClassInfo 0xb21da10, 0x858 bytes, vtable 0x5427428, base CustomIKChainTargets
// 0x541b310): the wall crawl's hand and foot targets. Each frame (batch 0x101fd00) it casts a ray per limb along the
// hero's up through the limb's locator (four looking ahead along the move while the crawl moves, from the playing
// clip's future pose), keeps the highest wall contact per limb, springs per-limb and mean heights above the hero's
// plane, and tilts and lifts the hero's matrix onto the wall (the body fit, undone by vf11 after the pose). The chain
// target component asks it for each chain's target (vf10): the locator raised to its limb's spring height, kept
// within a band around the body offset. RE notes: docs/re/abilities/wall-crawl.md "IK".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/coll.h"
#include "msm2/math.h"

namespace msm2::wallcrawl {

// Chains in activation order (0x101f410): legs, arms, then five chains of other rigs.
constexpr uint32_t kIkTargetChains[9] = {0x6c8e2082, 0x96811de1, 0xbb15a07f, 0xa8a6e397, 0x0b11bab9,
                                         0xd3491188, 0x54ab3147, 0x33e832a0, 0x311d089a};
constexpr uint32_t kLeftArm = 0xbb15a07f, kRightArm = 0xa8a6e397;

struct IkTargetChain {
  uint32_t hash;
  uint8_t flags;  // bit 0 look ahead (four rays), bit 1 meshes up to 3000 triangles (else 350), bit 2 wide band,
                  // bits 2-3 mesh contact within 0.8 m (else 1.2)
  uint8_t pad[3];
};

// One limb's wall contact (0x30 bytes at +0x5c0).
struct IkContact {
  Vec3 pos;        // +0x00
  Vec3 normal;     // +0x0c
  uint32_t body;   // +0x18 the hit's collidable (0x2bf1a00)
  uint32_t f1c;
  uint64_t stamp;  // +0x20 game clock (.data 0xc10e6e0) when taken; -1.0 (double) after activation
  uint8_t flags;   // +0x28 bit 0 valid, bit 1 on the hit entity's mesh
  uint8_t pad29[7];
};
static_assert(sizeof(IkContact) == 0x30);

struct IkTargets {
  uint8_t pad0[0x10];
  void* owner;                 // +0x10
  float timeScale;             // +0x18
  uint8_t pad1c[9];
  uint8_t compFlags;           // +0x25 bit 0 enabled, bit 1 suspended
  uint8_t pad26[0x22];
  IkTargetChain chains[9];     // +0x48
  uint32_t rays[9][4];         // +0x90 per chain and look-ahead step
  uint32_t handRays[2][4];     // +0x120 left / right hand, rays stepped back along the hero's forward
  Mat4 model[9];               // +0x140 the limb's locator (or joint), model space
  Mat4 world[9];               // +0x380 world
  IkContact contacts[9];       // +0x5c0
  Mat4 held;                   // +0x770 the hero's matrix before the body fit
  Mat3 tilt;                   // +0x7b0 body fit rotation
  Vec3 handOffset[2];          // +0x7d4 left / right hand contact offset in the hero's plane, sprung
  float handVel[2];            // +0x7ec
  float height[9];             // +0x7f4 limb heights above the hero's plane, sprung
  float heightVel[9];          // +0x818
  float meanHeight;            // +0x83c
  float meanHeightVel;         // +0x840
  float bodyOffset;            // +0x844 the hero lifted along his up
  float bodyOffsetVel;         // +0x848
  float bodyAngle;             // +0x84c the hero tilted about his side axis
  float bodyAngleVel;          // +0x850
  uint8_t state;               // +0x854 bit 0 body fit applied (held kept), bit 1 hold (no look-ahead, springs fast)
  uint8_t pad855[3];
};
static_assert(offsetof(IkTargets, chains) == 0x48 && offsetof(IkTargets, rays) == 0x90 &&
              offsetof(IkTargets, model) == 0x140 && offsetof(IkTargets, contacts) == 0x5c0 &&
              offsetof(IkTargets, held) == 0x770 && offsetof(IkTargets, handOffset) == 0x7d4 &&
              offsetof(IkTargets, height) == 0x7f4 && offsetof(IkTargets, meanHeight) == 0x83c &&
              offsetof(IkTargets, state) == 0x854 && sizeof(IkTargets) == 0x858);

struct IkTargetsWorld {
  virtual const Mat4* Actor() = 0;  // [owner]: the hero's transform, null without
  virtual bool ActorHidden() = 0;   // its +0x5f
  virtual void SetActor(const Mat4& m) = 0;  // 0x2cf66b0([owner], &m, [owner] +0x70)
  virtual bool Restricted() = 0;    // 0x14541f0(owner): 0x1454640(owner, 0x1450920) != 0
  // MoverStandard 0xc22b320: velocity vf+0x80(&v, 1) and up vf+0x88; false without the mover.
  virtual bool Mover(Vec3* vel, Vec3* up) = 0;
  // The hero's skeleton: locator 0x2b16f60 / Anim_JointMatrix 0x2b15fe0, joint 0x2b16f20 / 0x2b15dc0, model space.
  virtual bool HasLocator(uint32_t hash) = 0;
  virtual bool HasJoint(uint32_t hash) = 0;
  virtual Mat4 Locator(uint32_t hash) = 0;
  virtual Mat4 Joint(uint32_t hash) = 0;
  // AnimControllerComponent 0xba9e3a0's layer-0 instance (Handle_Get 0x28d2480, 0x28b6720): phase +0x3f4, length
  // +0x400, looping (+4 bit 2); false without one. Its locator 0x28da620 / joint 0x28da300 at instance time t.
  virtual bool Clip(float* phase, float* length, bool* loops) = 0;
  virtual Mat4 ClipLocator(uint32_t hash, float t) = 0;
  virtual Mat4 ClipJoint(uint32_t hash, float t) = 0;
  virtual uint64_t Clock() = 0;  // .data 0xc10e6e0
  // Coll_IssueRay 0x2c006d0 with the component's request (0x2bcdf60, mask | 9, layers 0x2bce000(2, 1), the hero
  // excluded): the handle.
  virtual uint32_t Ray(const Vec3& from, const Vec3& to) = 0;
  // Coll_GetResult 0x2beea10(handle): the finished query's hit 0, null without; sets *handle to 0xffff.
  virtual const coll::Hit* Result(uint32_t* handle) = 0;
  // The hit's entity (0x2bf19a0, shown): its mesh's triangle count (records +0x98 of its model's mesh list, each u32
  // / 3); false without.
  virtual bool HitMesh(const coll::Hit& hit, uint32_t* triangles) = 0;
  // 0x2afd370 on that mesh: the point and normal nearest the ray from `from` along `dir`; false without one.
  virtual bool MeshPoint(const coll::Hit& hit, const Vec3& from, const Vec3& dir, Vec3* point, Vec3* normal) = 0;
  // MovingSurfaceRider 0xc22cdf0 with an entity (0x28a8970(+0x88)): its point transform 0x3533c10 and direction
  // transform 0x3533ae0 (at Driver_ActorPosition 0x29ba760).
  virtual bool Platform() = 0;
  virtual Vec3 PlatformPoint(const Vec3& p) = 0;
  virtual Vec3 PlatformDir(const Vec3& d) = 0;
};

// 0x101fde0 (constructor 0x1020050): every ray handle 0xffff, every contact's body and flags 0.
void IkTargetsConstruct(IkTargets& t);
// vf0 0x101f410 (after CustomIKChainTargets vf0 0x325d2e0): the nine chains and flags (legs 7, arms 0xb, the rest
// 2 / 3), springs and hand offsets 0, held = the hero's matrix (identity without), tilt identity, state bits 0 and 1
// clear, contacts invalid with stamp -1.0, handles 0xffff.
void IkTargetsActivate(IkTargets& t, IkTargetsWorld& w);
// 0x10201a0: the body offset (+0x844), the crawl's transition requests' +0x50.
float IkTargetsOffset(const IkTargets& t);
// 0x10201b0(v): mean, body offset and every limb height snap to v, their velocities 0.
void IkTargetsSnap(IkTargets& t, float v);
// 0x1020210(on): state bit 1 (hold).
void IkTargetsHold(IkTargets& t, bool on);
// vf10 0x101f650(hash, &target): false for a hash not among the chains. With a valid contact the target turns by the
// rotation from the hero's up to the held (fit-free) up, and its position moves along the held up to its height
// above the hero plus the limb height (clamped to the body offset +- a band from 0.2 m down to 0.05 m or 0 as the
// locator's distance from the root rises), plus the hand offset for the arms.
bool IkTargetsProvide(IkTargets& t, uint32_t hash, Mat4* target, IkTargetsWorld& w);
// vf11 0x101fc80: with state bit 0, the hero's matrix back to held; bit 0 cleared.
void IkTargetsRestore(IkTargets& t, IkTargetsWorld& w);
// 0x1020ce0 (UpdatePositionHistory): per chain until the first the skeleton lacks, the locator (else joint) into
// model[] / world[] (x and z from the clip at time 0 while holding), then the rays: last frame's results taken, new
// rays issued along the hero's up from 0.5 m above his plane (to 1.5 m below for a limb on the plane), at the locator now and, for look-ahead chains while not
// holding, at 1-3 frames of the hero's planar velocity ahead from the clip's future pose. Hands without a hit at step
// 0 try four rays stepped back 0.08 m along the forward. The highest hit becomes the contact. Platform moves last.
void IkTargetsProbe(IkTargets& t, float dt, IkTargetsWorld& w);
// 0x1020230: limb heights sprung toward the contacts' heights above the hero plane (rates rising with the hero's
// planar speed, 0.5 to 3.5 m/s), the hands' in-plane offsets, the mean height; then (.data 0x99e6ee0, 1) unless
// state bit 0, the body fit: the slope of the contact heights over their forward distances tilts the hero about his
// side axis (-8 to 15 degrees, sprung), the hero rises to the mean contact height (not above 0 when Restricted), held
// = the matrix before, state bit 0 set.
void IkTargetsFit(IkTargets& t, float dt, IkTargetsWorld& w);
// Batch 0x101fd00: components enabled (+0x25 bit 0) and not suspended (bit 1) run IkTargetsProbe and IkTargetsFit with
// dt times +0x18.
void IkTargetsFrame(IkTargets& t, float dt, IkTargetsWorld& w);

}  // namespace msm2::wallcrawl

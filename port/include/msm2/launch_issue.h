// HeroPerchTargeting sweep issue and the per-frame resolve tail (docs/re/pointlaunch.md section 6).
// 0x10c0f70 IssueZipToPerchCollision with its helpers 0x10bf850, 0x10c1e40, 0x1457130, 0x1457440/0x1457590,
// 0x14578a0, 0x1458040, 0xf97c90; the sweep origin 0x1457040; the target change update 0x10c5520 and the
// batch update tail of 0x10be6c0 / 0x10c59e0; the targeting setup 0x10c5a60.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_gather.h"
#include "msm2/launch_select.h"

namespace msm2::launch {

static_assert(offsetof(PerchRecord, SweepCount) == 0xac && offsetof(PerchTargeting, LastTargetId) == 0xfa0 &&
              offsetof(PerchTargeting, PriorityPosted) == 0xfa8 && offsetof(PerchTargeting, AltBuilder) == 0xfb8 &&
              offsetof(TargetingView, Normal) == 0x1c0 && offsetof(TargetingView, F1e1) == 0x1e1 &&
              offsetof(TargetingView, F1e3) == 0x1e3);

// Component ClassInfos looked up on the record entity.
enum : uint32_t {
  kClassCustomPointLaunch = 0xb1f88f0,
  kClassLedgePathCylinderCrawl = 0xb1f8d50,
  kClassBendableLine = 0xae9d900,
};

// [entity+0] as read by the CustomPointLaunch point 0xf97c90 (first 0x60 bytes).
struct LaunchShape {
  float M[4][4];  // rows right, up, forward, position
  uint8_t pad40[0x14];
  float Offset54;  // +0x54 along -up
  float Radius58;  // +0x58 along the facing side of forward (+ 0.4)
  uint8_t pad5c[3];
  uint8_t Type;  // +0x5f, 2: has the transform
};
static_assert(sizeof(LaunchShape) == 0x60 && offsetof(LaunchShape, Offset54) == 0x54 &&
              offsetof(LaunchShape, Type) == 0x5f);

// World queries and collision requests of the issue, in call order. Handles are the collision query
// handles stored in the record (released by the resolve, Coll_GetResult).
struct IssueQueries {
  virtual uint64_t Entity(uint32_t id) = 0;                       // 0x28a8970, 0 = none
  virtual uint64_t Component(uint64_t entity, uint32_t cls) = 0;  // Actor_FindComponent, 0 = none
  virtual uint64_t CustomLaunchIgnore(uint64_t cpl) = 0;          // 0xf981d0: object excluded from the sweeps
  virtual bool CustomLaunchActive(uint64_t cpl) = 0;              // 0xf98540: cpl+0xb8 != 0
  virtual uint64_t CustomLaunchEntity(uint64_t cpl) = 0;          // 0xf98190, 0 = none
  // [entity], null = none. 0xf97c90 finds the same shape again through the entity id.
  virtual const LaunchShape* Shape(uint64_t entity) = 0;
  virtual void Ignore(uint64_t obj) = 0;                          // 0x2bd6bc0(request, obj)
  virtual void Unignore(uint64_t obj) = 0;                        // 0x2bd7300(request, obj)
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;  // Coll_IssueSweep 0x2c00900
  virtual uint32_t Ray(const Vec3& from, const Vec3& to) = 0;                  // Coll_IssueRay 0x2c006d0
};

// 0x1457040: origin of the sweeps. k: the issue driver passes 0.55 when view F1e3 or F1e4, else -1.
Vec3 SweepOrigin(const TargetingView& v, float k);
// The driver's choice of k (0x10be550 / 0x10c5900) applied to SweepOrigin.
Vec3 IssueOrigin(const TargetingView& v);
// 0x1458040: a moved toward b by min(0.4 |b - a|, 0.404); flags bit 0: direction in XZ only; bit 1: a when
// a.y < b.y.
Vec3 StepToward(const Vec3& a, const Vec3& b, uint32_t flags);
// 0x10bf850: aim sample between the origin o and the target p.
Vec3 AimSample(const Vec3& o, const Vec3& p, float s, float c);
// 0x10c1e40: v pushed along the ledge normal n when p is more than 30 degrees above o.
Vec3 LiftSample(const Vec3& o, const Vec3& p, const Vec3& n, const Vec3& v);
// 0xf97c90 with a shape of type 2 and a direction d: CustomPointLaunch point q and the side n of forward
// facing d.
void CustomLaunchPoint(const LaunchShape& s, const Vec3& d, Vec3* q, Vec3* n);

// 0x1457590 (0x1457440 is radius 0.4): sweep from a (StepToward(a, b, 3) when step) to b; required: flag 4.
void IssueSweepTest(PerchRecord& r, const Vec3& a, const Vec3& b, float radius, bool step, bool required,
                    IssueQueries& q);
// 0x1457130 IssueDirectTestRadius: vertical sweep above p.
void IssueDirectTest(PerchRecord& r, const Vec3& p, float radius, IssueQueries& q);
// 0x14578a0 IssueSandTest: ray 0.35 down onto p, flag 8.
void IssueSandTest(PerchRecord& r, const Vec3& p, IssueQueries& q);
// 0x1457670 IssueOverTest: A = h above the target, min(|d|xz / 2, 2) short of it toward the origin o; sweeps
// StepToward(o, A, flags) -> A and A -> h above the target, radius 0.4.
void IssueOverTest(PerchRecord& r, const Vec3& o, float h, uint32_t flags, IssueQueries& q);

// 0x10c0f70: sweeps for the first min(Count, 8) ranked records in acquire range; IssueFrame = frame.
void IssueSweeps(PerchTargeting& t, const TargetingView& v, const Vec3& origin, uint32_t frame, IssueQueries& q);

// Messages of the target change update: 0x2a3eea0(0xbb51c20, hash, owner, ...), with the u32 written at
// message +0x138 and n13c bytes of a13c written at +0x13c.
struct ChangeQueries {
  virtual bool Entity(uint32_t id) = 0;  // 0x28a8970 != null
  virtual void Post(uint32_t hash, uint32_t a138, uint32_t a13c, uint32_t n13c) = 0;
};

// 0x10c5520: target age, last target id, target change messages; break limits while the target is young.
void UpdateTargetChange(PerchTargeting& t, float dt, ChangeQueries& q);

// ZipToPerchTargetingRangeData (0x107d590 result, first 0x24 bytes).
struct PerchRangeData {
  uint8_t pad00[0xc];
  float RangeInner, RangeOuter, RangeBreak;                          // +0x0c
  float PriorityRangeInner, PriorityRangeOuter, PriorityRangeBreak;  // +0x18
};
// ZipToPerchTargetingAngleData (0x107d480 result, first 0x48 bytes).
struct PerchAngleData {
  uint8_t pad00[0xc];
  float PriorityFalloffValue, PriorityFalloffAngle;  // +0x0c
  float Horz[3];                                     // +0x14 inner, outer, break
  float Up[3];                                       // +0x20
  float Down[3];                                     // +0x2c
  float BreakTime;                                   // +0x38
  float OverrideAngle;                               // +0x3c
  float HorzOverride, DownOverride;  // +0x40 how much of OverrideScale - 1 widens Horz / Down
};
static_assert(sizeof(PerchRangeData) == 0x24 && sizeof(PerchAngleData) == 0x48);

static_assert(offsetof(PerchTargeting, TargetingConfig) == 0x58 && offsetof(PerchTargeting, LockDelay) == 0xf98 &&
              offsetof(PerchTargeting, LockReady) == 0xf9d && offsetof(TargetingView, OverrideAngle) == 0xf0 &&
              offsetof(TargetingView, LockHold) == 0x1eb);

// World queries of the targeting setup, in call order.
struct SetupQueries {
  virtual uint64_t Config() = 0;      // 0x107e2d0([[T+0x48]+0x80])
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760(T)
  virtual const PerchRangeData& RangeData(const Vec3& pos, uint32_t mode) = 0;  // 0x107d590
  virtual const PerchAngleData& AngleData(const Vec3& pos, uint32_t mode) = 0;  // 0x107d480
  virtual bool OnlyFlag22() = 0;     // 0xfa5000: u32 [0xb2159f0] != 0
  virtual Vec3 Velocity() = 0;       // [[T+0x48]+0xf8] vf16 (MoverStandard GetVelocity, excludePlatform 0)
  virtual bool Entity(uint32_t id) = 0;  // 0x28a8970 != null
  virtual void HunterRange(float r) = 0;  // 0xfa2420([[T+0x48]+0x270], r, 1); no call without a hunter
};

// 0x10c5a60: per-frame targeting setup before the gather: configs, AltBuilder, the limits +0xf30..+0xf84
// from the range / angle data of mode 1 (default), 2 (alternate builder) or 3, the view cull values, the
// lock timers +0xf90..+0xf9d, and the LedgePathHunter range.
void SetupTargeting(PerchTargeting& t, const TargetingView& v, float dt, SetupQueries& q);

// ZipToPerchMarkup component (ClassInfo 0xae9eb10, first 0x78 bytes): a LedgePath point the view targets
// directly when inside its range and angle.
struct ZipToPerchMarkup {
  uint8_t pad00[0x10];
  uint64_t Owner;     // +0x10 owner transform component
  uint8_t pad18[0x34];
  uint32_t EntityId;  // +0x4c LedgePath entity
  float T;            // +0x50 curve parameter of the record ledge
  uint8_t pad54[4];
  Vec3 Local;         // +0x58 point in the owner frame (record Adjusted)
  float MinRange;     // +0x64
  float MaxRange;     // +0x68 < 0: RangeOuter
  float Angle;        // +0x6c degrees, scaled by OverrideScale; < 0: HorzOuter
  uint8_t Priority;   // +0x70 record PathFlags |= 0x1'4000'0000
  uint8_t Enabled;    // +0x71
  uint8_t pad72[6];
};
static_assert(sizeof(ZipToPerchMarkup) == 0x78 && offsetof(ZipToPerchMarkup, EntityId) == 0x4c &&
              offsetof(ZipToPerchMarkup, Local) == 0x58 && offsetof(ZipToPerchMarkup, Enabled) == 0x71);

// World queries of the markup candidates, in call order.
struct MarkupQueries {
  virtual uint32_t MarkupCount() = 0;  // 0x2cf8190(system 0xc0bd340, &list, ClassInfo 0xae9eb10, 0, 0)
  virtual const ZipToPerchMarkup& Markup(uint32_t i) = 0;  // 0x29bd7b0(&list[i] + 8)
  virtual bool OwnerActive(uint64_t owner) = 0;            // owner +0x10 bit 0
  virtual Vec3 OwnerPosition(uint64_t owner) = 0;          // [owner] +0x30, null: the default transform 0xa0199a0
  virtual uint64_t Entity(uint32_t id) = 0;                // 0x28a8970, 0 = none
  virtual uint64_t LedgePath(uint64_t entity) = 0;         // FindComponent ClassInfo 0xb1f8b70
  virtual const LedgePathComponent& Component(uint64_t comp) = 0;
  virtual uint32_t EntityId(uint64_t entity) = 0;  // (+8 & 0x7ff) << 20 | (+0xc & 0xfffff)
  virtual void SetLedge(ledge::Entry& e, uint64_t entity, float t) = 0;  // 0xfaa0a0(&e, handle, t, 0, null)
  virtual Mat4 OwnerWorld(uint64_t owner) = 0;                           // 0x3967b0
  virtual void Insert(PerchTargeting& t, const PerchRecord& r) = 0;      // InsertRanked 0x10becc0
};

// 0x10c00d0: inserts a type-2 record (score 10000) for the enabled markup in range with the smallest angle
// between the view facing and the direction from view AltOrigin, if it is in front of the eye and its
// entity has a LedgePath. Markups with a larger angle than the last inserted one are skipped.
void MarkupCandidates(PerchTargeting& t, const TargetingView& v, MarkupQueries& q);

// Batch update 0x10be6c0 per targeting: Resolve, UpdateTargetChange, then the records and count cleared.
void ResolveFrame(PerchTargeting& t, uint32_t frame, float dt, bool debugHits, SweepQueries& sq, ChangeQueries& cq);
// Batch update 0x10be790 / 0x10c5a30 per targeting: SetupTargeting, Count = 0, MarkupCandidates.
void SetupFrame(PerchTargeting& t, const TargetingView& v, float dt, SetupQueries& sq, MarkupQueries& mq);
// Batch update 0x10be550 / 0x10c5900 per targeting: Gather from IssueOrigin, then IssueSweeps. The caller
// opens the collision request (5 queries, the hero +0x3bc filter, the hero ignored) around it.
void IssueFrame(PerchTargeting& t, const TargetingView& v, const PerchModeSet& set, bool traverseGlobal,
                uint32_t frame, GatherQueries& gq, IssueQueries& iq);

// One HeroPerchTargeting component's frame in ClassInfo order (+0x00 update, +0x10 setup, +0x20 issue);
// dt is already scaled by the targeting +0x18 time scale. The sweeps issued at the end are resolved by the
// next frame's update.
struct PerchWorld {
  SweepQueries& Sweep;
  ChangeQueries& Change;
  SetupQueries& Setup;
  MarkupQueries& Markup;
  GatherQueries& Gather;
  IssueQueries& Issue;
};
void PerchTargetingFrame(PerchTargeting& t, const TargetingView& v, const PerchModeSet& set, bool traverseGlobal,
                         uint32_t frame, float dt, bool debugHits, PerchWorld& w);

}  // namespace msm2::launch

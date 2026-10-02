// Hero::BeamPathFinder (component ClassInfo 0xb1f87f0): what lies along the perched beam. It samples the ledge
// ahead of and behind the perch, sweeps the hero's capsule along the samples and one sweep straight ahead, and from
// the results keeps how far the hero can walk each way, the ledge entry the stick points at (a turn onto a connected
// path or around a corner of the same path) and a parallel path to hop onto. The beam states read it through
// 0xf93d70 / 0xf93c60 / 0xf97850 / 0xf93de0. docs/re/abilities/perch.md "BeamPathFinder".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/math.h"

namespace msm2::state {

#pragma pack(push, 4)
struct BeamPathFinder {
  uint8_t component[0x50];  // +0x00 component header: +0x10 actor, +0x1c handle, +0x25 flags, +0x48 cache
  uint32_t aheadSweep[3];   // +0x50 capsule casts between consecutive ahead samples
  Vec3 ahead[4];            // +0x5c samples along the tangent: 0 at the perch, 1..3 out to about 5 m
  Vec3 aheadHit;            // +0x8c the first capsule hit
  uint8_t pad98[4];
  uint8_t aheadBlocked[3];  // +0x9c which capsule hit first
  uint8_t pad9f;
  uint32_t behindSweep[3];  // +0xa0
  Vec3 behind[4];           // +0xac samples against the tangent
  Vec3 behindHit;           // +0xdc
  uint8_t pade8[4];
  uint8_t behindBlocked[3];  // +0xec
  uint8_t padef;
  uint32_t forwardSweep;  // +0xf0 sphere sweep 5 m along the walking direction
  uint8_t padf4[8];
  Vec3 forwardFrom;  // +0xfc
  Vec3 forwardTo;    // +0x108
  uint8_t pad114[0x18];
  Vec3 forwardHit;  // +0x12c
  uint8_t pad138[4];
  uint8_t forwardBlocked;  // +0x13c
  uint8_t f13d;            // +0x13d cleared with +0x13c
  uint8_t pad13e[2];
  uint8_t issued;  // +0x140 the sweeps of the update pass are out
  uint8_t pad141[3];
  uint32_t hopSweep[2];  // +0x144 hero to the hop point, +0x148 vertical at the hop point
  Vec3 hopPoint;         // +0x14c
  uint64_t hopHandle;    // +0x158 the hop path
  float hopT;            // +0x160
  float hopDist;         // +0x164 along the walking direction
  uint8_t hopFound;      // +0x168
  uint8_t hopClear;      // +0x169 both hop sweeps came back empty
  uint8_t hopPending;    // +0x16a the hop sweeps are out
  uint8_t pad16b;
  Mat4 actor;         // +0x16c the actor matrix
  Vec3 stick;         // +0x1ac StickWorldDirection
  float stickMag;     // +0x1b8
  float radius;       // +0x1bc the mover's radius
  uint8_t forward;    // +0x1c0 walking along the tangent
  uint8_t pad1c1[3];
  float sideAhead;    // +0x1c4 walkable length ahead (path length, then the capsule distance less the radius)
  float sideBehind;   // +0x1c8
  float availAhead;   // +0x1cc AvailableLength along the tangent (5 m, turns up to 45 degrees)
  float availBehind;  // +0x1d0
  float bendAhead;    // +0x1d4 its length on the perched path
  float bendBehind;   // +0x1d8
  float distAhead;    // +0x1dc along the samples to the first capsule hit
  float distBehind;   // +0x1e0
  float distForward;  // +0x1e4 to the forward sweep's hit along the tangent
  const ledge::Entry* ref;  // +0x1e8 the perched LedgeRef
  ledge::Entry entry;       // +0x1f0 the entry the stick points at
  float entryDist;          // +0x234 its distance along the walking direction
  uint8_t entryAligned;     // +0x238 the stick within 70 degrees of it
  uint8_t entryFound;       // +0x239
  uint8_t active;           // +0x23a
  uint8_t pad23b;
  uint32_t moveLocal;  // +0x23c the actor's HeroStateBeamMove Local (component handle)
};
#pragma pack(pop)
static_assert(offsetof(BeamPathFinder, ahead) == 0x5c && offsetof(BeamPathFinder, behindBlocked) == 0xec &&
              offsetof(BeamPathFinder, forwardHit) == 0x12c && offsetof(BeamPathFinder, hopHandle) == 0x158 &&
              offsetof(BeamPathFinder, actor) == 0x16c && offsetof(BeamPathFinder, ref) == 0x1e8 &&
              offsetof(BeamPathFinder, entry) == 0x1f0 && offsetof(BeamPathFinder, moveLocal) == 0x23c &&
              sizeof(BeamPathFinder) == 0x240);

// The engine calls of the finder.
struct BeamFinderEnv {
  virtual Mat4 ActorMatrix() = 0;  // actor +0x00 (identity .data 0xa019980 when null)
  // StickWorldDirection 0x144e060(actor, &mag, null, realign 1, window 0.02, dead zone 0, up null, kMoveX, kMoveY,
  // 0, snap 1, 0).
  virtual Vec3 Stick(float* mag) = 0;
  // 0xfa9740 (dir 0) / 0xfa9610 (dir 1)(ref, &0x80, 5, static, avail, 0.785398, first, any loop).
  virtual void AvailableLength(const ledge::Entry& ref, int dir, float* avail, float* first) = 0;
  virtual const float* MoverRadius() = 0;  // [cache +0xf8] + 0x78, null without a mover
  // 0x29bd7b0(&handle): the component's +0x2ad byte, false when the handle resolves to nothing.
  virtual bool MoveLocalByHandle(uint32_t handle, uint8_t* f2ad) = 0;
  virtual uint32_t ActorMoveLocal() = 0;  // the actor's component 0xb237e90: its handle +0x1c, 0 without one
  virtual bool MacroState(bool* holds) = 0;  // [cache +0xa8] vf+0x60(0x100000); false without the object

  // LedgeRef operations (msm2/ledge.h).
  virtual void Assign(ledge::Entry& dst, const ledge::Entry& src) = 0;  // 0xfa5260
  virtual void Refresh(ledge::Entry& e) = 0;                            // 0xfaa060
  virtual void SetRef(ledge::Entry& e, uint64_t handle, float t, bool flag) = 0;  // 0xfaa0a0(e, h, t, flag, null)
  virtual void Clear(ledge::Entry& e) = 0;  // 0xfa5de0: handle released, everything else zero
  // 0xfa54e0(e, &0, dist, 1, dirOverride, maxAngle).
  virtual void MoveRef(ledge::Entry& e, float dist, const Vec3* dirOverride, float maxAngle) = 0;
  // 0xfa8f60 (dir 0) / 0xfa8fb0 (dir 1)(ref, &0x80, dynamic, out, &outDir, dirOverride, pi): NextLedge.
  virtual bool NextLedge(const ledge::Entry& ref, int dir, ledge::Entry* out, int32_t* outDir,
                         const Vec3* dirOverride) = 0;
  // 0xfa9840(ref, &0, handle, 8, 1, 0): the path of handle is reached walking 8 m from ref.
  virtual bool Reaches(const ledge::Entry& ref, uint64_t handle) = 0;
  // 0x34d2d20: the curve transform of a handle's entity when its type byte +0x5f is 4, else null.
  virtual const ledge::CurveXform* Path(uint64_t handle) = 0;
  virtual uint64_t EntityHandle(uint64_t handle) = 0;      // 0x34d2b10 of the resolved entity
  virtual bool SameEntity(uint64_t a, uint64_t b) = 0;     // 0x34d2b50
  // The LedgePath component (0xb1f8b70) of the handle's entity: its +0x78 flags; false without the component.
  virtual bool PathFlags(uint64_t handle, uint64_t* flags) = 0;
  virtual Vec3 ControlPoint(const ledge::CurveXform& x, int32_t i) = 0;   // 0x795640
  virtual float SegmentParam(const ledge::CurveXform& x, float s) = 0;    // 0x3109860(x.curve, s)
  virtual Vec3 PointWorld(const ledge::CurveXform& x, float t) = 0;       // 0x394bc0
  virtual Vec3 Closest(const ledge::CurveXform& x, const Vec3& p, float* t) = 0;  // 0x29e7250(x, p, t, null, 8)
  // LedgePathHunter (actor component 0xb215790) list 6, 0xfa1840(hunter, 6, &n).
  virtual const ledge::Entry* HunterList(uint32_t* n) = 0;
  virtual Vec3 ActorPosition() = 0;  // 0x29ba760

  // Collision (0x9f57530; filter kind 3 with the hero excluded, mode 2).
  virtual uint32_t Capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move) = 0;  // 0x2c007d0
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;                 // 0x2c00900
  // 0x2beea10(&handle): true with the first hit's position (0x2bf1a40(result, 0)); the handle becomes 0xffff.
  virtual bool Take(uint32_t& handle, Vec3* hit) = 0;
};

// 0xf952b0 / 0xf95290: the ref set, entryFound cleared, active, entryAligned cleared, then FinderInputs.
void BeamFinderActivate(BeamPathFinder& F, const ledge::Entry* ref, BeamFinderEnv& env);
// 0xf96a30: the actor matrix, the stick, the available lengths, the radius and the walking direction (the BeamMove
// Local's +0x2ad bit 5, else the tangent . the actor's forward > 0).
void BeamFinderInputs(BeamPathFinder& F, BeamFinderEnv& env);
// 0xf95670: the entry the stick points at among the control points next to the perch on a linear path and the
// paths connected at its ends.
void BeamFinderEntry(BeamPathFinder& F, BeamFinderEnv& env);
// 0xf937b0: distAhead / distBehind / distForward from the samples and the last results, and the walkable sides.
void BeamFinderDistances(BeamPathFinder& F);
// 0xf94030: the samples and the sweeps along them.
void BeamFinderIssue(BeamPathFinder& F, BeamFinderEnv& env);
// 0xf96cc0: a parallel path to hop onto (hunter list 6) and the two sweeps that test the hop.
void BeamFinderHop(BeamPathFinder& F, BeamFinderEnv& env);
// 0xf953f0: the sample and forward sweep results.
void BeamFinderResults(BeamPathFinder& F, BeamFinderEnv& env);

// 0xf96510 (results pass 0xf935d0, for finders with flags bit 0 set and bit 1 clear): active while the ref is set
// and the macro state holds (the ref dropped otherwise), FinderInputs when active, the results and the distances.
void BeamFinderResultsPass(BeamPathFinder& F, BeamFinderEnv& env);
// The update pass 0xf93640 (same flags, active finders) and the refresh 0xf97800: Inputs, Entry, Distances, Issue,
// Hop.
void BeamFinderUpdate(BeamPathFinder& F, BeamFinderEnv& env);

// 0xf93c60: the hop results when pending; true with out set to the hop entry when the hop is clear and farther
// than dist.
bool BeamFinderHopTarget(BeamPathFinder& F, ledge::Entry& out, float dist, BeamFinderEnv& env);
// 0xf93d70: the entry the stick points at when it is nearer than dist, or null. strict (BeamIdle) also needs the
// stick within 70 degrees of it and 0.4 m of samples past it; otherwise (BeamMove) any found entry passes.
const ledge::Entry* BeamFinderAhead(const BeamPathFinder& F, float dist, bool strict);
// 0xf97850: walking off the end: no entry, more than 1 m of samples ahead and nothing within 1.9 m forward.
bool BeamFinderPastEnd(const BeamPathFinder& F);
inline bool BeamFinderForward(const BeamPathFinder& F) { return F.forward; }  // 0xf93de0

}  // namespace msm2::state

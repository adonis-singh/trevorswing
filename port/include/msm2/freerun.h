// HeroFreeRunTargeting (hero component at [cache+0x240], 0x6328 bytes): finds the ledge a sprinting hero can
// mount, for TransitionFreeRun 0x1112f90 and the mount 0x1113130 (msm2/state_mount.h). RE notes:
// docs/re/abilities/free-run.md. One frame runs four batch phases over the components: inputs 0x109c800,
// search 0x109c4f0, sweeps 0x109c570, results 0x109c640.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#include "msm2/ledge_query.h"
#include "msm2/stick.h"

namespace msm2::freerun {

using ledge::Entry;
using ledge::SegCandidate;

constexpr uint32_t kListCap = 128;      // ledge paths copied from LedgePathHunter list 8
constexpr uint32_t kCandidateCap = 64;  // per candidate list

// Per candidate (0x18), from 0x10a3a50.
struct CandidateScore {
  uint32_t markup;  // +0x00 markup component (ClassInfo 0xb1f0c00) +0x1c, 0 without
  Vec3 point;       // +0x04 path point 0 (world) with path flag 0xd
  uint32_t flags;   // +0x10 kScore*
  uint8_t kind;     // +0x14 LedgePath component +0x87
  uint8_t _15[3];
};
static_assert(sizeof(CandidateScore) == 0x18);
enum : uint32_t {
  kScoreAhead = 0x1,         // the hero is on the side's positive side (paths without bit 2)
  kScoreKind = 0x2,          // kind != 0
  kScoreFlagB = 0x4,         // path flag 0xb
  kScoreFlag4 = 0x8,         // path flag 4
  kScoreFlag5 = 0x10,        // path flag 5
  kScoreTwoSided = 0x20,     // path flag 2 or kind 4: the side flips to face the hero
  kScoreOpposed = 0x40,      // another candidate within 0.5 m (XZ) faces the opposite way
  kScoreMarkup133 = 0x100,   // markup component +0x133
  kScoreNoMarkup = 0x200,    // no markup component, flag114 set
  kScoreSkip = 0x400,        // path flags 2 and 4, 0xd or 6, kind 4, or a two-point path under 0.3 m
  kScoreShort = 0x800,       // kind 4 or a two-point path under 0.3 m
  kScoreFlagD = 0x1000,      // path flag 0xd (point = path point 0)
  kScoreFlagE = 0x2000,      // path flag 0xe
  kScorePairMask = 0x3c0,    // candidates with any of these are not paired for kScoreOpposed
};

#pragma pack(push, 1)
// The fit request of 0x10a59f0 (0x60 bytes, built on the stack by 0x10a4ca0, 0x109d730, 0x109ddd0, 0x109ec40).
struct FitRequest {
  Vec3 origin;          // +0x00
  Vec3 dir;             // +0x0c
  uint8_t _18[0x18];    // read by the callers only
  float alongNear;      // +0x30 along below this with dy below 0.42: too close
  float alongMax;       // +0x34 (+2 for a perched hero on FlagB paths)
  float dyMin;          // +0x38
  float dyMax;          // +0x3c
  float facingMin;      // +0x40 |facing . dir| at least this
  float sideMin;        // +0x44 flat direction . dir at least this
  float reachNear;      // +0x48 lateral reach at flat distance 0
  float reachFar;       // +0x4c lateral reach at flat distance reachDist
  float reachDist;      // +0x50
  float reachOblique;   // +0x54 reach scale with |side . dir| up to 0.92 (1 from 0.98)
  uint8_t allowAhead;   // +0x58 score Ahead paths may fit
  uint8_t onlyAhead;    // +0x59
  uint8_t allowKind4;   // +0x5a kind 4 paths without Flag4/Flag5 may fit
  uint8_t needBoth;     // +0x5b facing and reach (else facing, or reach with the path ahead in XZ)
  uint8_t keepPoint;    // +0x5c FlagD paths keep the candidate point
  uint8_t _5d[3];
};
static_assert(sizeof(FitRequest) == 0x60 && offsetof(FitRequest, allowAhead) == 0x58);

// The fitted target: the first 0x50 bytes of a fit result, which the search keeps at +0x5c24.
struct FitTarget {
  uint32_t entity;      // +0x00 0x34d2e50 of the candidate's handle
  Vec3 facing;          // +0x04 the candidate side, or minus the flat direction on Skip paths
  Vec3 point;           // +0x10 the candidate point, or the score point on FlagD paths
  uint8_t _1c[0xc];     // zeroed by ChainResults when the target stays clear
  float t;              // +0x28 the curve parameter (0 with the score point)
  float prio;           // +0x2c the target list's priority (InsertTarget)
  float blockAlong;     // +0x30 along of the ledge that blocks it in ClearOfLedgesBeyond, else 1e30
  uint8_t _34[4];
  uint32_t index;       // +0x38 the candidate's index
  uint8_t reversed;     // +0x3c the entry flag, inverted when the facing points along dir
  uint8_t kind4;        // +0x3d
  uint8_t twoSided;     // +0x3e score TwoSided
  uint8_t flagB;        // +0x3f score FlagB
  uint8_t found;        // +0x40 set by the search with a kept target (the fit leaves it)
  uint8_t clear;        // +0x41 set with it; the results phase clears it when a launch sweep hits low
  uint8_t flag42;       // +0x42 cleared by ClearOfLedgesBeyond
  uint8_t nearDropoff;  // +0x43 the run-launch results: 0xf0c150(actor, 7, 5)
  // +0x44 markup +0x12e == 0, +0x12f, +0x130, +0x131 (0 without the component); the melee vault results set the
  // first three to 1, 0, 0.
  uint8_t markup[4];
  // +0x48 the landing results (step-up, melee vault), cleared by a land sweep's drop over 0.33 (melee vault 0.7)
  // nearer than 1.6 m, over the same nearer than 3.1 m, over 0.75 nearer than 2.1 m; the fourth: step-up, ground
  // within 1.5 m below at every step (0.5 from the fourth on); melee vault, a landing in config +0xd4..+0xdc.
  uint8_t land[4];
  uint8_t dismount;     // +0x4c set by the search on the first target when the dismount tests go out
  uint8_t _4d[3];
};
static_assert(sizeof(FitTarget) == 0x50 && offsetof(FitTarget, markup) == 0x44);

// The fit result (0x7c bytes).
struct FitResult {
  FitTarget target;
  Vec3 flatOffset;      // +0x50 (dx, 0, dz) from the origin
  Vec3 flatDir;         // +0x5c its XZ direction
  float facingDot;      // +0x68 -|facing . dir|
  float sideDot;        // +0x6c flatDir . dir
  float lateral;        // +0x70 the offset along Norm(dir.z, 0, -dir.x)
  float flatDist;       // +0x74
  uint8_t ahead;        // +0x78 score Ahead
  uint8_t _79[3];
};
static_assert(sizeof(FitResult) == 0x7c && offsetof(FitResult, ahead) == 0x78);

// The chain validation of one listed target (0x24), PostProcessChainTarget 0x10a3150.
struct ChainValidation {
  uint32_t sweeps[4];  // +0x00 above the origin to above the target and on past it; up over the origin and across
  uint32_t rays[3];    // +0x10 3 m down from over the origin, 1, 2 and 3 steps toward the target
  float step;          // +0x1c a third of the reach past the target
  uint8_t issued;      // +0x20
  uint8_t _21[3];
};
static_assert(sizeof(ChainValidation) == 0x24);

// HeroTraversalConfig free-run block (0x10a06c0: the override volume's config ([cache+0x2f8] component 0xb1f7c20
// +0x48) or HeroTraversalConfig, at +0x30, or +0x158 while indoor).
struct FreeRunConfig {
  uint8_t _00[8];
  float stepUpDy;         // +0x08 step-up fits (0x109ec40): dy from 0.42 up to this
  float stepUpAlong;      // +0x0c and along up to this
  float searchAlong;      // +0x10 search box: along the stick up to this + 1; the target list's alongMax
  float targetDyMin;      // +0x14 the target list's dyMin
  float searchDy;         // +0x18 and +-(this + 1) vertically; the target list's dyMax
  float chainClearance;   // +0x1c the chain results keep a target whose past-sweep hit is this far (flat) or more
  float launchAlong;      // +0x20 the run-launch fit's alongMax (0x10a4ca0)
  float launchAlongOverride;  // +0x24 the same while the point override is set
  uint8_t _28[0x18];
  float reachNear;        // +0x40 the fit requests' reach (FitRequest +0x48..+0x54)
  float reachFar;         // +0x44
  float reachDist;        // +0x48
  float reachOblique;     // +0x4c
  uint8_t _50[8];
  // The target list's reach (FitRequest +0x48..+0x54) while at most one free run so far (+0x631c < 2); its
  // reachFar is also the search box's lateral + 1.
  float targetReachNear;  // +0x58
  float searchLateral;    // +0x5c
  float targetReachDist;  // +0x60
  float targetReachOblique;  // +0x64
  uint8_t _68[8];
  float targetReachNear2;    // +0x70 the same from the second free run on
  float searchLateral2;      // +0x74
  float targetReachDist2;    // +0x78
  float targetReachOblique2;  // +0x7c
  uint8_t _80[0x38];
  float meleeVaultReachNear;  // +0xb8 the melee vault fit's reach (FitRequest +0x48..+0x54 = +0xb8..+0xc4)
  float directedLateral;  // +0xbc directed search (0x10a0380): lateral + 1
  float directedAlong;    // +0xc0 along + 1; negative: the target distance + 1
  float meleeVaultReachOblique;  // +0xc4
  float directedDy;       // +0xc8 +-(this + 1); the melee vault fit's dyMax
  float meleeVaultRadius;  // +0xcc the melee vault target within this of the entity (when positive)
  float meleeVaultAlong;  // +0xd0 its alongMax along directedDir
  float meleeVaultLandDrop;  // +0xd4 the melee vault landing: under 1 + this below the target
  float meleeVaultLandNear;  // +0xd8 and this far (flat) from it
  float meleeVaultLandFar;   // +0xdc up to under this
  uint8_t _e0[8];
  float rankFull;         // +0xe8 target ranking (0x10a12e0) by flat distance: scale 1 from here
  float rankNear;         // +0xec rankNearScale here, 0 at half of it
  float rankNearScale;    // +0xf0
  float rankMid;          // +0xf4 rankMidScale here
  float rankMidScale;     // +0xf8
  float rankFar;          // +0xfc rankFarScale here
  float rankFarScale;     // +0x100
  uint8_t _104[0x128 - 0x104];
};
static_assert(sizeof(FreeRunConfig) == 0x128 && offsetof(FreeRunConfig, directedDy) == 0xc8 &&
              offsetof(FreeRunConfig, rankFarScale) == 0x100);

struct FreeRunTargeting {
  uint8_t _component0[0x10];
  uint64_t actor;           // +0x10
  uint8_t _component18[0xd];
  uint8_t compFlags;        // +0x25 bit 0 enabled, bit 1 off: the batch phases run with 1 and not 2
  uint8_t _component26[0x22];
  uint64_t cache;           // +0x48 HeroPointerCache
  uint32_t perchHandle;     // +0x50 the perch entity's handle (results phase, with perch)
  Mat4 frame;               // +0x54 actor transform ([actor] matrix, identity .data 0xa019980 without)
  Mat4 camera;              // +0x94 camera basis ([cache+0x108] vf+0x78) rows, w 0, row 3 (0, 0, 0, 1)
  Vec3 flatFwd;             // +0xd4 camera forward flattened and normalized
  Vec3 flatRight;           // +0xe0 (flatFwd.z, 0, -flatFwd.x) normalized
  Vec3 stickDir;            // +0xec StickWorldDirection, or the frame forward under stick magnitude 0.01
  Vec3 vel;                 // +0xf8 mover velocity ([cache+0xf8] vf+0x80(1))
  Vec3 velDir;              // +0x104 vel flattened and normalized from 0.1 m/s on, else flatFwd
  float stickMag;           // +0x110
  uint8_t flag114;          // +0x114 [cache+0xb8] +0x7c4 bit 8
  uint8_t _115[3];
  Vec3 pointOverride;       // +0x118 replaces the frame position when nonzero
  Entry paths[kListCap];    // +0x124 LedgePathHunter list 8
  uint32_t pathCount;       // +0x2324
  SegCandidate cand[kCandidateCap];       // +0x2328
  CandidateScore score[kCandidateCap];    // +0x3928
  uint32_t candCount;                     // +0x3f28
  SegCandidate cand2[kCandidateCap];      // +0x3f2c
  CandidateScore score2[kCandidateCap];   // +0x552c
  uint32_t cand2Count;                    // +0x5b2c
  FitTarget stepUp;                       // +0x5b30 the step-up target (0x109ec40)
  uint32_t stepUpSweeps[4];               // +0x5b80 IssueStepUpValidation 0x10a2b10: hero to target, two ways
  uint8_t _5b90[8];
  uint32_t stepUpRay;                     // +0x5b98 forward from the target
  uint32_t stepUpLandSweeps[16];          // +0x5b9c down, stepping forward from the target
  float stepUpLandDist[16];               // +0x5bdc their distances
  uint32_t stepUpLandCount;               // +0x5c1c
  uint8_t stepUpIssued;                   // +0x5c20
  uint8_t _5c21[3];
  FitTarget fit;                          // +0x5c24 the kept fit (0x10a4ca0)
  uint32_t launchSweeps[4];               // +0x5c74 IssueRunLaunchValidation 0x10a2590: hero to target, two ways
  uint8_t _5c84[0x5c90 - 0x5c84];
  uint32_t launchDropSweep;               // +0x5c90 down from beyond the target
  uint8_t _5c94[0x5d14 - 0x5c94];
  uint8_t launchIssued;                   // +0x5d14
  uint8_t _5d15[3];
  FitTarget targets[4];                   // +0x5d18 the target list (0x109d730 from the hero along the stick)
  ChainValidation targetChains[4];        // +0x5e58 PostProcessChainTarget of the targets
  uint32_t targetCount;                   // +0x5ee8
  FitTarget stepTargets[4];               // +0x5eec the target list from the step-up target, while it is clear
  ChainValidation stepTargetChains[4];    // +0x602c and of the step-up target's list
  Vec3 stepTargetOrigin;                  // +0x60bc the step-up target's point
  uint32_t stepTargetCount;               // +0x60c8
  uint8_t _60cc[0x60e0 - 0x60cc];
  // +0x60e0 picked from the volume list +0x60d0 (count +0x60d8) by 0x109e3f0, which nothing in the exe calls; with
  // volumeIssued the results phase reads volumeSweeps (they block it like the step-up's) and weighs it against the
  // step-up target and the first clear listed target.
  FitTarget volumeTarget;
  uint32_t volumeSweeps[4];               // +0x6130
  uint8_t _6140[0x61d0 - 0x6140];
  uint8_t volumeIssued;                   // +0x61d0
  uint8_t _61d1[3];
  uint32_t dismountSweep;                 // +0x61d4 IssueDismountClearableTests 0x10a1a90: along the stick
  uint32_t dismountRays[6];               // +0x61d8 down, a metre apart along it
  float dismountAlong;                    // +0x61f0 the furthest target along the stick (-1 without the tests)
  uint8_t dismount;                       // +0x61f4 the tests went out
  uint8_t dismountClear;                  // +0x61f5 set by the results
  uint8_t _61f6[2];
  FitTarget meleeVault;                   // +0x61f8 the melee vault target (0x109ddd0)
  Vec3 meleeVaultLanding;                 // +0x6248 the results phase's landing point (0 without)
  uint32_t meleeVaultSweeps[4];           // +0x6254 IssueMeleeVaultValidation 0x10a1ed0: hero to target, two ways
  uint32_t meleeVaultEntitySweeps[2];     // +0x6264 target to above the kept entity, then down to it
  uint32_t meleeVaultRay;                 // +0x626c forward from the target
  uint32_t meleeVaultLandSweeps[16];      // +0x6270 down, stepping forward from the target
  float meleeVaultLandDist[16];           // +0x62b0 their distances
  uint32_t meleeVaultLandCount;           // +0x62f0
  uint8_t meleeVaultIssued;               // +0x62f4
  uint8_t _62f5[3];
  uint32_t meleeVaultEntity;              // +0x62f8 directedTarget when the melee vault target was found
  Vec3 meleeVaultDir;                     // +0x62fc and its direction
  uint32_t directedTarget;                // +0x6308 entity handle of the directed search (0 = directedDir)
  Vec3 directedDir;                       // +0x630c its flat direction (written toward the target)
  uint32_t meleeVaultFrame;               // +0x6318 frame counter 0xc10e6f4 at the last melee vault validation
  uint32_t runCount;                      // +0x631c free runs so far
  uint8_t countPending;                   // +0x6320 the results phase then resets runCount, or counts one with countKeep
  uint8_t countKeep;                      // +0x6321
  uint8_t swept;                          // +0x6322 set by the sweeps phase
  uint8_t indoor;                         // +0x6323 0x14543b0(actor), by the results phase
  uint8_t perched;                        // +0x6324 the search checks the perch instead of fitting
  uint8_t perchFlagB;                     // +0x6325 the perch path's flag 0xb
  uint8_t _6326[2];
};
#pragma pack(pop)
static_assert(offsetof(FreeRunTargeting, frame) == 0x54 && offsetof(FreeRunTargeting, pointOverride) == 0x118);
static_assert(offsetof(FreeRunTargeting, cand) == 0x2328 && offsetof(FreeRunTargeting, cand2Count) == 0x5b2c);
static_assert(offsetof(FreeRunTargeting, stepUpLandCount) == 0x5c1c && offsetof(FreeRunTargeting, fit) == 0x5c24 && offsetof(FreeRunTargeting, launchIssued) == 0x5d14);
static_assert(offsetof(FreeRunTargeting, meleeVault) == 0x61f8 && offsetof(FreeRunTargeting, meleeVaultSweeps) == 0x6254 &&
              offsetof(FreeRunTargeting, meleeVaultIssued) == 0x62f4 && offsetof(FreeRunTargeting, meleeVaultFrame) == 0x6318);
static_assert(offsetof(FreeRunTargeting, targets) == 0x5d18 && offsetof(FreeRunTargeting, targetCount) == 0x5ee8 &&
              offsetof(FreeRunTargeting, stepTargetCount) == 0x60c8 && offsetof(FreeRunTargeting, dismountSweep) == 0x61d4 &&
              offsetof(FreeRunTargeting, dismount) == 0x61f4 && offsetof(FreeRunTargeting, volumeTarget) == 0x60e0 &&
              offsetof(FreeRunTargeting, volumeSweeps) == 0x6130 && offsetof(FreeRunTargeting, volumeIssued) == 0x61d0 &&
              offsetof(FreeRunTargeting, meleeVaultLanding) == 0x6248);
static_assert(offsetof(FreeRunTargeting, directedDir) == 0x630c && offsetof(FreeRunTargeting, perched) == 0x6324 &&
              sizeof(FreeRunTargeting) == 0x6328);

// The flat length of (x, z) scaled by m, the larger magnitude; 0 unless m > 0.
sf FlatLen(sf x, sf z, sf m);
// The flat direction (dx, 0, dz) normalised by the larger magnitude first; unchanged unless that is positive.
Vec3 FlatDir(sf dx, sf dz);

enum FitStatus : uint32_t { kFit = 0, kFitTooClose = 1, kFitRejected = 2 };

// The engine reads of the inputs phase.
struct InputWorld {
  // [[c+0x10]]: the actor transform, null without one.
  virtual const Mat4* frame() = 0;
  // 0x144e060(out, actor, &stickMag, null, args).
  virtual Vec3 stick(const stick::Args& a, float* mag) = 0;
  // [cache+0x108] vf+0x78: camera basis rows.
  virtual Mat3 camera() = 0;
  // [cache+0xf8] vf+0x80(out, 1).
  virtual Vec3 velocity() = 0;
  // [cache+0xb8] +0x7c4, false when [cache+0xb8] is null.
  virtual bool flags7c4(uint32_t* out) = 0;
  // 0xfa1840([cache+0x270], 8, &count): LedgePathHunter list 8.
  virtual std::span<const Entry> paths() = 0;
};

// The StickWorldDirection arguments of 0x109d230.
constexpr stick::Args kStickArgs{true, 0.02f, 0.0f, nullptr, stick::kMoveX, stick::kMoveY, false, true, 0};

// The flat blend of the segment query (.data 0x99c9a88 / 0x99c9a8c).
constexpr float kFlatBlend0 = 0.85f, kFlatBlend1 = 0.98f;

// 0x109d230: frame, camera basis, stick direction, velocity.
void Inputs(FreeRunTargeting& h, InputWorld& w);
// 0x109c800 for one component: with compFlags bit 0 set and bit 1 clear, Inputs and the first kListCap
// entries of list 8.
void InputsPhase(FreeRunTargeting& h, InputWorld& w);

// 0x10a00d0: binds each path of the list to q and, when its owner's bounding sphere reaches the query box
// (0.1 m margin; no owner transform: the centre (0, -1048576, 0)), collects its segments; sorted by along
// (0x3080580, comparator 0x10a30f0). Paths without a LedgePath component or with component +0x78 bit 12 are
// skipped. Returns the count, at most max.
uint32_t Candidates(const FreeRunTargeting& h, SegCandidate* out, uint32_t max, ledge::SegQuery& q,
                    ledge::SegLookup& world);

struct DirectedWorld : ledge::SegLookup {
  // 0x28a8970 on the handle, then 0x378800: the entity's transform +0x30 ((-1048576)x3 without one). False
  // when the handle resolves to nothing.
  virtual bool targetPosition(uint32_t handle, Vec3* p) = 0;
};

// 0x10a0380: the second candidate list (cand2), searched from the hero along the flat direction toward the
// directed target (stored in directedDir), or along directedDir without a target (none while it is zero or
// NaN).
void DirectedCandidates(FreeRunTargeting& h, const FreeRunConfig& cfg, DirectedWorld& w);

struct FitWorld {
  virtual uint32_t entityId(uint64_t handle) = 0;  // *0x34d2e50(&handle)
  // 0x29bd7b0 on the score's markup handle: the component (0 when it resolves to nothing) and its bytes
  // +0x12e..+0x131.
  virtual uint64_t scoreMarkup(uint32_t handle, uint8_t out[4]) = 0;
};

// 0x10a59f0: whether candidate c (score s, list index) can be mounted from rq.origin heading rq.dir; out is
// written only on kFit. force skips the range, Ahead and facing/reach rejections.
FitStatus Fit(const FreeRunTargeting& h, const FitRequest& rq, const SegCandidate& c, const CandidateScore& s,
              uint32_t index, FitResult* out, bool force, FitWorld& w);

// Entities are opaque pointers.
struct EntityWorld {
  virtual uint64_t entityOf(uint32_t id) = 0;                      // 0x28a8970(&id)
  virtual Vec3 position(uint64_t entity) = 0;                      // [0x378800(entity)]
};

// The collision queries of the validations: preset 3 (0x2bcdee0) leaving out the actor's collision object
// (0x2be4170, 0x2bd6cd0) and the actor (0x2bd6bc0), +0x14 bit 0 cleared; the step-up's also gets 0x2bce000(5, 1)
// (+0xc |= 0x20, a mask of 1 cleared first).
enum class Validation { RunLaunch, StepUp, MeleeVault, DismountClearable, ChainTarget };
struct ValidationWorld {
  // Coll_IssueSweep([0x9f57530], .., radius, 2, name of the validation): the handle.
  virtual uint32_t issueSweep(Validation v, const Vec3& from, const Vec3& to, float radius) = 0;
  // Coll_IssueRay([0x9f57530], .., 0, 2, name): the handle.
  virtual uint32_t issueRay(Validation v, const Vec3& from, const Vec3& to) = 0;
};

// 0x10a2590 IssueRunLaunchValidation: with fit.clear, sphere sweeps from 1 m above the hero to 1 m above the fit
// point through the midpoint and through the point above the hero (both at the higher end), and a 10 m drop
// 0.66 m beyond the point; launchIssued says whether they went out.
void IssueRunLaunchValidation(FreeRunTargeting& h, ValidationWorld& w);

// 0x10a2b10 IssueStepUpValidation: with stepUp.clear, 0.35 sweeps from 1 m above the hero (moved back to at least
// 0.45 from the target) to 1 m above the step-up target, through the point short of it and the point above the
// hero; a 10 m ray onward from it; 0.2 sweeps 10 m down at 0.5 m, then 1 m steps up to 6.1 m beyond it.
void IssueStepUpValidation(FreeRunTargeting& h, ValidationWorld& w);

// 0x10a1ed0 IssueMeleeVaultTargetValidation: stamps meleeVaultFrame; with meleeVault.clear, the step-up
// validation's sweeps, ray and drop sweeps toward the melee vault target, plus 0.2 sweeps from 1 m above it to
// 1.2 m above the meleeVaultEntity's position (at least as high) and down to that point.
struct MeleeVaultWorld : virtual FitWorld, virtual ValidationWorld, virtual EntityWorld {
  virtual uint32_t frameCounter() = 0;  // [0xc10e6f4]
};
void IssueMeleeVaultValidation(FreeRunTargeting& h, MeleeVaultWorld& w);

// 0x109ddd0: the melee vault target, toward directedTarget's entity (flat, alongMax its flat distance - 0.35 up to
// config +0xc0 when positive, within config +0xcc of it when positive) or else along directedDir (alongMax config
// +0xd0; nothing at all while it is zero or NaN). Of the second candidate list without markup, up to the first
// beyond alongMax, the fit (dy 0.42..config +0xc8, reach config +0xb8..+0xc4) with the best flatDir . dir by 0.005
// becomes meleeVault, found and clear; then meleeVaultEntity / meleeVaultDir record the request, the request is
// cleared and IssueMeleeVaultValidation runs.
void SelectMeleeVault(FreeRunTargeting& h, const FreeRunConfig& cfg, MeleeVaultWorld& w);

// 0x10a1a90 IssueDismountClearableTests: from 1 m above the first target, a 0.4 sweep 10 m along dir, and 8 m rays
// down from 1..6 m along it.
void IssueDismountClearableTests(FreeRunTargeting& h, const Vec3& dir, ValidationWorld& w);

// 0x109ec40: the step-up target. The fit with the best flat direction . stick (by 0.005; a later one that is
// enough higher for how much further it is also wins) over the first list with dy 0.42..stepUpDy, then, unless
// flag114, fits a little beyond and above it; then IssueStepUpValidation (tail call).
void SelectStepUp(FreeRunTargeting& h, const FreeRunConfig& cfg, FitWorld& fw, ValidationWorld& vw);

// 0x10a5640: whether no earlier ledge blocks the target. It looks at candidates before t.index without Pair or
// FlagE scores, 3.1 or more along rq.dir and within 0.5 across the hero-target line (none while the run fit is
// clear at t.index). The first one without kScoreAhead passes; an Ahead one within 1.5 m in height of the hero
// and of the hero-target line blocks unless it is more than 20 degrees lower than the target as seen from the
// hero and over 0.5 m below it. A block sets t.blockAlong to its along and clears t.clear.
bool ClearOfLedgesBeyond(const FreeRunTargeting& h, const FitRequest& rq, FitTarget& t);
// 0x10a6070: false when an earlier candidate without a Pair score, 0.1 or more along rq.dir, within 0.15 across
// the hero-target line and 0.25 or more above the target is over 0.6 above the hero, or above the target by more
// than 0.25 + 1.75 LinearStep(beyond, 1, 6) (+ |dy| / along * beyond when under 0.05 above the hero), beyond being
// the target's distance past it along rq.dir.
bool ClearOfLedgesAbove(const FreeRunTargeting& h, const FitRequest& rq, const FitTarget& t);

// A target list entry's rank (0x10 bytes, beside the list).
struct TargetRank {
  float prio;      // +0x00 (1 + max(velDir . flatDir, 0) / 2) * 2/3 (its stick angle term is 0: radians vs 5..45)
  float scale;     // +0x04 the flat distance scale (rank* in FreeRunConfig)
  float flatDist;  // +0x08
  uint8_t flagB;   // +0x0c
  uint8_t _d[3];   // not written for a new entry (the original's stack)
};
static_assert(sizeof(TargetRank) == 0x10);

// 0x10a12e0: inserts the fit r into list / ranks (cap entries, *count used) before the first entry it beats;
// the entries after it move down and the last falls off. A FlagB fit beats a non-FlagB entry; a non-FlagB fit
// passes over a FlagB entry that is not pinned (Ahead score, under 4 m, or the perch entity) and over any entry
// 0.025 or more above it in priority. Otherwise: by priority when the flat directions are 4 degrees or more
// apart, else by distance scale, with a bonus for the higher (or the nearer) one when their heights differ.
bool InsertTarget(const FreeRunTargeting& h, const FreeRunConfig& cfg, const FitRequest& rq, FitTarget* list,
                  TargetRank* ranks, uint32_t cap, uint32_t* count, const FitResult& r);

// The engine calls of MarkupTarget.
struct MarkupWorld : virtual EntityWorld {
  virtual uint64_t trackerTarget() = 0;                            // 0xf2fde0([cache+0x250])
  virtual uint64_t markup(uint64_t entity, uint8_t bytes[4]) = 0;  // component 0xb1f0c00 (0 without), +0x12e..+0x131
  virtual uint32_t linkCount(uint64_t markup) = 0;                 // 0xf0f1e0
  virtual uint64_t link(uint64_t markup, uint32_t i) = 0;          // 0xf0f150
  // With the LedgePath component 0xb1f8b70 and a kind 4 path object [entity] (+0x5f): its matrix (+0) and its curve
  // point at 0.5 (0x310f440 on +0x80).
  virtual bool ledgeMid(uint64_t entity, Mat4* m, Vec3* local) = 0;
  virtual uint32_t linkId(uint64_t entity) = 0;                    // (+8 & 0x7ff) << 20 | (+0xc & 0xfffff)
  virtual Vec3 ledgeDir(uint64_t entity, float t) = 0;             // LedgeRef_Build 0xfa5300(0x34d2b10(entity), t) +0x10
};

// 0x10a0a70: the target the markup of entity names (else of the tracker's target, else of the kept fit while it is
// clear). Of its linked entities, the one whose flat direction from origin is nearest the stick (within 90 degrees
// unless markup +0x131) becomes out[0] with *count = 1: at its ledge middle (t 0.5) or its position, facing the
// ledge direction turned away from the hero. False (out untouched) without one.
bool MarkupTarget(const FreeRunTargeting& h, const Vec3& origin, uint64_t entity, FitTarget* out, uint32_t* count,
                  MarkupWorld& w);

struct TargetWorld : virtual FitWorld, virtual MarkupWorld {};

// 0x109d730: the ranked list (up to 4, InsertTarget) of the candidates that fit from origin heading dir with the
// target request (alongNear 1, along / dy and reach from the config, facing 0.4, kind 4 allowed, both tests),
// pass both ledge scans and the near-height rule, in candidate order up to the first beyond alongMax (+4 for FlagB
// paths with a FlagB perch). Fits that are not inserted lend their markup's first link to the fits after them; the
// markup target replaces the list when it has one (first try) or when the list stays empty and a fit was too close.
void TargetList(const FreeRunTargeting& h, const FreeRunConfig& cfg, const Vec3& origin, const Vec3& dir,
                FitTarget out[4], uint32_t* count, TargetWorld& w);

// The engine reads of 0x10a3a50.
struct ScoreWorld : ledge::RefLookup {
  // The markup component (ClassInfo 0xb1f0c00) of the entity the handle resolves to: +0x1c and +0x133. False
  // without one.
  virtual bool markup(uint64_t handle, uint32_t* f1c, bool* f133) = 0;
  // 0x29bd7b0 on a LedgePath component handle: its +0x78 flags (0xf9b220 tests bits) and +0x87 kind.
  virtual void pathComponent(uint32_t handle, uint64_t* flags78, uint8_t* kind) = 0;
  // [entity] of the handle when its type byte is 4, else null.
  virtual const ledge::CurveXform* transform(uint64_t handle) = 0;
};

// 0x10a3a50 on scores zeroed by the caller: flags and markup per candidate, then kScoreOpposed pairs. With
// kScoreTwoSided and the hero on the side's positive side, the candidate's entry flag is normalized to 0 / 1
// and the entry refreshed (0xfaa060).
void Score(const FreeRunTargeting& h, CandidateScore* score, SegCandidate* cand, uint32_t n, ScoreWorld& w);

struct SearchWorld : DirectedWorld, ScoreWorld, TargetWorld, MeleeVaultWorld {};

// 0x10a4ca0, the search phase. Candidates in a box around the stick line (along -2..searchAlong + 1, +-(searchDy +
// 1), lateral searchLateral(2) + 1, flat) and the directed ones, both scored. Unless perched, the run-launch fit
// over them (the first Ahead or TwoSided fit is kept at +0x5c24; one at or behind the hero is replaced by a later
// one) and its validation. Then the step-up, the target list, the melee vault, the dismount tests and the target
// list from the step-up target.
void Search(FreeRunTargeting& h, const FreeRunConfig& cfg, SearchWorld& w);

struct ChainWorld : virtual ValidationWorld, virtual MarkupWorld {
  virtual bool linked(uint64_t markup, uint32_t entity) = 0;  // 0xf0f250: the markup links the entity id
};

// 0x10a3150 PostProcessChainTarget: for each clear target of list (count of them) not linked by the markup of the
// tracker's target, 0.2 sweeps from 1 m above origin to 1 m above the target and on past it by the reach (half
// the gap to the path's next candidate, 0.25..1; 0.25 for TwoSided), then up over origin (by up to 1.5 m, less
// within a metre and a half of the target) and across to above the target; without TwoSided, three 3 m rays down
// from over origin at a third of the reach and its multiples toward the target.
void PostProcessChainTarget(const FreeRunTargeting& h, const FitTarget* list, ChainValidation* out, uint32_t count,
                            const Vec3& origin, ChainWorld& w);

// 0x109c570 for one component: with compFlags bit 0 set and bit 1 clear, PostProcessChainTarget for the targets
// from the hero and, while stepUp.clear, for those from the step-up target; then swept.
void SweepsPhase(FreeRunTargeting& h, ChainWorld& w);

// The engine reads of the results phase.
struct ResultWorld : virtual EntityWorld {
  // Coll_GetResult 0x2beea10(&handle): 0 without a hit; the caller then sets the handle to 0xffff (0x2bf3110 does
  // on every path).
  virtual uint64_t result(uint32_t handle) = 0;
  virtual Vec3 hitPosition(uint64_t result) = 0;         // *CollResult_HitPosition 0x2bf1a40(result, 0)
  virtual const FreeRunConfig& config(bool indoor) = 0;  // 0x10a06c0
  virtual bool nearDropoff() = 0;                        // 0xf0c150(actor, 7, 5)
  virtual bool indoor() = 0;                             // 0x14543b0(actor)
  // The actor's LedgeRef component (0xb215be0): the entity of its handle +0x7c (EntityHandle_Resolve) and that
  // entity's LedgePath component (0xb1f8b70): *flagB = 0xf9b220(component, 0xb), *id = the entity's link id.
  // False, with neither written, when one is missing.
  virtual bool perchPath(uint8_t* flagB, uint32_t* id) = 0;
};

// 0x109ff00: reads the results of the validations that went out (each block clears its issued flag, so a second
// call reads nothing). A chain whose direct sweep hit while the lifted path also hit, or whose past-the-target
// sweep hit under chainClearance (flat) of a non-kind-4 target, clears the target's clear. Hero-to-target sweeps
// that hit on both ways clear the volume, step-up, run-launch and melee vault targets (the melee vault's also
// needs one entity sweep hit); a run-launch drop hit under 0.35 below the point clears it too, and
// fit.nearDropoff is set. The step-up and melee vault land sweeps up to the forward ray's flat hit distance set
// their land flags (FitTarget +0x48); a melee vault without a landing loses clear. After the sweeps phase, a
// clear volume target is weighed against the step-up target and then the first clear listed targets until one
// side loses: the one nearer the stick by 2 degrees or more wins, else the nearer. The dismount results set
// dismountClear unless the sweep hit or a ray missed or hit outside -0.25..3.1 below the hero.
void Results(FreeRunTargeting& h, ResultWorld& w);

// 0x109c640 for one component: with compFlags bit 0 set and bit 1 clear, indoor, the free-run count (with
// countPending: reset, or one more with countKeep), the perch path's flag 0xb and handle while perched, then
// Results.
void ResultsPhase(FreeRunTargeting& h, ResultWorld& w);

// The getters, each after Results. 0x10a0920: the first listed target that is clear and, unless withFlag42, has
// flag42 clear; none with checkDismount when that target has the dismount tests (no markup[3]) and dismountClear.
FitTarget* FirstTarget(FreeRunTargeting& h, bool withFlag42, bool checkDismount, ResultWorld& w);
// 0x10a1260: the same over the step-up target's list.
FitTarget* FirstStepTarget(FreeRunTargeting& h, bool withFlag42, ResultWorld& w);
FitTarget* StepUpTarget(FreeRunTargeting& h, ResultWorld& w);     // 0x10a0730: stepUp while clear
FitTarget* RunLaunchTarget(FreeRunTargeting& h, ResultWorld& w);  // 0x10a11c0: fit while clear

}  // namespace msm2::freerun


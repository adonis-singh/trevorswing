// Perched on a beam or pole (LedgePath): HeroStateBeamIdle (processor ClassInfo 0xb237840, 0x1b0; Local 0xb237b40,
// 0x1d8). HeroStateBeamIdleChargeJump (0xb237940 / 0xb237a40) runs the same Local functions.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/launch_snap.h"
#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/zip_perch.h"

namespace msm2::state {

// HeroTraversalConfig.BeamWalkConfig (+0x150).
struct BeamWalkConfig {
  float groundEntryRange;         // +0x158
  float inputMotionAngle;         // +0x15c degrees between the stick and the beam that keep the hero moving
  float sideWalkoffDropDistance;  // +0x160
  float sideWalkoffInputAngle;    // +0x164 degrees from the beam's side within which the stick walks off
  float sideWalkoffTestLeft;      // +0x168
  float sideWalkoffTestRadius;    // +0x16c
  float sideWalkoffInputTime;     // +0x170 seconds of side input before the walk-off
};

// HeroStateBeamIdle processor fields (+0x10 actor; the Local reads it through 0x119f3f0).
struct BeamIdleProc {
  uint8_t base[0x100];
  uint64_t ref;        // +0x100 the perched LedgeRef (ledge::Entry*)
  uint8_t f108[0x10];
  ledge::Entry other;  // +0x118 a second beam (the one 0x1204860 can move to)
  uint8_t f15c[0xc];
  uint32_t f168;       // +0x168
  uint8_t f16c[0xc];
  uint8_t phase[0xc];  // +0x178 phase tracker (0x3676910): id at +0x178
  uint32_t anim;       // +0x184 the clip to request
  uint32_t animClass;  // +0x188 the class layer 0 plays (or the requested clip)
  float f18c;
  float fallSpeed;     // +0x190 vertical speed while dropping onto the beam point
  float eventA;        // +0x194 clip event 0x372bbe14 (1e30 without)
  float eventEnd;      // +0x198 clip event 0x3bff28c9 (1e30 without)
  float holdDist;      // +0x19c the hero stays put while the beam point is closer (request +0x40, 0 after a move)
  float fidgetTimer;  // +0x1a0 seconds to the next fidget clip in the loop phase (5..8 s)
  int32_t mode;        // +0x1a4 perch mode (-1 unknown)
  uint8_t flags;       // +0x1a8 bit 2: snap to the point this frame, bit 3: charge-jump type 0x1c, else 3
};
static_assert(offsetof(BeamIdleProc, ref) == 0x100 && offsetof(BeamIdleProc, other) == 0x118 &&
              offsetof(BeamIdleProc, f168) == 0x168 && offsetof(BeamIdleProc, phase) == 0x178 &&
              offsetof(BeamIdleProc, anim) == 0x184 && offsetof(BeamIdleProc, fallSpeed) == 0x190 &&
              offsetof(BeamIdleProc, holdDist) == 0x19c && offsetof(BeamIdleProc, mode) == 0x1a4 &&
              offsetof(BeamIdleProc, flags) == 0x1a8);

// The engine calls of the BeamIdle motion 0x12099b0, in the order it makes them.
struct BeamIdleMotionEnv {
  // 0x3535670(EntityHandle_Resolve(handle), &p): how far the entity's platform moved p this frame (0 without one).
  virtual Vec3 PlatformMotion(uint64_t handle, const Vec3& p) = 0;
  // 0x35357e0(EntityHandle_Resolve(handle)) and its vf+0x70(&q, &p, -1): false without a platform.
  virtual bool PlatformTurn(uint64_t handle, const Vec3& p, Quat* q) = 0;
  virtual Mat4 Actor() = 0;  // [[proc+0x10]] (identity 0xa019980 without one)
  virtual void HeroMove(const Vec3& disp, const Vec3& facing) = 0;  // HeroState_Move 0x119e880(proc, &d, &f, 0)
};

// 0x12037e0 with a platform: the tangent rotated by the inverse of the platform's turn q (q conjugated over its
// squared norm, Rotate 0x31297d0).
Vec3 BeamUnturn(const Vec3& tangent, const Quat& q);

// 0x12099b0(proc, dt), the first step of the update 0x1209580: moves the hero toward the beam point (platform
// motion taken out) at 4 m/s, dropping under 30 m/s^2 gravity from at least 4 m/s when above it (all at once
// with flags bit 2, which it clears), facing along the beam tangent (platform turn taken out) the way the hero
// faces (flags bit 3: the hero's own facing). No move while the point is within holdDist.
void BeamIdleMotion(BeamIdleProc& p, const ledge::Entry& ref, float dt, BeamIdleMotionEnv& env);

// The engine calls of the hand-pose ray in the update 0x1209580 (Hero::HeroStateBeamIdle::UpdateHandPoses), in order.
struct BeamIdleHandEnv {
  virtual bool Macro100() = 0;                // HeroMacroState [cache+0xa8] vf+0x60(0x100)
  virtual Mat4 Actor() = 0;                   // [[proc+0x10]] (identity 0xa019980 without one)
  virtual bool Ready(uint32_t handle) = 0;    // 0x2beead0(&proc+0x168): the query finished
  virtual bool Hit(uint32_t handle) = 0;      // Coll_GetResult 0x2beea10(&proc+0x168) != 0 (releases it)
  // Coll_IssueRay 0x2c006d0 on the collision world 0x9f57530 with query preset 3 (0x2bcdee0) leaving out the
  // actor (0x2bd6cd0(q, 0), 0x2bd6bc0(q, actor)), q +0x14 bit 0 cleared: the new query's handle.
  virtual uint32_t Ray(const Vec3& from, const Vec3& to) = 0;
};

// The hand-pose ray of 0x1209580, between the motion and vf23: with flags bit 5 (hands on a surface) and bit 3 set,
// bit 7 clear and no HeroMacroState 0x100, the last ray's result (when finished) sets bit 5 to whether it hit, and
// while bit 5 holds a new ray goes down from 0.1 above to 0.1 below the point 0.15 ahead of the actor (row 2). With
// bit 5 gone, vf23 plays LedgePerch_ToPointPerch 0xee09575 and sets the graph's Perch_Grip 0x67421fec to 1.
void BeamIdleHandPoses(BeamIdleProc& p, BeamIdleHandEnv& env);

// HeroStateBeamBaseLocal, the head of the PerchEnter, BeamIdle and BeamMove Locals.
struct BeamBaseLocal {
  uint8_t base[0x140];  // HeroStateBaseLocal: +0x10 actor, +0x110 TM, +0x128 HeroPointerCache
  uint64_t ref;         // +0x140 the perched LedgeRef (ledge::Entry*)
  uint32_t f148;        // +0x148 a handle 0x29bd7b0 resolves
  uint8_t actorBlock[0x40];  // +0x14c copy of the 0x40 bytes at the actor's [+0] (0xa019980 when null)
  Vec3 stickDir;        // +0x18c world stick direction
  float stickMag;       // +0x198
  float lookPitch;      // +0x19c camera look blend (0x1204d70), 0.5 at OnEnter
  float lookYaw;        // +0x1a0
  float lookPitchVel;   // +0x1a4 spring velocities of the two
  float lookYawVel;     // +0x1a8
  uint8_t lookSpring;   // +0x1ac the springs still move
  uint8_t f1ad[3];
  float finderAhead, finderBehind;  // +0x1b0 the BeamPathFinder's +0x1c4 / +0x1c8 (0x29bd7b0(+0x148))
  float ahead;          // +0x1b8 ledge available along the perch tangent (up to 5 m)
  float behind;         // +0x1bc ledge available against it
  float shortTime;      // +0x1c0 seconds with neither finder side above 0.5 (BeamIdle batch A)
  uint8_t along;        // +0x1c4 the tangent points the way the actor block faces
  uint8_t f1c5[3];
};
static_assert(offsetof(BeamBaseLocal, stickDir) == 0x18c && offsetof(BeamBaseLocal, lookPitch) == 0x19c &&
              offsetof(BeamBaseLocal, lookSpring) == 0x1ac && offsetof(BeamBaseLocal, finderAhead) == 0x1b0 &&
              offsetof(BeamBaseLocal, ahead) == 0x1b8 && offsetof(BeamBaseLocal, shortTime) == 0x1c0 &&
              offsetof(BeamBaseLocal, along) == 0x1c4 && sizeof(BeamBaseLocal) == 0x1c8);

struct BeamIdleLocal {
  BeamBaseLocal b;
  float walkoffTime;    // +0x1c8 seconds of side input (BeamWalkConfig +0x164)
  float lookDelay;      // +0x1cc time in state before the camera look (0x1204d70) runs
  float lookHold;       // +0x1d0 seconds left of the hold after camera input (processor flags bit 1)
  uint8_t phase5;       // +0x1d4 latched while the processor is in anim phase 5
  uint8_t jumped;       // +0x1d5 set when TransitionGroundJump takes
  uint8_t f1d6[2];
};
static_assert(offsetof(BeamIdleLocal, walkoffTime) == 0x1c8 && offsetof(BeamIdleLocal, lookHold) == 0x1d0 &&
              offsetof(BeamIdleLocal, jumped) == 0x1d5 && sizeof(BeamIdleLocal) == 0x1d8);

// The calls the beam Locals' CheckTransitions (BeamIdle 0x120a530, BeamMove 0x120d250) share. o = [cache+0xd8].
// Components: the actor's 0xb1f12f0, the perched entity's LedgePath 0xae9d900 and 0xb1f8b70.
struct BeamCheckEnv {
  virtual bool Ready() = 0;            // 0x115e000(o): o's actor component 0xb2639b0 missing, or +0x194 clear and 0x146f8c0
  // this vf+0x98 (BeamBaseLocal 0x1203a40): the actor block, tm 0x1136c70 (world stick direction) and 0x1136cb0
  // (stick magnitude).
  virtual void Inputs(uint8_t block[0x40], Vec3* stickDir, float* stickMag) = 0;
  virtual void RefreshSides() = 0;     // 0x1203c30(this)
  virtual bool Tm113b0d0() = 0;        // 0x113b0d0(tm)
  virtual bool Tm688() = 0;            // tm vf+0x688(0, 0, 0)
  virtual bool Tm1c0() = 0;            // tm vf+0x1c0
  virtual bool Tm1f8() = 0;            // tm vf+0x1f8
  virtual bool Tm4c0() = 0;            // tm vf+0x4c0(ref, 0)
  virtual bool Tm170(float window) = 0;  // tm vf+0x170(window)
  virtual bool Tm260() = 0;            // tm vf+0x260(0, 1)
  virtual bool Tm278() = 0;            // tm vf+0x278(ref, 1)
  virtual bool Tm3e0(uint32_t flags) = 0;  // tm vf+0x3e0(flags, 0, 0)
  virtual bool JumpDir(Vec3* out) = 0;  // 0x1203da0(this, &out)
  // 0xba4780(LedgePath component of the perched entity, ref t, 1); false without the entity or component.
  virtual bool PathJumpScale(float t, float* out) = 0;
  virtual bool GroundJump(uint8_t type, uint32_t flags, const Vec3* dir, const SwingJumpData& d, float window) = 0;  // tm vf+0x2a8
  virtual bool Jump(float window) = 0;  // tm vf+0xe0(window, 0, 1, 0, 0, 0, -1.0f, -1)
  virtual bool Tm728() = 0;            // tm vf+0x728
  virtual bool Tm113b9a0(uint32_t clip, bool chargeType) = 0;  // 0x113b9a0(tm, clip, chargeType, ref)
  virtual bool Tm650() = 0;            // tm vf+0x650
  virtual bool Q1219210() = 0;         // 0x1219210(this)
  virtual BeamWalkConfig Config() = 0;  // 0x107e070([cache+0x80]) +0x150
  virtual bool HasActorPerch() = 0;    // actor component 0xb1f12f0
  virtual bool SideInput(const Vec3& stick, float angle) = 0;  // 0xf116a0(component, &stick, angle)
  // The perched entity resolves with component 0xb1f8b70 whose +0x78 bit 8 is set (no walk-off, no side exit).
  virtual bool NoSideExit() = 0;
  virtual bool Walkoff(const Vec3& stick, uint32_t type) = 0;  // 0x1204a40(this, &stick, type)
  virtual bool Q12045f0() = 0;         // 0x12045f0(this, 0, 0, 0)
  virtual bool Q1204be0() = 0;         // 0x1204be0(this)
};

// The rest of BeamIdleLocal::CheckTransitions 0x120a530's calls.
struct BeamIdleCheckEnv : BeamCheckEnv {
  virtual bool HasCombat() = 0;        // 0x115c720(o): o's actor component 0xb2639b0
  virtual bool CombatMode12() = 0;     // 0x115c690(o): that component's +0x124 == 12
  virtual float TimeInState() = 0;     // 0x3673d70(this)
  virtual bool Q115dd50() = 0;         // 0x115dd50(o)
  virtual uint8_t ActorF2f7e0() = 0;   // 0xf2f7e0(actor): component 0xb1f3990 +0x1bc, 0 without
  virtual const BeamIdleProc& Processor() = 0;  // 0x119f3f0(this)
  virtual bool Proc1209050() = 0;      // 0x1209050(processor)
  // 0x1203f70(this, &out, dist, along): the next beam within dist of the perched one's end.
  virtual bool NextBeam(ledge::Entry* out, float dist, bool along) = 0;
  // MoverStandard +0x744 set and the perched entity's owner 0x35357e0 differs from the one of mover +0x1b0
  // (0x28a8970): TransitionGroundJump flag 0x800.
  virtual bool PlatformChanged() = 0;
  // 0xf11750(actor component 0xb1f12f0, &a, &b), then 0x1056720([tm+0x60], 0x10e38fe, window, 0, 0), then tm
  // vf+0x528(&a, &b); each step only when the one before is true.
  virtual bool PerchTarget() = 0;
  virtual bool Pressed(uint32_t action, float window) = 0;
  virtual bool Tm528() = 0;
  // The perched entity is a type-4 transform whose curve is longer than 1.01 (0x310ec80) and has a LedgePath
  // component: tm vf+0xb0(&zero, 1, 0), then [cache+0x60] vf+0x50 (0xf / 0x21 / 0x20, 2, 0.5).
  virtual bool DropEligible() = 0;
  virtual bool Fall() = 0;
  virtual void LockActions() = 0;
  virtual bool F93d70() = 0;           // 0xf93d70(0x29bd7b0(this+0x148), 1.25, 1) != null
  // 0x1204860(this, angle, mode, ref, hash): the move along the beam (or onto ref).
  virtual bool Move(float angle, uint32_t mode, const ledge::Entry* ref, uint32_t hash) = 0;
  virtual bool OtherResolves() = 0;    // 0x34d2d20(processor +0x118 handle) non-null
  virtual double Dt() = 0;             // f64 .data 0xc10e700
  virtual bool Tm340() = 0;            // tm vf+0x340(perched entity)
  virtual bool Tm318() = 0;            // tm vf+0x318
  virtual bool LocalVfa0() = 0;        // this vf+0xa0 (0x120b040)
};

// 0x1203c30 RefreshSides(local): finderAhead / finderBehind copied from the BeamPathFinder; ahead / behind = the
// ledge available from ref up to 5 m along / against its tangent (0xfa9740 / 0xfa9610: AvailableLength with walk
// flags 0x80, dynamic, turns up to 100 degrees, the tangent as direction); along = the tangent . the actor block's
// forward (+0x16c) > 0.
void BeamRefreshSides(BeamBaseLocal& L, const ledge::Entry& ref, float finderAhead, float finderBehind,
                      launch::SnapWorld& w);
// 0x1203da0: with the stick held (magnitude >= 0.05; NaN too), the beam tangent flattened and turned toward the
// stick, slerped toward the stick by Sat(angle / 10 deg - 1) and normalized. True while that weight is below 0.99
// (the stick within 19.9 deg of the beam).
bool BeamJumpDir(const BeamBaseLocal& L, const ledge::Entry& ref, Vec3* out);

// 0x120a530 (vf12): the transitions off a perch in priority order; true when one was taken. The jump is
// TransitionGroundJump with type 0x1c (processor +0x1a8 bit 3) or 3, flags 0x104 (| 2 without bit 3, | 0x800 on a
// changed platform), the direction 0x1203da0 unless the hero is in mode 1/4/9 without a next beam, and
// SwingJumpData +0x28 = Sat(0xba4780). Writes walkoffTime and jumped.
bool BeamIdleCheckTransitions(BeamIdleLocal& L, const ledge::Entry& ref, BeamIdleCheckEnv& env);

// ---- Walk-off: HeroBeamCollision (ClassInfo 0xb1f12f0, 0x418 bytes) and 0x1204a40 --------------------------------

// HeroBeamCollision fields. Its batch B 0xf11350, while HeroMacroState vf+0x60(0x100000) holds and the actor has a
// BeamBaseLocal, copies point and side from that Local's ref, sets charge from the BeamIdle processor's flags bit 3
// and issues the side sweeps 0xf11820 (and with charge the jump-arc tests 0xf11bc0); otherwise it clears valid.
// Batch A 0xf112d0 reads the results 0xf11e00 (and 0xf120d0).
struct BeamCollision {
  Vec3 point;        // +0x3f8 the perched ref's point
  Vec3 side;         // +0x404 the ref's side
  uint8_t clear[2];  // +0x410 / +0x411 the hero can walk off toward +side / -side
  uint8_t pending;   // +0x412 the side sweeps are out
  uint8_t valid;     // +0x413 clear holds results
  uint8_t charge;    // +0x414
};

// The down sweep's hit 0: 0x2bf1a40(result, 0) +4 and 0x2bf1880(result, 0).
struct BeamSideHit {
  float y;
  uint32_t flags;
};

struct BeamCollisionEnv {
  // Coll_IssueSweep 0x2c00900 (mode 2, the hero excluded) into slot 0..3 (handles +0x3e6, +0x3ea, +0x3ee, +0x3f2).
  virtual void Sweep(int slot, const Vec3& from, const Vec3& to, float radius) = 0;
  // Coll_GetResult 0x2beea10 on the slot's handle: false without a hit, else hit 0.
  virtual bool Result(int slot, BeamSideHit* hit) = 0;
};

// 0xf11820: per side (+side into slots 0 / 1, -side into 2 / 3) a sweep of radius r = sideWalkoffTestRadius from
// the point raised r + 0.35 and moved r along the side out to max(sideWalkoffTestLeft - 2r, 0.05) further, then
// from there down by sideWalkoffDropDistance + 4. Sets pending.
void BeamCollisionIssue(BeamCollision& c, const BeamWalkConfig& cfg, BeamCollisionEnv& env);
// 0xf11e00: with sweeps pending, clears both sides, pending and sets valid; a side is clear when its outward sweep
// has no hit and its down sweep hits between 0.275 above and sideWalkoffDropDistance below the point on a surface
// with flags bit 2.
void BeamCollisionResults(BeamCollision& c, const BeamWalkConfig& cfg, BeamCollisionEnv& env);
// 0xf116a0(c, &stick, angle): valid, the side the stick points to (side . stick > 0: +side) clear and the stick
// within angle degrees of the side line.
bool BeamSideInput(const BeamCollision& c, const Vec3& stick, float angle);

// HeroStateRun (0xb248790) data of the walk-off (ctor 0x1301d00): +0x33 and +0x3f speed, +0x37 type, +0x43
// 0x36fd9c0(dir).
struct BeamRunRequest {
  float speed;
  uint32_t type;
  Vec3 dir;
};

struct BeamWalkoffEnv {
  virtual uint32_t TmF7c0() = 0;  // [L+0x110] +0x7c0
  // The mover [cache+0xf8] and its platform 0x35135e0: 0x3967b0's rotation rows; false without either.
  virtual bool PlatformRotation(Mat3* m) = 0;
  virtual bool RequestRun(const BeamRunRequest& r) = 0;  // HeroState_RequestTransition 0x119fac0
  // [cache+0x258] present and the perched entity resolves: 0x114f520(hunter, its packed id, time).
  virtual void SkipPerched(float time) = 0;
  virtual void AddLock(uint32_t index, uint32_t set, float time) = 0;  // [cache+0x60] present: vf+0x50
};

// 0x1204a40(L, &stick, type): unless TM +0x7c0 bit 4, HeroStateRun with type 0x17 (speed 0.5) for type 0x17, else
// 0x18 (0.4), toward the stick (rotated by the platform); taken: the perched entity skipped for 1.25 s and ability
// lock 0x21 set 2 for speed seconds.
bool BeamWalkoff(const Vec3& stick, uint32_t type, BeamWalkoffEnv& env);

// The calls of the side exit 0x1204be0.
struct BeamSideExitEnv {
  virtual bool StickGate(const Vec3& stick) = 0;  // 0x144ec00(actor, &stick), inside 0x1138380(tm, 0)
  // The perched entity (Local ref +0x34) resolves with component 0xb1f8b70 whose +0x78 bit 8 is set.
  virtual bool NoSideExit() = 0;
  virtual bool GroundFreeRun() = 0;  // tm vf+0x330(0): TransitionGroundFreeRun 0x1114d00
};

// 0x1204be0(L), BeamIdle's and BeamMove's side exit: the TM stick gate 0x1138380 (TM +0x7d4 not at most 0.02 (.data
// 0x99c1820; NaN passes) and 0x144ec00 on the TM stick), the free-run button (TM_Bit802_6 0x1138aa0), the perched
// entity without bit 8 of its 0xb1f8b70 +0x78, the stick within acos 0.8 of the actor block's forward (+0x16c; NaN
// fails), at most 1.5 m of ledge the way the hero faces (ahead when along, else behind; NaN passes), then the
// free-run launch off the ground, TM vf102.
bool BeamSideExit(const BeamBaseLocal& L, const TransitionManager& tm, BeamSideExitEnv& env);

// ---- HTM vf218 0x112e110 (+0x6d0): the air states' perch enter ----------------------------------------------

#pragma pack(push, 1)
// The transition data of HeroStateBeamMove (ctor 0x120be30), HeroStateBeamIdle (0x1209010) and HeroStatePerchEnter
// (0x134cd00), all on the LedgePath base 0x1218770 and TransitionData_InitBase 0x3674cd0.
struct LedgeRequestHead {
  uint32_t typeId;       // +0x00 u32 global 0xb237e0c / 0xb2378bc / 0xb24d1fc
  uint8_t size;          // +0x04 0x44 / 0x50 / 0x54
  uint8_t base05[0x1e];  // zero, except +0x1d..+0x20 not written
  uint64_t handle;       // +0x23 perch entity (0x12189b0 copies a LedgeRef's handle, extra, t, flag; 0x1218970
  Vec3 extra;            // +0x2b   sets handle, t and flag from an entity)
  float t;               // +0x37
  uint8_t flag;          // +0x3b
};
static_assert(sizeof(LedgeRequestHead) == 0x3c && offsetof(LedgeRequestHead, handle) == 0x23);
struct BeamMoveRequest {
  LedgeRequestHead head;
  uint32_t anim;         // +0x3c clip hash
  uint8_t f40;           // +0x40 no start clip (Local +0x2ac bit 1 = !f40, 0x120cf90)
  uint8_t f41;           // +0x41 the stick is not along the beam: the walk direction from the facing
  uint8_t f42;           // +0x42 Local +0x2ae bit 5
  uint8_t f43;           // +0x43 Local +0x2ae bit 7
};
static_assert(sizeof(BeamMoveRequest) == 0x44);
struct BeamIdleRequest {
  LedgeRequestHead head;
  uint32_t anim;         // +0x3c clip hash
  float f40;             // +0x40 TransitionBeamIdle's sixth argument
  uint8_t f44, f45, f46;  // +0x44 flags bit 2, +0x45 bit 6, +0x46 bit 1
  uint8_t f47;
  uint8_t charge;        // +0x48 flags & 0x9e, or perch mode 4
  uint8_t f49, f4a;      // +0x49 flags bit 5, +0x4a bit 0
  uint8_t f4b;           // +0x4b 1
  uint8_t f4c;           // +0x4c flags bit 9; with bit 8 the graph float 0x67421fec > 0.99
  uint8_t f4d;
  uint8_t pad4e[2];      // not written
};
static_assert(sizeof(BeamIdleRequest) == 0x50 && offsetof(BeamIdleRequest, charge) == 0x48);
struct PerchEnterRequest {
  LedgeRequestHead head;
  uint8_t f3c[0xc];
  uint32_t anim;         // +0x48 clip hash
  uint8_t impact;        // +0x4c the Local plays the "Perch Entry Impact" camera effect
  uint8_t charge;        // +0x4d
  uint8_t resetRate;     // +0x4e
  uint8_t clipDriven;    // +0x4f with a ballistic flight
  uint8_t checkLedge;    // +0x50
  uint8_t pad51[3];      // not written
};
static_assert(sizeof(PerchEnterRequest) == 0x54 && offsetof(PerchEnterRequest, anim) == 0x48);
#pragma pack(pop)

// The TM fields vf218 reads.
struct PerchTmInput {
  Vec3 pos;          // +0x710
  Vec3 vel;          // +0x7b4
  uint32_t f7c4;     // +0x7c4 bit 0 blocks the perch, bit 1 blocks the direct BeamIdle / BeamMove of kind 2
  float stickMag;    // +0x7d4
};

struct PerchTypeIds {
  uint32_t beamMove, beamIdle, perchEnter;  // u32 globals 0xb237e0c, 0xb2378bc, 0xb24d1fc
};

struct TransitionPerchEnv {
  virtual const launch::PerchRecord* Selected() = 0;  // 0x11486e0([[tm+0x658]+0x258], null): the swept type-3 record
  virtual bool Pressed() = 0;                 // HeroButtonCache_Pressed 0x1056720([tm+0x60], 0x10e38fe, 0.2, 0, 0)
  // 0x34d2d20(handle) (not null-checked) and its LedgePath component 0xae9d900 (none in Los Santos).
  virtual bool HasPathComponent(uint64_t handle) = 0;
  // 0x34d2d20(handle), the component 0xae9d900 and 0xba4520(component, t); false when either is missing.
  virtual bool PathT(uint64_t handle, float t, float* out) = 0;
  // [tm+0x50] vf+0x50(classInfo, &d); d is the head of a BeamMove-, BeamIdle- or PerchEnterRequest.
  virtual bool Request(uint32_t classInfo, const LedgeRequestHead& d) = 0;
};

// Kind 2 goes straight to BeamMove (stick above 0.04, .data 0x99c181c) or BeamIdle unless TM +0x7c4 bit 1; kinds 1
// and 3 need the button within 0.2 s; every other path requests PerchEnter. The perch point must be at most
// 2.5 m below the hero, not below 0.1 * vy (unless force), and within (1 + Sat((|dy| - 0.5) / 3.5)) / 2 m
// horizontally; horizontal speed at most 18 (12 without the 0xae9d900 component); vy at most 5 unless force.
bool TransitionPerch(bool force, const PerchTmInput& tm, const PerchTypeIds& ids, TransitionPerchEnv& env);

// ---- HTM vf219 0x112e540 (+0x6d8) TransitionBeamIdle(tm, entity, t, anim, flags, f40) ----------------------------

struct TransitionBeamIdleEnv {
  // The entity's LedgePath component 0xb1f8b70 (Actor_FindComponent on +0x80 or 0x29bea20 on +0x58 by +0x88):
  // false without one, else *mode = its byte +0x87.
  virtual bool PerchMode(uint64_t entity, uint8_t* mode) = 0;
  virtual uint64_t EntityHandle(uint64_t entity) = 0;  // EntityHandle_FromEntity 0x34d2ea0
  // 0x28d2a10([[tm+0x658]+0x50]+0x70, &v, 0x67421fec, 1) with v = 0 before the call: v.
  virtual float GraphFloat() = 0;
  virtual bool Request(uint32_t classInfo, const LedgeRequestHead& d) = 0;  // [tm+0x50] vf+0x50(0xb237840, &d)
};

// The BeamIdle request on `entity` at t (flag 0), typeId = u32 global 0xb2378bc. False without an entity or its
// 0xb1f8b70 component, else the request's result.
bool TransitionBeamIdle(uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40, uint32_t typeId,
                        TransitionBeamIdleEnv& env);

// ---- BeamIdle's move along the beam 0x1204860 and its stick test 0x1204470 ---------------------------------------

// 0x1204470(this, angle, minMag, neg): the stick (magnitude at least minMag, NaN passes) is within angle degrees of
// ref's tangent (negated for neg), flattened to XZ.
bool BeamStickAlong(const BeamBaseLocal& L, const ledge::Entry& ref, float angle, float minMag, bool neg);

struct BeamMoveEnv {
  // 0x144ec00(actor, &tm +0x760): the hero's HeroEnvironmentManagerLocal 0xb220880 allows the stick (true without
  // one).
  virtual bool EnvironmentAllows() = 0;
  // 0x34d2d20(handle) and its LedgePath component 0xb1f8b70 (0x29bd860 / 0x29bea20 by +0x88): its +0x87 is 6.
  virtual bool DynamicSpline(uint64_t handle) = 0;
  // 0x119fac0(this, classInfo, &d): d is a BeamMoveRequest.
  virtual bool Request(uint32_t classInfo, const LedgeRequestHead& d) = 0;
};

// The BeamMove (or HeroStateDynamicSplineMove 0xb2380e0 on a kind-6 path) request onto ref (the perch ref when
// null), typeId = u32 global 0xb237e0c. Needs the stick along a side whose finder length exceeds 0.255, or mode
// bit 1, and the TM stick gate 0x1138380 (stick above 0.02); mode & 0x18 skips both. False on TM +0x7c4 bit 1.
bool BeamMove(const BeamBaseLocal& L, uint32_t tmF7c4, float tmStickMag, float angle, uint32_t mode,
              const ledge::Entry* ref, uint32_t hash, uint32_t typeId, BeamMoveEnv& env);

// ---- HeroStateBeamIdle processor OnEnter 0x1208350 and its clip request 0x1209140 --------------------------------

// The engine calls of both, in the order they make them. graph = [cache+0x50]; an instance is an anim graph
// instance (0 none).
struct BeamIdleEnterEnv {
  virtual void BaseEnter() = 0;                 // HeroStateBeamBase vf11 0x1202d90
  virtual void ProcFlags(uint32_t flags) = 0;   // HeroState_SetProcFlags 0x119e120(proc, flags)
  virtual void HeroPerch() = 0;                 // 0xf1be40([cache+0xa8], EntityHandle_Resolve(ref.handle))
  virtual uint64_t LayerInstance() = 0;         // Handle_Get(graph+0x70) and EntityRegistry_Lookup 0x28b6720
  virtual uint32_t InstanceClass(uint64_t inst) = 0;                          // the instance's u32 +0
  virtual void InstanceFlag(uint64_t inst, uint32_t hash, bool on) = 0;       // 0x28daca0
  virtual void InstanceVar(uint64_t inst, uint32_t hash, bool on) = 0;        // 0x28db0d0
  virtual void GraphPair(uint32_t a, uint32_t b) = 0;                         // 0x28ce990(graph, a, b)
  virtual void SetPhase(uint8_t id) = 0;        // 0x3676910(proc+0x178, id)
  virtual void ActorF32780() = 0;               // 0xf32780(actor)
  virtual void SetGraphFloat(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  virtual float EventTime(uint64_t inst, uint32_t tag) = 0;  // EntityConfig_Range 0x3257000(actor, inst, tag)
  // 0x12031f0(proc): once (+0x160): both leg target records on (0x325e780: locator 0, align, 0.45 m probes), pelvis
  // state on (0x3260850), the leg entries' +0x5e cleared (0x3260310). docs/re/ik.md.
  virtual void FootIk() = 0;
  virtual void MoverFlags(uint32_t bits) = 0;   // mover +0x154 |= bits
  virtual void Fbb0a0(uint32_t hash) = 0;       // 0xfbb0a0([cache+0x1f0], hash)
  virtual void Q115ca20(uint8_t v) = 0;         // 0x115ca20([cache+0xd0], v)
  virtual void Q115cbb0(uint32_t v) = 0;        // 0x115cbb0([cache+0xd0], v)
  virtual Vec3 MoverVelocity() = 0;             // mover vf+0x80(&v, 0)
  virtual void CameraHint(uint32_t hash) = 0;   // [cache+0x98] +0x6c = hash (when present)
  // [cache+0x278] +0x7c resolved, its LedgePath component 0xb1f8b70: false when any is missing, else *mode = its +0x87.
  virtual bool PerchTargetMode(uint8_t* mode) = 0;
  virtual void ClearCrawlFlag() = 0;            // [cache+0x2a8] +0x88 &= ~8 (when present)
  // ---- 0x1209140
  virtual void GraphReset() = 0;                // 0x28cb150(graph, 0)
  virtual uint8_t ActorF2f7e0() = 0;            // 0xf2f7e0(actor)
  virtual void SetGraphBool(uint32_t hash, uint8_t v) = 0;  // 0x28ceaf0(graph, hash, v)
  virtual float GraphFloat(uint32_t hash) = 0;  // 0x28d2a10(graph+0x70, &v, hash, 1) with v = 0 before the call: v
  virtual bool HasCombat() = 0;                 // 0x115c720([cache+0xd0])
  virtual bool Q115dd50() = 0;                  // 0x115dd50([cache+0xd8]); false without it
  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, rate, 0) and EntityRegistry_Lookup of h.
  virtual uint64_t RequestClip(uint32_t anim, float rate) = 0;
};

// 0x1209140(proc, syncVar): requests clip p.anim at rate 1 (0 with flags bit 2) and, when the instance exists,
// animClass = anim and the event times eventA / eventEnd. syncVar: graph float 0x67421fec = flags bit 5 ? 0 : 1, and
// flags bit 6 = bit 5.
void BeamIdleRequestClip(BeamIdleProc& p, bool syncVar, BeamIdleEnterEnv& env);
// 0x1208350(proc, request): flags from the request (bit 2 +0x45, bit 3 +0x48, bit 4 +0x49, bit 0 set, bit 1 clear, bits
// 5-7 from +0x4c / +0x4d), anim +0x3c, holdDist +0x40, the anim phase (0 or 1 plain, 2 / 3 / 4 charge) and its clip
// (0xf0d04aa7 plain; 0x90f34330 / 0x99e042eb charge), fallSpeed = min(mover vy, 0), mode -1 or the perch target's.
void BeamIdleOnEnter(BeamIdleProc& p, const BeamIdleRequest& q, BeamIdleEnterEnv& env);

struct BeamIdlePhaseEnv {
  virtual bool PhaseDone() = 0;      // 0x3673dc0(proc, 0)
  virtual float TimeInPhase() = 0;   // State_TimeInPhase 0x3673d20(proc, 0)
};
// 0x1209050 (CheckTransitions' Proc1209050): true outside anim phases 1 and 4, else once the time in phase reaches
// eventA or eventEnd (NaN: false). It calls 0x3673dc0 and drops the result.
bool BeamIdleIntroDone(const BeamIdleProc& p, BeamIdlePhaseEnv& env);

// The engine calls of the processors' vf23 (BeamIdle 0x1208ab0, ChargeJump 0x1209e10) beyond OnEnter's.
struct BeamIdleUpdateEnv : BeamIdleEnterEnv, BeamIdlePhaseEnv {
  virtual uint64_t GraphInstance(uint32_t anim) = 0;  // 0x28cc1a0(graph, anim): the instance of class anim, 0 none
  virtual uint32_t InstanceWord(uint64_t inst) = 0;   // the instance's u32 +4
  virtual void GraphRequest(uint32_t anim) = 0;       // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0, 0)
  virtual void SetAnimRate(float rate) = 0;           // 0x28ce590(graph, rate, 0)
  virtual float PhaseClock() = 0;                     // 0x3676890(proc+0x178): seconds since the last SetPhase
  virtual float Random(float lo, float hi) = 0;       // 0x38b4f0: lo + (hi - lo) * (Xorshift128 >> 8) * 2^-24
  virtual bool CameraBusy() = 0;                      // [cache+0x60] present and its vf+0x70(0x2c)
  virtual bool Q0a8e4d0() = 0;                        // 0xa8e4d0(.data 0x9937b60)
  virtual void Fidget(uint32_t anim) = 0;             // 0x119e380(proc, anim)
};
// 0x1208ab0 (vf23, tail-called by the update 0x1209580; dt in xmm1): the anim phases. With combat (0x115c720) and
// the graph playing 0x8fb2406f, outside phase 6, the stance clip (0xc8a42f82, charge 0x6ef065cd) at rate 0 and phase
// 6. Phase 1: when done, the loop 0xf0d04aa7 and phase 0. Phase 2 (charge loop): on entry the fidget timer from
// Random(5, 8); with flags bit 6 and not 5 the clip 0xee09575 (sync) and phase 4; with flags bit 0 the timer counts
// down by dt and, run out with dt >= 0, unless flags bit 1, CameraBusy or 0xa8e4d0, the fidget 0xfdaae112 (flags
// bit 0 = it exists; then phase 5) else a new timer. Phase 3: 3 s after SetPhase, flags bit 4 cleared, 0x578c9dae
// (sync) and phase 4. Phase 4: done or past eventA: with flags bit 6 and not 5 or 4, 0xee09575 (sync) and phase 4;
// else when done, 0x99e042eb (flags bit 4) or 0x90f34330, phase 3 or 2. Phase 5: when done, 0x90f34330 and phase 2.
// Phase 6: without combat and with 0x8fb2406f gone or its instance word bit 21, the stance clip, flags bit 4
// cleared, phase 4 (charge) or 1.
void BeamIdleAnimUpdate(BeamIdleProc& p, float dt, BeamIdleUpdateEnv& env);

// The engine calls of the processor OnExit 0x12088c0 (ChargeJump's vf13 0x1209e00 jumps to it), in its order.
struct BeamIdleExitEnv {
  virtual void BaseExit() = 0;                  // HeroStateBeamBase OnExit 0x1202e50(proc, next class)
  virtual void MoverClear(uint32_t bits) = 0;   // mover +0x154 &= ~bits (when present)
  virtual void CameraHint(uint32_t hash) = 0;   // [cache+0x98] +0x6c = hash (when present)
  virtual void MacroClear(uint32_t bits) = 0;   // HeroMacroState [cache+0xa8] vf+0x58(bits) (when present)
  virtual void SetCrawlFlag() = 0;              // [cache+0x2a8] +0x88 |= 8 (when present)
  virtual void Q115b440() = 0;                  // 0x115b440([cache+0xd0]) (when present)
  virtual void GraphPair(uint32_t a, uint32_t b) = 0;  // 0x28ce990(graph, a, b) (when there is a graph)
};
// 0x12088c0(proc, next class): the base OnExit, mover bit 2 and the camera hint cleared, HeroMacroState's 0x80000
// cleared after a charge entry (flags bit 3), the crawl flag set, 0x115b440, and the graph tag 0x4548da6 back to
// 0xfe3ea8d6 unless the next state is HeroStateZipToPointLaunch (class 0xb255bb0).
void BeamIdleOnExit(const BeamIdleProc& p, bool toPointLaunch, BeamIdleExitEnv& env);

// ---- HeroStateBeamIdleChargeJump (processor 0xb237940, 0x1b8; Local 0xb237a40, 0x1d8) ---------------------------
// BeamIdle with the charge crouch: the processor and Local keep BeamIdle's layouts and functions except processor
// OnEnter vf11, the end of its update (vf23, tail-called by 0x1209580) and the Local's vf12 and vf20 (0x120a0c0:
// false, so BeamIdle's CheckTransitions makes no charge-jump request).

// 0x1209de0 (vf11): BeamIdle's OnEnter, then flags bit 0 cleared.
void BeamChargeJumpOnEnter(BeamIdleProc& p, const BeamIdleRequest& q, BeamIdleEnterEnv& env);

// 0x1209e10 (vf23): in anim phase 1 or 4, once the phase is done or its time is past eventA (NaN not), the crouch loop
// 0xbe7e406b through 0x1209140 (no sync variable) and phase 2.
void BeamChargeJumpUpdate(BeamIdleProc& p, BeamIdleUpdateEnv& env);

struct BeamChargeJumpCheckEnv : BeamIdleCheckEnv {
  virtual bool TrackerCharge(float* charge) = 0;  // [cache+0x250] (HeroTraversalTracker) +0x2fc; false without it
  // TransitionBeamIdle tm vf+0x6d8(EntityHandle_Resolve 0x34d2d20(&handle), t, anim, flags, f40).
  virtual bool BeamIdle(uint64_t handle, float t, uint32_t anim, uint32_t flags, float f40) = 0;
};
// 0x120a0d0 (vf12): BeamIdle's CheckTransitions 0x120a530; else, with the tracker charge spent (0 >= charge, NaN
// not), back to BeamIdle on ref (clip 0x597a6fc5, flags 0x210, 0.1).
bool BeamChargeJumpCheckTransitions(BeamIdleLocal& L, const ledge::Entry& ref, BeamChargeJumpCheckEnv& env);

// ---- HeroStatePerchEnter (processor 0xb24d180, 0x1e0; Local 0xb24d280, 0x1e0) -------------------------------

struct PerchEnterLocal {
  BeamBaseLocal b;      // +0x130 of base: the graph owner
  Vec3 entryDir;        // +0x1c8 unit direction from the hero to the perch point at OnEnter
  float minPhaseTime;   // +0x1d4 the phase time before the hand-off to BeamIdle (with waitPhase)
  float impactTime;     // +0x1d8 phase time of the impact effect (anim event 0xfaac5e2), 1e30 at OnEnter
  uint8_t waitPhase;    // +0x1dc
  uint8_t impactPending;  // +0x1dd the "Perch Entry Impact" camera effect is still to play
  uint8_t charge;       // +0x1de BeamIdle flags bit 2
  uint8_t checkLedge;   // +0x1df tm vf+0x4c0 first
};
static_assert(offsetof(PerchEnterLocal, entryDir) == 0x1c8 && offsetof(PerchEnterLocal, waitPhase) == 0x1dc &&
              offsetof(PerchEnterLocal, checkLedge) == 0x1df && sizeof(PerchEnterLocal) == 0x1e0);

// The calls of PerchEnterLocal::CheckTransitions 0x134e2e0 and its jump 0x134e780, in the order they make them.
struct PerchEnterCheckEnv {
  virtual uint64_t Processor() = 0;       // 0x119f3f0(this)
  virtual bool PhaseDone() = 0;           // 0x3673dc0(this, 0)
  virtual bool AtTarget(uint64_t proc) = 0;  // 0x134d5d0(proc): within 0.01 m and 1 deg of 0x134d2e0's target
  virtual float TimeInPhase() = 0;        // State_TimeInPhase 0x3673d20(this, 0)
  virtual bool Tm4c0() = 0;               // tm vf+0x4c0(ref, 1)
  virtual bool Tm3e0() = 0;               // tm vf+0x3e0(8, 0, 0)
  virtual bool Tm2f0() = 0;               // tm vf+0x2f0
  virtual float TimeInState() = 0;        // State_TimeInState 0x3673d70(this)
  virtual Vec3 StickDir() = 0;            // 0x1136c70(tm)
  // 0x29e1050 / 0x29deee0 on [[this+0x130]+0x50] for action 0xd69724b0 with gate (0, hold, 0, 0.2, 0.2); false
  // without the graph or the binding.
  virtual bool JumpGate(float hold) = 0;
  // TransitionGroundJump tm vf+0x2a8(type, flags, null direction, d, window).
  virtual bool GroundJump(uint8_t type, uint32_t flags, const SwingJumpData* d, float window) = 0;
  virtual bool Jump(float window) = 0;    // TransitionJump tm vf+0xe0(window, 0, 1, ...)
  virtual bool Tm1c0() = 0;
  virtual bool Tm1f8() = 0;
  virtual bool Tm170(float window) = 0;
  virtual bool Tm260() = 0;               // tm vf+0x260(0, 1)
  virtual uint64_t Resolve(uint64_t handle) = 0;  // EntityHandle_Resolve 0x34d2d20
  // TransitionBeamIdle tm vf+0x6d8(entity, t, anim 0, flags, f40).
  virtual bool BeamIdle(uint64_t entity, float t, uint32_t flags, float f40) = 0;
};

// 0x134e2e0 (vf12): once the enter is done (PhaseDone or AtTarget; with waitPhase AtTarget alone also needs
// minPhaseTime of phase time), the exits, the jump 0x134e780 and the hand-off to BeamIdle with flags 0x10 (| 1 with
// waitPhase, | 4 with charge).
bool PerchEnterCheckTransitions(const PerchEnterLocal& L, const ledge::Entry& ref, PerchEnterCheckEnv& env);

// The perched entity's path for 0x1203420 / 0x1203340.
struct PerchPathEnv {
  // EntityHandle_Resolve(handle), its curve transform ([entity] with type byte +0x5f == 4) and its LedgePath component
  // 0xb1f8b70: null when any of them is missing, else the transform and *mode = the component's byte +0x87.
  virtual const ledge::CurveXform* Path(uint64_t handle, uint8_t* mode) = 0;
  virtual bool Custom(uint64_t handle) = 0;                          // component vf+0x58 (LedgePath 0xf98f20: false)
  virtual void Adjust(uint64_t handle, Vec3* point, Vec3* dir) = 0;  // component vf+0x60(point, dir)
  virtual Vec3 PlatformMotion(uint64_t handle, const Vec3& p) = 0;   // 0x3535670(EntityHandle_Resolve(handle), &p)
};
// 0x1203420(handle, t, fwd, point, dir, tangent): the path's point and unit tangent at t in world space (point 0 and
// tangent untouched without the path). dir = fwd, or with perch mode 2 the tangent's horizontal perpendicular on fwd's
// side; then the component's Adjust when Custom.
void PerchPathFrame(uint64_t handle, float t, const Vec3& fwd, Vec3* point, Vec3* dir, Vec3* tangent, PerchPathEnv& env);
// 0x1203340(actor, handle, t, point, tangent, fwd, platform): PerchPathFrame with fwd = the actor's forward when null
// (actor: identity 0xa019980 without one), dir dropped; platform: the platform motion taken out of point.
void PerchPathPoint(const Mat4& actor, uint64_t handle, float t, Vec3* point, Vec3* tangent, const Vec3* fwd,
                    bool platform, PerchPathEnv& env);

// 0x134d2e0(proc, point out, dir out): point and normal come from 0x1203340(proc +0x10 actor, ref.handle, ref.t) with
// ref = proc +0x100. dir is the actor's flattened forward, or the flattened way to point when that is more than 0.3 m;
// when Opposed(proc +0x178, up), it is -(proc +0x188) without its normal component, normalized.
Vec3 PerchEnterTargetDir(const Mat4& actor, const Vec3& point, const Vec3& normal, const Vec3& f178, const Vec3& f188);
// 0x134d5d0(proc): the actor is within 0.01 m of the target point and 1 degree of the target dir.
bool PerchEnterAtTarget(const Mat4& actor, const Vec3& point, const Vec3& dir);

// HeroStatePerchEnter processor fields (+0x10 actor, +0xf0 cache: +0x50 graph, +0xf8 mover; +0x100 ref).
struct PerchEnterProc {
  uint8_t f0[0x168];
  Mat4 start;          // +0x168 the actor's transform at OnEnter: up +0x178, forward +0x188, position +0x198
  Vec3 vel;            // +0x1a8
  uint8_t f1b4[0xc];   // request +0x3c
  float gravity;       // +0x1c0
  float decel;         // +0x1c4 horizontal speed lost per second
  float duration;      // +0x1c8 clip time of the alignment (event 0xfaac5e2, else the clip length)
  float f1cc;          // +0x1cc event 0x3bff28c9 (1e30 without)
  float rate;          // +0x1d0 clip rate
  uint16_t f1d4;       // +0x1d4
  uint8_t snapY;       // +0x1d6
  uint8_t ballistic;   // +0x1d7
  uint8_t clipDriven;  // +0x1d8
  uint8_t f1d9[7];
};
static_assert(offsetof(PerchEnterProc, vel) == 0x1a8 && offsetof(PerchEnterProc, gravity) == 0x1c0 &&
              offsetof(PerchEnterProc, rate) == 0x1d0 && offsetof(PerchEnterProc, snapY) == 0x1d6 &&
              sizeof(PerchEnterProc) == 0x1e0);

// The engine calls of the PerchEnter processor functions, each in the order its function makes them.
struct PerchEnterEnv {
  virtual Mat4 Actor() = 0;  // [[proc+0x10]] (identity 0xa019980 without one)
  virtual void PathPoint(Vec3* point, Vec3* normal) = 0;  // 0x1203340(actor, ref.handle, ref.t, point, normal, 0, 0)
  // ---- OnEnter 0x134ca10 and its setup 0x134cda0
  virtual void BaseEnter() = 0;  // HeroStateBeamBase vf11 0x1202d90: ref, perched entity off the mover's collision
  // 0x28ce180(graph, &h, anim, 0) and its instance (0x28b6720); false without one, else *length = instance +0x400.
  virtual bool ProbeClip(uint32_t anim, float* length) = 0;
  virtual float EventTime(uint32_t tag) = 0;  // EntityConfig_Range 0x3257000(actor, probed instance, tag)
  virtual Vec3 MoverVelocity() = 0;           // mover vf+0x80(&out, 0)
  virtual void ReleaseClip() = 0;             // 0x28cc150(graph, h)
  virtual void RequestClip(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0, 0)
  virtual void ActorEnter() = 0;  // 0x13daca0(actor), then the actor's z bias word +0x9c = -81 (0x2cf6400 on change)
  // ---- update 0x134d700
  virtual float ClipTime() = 0;  // layer 0 instance (Handle_Get(graph+0x70), 0x28b6720) +0x3f4 * +0x400
  virtual launch::RootDelta Root(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1)
  virtual void MoverUp(const Vec3& up) = 0;                 // 0x3509be0(mover+0x5f4, &up)
  // mover +0x628 = +0x624 = 4, +0x104 = up, +0x77c |= 4, then 0x3514690(mover, &disp, &rot).
  virtual void MoverPose(const Vec3& up, const Vec3& disp, const Mat3& rot) = 0;
  virtual float AnimTime() = 0;                             // 0x28cc750(graph, 0)
  virtual void SetAnimRate(float rate) = 0;                 // 0x28ce590(graph, rate, 0)
};

// 0x134cda0(proc, anim): false without anim or its clip. Otherwise the flight to the target (0x134d2e0) over
// tt = clamp(dist / max(speed toward it, 30), duration / 2, 3 duration): horizontal speed from max(current toward
// it, 1.25 x the average) decelerating to land on time, vertical speed signed like the height difference, gravity
// for the height; rate = duration / tt (1 under 0.05 s); snapY when vertical speed and gravity differ in sign and
// the apex comes after duration.
bool PerchEnterSetup(PerchEnterProc& p, uint32_t anim, PerchEnterEnv& env);
// 0x134ca10(proc, request): start = the actor's transform; ballistic = PerchEnterSetup(request anim); clipDriven
// = ballistic and request +0x4f; rate 1 with request +0x4e or clipDriven; the clip requested when ballistic.
void PerchEnterOnEnter(PerchEnterProc& p, const PerchEnterRequest& q, PerchEnterEnv& env);

// 0x134d700(proc, dt): moves the hero onto the perch target (0x134d2e0). clipDriven: the clip's root motion from
// the start frame, blended toward the target by clip time / duration (position linearly, rotation by MatSlerp
// from the identity). ballistic: the velocity under gravity with the horizontal speed decaying to 2 and the step
// limited to the target. Otherwise MoveTowardsV at 8 m/s. Never below the target's height except clipDriven.
// The clip rate goes to 1 once the clip time reaches duration.
void PerchEnterUpdate(PerchEnterProc& p, float dt, PerchEnterEnv& env);

// ---- Local lifecycle: OnEnter, batches and OnExit of the PerchEnter and BeamIdle Locals ----------------------------
// cam = [cache+0x108] (HeroCameraManager), aim = [cache+0x118] (AimAngleGeneratorLocal), graph = [cache+0x50],
// o = [cache+0xd8].
struct BeamLocalEnv {
  // ---- 0x12039b0 HeroStateBeamBaseLocal OnEnter, Inputs 0x1203a40
  virtual void BaseEnter() = 0;  // 0x3678b70(L, request)
  // 0x1218fe0: 0xfaa0a0(ref, handle, t, flag, &extra) from the request head.
  virtual void SetRef(uint64_t handle, const Vec3& extra, float t, bool flag) = 0;
  virtual uint32_t RefHandle() = 0;          // *0xf952b0(&h, ref, actor)
  virtual const Mat4* ActorMatrix() = 0;     // [actor+0], null without one
  virtual Vec3 StickDir() = 0;               // 0x1136c70(tm, &v): tm +0x760
  virtual float StickMag() = 0;              // 0x1136cb0(tm): tm +0x7d4
  // 0x1203c30 (BeamRefreshSides with the config 0x29bd7b0(+0x148) resolves).
  virtual void RefreshSides() = 0;
  virtual void EnsureBeamCollision() = 0;    // 0x28a42c0(actor, HeroBeamCollision 0xb1f12f0, 0): find or create
  // ---- 0x120a330 BeamIdleLocal OnEnter
  virtual void ClearCache2d8() = 0;          // [cache+0x2d8] +0x240 = -1 when present
  // 0x29b9ef0(L, {0x120b180, message [0xba45e18], 0x10101}): on that message the Local's lookDelay = -1.
  virtual void RegisterLookReset() = 0;
  virtual float GraphFloat(uint32_t hash) = 0;           // 0x28d2a10(graph+0x70, &v, hash, 1) with v = 0: v
  virtual void SetGraphFloat(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  virtual void GraphReset() = 0;                         // 0x28cb150(graph, 0)
  // ---- 0x1204d00 BeamIdleLocal batch A, 0x120b370 batch B and its camera look 0x1204d70
  virtual void BaseBatchA(float dt) = 0;   // 0x1219370: 0x29ba030(L, 0xb2386e0, 0, dt), 0xfaa060(ref), 0xfa3f90(entity)
  virtual void BaseBatchB(float dt) = 0;   // 0x12193c0
  virtual bool HasCombat() = 0;            // 0x115c720(o)
  virtual bool Q115dd50() = 0;             // 0x115dd50(o)
  virtual uint32_t Cache128F68() = 0;      // [[cache+0x128] +0x68]
  virtual bool ProcPhase5() = 0;           // 0x1209130(processor): its anim phase is 5
  virtual void ProcHold(bool on) = 0;      // processor +0x1a8 bit 1
  virtual float CameraTurnX() = 0;         // cam vf+0x90
  virtual float CameraTurnY() = 0;         // cam vf+0x98
  virtual void AimFlag(bool on) = 0;       // aim +0x1b4 bit 5 (when present)
  virtual float TimeInState() = 0;         // State_TimeInState 0x3673d70(L)
  virtual void AimUpdate() = 0;            // 0xf68eb0(aim, 0)
  virtual float AimYaw() = 0;              // aim vf+0x58
  virtual float AimPitch() = 0;            // aim vf+0x50
  virtual int32_t GraphInt(uint32_t hash) = 0;  // 0x28d2a10(graph+0x70, &v, hash, 0) with v = 0: v
  virtual uint64_t LayerInstance() = 0;    // EntityRegistry_Lookup(0xba9da60, Handle_Get(graph+0x70)); 0 when none
  virtual uint32_t InstanceClass(uint64_t inst) = 0;  // inst +0
  // inst +4 &= ~0x2000000, then 0x28db050(inst, v, hash); InstanceDone: inst +4 |= 0x2000000.
  virtual void InstanceFloat(uint64_t inst, uint32_t hash, float v) = 0;
  virtual void InstanceDone(uint64_t inst) = 0;
  // ---- 0x120afd0 BeamIdleLocal OnExit
  virtual void BaseExit() = 0;             // 0x1219040
  // When cam is present: cam +0x1214 = Driver_ActorPosition([cam+0x3a8]), +0x1228 = +0x788, +0x1220 = 0.05,
  // +0x1224 = 1.5, +0x122c = +0x122d = 1.
  virtual void CameraJumpBlend() = 0;
  // ---- PerchEnterLocal
  virtual Vec3 ActorPosition() = 0;        // Driver_ActorPosition 0x29ba760(L)
  virtual float EventTime(uint32_t tag) = 0;  // 0x3256ed0(actor, tag, 0)
  virtual float TimeInPhase() = 0;         // State_TimeInPhase 0x3673d20(L, 0)
  virtual bool AtTarget() = 0;             // 0x134d5d0(processor)
  // cam vf+0xc0(&id, 0x107dad0([cache+0x80]) +0x1ac, "Perch Entry Impact", 1, 1); false without cam or [cache+0x80].
  virtual bool PlayImpact() = 0;
};

// 0x1203a40 (the Locals' vf+0x98): actorBlock = the actor matrix (0xa019980 identity without one), stick direction
// and magnitude.
void BeamInputs(BeamBaseLocal& L, BeamLocalEnv& env);
// 0x12039b0(L, request): base OnEnter, ref from the request head, f148, Inputs, RefreshSides, the actor's
// HeroBeamCollision, look blends 0.5 with the springs moving, shortTime = 0.
void BeamBaseLocalEnter(BeamBaseLocal& L, const LedgeRequestHead& head, BeamLocalEnv& env);
// 0x120a330(L, request): lookDelay 1.5 with request +0x44 or +0x4b, else -1. +0x44: the look blends go to the
// graph; neither: they are read from it and the graph reset.
void BeamIdleLocalOnEnter(BeamIdleLocal& L, const BeamIdleRequest& q, BeamLocalEnv& env);
// 0x1204d00(L, dt), BeamIdle's batch A and the start of BeamMove's: shortTime counts the time with neither finder
// side above 0.5 (0 when either is NaN); Inputs; RefreshSides.
void BeamBaseLocalBatchA(BeamBaseLocal& L, float dt, BeamLocalEnv& env);
// 0x1204d70(L, dt): the look blends follow the aim yaw / pitch (springs, snapped when they stop or in combat) into
// the graph and the layer instance (yaw mirrored on clips 0xf0d04aa7 / 0xc8a42f82 / 0x6ef065cd with graph int
// 0x65df552d).
void BeamLook(BeamBaseLocal& L, float dt, BeamLocalEnv& env);
// 0x120b370(L, dt): lookDelay 0 in combat; lookHold 0.5 s after camera input (processor flags bit 1); aim flag bit
// 5 latched with anim phase 5 until camera input; once TimeInState >= lookDelay, BeamLook.
void BeamIdleLocalBatchB(BeamIdleLocal& L, float dt, BeamLocalEnv& env);
// 0x120afd0(L): base OnExit, aim flag bit 5 off, CameraJumpBlend after a ground jump.
void BeamIdleLocalOnExit(BeamIdleLocal& L, BeamLocalEnv& env);
// 0x134e190(L, request): BeamBaseLocalEnter; impactTime 1e30; waitPhase and minPhaseTime (-1: from the anim event
// in the batch; 1e30) from the request anim; impact / charge / checkLedge from the request; entryDir = unit vector
// from the hero to the perch point (the raw difference when zero).
void PerchEnterLocalOnEnter(PerchEnterLocal& L, const PerchEnterRequest& q, const ledge::Entry& ref,
                            BeamLocalEnv& env);
// 0x134ea20(L): while minPhaseTime < 0 it and impactTime come from the anim events 0x3bff28c9 (1e30 when negative)
// and 0xfaac5e2; then 0x134eaa0(L, false).
void PerchEnterLocalBatch(PerchEnterLocal& L, BeamLocalEnv& env);
// 0x134e570(L): base OnExit, 0x134eaa0(L, true). 0x134eaa0(L, force): with impactPending, once the phase time
// reaches impactTime (when >= 0) or at the target (or force) the impact effect plays and clears impactPending.
void PerchEnterLocalOnExit(PerchEnterLocal& L, BeamLocalEnv& env);

}  // namespace msm2::state

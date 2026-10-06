// HeroStateWebLineFire's processor (docs/re/web-strike.md): the state TransitionWebLineFire (msm2/web_line_fire.h)
// requests (ClassInfo 0xb23f190, 0x1e0 bytes). It plays the fire clip, keeps a WebLineEventManager on the hero aimed at
// the target (its StartWebLineEvent spawns the line), plans and runs the hero's motion while firing (vf23 0x1287470,
// vf24 0x12878f0 over MoverStandard_Move), turns him to the target and, when the line has reached it, sends the target
// its web strike / yank reaction (0x1289350) and plays the attach and pull clips. The Local (state_web_line_fire_local.h)
// drives it with HeroStateWebLineFireTargetAction / HeroStateWebLineYankReactionAction messages: here TargetAction() /
// YankReaction().
//
// The processor keeps MSM2's byte layout (the oracle compares it). Engine calls go through WebLineFireEngine, one virtual
// per MSM2 call or fixed call group, named where declared.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/web_line_fire.h"

namespace msm2::state {

// TimedValue<u8> (0xc bytes): 0x3676910 sets it, 0x3676890 its age.
struct WlfTimedByte {
  uint8_t value;    // +0x0
  uint8_t prev;     // +0x1
  uint8_t flags;    // +0x2
  uint8_t pad3;
  float time;       // +0x4
  uint32_t handle;  // +0x8
};
static_assert(sizeof(WlfTimedByte) == 0xc);

// HeroStateWebLineFire (0x1e0). +0x00 .. +0xff are the State / HeroStateBase words the engine owns.
struct WebLineFireProc {
  uint8_t base[0x100];
  WlfTimedByte phase;    // +0x100 0 firing, 1 attached (0x1288f40)
  uint32_t mode;         // +0x10c 0, 1 strike, 2 pull (TargetAction 0x35ab6d5e)
  uint32_t sweep[2];     // +0x110 the obstacle sweeps (0xffff none)
  Vec3 sweepSide;        // +0x118 (x, 0, z)
  uint32_t manager;      // +0x124 the WebLineEventManager's handle
  uint32_t awareness;    // +0x128 the target's SkirmishAwareness handle
  uint32_t target;       // +0x12c the target's id
  uint32_t move;         // +0x130 the WAM move (data +0x2f)
  uint32_t f134;         // +0x134 data +0x2b
  uint32_t stance;       // +0x138 data +0x33
  uint32_t lineFrame;    // +0x13c 0xc10e6f4 when the fire clip reached its line event
  uint32_t pullTag;      // +0x140 tag 0xc082b23 (0xb9161f1f; 0x1d2e1462 with TargetData +0x4c bit 7)
  uint32_t anim[3];      // +0x144 fire, attach, pull clip classes
  uint32_t subLocation;  // +0x150 the WAMTarget sub-location (0xfddcd0 +0x1c)
  Vec3 toTarget;         // +0x154 the XZ heading to the target
  Vec3 targetPos;        // +0x160
  uint32_t stanceKind;   // +0x16c 0, 1 (0x28320e0e), 2 (0xa037459e / 0xcebd9429), 3 (0x2500434)
  uint32_t yankType;     // +0x170 (YankReaction 0xb7608200)
  uint32_t yankHit;      // +0x174 (YankReaction 0xbd757438)
  float lineTime;        // +0x178 the fire clip's StartWebLineEvent time
  float attachTime;      // +0x17c the attach clip's 0xc34cc0cc time
  Vec3 dataDir;          // +0x180 data +0x4f
  Vec3 up;               // +0x18c the hero's up (mover +0x600), slerped to world up
  Vec3 vel0;             // +0x198
  Vec3 vel;              // +0x1a4
  float accelY;          // +0x1b0
  float decelXZ;         // +0x1b4
  float duration;        // +0x1b8
  float minDy;           // +0x1bc
  float maxDy;           // +0x1c0
  float dy;              // +0x1c4
  uint8_t pad1c8[4];
  uint32_t pullClass;    // +0x1cc
  float pullStart;       // +0x1d0
  float pullEnd;         // +0x1d4
  uint8_t flags0;        // +0x1d8 bit 0 rate set, 1 line event, 2 pull event, 3 face clip, 4 no hit react,
                         //        5 stop, 6 attached, 7 no target
  uint8_t flags1;        // +0x1d9 bit 0 user state 8, 1 react, 2 manager counts, 3 data, 4 slope, 5 data, 6 / 7 data
  uint8_t flags2;        // +0x1da
  uint8_t pad1db[5];
};
static_assert(sizeof(WebLineFireProc) == 0x1e0 && offsetof(WebLineFireProc, mode) == 0x10c &&
              offsetof(WebLineFireProc, manager) == 0x124 && offsetof(WebLineFireProc, anim) == 0x144 &&
              offsetof(WebLineFireProc, toTarget) == 0x154 && offsetof(WebLineFireProc, lineTime) == 0x178 &&
              offsetof(WebLineFireProc, vel) == 0x1a4 && offsetof(WebLineFireProc, pullClass) == 0x1cc &&
              offsetof(WebLineFireProc, flags0) == 0x1d8);

// .data words the processor reads.
struct WlfGlobals {
  float f8078;  // 0x99e8078 (1.0): the stance kinds' decel time scale
  float f807c;  // 0x99e807c (0.5): its cap
  float f190c;  // 0x99c190c (0.65): the collider touch time
};

struct WebLineFireEngine {
  virtual ~WebLineFireEngine() = default;
  // ---- the state machine and clocks
  virtual void StateOnEnter() = 0;          // State_OnEnter 0x3673ab0
  virtual void ProcessorBaseOnExit() = 0;   // 0x3674a80
  virtual void InitProcessor() = 0;         // HeroState_InitProcessor 0x119deb0
  virtual void BaseEvent() = 0;             // HeroStateBase vf15 0x119dfd0 on the message
  virtual void AddEventHandler() = 0;       // 0x29b9ef0(this, {0x1288730, key [0xba45ee0]})
  virtual float TimeInState() = 0;          // State_TimeInState 0x3673d70
  virtual float TimeInPhase() = 0;          // State_TimeInPhase(this, 0)
  virtual float PhaseClock() = 0;           // 0x3676910's time source for +0x100
  virtual uint32_t Frame() = 0;             // 0xc10e6f4
  // ---- ids and actors
  virtual uint32_t IdOfHandle(uint64_t handle) = 0;  // 0x34d2e50
  virtual uint64_t Resolve(uint32_t id) = 0;          // 0x28a8970
  virtual Vec3 ActorPosition(uint64_t actor) = 0;     // [actor] +0x30 (the static (-1048576) x3 without)
  virtual Vec3 HeroPosition() = 0;                    // Driver_ActorPosition 0x29ba760
  virtual Mat4 HeroMatrix() = 0;                      // [[this+0x10]], identity 0xa019980 without
  // ---- the WAM move and the HeroMeleeManager [cache+0x178]
  virtual bool MoveExists(uint32_t move) = 0;         // 0xfbe2c0
  virtual uint32_t MoveVariety(uint32_t move) = 0;    // [move +0x98] +0x14
  virtual bool MoveLineFire(uint32_t move, uint8_t* f2c) = 0;  // [[move+0x90]+0x258] vf+0x40(0x741c8ae2) and +0x2c
  virtual void MeleeMoveStart(uint32_t move) = 0;     // 0x10b87a0([cache+0x178], move, 5)
  virtual bool MeleeManager() = 0;                    // [cache+0x178] != 0
  virtual void MeleeMoveEnd() = 0;                    // 0x10b81f0
  virtual const uint8_t* MeleeConfig() = 0;           // 0x10b7370: HeroMeleeConfig
  virtual bool AimVariant() = 0;                      // [cache+0xb8] && (0x11389b0 || 0x11387d0)
  virtual const uint8_t* MotionVariant(const uint8_t* rec, uint32_t i) = 0;         // 0x19411e0
  virtual const uint8_t* MotionVariant1941180(const uint8_t* rec, uint32_t i) = 0;  // 0x1941180
  // ---- the mover [cache+0xf8]
  virtual uint8_t* Mover() = 0;                       // null without
  virtual Vec3 MoverVelocity() = 0;                   // mover vf+0x80(&v, 1)
  virtual void MoverSetF5c8(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50
  virtual void MoverFacing(const Vec3& up) = 0;       // 0x3509be0(mover +0x5f4, up)
  virtual void MoverMove(const Vec3& disp, const Vec3& face, bool rootOnly) = 0;  // MoverStandard_Move(.., 0)
  // ---- the hero's other components
  virtual void ActorFlag80(bool set) = 0;             // 0x35206b0 / 0x351fc80(actor, 0x80)
  virtual void ActorFocus(bool on) = 0;               // 0xafa480 / 0xafa4a0(actor)
  virtual void Cache310() = 0;                        // [cache+0x310] && 0xf194a0(c, 0, -1)
  virtual void Cache140(bool on) = 0;                 // 0xf2b350 / 0xf2b220([cache+0x140])
  virtual bool Cache260() = 0;                        // [cache+0x260] != 0
  virtual uint32_t Cache260Count() = 0;               // 0x1161fd0([cache+0x260])
  virtual const uint8_t* LineFireTracker() = 0;       // the hero's HeroWebLineFireTracker 0xb23f290 (+0x48)
  virtual bool AwarenessOn(uint64_t target, uint32_t* handle) = 0;  // SkirmishAwareness 0xae7ecb0: 0xa49560(c, 0), +0x1c
  virtual void AwarenessOff(uint32_t handle) = 0;     // 0x29bd7b0 + 0xa49560(c, 1)
  virtual void StrikeTarget(uint64_t target, bool on) = 0;  // TimedTraversalStrikeTarget 0xad997b0: 0x62a240 / 0x62a1a0
  virtual bool NextIs(uint64_t next, uint32_t classInfo) = 0;  // ClassInfo_IsA(next, cls)
  virtual void ReleaseManager(uint32_t* handle) = 0;  // 0x29bd730(&+0x124)
  virtual bool TargetDataFlag(uint64_t target) = 0;   // TargetData 0xc24ffc0 +0x4c bit 7 (false without)
  // ---- the anim graph [cache+0x50]
  virtual bool HasGraph() = 0;                        // [cache+0x50] != 0
  virtual void GraphRestart() = 0;                    // 0x28cb150(g, 0)
  virtual void GraphTag(uint32_t tag, uint32_t value) = 0;  // 0x28ce990
  virtual void GraphRate(float rate) = 0;             // 0x28ce590(g, rate, 0)
  virtual void GraphRequest(uint32_t cls, float blend) = 0;  // AnimGraph_Request(g, &h, cls, 0, blend, 0)
  virtual float GraphTime() = 0;                      // 0x28cc750(g, 0)
  virtual float GraphDuration() = 0;                  // 0x28cc330(g, 0)
  virtual void GraphRootDelta(float out[5]) = 0;      // 0x28ccad0(g, &out)
  virtual float ClipEvent(uint32_t key) = 0;          // 0x3256ed0(actor, key, 0)
  virtual float ClassDuration(uint32_t cls) = 0;      // 0x3256990(g, cls)
  virtual void CurrentClipFlags() = 0;                // Handle_Get / 0x28b6720 / 0x28db0d0(0xb9381d66, 1) / 0x28daca0(0x5398d53b, 1)
  virtual bool CurrentClipEntry() = 0;                // Handle_Get / 0x28b6720 non-null
  virtual float ClassStartTime(uint32_t cls) = 0;     // 0x28cc2b0(g, 0, cls)
  virtual bool GraphReady() = 0;                      // 0x28cd810
  virtual bool GraphHas(uint32_t cls) = 0;            // 0x28cc1a0(g, cls) != 0
  virtual void GraphSetTime(float t) = 0;             // 0x28ce660(g, t, 0)
  virtual float ClipRange(uint32_t key) = 0;          // Handle_Get / 0x28b6720 / EntityConfig_Range(actor, e, key)
  virtual void GraphMotion(float out[8]) = 0;         // 0x425ee0(g, &out): +0x14 .. +0x1f the root translation
  virtual void GraphFace(Vec3* dir, const uint8_t req[0x1b]) = 0;  // 0x28c8f30(g, &dir, &req)
  // ---- the combat location [cache+0x1f0] and the facing component [cache+0x1f8]
  virtual uint32_t Stance() = 0;                      // 0xfb9650
  virtual void StanceSet(uint32_t stance) = 0;        // 0xfbb0a0
  virtual bool UserState8() = 0;                      // 0xfb94e0(c, 8)
  virtual void FaceReset() = 0;                       // 0x1160dc0
  virtual void FaceToward(float dt, const Vec3& pos) = 0;  // 0x1160dd0(c, -180, 180), 0x11618b0(c, dt, &pos, 0)
  // ---- the HeroRangedTargetProcessor [cache+0x138] and Collider [cache+0x130]
  virtual bool TargetValid(uint32_t id) = 0;          // 0x10de410
  virtual bool HasCollider() = 0;                     // [cache+0x130] != 0
  virtual const uint8_t* CollEntry(uint32_t id) = 0;  // 0x10d2f20(coll, id, -1)
  virtual void CollTouch(uint32_t id, float t) = 0;   // 0x10d7780(coll, id, t)
  // ---- the WebLineEventManager (+0x124) and its WebLineLocation (+0x58)
  virtual const uint8_t* Manager(uint32_t handle) = 0;  // 0x29bd7b0 (+0xc0 spawns, +0xc4 first spawn frame)
  virtual void ManagerStop(uint32_t handle) = 0;      // 0x1032b30
  virtual bool LineNear(uint32_t handle, Vec3* out) = 0;  // 0x1032d80 (0x1160700 on +0x58)
  virtual bool LineFar(uint32_t handle, Vec3* out) = 0;           // 0x1032d70
  virtual uint32_t LocEntity(uint32_t handle) = 0;    // 0x11602a0(m +0x58, &id)
  virtual bool LocAttached(uint32_t handle) = 0;      // 0x1161370(m +0x58)
  virtual bool ManagerSide(uint32_t handle, uint32_t side) = 0;  // 0x1032ed0(m, side)
  virtual void LocSetAttached(uint32_t handle, uint32_t side) = 0;  // 0x1161030(m +0x58, 0, side)
  virtual void LocSetEntityJoint(uint32_t handle) = 0;  // 0x1160ea0(m +0x58, 0)
  virtual void LocSetJoint(uint32_t handle, uint32_t joint) = 0;  // 0x1160f00(m +0x58, joint, 0)
  // 0x1288350's: a WebLineLocation on the target (0x34d2b30, 0x1160d50, 0x11610d0(loc, id), 0x1161130(loc, 0)), the
  // manager added with it (0x1032080, 0x28a42c0(hero, 0xb21e980, desc) -> +0x1c), the location's point copied
  // (0x115fa80 / 0x1160f90(loc, p, 2)) and 0x1032f00(manager, loc).
  virtual void LocNew(uint32_t target) = 0;
  virtual uint32_t ManagerAdd() = 0;
  virtual void LocCopyPoint() = 0;
  virtual void ManagerSetLocation(uint32_t handle) = 0;
  // The target's WAMTarget (0xb2173d0) with 0xfdd920; the WAM web strike query 0xfc5590 / 0xfc7740(picker, q, 2, 3,
  // target, 0x20, 0) (the move on success); the move's HeroStateType IsA WebStrikeIntro (0xfbe2c0, vf+0x40, non-null)
  // and its follow-up 0xfc8c70(picker, &out, move); the sub-location 0xfddcd0(wamTarget, hero, move) +0x1c.
  virtual bool WamTargetActive(uint64_t target) = 0;
  virtual void WebStrikeQuery(uint64_t target, uint32_t* move) = 0;
  virtual bool MoveIsStrike(uint32_t move) = 0;
  virtual uint32_t FollowMove(uint32_t move) = 0;
  virtual bool SubLocation(uint64_t target, uint32_t move, uint32_t* sub) = 0;
  // The target's HitReactGame (0xadf08f0): false without; 0x69a440(c, 0, 0, yankHit, hero handle, 0).
  virtual bool TargetYankHit(uint64_t target, uint32_t yankHit) = 0;
  // ---- collision
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, uint64_t target) = 0;  // Coll_IssueSweep(r 0.4, 2)
  virtual bool SweepNormal(uint32_t handle, Vec3* normal) = 0;  // Coll_GetResult with +0xa != 0, 0x2bf1960(r, 0)
  // ---- the line events (0x1289350): the hero's 0x7507304a message (+0x13c 0x8eed688b); the target's 0x1d48f03d
  // message (+0x168 stance, +0x138 the far end when there is one); its HitReactGame packet (0xbe0e90 with the line's
  // ends, else 0xbe0df0; kind 0xf the line reached it, 0x20 the pull; +0x160 bit 30, flags 0x80000; tag 0x216ac58e).
  virtual void HeroLineMessage() = 0;
  virtual void TargetLineMessage(uint64_t target, uint32_t stance, const Vec3* farEnd) = 0;
  virtual bool TargetHitReact(uint64_t target) = 0;
  virtual void TargetHitPacket(uint64_t target, uint32_t kind, const Vec3* farEnd, const Vec3& nearEnd, bool tag) = 0;
  // ---- platforms and the motion's other modifiers
  virtual bool Platform() = 0;                        // [cache+0x100] != 0
  virtual Vec3 PlatformPoint(const Vec3& p) = 0;      // Platform_TransformPoint 0x3533c10
  virtual Vec3 PlatformDir(const Vec3& from, const Vec3& dir) = 0;  // 0x3533ae0
  virtual Vec3 GroundAdjust(const Vec3& up, const Vec3& disp) = 0;  // 0x145a970(&up, actor, &disp, 1)
  virtual void Cushion(const Vec3& up, float dt, Vec3* disp) = 0;   // CeilingCushioner 0xae90720: 0xafa230
  virtual bool SlopeHold() = 0;                       // 0xf0c660(actor, .., 0.75, 0.75)
  virtual void SlopeSet(const Vec3& disp) = 0;        // 0xf0cb50(actor, &disp)
};

// The processor's entries.
void WlfInitProcessor(WebLineFireProc& p, WebLineFireEngine& e);                       // vf10 0x1286630
void WlfOnEnter(WebLineFireProc& p, const WebLineFireData& d, const WlfGlobals& g,
                WebLineFireEngine& e);                                                 // vf11 0x1286710
void WlfOnExit(WebLineFireProc& p, uint64_t next, WebLineFireEngine& e);               // vf13 0x1286c20
void WlfUpdate(WebLineFireProc& p, float dt, const WlfGlobals& g, WebLineFireEngine& e);  // batch 0x12897d0
// HeroStateWebLineFireTargetAction (vf15 0x1286e00): the fields the message carries.
struct WlfTargetMsg {
  bool hasTarget;
  uint64_t target;   // 0x98554e8c
  bool hasF134;
  uint32_t f134;     // 0x82665f99
  bool hasAttach;    // 0x95a9dad3 (read only with the target)
  bool hasMode;
  uint32_t mode;     // 0x35ab6d5e
};
void WlfTargetAction(WebLineFireProc& p, const WlfTargetMsg& m, WebLineFireEngine& e);
// HeroStateWebLineYankReactionAction: 0xbd757438 -> +0x174, 0xb7608200 -> +0x170 (null when the message lacks it).
void WlfYankReaction(WebLineFireProc& p, const uint32_t* yankHit, const uint32_t* yankType, WebLineFireEngine& e);

}  // namespace msm2::state

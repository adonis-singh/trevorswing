// HeroStateBeamMove (processor 0xb237d90, 0x1b8 bytes; Local 0xb237e90, 0x2b0 bytes): the walk along a perch
// beam that BeamIdle's 0x1204860 requests. docs/re/abilities/perch.md "BeamMove".
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/state_beam.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// StateValue (0x3676910 sets it, 0x3676890 reads the seconds since): the walk phase.
struct BeamMovePhase {
  int8_t value;    // +0x1c8 0 pick the start clip, 1 start clip, 2 walk, 3 stop clip
  int8_t prev;     // the value before the last change
  uint8_t flags;   // bit 0 set by every set (cleared by 0x120dd90), bits 1-3 the clock source
  uint8_t pad;
  float time;      // +0x1cc clock at the last set
  uint32_t clock;  // +0x1d0 entity clock handle
};

struct BeamMoveLocal {
  BeamBaseLocal b;
  BeamMovePhase phase;   // +0x1c8
  int32_t clip;          // +0x1d4 the playing clip's hash, 0 while walking (graph 0xfaf1bd0)
  uint32_t anim;         // +0x1d8 the request's clip hash, the first start clip
  int32_t variant;       // +0x1dc the clip's 0xbcb74ebf variant (graph 0xbcb74ebf)
  float pitch;           // +0x1e0 the beam's pitch in degrees, positive up the way the actor faces (graph 0x419f8944)
  uint8_t turnStart;     // +0x1e4 the start clip began while turning (graph 0x860eb7a1)
  uint8_t pad1e5[3];
  float stopTime;        // +0x1e8 the clip's 0x3bff28c9 event range (stop phase), -1 until read (0x120f500)
  float event1ec;        // +0x1ec clip events 0x3889fb34, 0x54638a5f, 0x372bbe14, 0xdaec0b0d (0x120f500)
  float event1f0;
  float startTime;       // +0x1f4 0x372bbe14 (start phase)
  float event1f8;
  Vec3 startFacing;      // +0x1fc the facing a turning start clip rotates from (0x120dd90)
  Vec3 graphFacing;      // +0x208 the facing the graph's facing request 0x28c8f30 last returned (0x120dd90)
  float rootScale;       // +0x214 scale on the clip's root-motion speed in the stop phase (0x120e520)
  ledge::Entry next;     // +0x218 the ref the walk blends onto (0xf93d70 / NextBeam 0x1203f70)
  float nextBlend;       // +0x25c 0..1 toward next
  Vec3 offset;           // +0x260 hero position minus the ref point
  float offsetVy;        // +0x26c vertical speed of the offset, at most -4 at OnEnter
  float gaitTime;        // +0x270 seconds in the walk gait in phase 2 (a run or sprint drops to walk after 0.2)
  float slowTime;        // +0x274 seconds the wanted gait has been below the current one in phase 1
  int32_t gait;          // +0x278 0x17 walk, 0x18 run, 0x19 sprint; -1 unset (graph 0x8011f4c8)
  int32_t moverMode;     // +0x27c 0x10bac40([cache+0xf0])
  float speed;           // +0x280 graph 0x16753237
  float accel;           // +0x284
  Vec3 lastDir;          // +0x288 stick direction used when the stick is released
  float f294;            // +0x294
  float idleTime;        // +0x298 seconds without stick along the beam
  float turnTime;        // +0x29c seconds of stick against the walk direction
  float lowTime;         // +0x2a0 seconds with the stick below 0.7
  float walkoffTime;     // +0x2a4 seconds of side input (BeamWalkConfig +0x164)
  float cameraTurn;      // +0x2a8 hold after the camera yaw jumped more than 45 degrees
  // +0x2ac bit 1 request +0x40 clear, bit 3 reset the clip events, bit 4 blending onto next, bit 5 the stick
  // turned toward a nearby path point, bit 6 the finder's 0xf93c60
  uint8_t f2ac;
  // +0x2ad bit 3 stick along +tangent, bit 4 along -tangent, bit 5 walking along +tangent, bit 6 turning
  uint8_t f2ad;
  // +0x2ae bit 1 sprint in mover mode 1, bit 2 sprint held, bit 4 stop, bit 5 request +0x42, bit 7 request +0x43
  uint8_t f2ae;
  uint8_t f2af;
};
static_assert(offsetof(BeamMoveLocal, clip) == 0x1d4 && offsetof(BeamMoveLocal, stopTime) == 0x1e8 &&
              offsetof(BeamMoveLocal, next) == 0x218 && offsetof(BeamMoveLocal, offset) == 0x260 &&
              offsetof(BeamMoveLocal, gait) == 0x278 && offsetof(BeamMoveLocal, speed) == 0x280 && offsetof(BeamMoveLocal, lastDir) == 0x288 &&
              offsetof(BeamMoveLocal, cameraTurn) == 0x2a8 && sizeof(BeamMoveLocal) == 0x2b0);

// ---- vf10 0x120cdf0 -----------------------------------------------------------------------------------------------

struct BeamMoveInitEnv {
  virtual void BaseInit() = 0;        // LedgePath Local vf10 0x1218fb0: driver activation, +0x140 (b.ref) = [cache+0x278] + 0x48
  virtual Mat4 ActorTransform() = 0;  // [[+0x10]] (.data 0xa019980 identity without one)
  virtual uint32_t EntityClock() = 0;  // 0x29ba730: the actor's clock handle (+8 & 0x7ff) << 20 | (+0xc & 0xfffff)
  virtual float PhaseClock() = 0;     // the clock StateValue_Set 0x3676910 stamps
};

// The Local's init before OnEnter: base init; speed, clip, anim, pitch, turnStart, accel, lastDir, nextBlend and the
// side / idle / turn / camera timers 0; variant, gait, f294 and the five clip event times -1; gaitTime 9, rootScale 1;
// both facings the actor's forward; +0x2ac & 0x40, +0x2ad & 0x39 | 1, +0x2ae & 0x50 | 9, +0x2af | 1; phase 0 on the
// entity clock (clock source bits 4).
void BeamMoveLocalInit(BeamMoveLocal& L, BeamMoveInitEnv& env);

// ---- inputs 0x1210620 ----------------------------------------------------------------------------------------------

// The phase clocks.
struct BeamMovePhaseEnv {
  virtual float TimeInPhase() = 0;     // State_TimeInPhase 0x3673d20(this, 0)
  virtual float PhaseTime() = 0;       // 0x3676890(+0x1c8)
};

// The engine calls of 0x1210620, in the order it makes them.
struct BeamMoveInputEnv : BeamMovePhaseEnv {
  // vf+0xb0 0x120db50: StickWorldDirection 0x144e060 with stick::Args{realign 1, window, dead zone .data 0x99c1824
  // (0.12), up null, kMoveX, kMoveY, 0, snap 1, 0}.
  virtual Vec3 Stick(float window) = 0;
  virtual float StickMagnitude() = 0;  // InputQueryByHash 0x144da50(actor, 0, 0x4453c00, 0x73420c96, 0xcf8dea56)
  virtual void ActorBlock(uint8_t out[0x40]) = 0;  // the 0x40 bytes at the actor's [+0] (0xa019980 when null)
  virtual int32_t MoverMode() = 0;     // 0x10bac40([cache+0xf0])
  // [cache+0x130]+0x50 input, its 0x29e1050 binding of kSprint 0x83646ce7 and Input_AnalogAbove 0x29df9b0; false
  // without either.
  virtual bool Sprint() = 0;
  // 0xf93d70(finder 0x29bd7b0(+0x148), 3, 1): the path entry 3 m ahead, or null.
  virtual const ledge::Entry* FinderAhead() = 0;
  virtual bool FinderEnd() = 0;        // 0xf93c60(finder, &0xfa5480 entry, 2)
  virtual float CameraYawDelta() = 0;  // [cache+0x108] vf+0x90
  virtual bool EnvironmentAllows() = 0;  // 0x144ec00(actor, &tm +0x760), as BeamMoveEnv
};

// The stick (averaged over 0.14 s; the unaveraged one when that is zero, then lastDir), its magnitude, the actor block, the walk
// direction bits (+0x2ad) from the stick within inputMotionAngle + 5 of the tangent, the next ref while blending, or a
// path point up to 3 m ahead the stick turns toward, and the timers and stop bit (+0x2ae bit 4). tmStickMag is
// TM +0x7d4 (the gate 0x1138380 in the stop phase).
void BeamMoveInputs(BeamMoveLocal& L, float dt, float inputMotionAngle, float tmStickMag, BeamMoveInputEnv& env);

// ---- clip events 0x120f500 ------------------------------------------------------------------------------------------

struct BeamMoveEventEnv {
  // The actor's component 0xba9e3a0, its clip id 0x28ce180(component, &id, clip, 1), the asset 0x28b6720(0xba9da60,
  // id) and EntityConfig_Range 0x3257000(actor, asset, 0x3bff28c9); false when the component or asset is missing.
  virtual bool StopRange(int32_t clip, float* out) = 0;
  virtual float EventTime(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
};

// In phases 1 and 3, the clip event times still negative (all of them after +0x2ac bit 3), with their fallbacks.
void BeamMoveEvents(BeamMoveLocal& L, BeamMoveEventEnv& env);

// ---- gait and speed 0x120ee00 -------------------------------------------------------------------------------------

// 0x107cb80([cache+0x80], 10) +0x20: the beam walk speeds.
struct BeamMoveSpeeds {
  float runStick;                       // +0x20 stick magnitude above which mover modes 1 / 4 run
  float walkMin, walkMax;               // +0x24 walk speed from stick 0 to runStick
  float runMin, f30, runMax;            // +0x2c run speed from runStick to 1
  float sprintMin, f3c, sprintMax;      // +0x38 sprint speed from stick 0.3 to 0.95
};

// The gait the stick, the mover mode and the sprint bits ask for, kept while turning or stopping, held by the start
// phase's timers (+0x2ac bits 2 / 3) and the lock (+0x2ac bit 7), and the speed for it, negative when walking against
// the tangent. reset sets the gait at once.
float BeamMoveSpeed(BeamMoveLocal& L, float dt, bool reset, const BeamMoveSpeeds& c, BeamMovePhaseEnv& env);

// ---- motion 0x120e520 ------------------------------------------------------------------------------------------------

struct BeamMoveMotionEnv : BeamMovePhaseEnv {
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(&v, 1)
  virtual Vec3 RootMotion() = 0;     // 0x425ee0([cache+0x50], &m): the clip's root translation this frame (m +0x14)
  virtual float ClipTime() = 0;      // 0x28cc750([cache+0x50], 0)
  // 0x3535670(EntityHandle_Resolve(handle), &p), as BeamIdleMotionEnv; 0x1203770 takes it off the point.
  virtual Vec3 PlatformMotion(uint64_t handle, const Vec3& p) = 0;
  // 0xfa54e0(ref, &0x80, dist, 1, &dir, 1.58824956 = 91 degrees), launch::MoveRef.
  virtual void MoveRef(ledge::Entry& ref, float dist, const Vec3& dir) = 0;
};

// The offset to the beam decays (XZ at 2 m/s, a height above the beam falls under 30 m/s^2); the speed is the gait
// speed (0x120ee00), in the start phase the clip's root speed until event1ec and then accelerating toward the gait
// speed from the mover's, in the stop phase the root speed times rootScale up to the mover's. The ref moves by that
// (kept 0.25 short of the finder's ends) along the path, or, while blending (+0x2ac bit 4), the point moves toward the
// next ref by the distance walked and the ref becomes next at a blend of 0.999. Returns the hero's displacement
// (point + offset - position); disp is the point's move.
Vec3 BeamMoveMotion(BeamMoveLocal& L, float dt, const BeamMoveSpeeds& c, BeamMoveMotionEnv& env, Vec3* disp);

// ---- facing 0x120dd90 ------------------------------------------------------------------------------------------------

// The graph's layer 0 clip, EntityRegistry_Lookup 0x28b6720(0xba9da60, Handle_Get 0x28d2480([cache+0x50]+0x70, 0)).
struct BeamMoveClip {
  bool exists;
  bool turns;      // +4 bit 20
  float progress;  // +0x410
};

struct BeamMoveFacingEnv {
  virtual bool PlatformTurn(uint64_t handle, const Vec3& p, Quat* q) = 0;  // as BeamIdleMotionEnv
  virtual BeamMoveClip Clip() = 0;
  // 0x2cf66b0([actor], &m, [actor]+0x70) when the actor has its transform ([[+0x10]] not null).
  virtual void SetActorMatrix(const Mat4& m) = 0;
  virtual bool Facing(Vec3* dir, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], dir, &r)
};

// The facing: the actor's forward outside phase 2 on the frame the phase was set (+0x1ca bit 0, cleared here) or
// while +0x2ae bit 0; otherwise the beam tangent (platform turn taken out) the way the walk goes, while blending turned from the actor's
// forward toward next's by (1 - cos(blend pi)) / 2, flattened. Outside phase 2 the graph's facing request (+0x2ad
// bit 7, +0x208) replaces it when it turns; a turning start clip in phase 1 (and the frame after, +0x2ac bit 0)
// rotates startFacing toward it by the clip's progress * 5/3, with the actor briefly set facing graphFacing for
// the request.
Vec3 BeamMoveFacing(BeamMoveLocal& L, BeamMoveFacingEnv& env);

// ---- clip phases 0x120f740 ---------------------------------------------------------------------------------------

struct BeamMovePhasesEnv : BeamMovePhaseEnv {
  // EntityRegistry_Lookup 0x28b6720(0xba9da60, Handle_Get 0x28d2480([cache+0x50]+0x70, 0)): the layer 0 clip's
  // first word; false without one.
  virtual bool LayerClip(uint32_t* id) = 0;
  virtual bool HasCombat() = 0;     // 0x115c720([cache+0xd8])
  virtual bool CombatMode12() = 0;  // 0x115c690([cache+0xd8])
  virtual float PhaseClock() = 0;   // the clock StateValue_Set 0x3676910 stamps (by the phase's clock source)
  virtual float ClipTime() = 0;     // 0x28cc750([cache+0x50], 0)
  virtual bool NearEnd(float window) = 0;  // 0x28cb900([cache+0x50], window, 0)
  virtual uint32_t StopClip() = 0;  // 0x120c230(0x119f3f0(this)): the processor's stop clip for the time in state
  virtual bool StanceFlag() = 0;    // 0xf2f7e0(actor): its component 0xb1f3990 +0x1bc, false without one
  // 0x28ce180([cache+0x50], &id, hash, 1), 0x28b6720(0xba9da60, id), the variant 0x28dafe0(clip, variant,
  // 0xbcb74ebf) when not negative, and 0x28d7b40(clip, 0); false when the clip is missing or does not start.
  virtual bool Play(uint32_t hash, int32_t variant) = 0;
  virtual Mat4 ActorTransform() = 0;  // [[+0x10]] (.data 0xa019980 identity without one)
  virtual void GraphMessage() = 0;    // vf21 +0xa8 0x120d990
};

// 0x12110e0: plays clip hash with variant; on success +0x2ae bit 3, clip, variant and turnStart, and with setFacing
// both facings from the actor's forward.
bool BeamMovePlay(BeamMoveLocal& L, uint32_t hash, int32_t variant, bool setFacing, bool turnStart,
                  BeamMovePhasesEnv& env);

// The walk phases. 0: the start clip (+0x2ae bit 5 0x1d283a1c, else the request's, unless +0x2ac bit 1 is clear
// then straight to 2) with a variant from the forward against the walk direction (0 within 0.7, 3 / 4 to the
// side, 1 / 2 behind). 1: to 2 at the stop range, near the clip's end or after event1f8 (+0x2ac bit 2); to 3 (the
// processor's stop clip) when stopping, back to 0 turning, both after startTime. 2: to 0 turning (out of combat),
// to 3 (0xb693a96) when stopping. 3: to 0 once the stop clears (out of combat). A change to 0 flips or sets the walk
// direction and runs again. Every call ends with the pitch.
void BeamMovePhases(BeamMoveLocal& L, const BeamMoveSpeeds& c, BeamMovePhasesEnv& env);

// ---- camera alignment 0x120fde0 -----------------------------------------------------------------------------------

// cm = [cache+0x108].
struct BeamMoveCameraEnv {
  virtual bool HasCamera() = 0;       // cm not null
  virtual Mat4 ActorTransform() = 0;  // [[+0x10]] (.data 0xa019980 identity without one)
  // 0xf715e0(cm+0x868, &side, &tangent) (+0x98, +0xa4, +0xe6 = 1), 0xf715c0(cm+0x868, &dir) (+0xb0, +0xe7 = 1),
  // 0xf7c1b0(cm+0x3a8) (+0xebd = 1, +0x5a5 = 0).
  virtual void CameraAlign(const Vec3& side, const Vec3& tangent, const Vec3& dir) = 0;
  virtual void CameraRelease() = 0;   // 0xf714c0, 0xf714b0(cm+0x868): +0xe6 = +0xe7 = 0
};

// +0x2ad bit 0 stays set until the actor's flat forward is within 0.998 of the flat tangent (of next while
// blending). While it is set or the walk blends, the camera is aligned to that ref once (+0x2ad bit 2; the
// direction against the tangent when walking backwards on the same entity); otherwise released.
void BeamMoveCamera(BeamMoveLocal& L, BeamMoveCameraEnv& env);

// ---- batch A 0x12101d0 ------------------------------------------------------------------------------------------

// The graph message batch A sends (StateDriver_SendMessageA 0x3678bf0, fields 0x3093b20 + 0x3505730 on [this+0xf8]).
struct BeamMoveGraphVars {
  Vec3 move;          // 0xcb86ef8f the motion's displacement
  Vec3 facing;        // 0xb37847ee
  uint8_t graphTurn;  // 0x7a248ff0 +0x2ad bit 7
  float speed;        // 0x16753237
  int32_t gait;       // 0x8011f4c8
  int32_t clip;       // 0xfaf1bd0
  int32_t variant;    // 0xbcb74ebf
  float pitch;        // 0x419f8944
  uint8_t turnStart;  // 0x860eb7a1
};

// The calls batch A makes itself.
struct BeamMoveBatchAEnv {
  virtual void BaseBatchA(float dt) = 0;          // 0x1204d00 (BeamBaseLocalBatchA)
  virtual const ledge::Entry* FinderNext() = 0;   // 0xf93d70(0x29bd7b0(+0x148), 0.66, 1)
  virtual bool NextBeam(ledge::Entry* out) = 0;   // 0x1203f70(this, out, 0.66, 0)
  virtual void MoverMode(int32_t mode) = 0;       // 0x115cb90([cache+0xd8], mode)
  virtual void CameraFlag(bool on) = 0;           // [[cache+0x128] +0xc9a6]
  virtual void SendGraphVars(const BeamMoveGraphVars& v) = 0;
};

struct BeamMoveEnvs {
  BeamMoveBatchAEnv& batch;
  BeamMoveEventEnv& events;
  BeamMoveInputEnv& inputs;
  BeamMoveMotionEnv& motion;
  BeamMoveFacingEnv& facing;
  BeamMovePhasesEnv& phases;
  BeamMoveCameraEnv& camera;
};

// The walk's frame: base batch, clip events, the next ref when not blending (the finder's entry 0.66 m ahead, else
// with the stick NextBeam; in phases 1 / 3 only 0.06 s after startTime / stopTime), inputs, mover mode 3 in the stop
// phase or a start clip with a variant (else 2), the camera flag (turning, or the first 0.35 s of the start phase),
// motion, facing, phases, the graph message, camera alignment; +0x2af bit 0 set, +0x2ae bit 0 cleared.
void BeamMoveBatchA(BeamMoveLocal& L, float dt, float inputMotionAngle, float tmStickMag, const BeamMoveSpeeds& c,
                    const BeamMoveEnvs& env);

// ---- batch B 0x120dc70 ------------------------------------------------------------------------------------------

// The update message 0x120f370 on [this+0xf0]: header 0x3536d00(msg, actor, 0), 0xe3c752bb = since (0x3678d40),
// 0x16753237 speed, 0x8011f4c8 gait, 0xfaf1bd0 clip, 0xbcb74ebf variant, 0x419f8944 pitch.
struct BeamMoveUpdate {
  float since;
  float speed;
  int32_t gait;
  int32_t clip;
  int32_t variant;
  float pitch;
};

struct BeamMoveBatchBEnv {
  virtual void Look(float dt) = 0;           // 0x1204d70 (BeamLook)
  virtual float SinceUpdate() = 0;           // 0x3678de0: clock - msgTime +0x108, 1e6 while msgTime is -1
  virtual float TimeInState() = 0;           // State_TimeInState 0x3673d70
  virtual void SendUpdate(const BeamMoveUpdate& u) = 0;  // 0x3678e20 sends it and stamps msgTime
  virtual void DriverBatch(float dt) = 0;    // 0x29ba030(this, 0xb237e90, 3, dt)
};

// 0x120dc70's body for one Local (dt already scaled by its +0x18): look, then the update message (its since 0.05
// above 100) when the time since the last one is above 0.1 s, on the first frame in the state or with +0x2ae bit 3
// set (cleared after), then the driver batch.
void BeamMoveBatchB(BeamMoveLocal& L, float dt, BeamMoveBatchBEnv& env);

// ---- OnEnter 0x120cf90, vf20 0x120d950, vf21 0x120d990, OnExit 0x120d920 -----------------------------------------

// vf21's message on [this+0xf8], sent by the processor 0x120c410(0x119f3f0(this), &msg).
struct BeamMoveProcVars {
  float speed;        // 0x16753237
  int32_t gait;       // 0x8011f4c8
  int32_t clip;       // 0xfaf1bd0
  int32_t variant;    // 0xbcb74ebf
  uint8_t walking;    // 0x5263ab89 !(+0x2ae bit 7)
  uint8_t turnStart;  // 0x860eb7a1
};

struct BeamMoveLifeEnv {
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(&v, 0)
  virtual void LookupMessages() = 0;  // +0xf8 / +0xf0 = 0x3505f00(0x5445938 / 0x5445950)
  virtual void SendProcVars(const BeamMoveProcVars& v) = 0;
};

struct BeamMoveLifeEnvs {
  BeamLocalEnv& local;
  BeamMoveLifeEnv& life;
  BeamMoveInputEnv& inputs;
  BeamMovePhasesEnv& phases;
  BeamMoveCameraEnv& camera;
};

// vf21 0x120d990.
void BeamMoveProcMessage(const BeamMoveLocal& L, BeamMoveLifeEnv& env);
// vf20 0x120d950: inputs and the gait with dt 0, RefreshSides, the phases.
void BeamMoveRefresh(BeamMoveLocal& L, float inputMotionAngle, float tmStickMag, const BeamMoveSpeeds& c,
                     const BeamMoveLifeEnvs& env);
// 0x120cf90(L, request): base OnEnter; +0x2ac bit 1 without request +0x40, +0x2ae bits 5 / 7 from +0x42 / +0x43,
// anim; the walk direction (+0x2ad bit 5): the stick along +/- tangent
// (BeamStickAlong at inputMotionAngle, 0.05) unless +0x41, else the actor's forward along the tangent (by the ref's
// t outside 0.03..0.97: t below 0.5), inverted by the ref's flag; offset = position - ref point, offsetVy = min(mover vy,
// -4); [cache+0x2d8] cleared, messages looked up, vf20.
void BeamMoveOnEnter(BeamMoveLocal& L, const BeamMoveRequest& q, float inputMotionAngle, float tmStickMag,
                     const BeamMoveSpeeds& c, const BeamMoveLifeEnvs& env);
// 0x120d920: base OnExit, +0x2ac bit 4 cleared, camera alignment.
void BeamMoveOnExit(BeamMoveLocal& L, const BeamMoveLifeEnvs& env);

// ---- CheckTransitions 0x120d250 -----------------------------------------------------------------------------------

struct BeamMoveTypeIds {
  uint32_t beamIdle, chargeJump;  // u32 globals 0xb2378bc, 0xb2379bc
};

// 0x1204780's calls (BeamMove's CheckTransitions and BeamIdle's Local vf20 0x120b040).
struct BeamChargeEnv {
  virtual bool TrackerCharge(float* charge) = 0;  // [cache+0x250] (HeroTraversalTracker) +0x2fc; false without it
  virtual bool Macro100() = 0;                    // [cache+0xa8] vf+0x60(0x100)
  virtual bool ChargeJumpBlocked() = 0;           // 0x29ba530([0xb223c48], 0xb237a40), false while that is null
  virtual bool Request(uint32_t classInfo, const LedgeRequestHead& d) = 0;  // 0x119fac0(this, classInfo, &d)
};

// 0x1204780: with tracker charge above 0.0001 (NaN too), Macro100 and ChargeJumpBlocked false, the
// BeamIdleChargeJump request (0x1209f50) onto ref: anim 0x7fd82c63, charge 1; typeId = u32 global 0xb2379bc.
bool BeamChargeJump(const ledge::Entry& ref, uint32_t typeId, BeamChargeEnv& env);

struct BeamMoveCheckEnv : BeamCheckEnv, BeamChargeEnv {
  virtual bool TmF802Bit6() = 0;  // 0x1138aa0(tm): tm +0x802 bit 6
  // 0xf0bfe0([cache+0xe8], dist, height): one of its points (+0x170, 12 bytes each) within dist of the actor in XZ
  // and height above.
  virtual bool NearPoint(float dist, float height) = 0;
  virtual bool MoverF45d() = 0;   // [cache+0xf8] +0x45d
  // The BeamPathFinder 0x29bd7b0(this+0x148): 0xf97850 (+0x239 clear, the length its way (+0x1dc forward, +0x1e0
  // back) above 1 and +0x1e4 above 1.9) and 0xf93de0 (+0x1c0: forward).
  virtual bool FinderPastEnd() = 0;
  virtual bool FinderForward() = 0;
  virtual double FrameDt() = 0;   // f64 .data 0xc10e6e8
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(this, 0)
  // 0x3673dc0(this, 0): the actor's component 0xba9e3a0 has bit 0 in +0xa0 and +0xa8 (true without it).
  virtual bool ClipDone() = 0;
};

// 0x1204730: the BeamIdle request (0x1209010) onto ref, +0x4b 0.
bool BeamMoveToIdle(const ledge::Entry& ref, const BeamMoveTypeIds& ids, BeamMoveCheckEnv& env);

// 0x120d250 (vf12): the TM transitions, the ground jump (type 3, flags 0x106, 0x1203da0's direction), 0x113b9a0
// (clip 0xb693a96 outside the stop phase), the side exits; off the end of the path (FinderPastEnd, the stick within 91
// degrees of the way the finder looks, 0.3 more than its length) the walk-off along the walk direction unless a
// NearPoint is within 1.8 m; the side walk-off after sideWalkoffInputTime of side input (walkoffTime); Tm650; in the
// stop phase after stopTime (or with the stop clip done) the charge jump and then BeamIdle; then 0x12045f0.
bool BeamMoveCheckTransitions(BeamMoveLocal& L, const ledge::Entry& ref, const BeamMoveTypeIds& ids,
                              BeamMoveCheckEnv& env);

}  // namespace msm2::state

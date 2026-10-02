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
  int8_t value;   // +0x1c8 1 start, 3 stop (the clip's phase from the graph)
  int8_t prev;
  uint8_t flags;
  uint8_t pad;
  float since;    // +0x1cc
  uint32_t clock;  // +0x1d0 entity clock handle
};

struct BeamMoveLocal {
  BeamBaseLocal b;
  BeamMovePhase phase;   // +0x1c8
  int32_t clip;          // +0x1d4 graph 0xfaf1bd0
  uint32_t anim;         // +0x1d8 the request's clip hash
  int32_t f1dc;          // +0x1dc graph 0xbcb74ebf
  int32_t f1e0;          // +0x1e0 graph 0x419f8944
  uint8_t f1e4;          // +0x1e4 graph 0x860eb7a1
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

// ---- inputs 0x1210620 ----------------------------------------------------------------------------------------------

// The phase clocks.
struct BeamMovePhaseEnv {
  virtual float TimeInPhase() = 0;     // State_TimeInPhase 0x3673d20(this, 0)
  virtual float PhaseTime() = 0;       // 0x3676890(+0x1c8)
};

// The engine calls of 0x1210620, in the order it makes them.
struct BeamMoveInputEnv : BeamMovePhaseEnv {
  // vf+0xb0 0x120db50: StickWorldDirection 0x144e060(actor, 0, 0, 1, deadZone, .data 0x99c1824, 0, kMoveX, kMoveY,
  // 0, 1, 0).
  virtual Vec3 Stick(float deadZone) = 0;
  virtual float StickMagnitude() = 0;  // InputQueryByHash 0x144da50(actor, 0, 0x4453c00, 0x73420c96, 0xcf8dea56)
  virtual void ActorBlock(uint8_t out[0x40]) = 0;  // the 0x40 bytes at the actor's [+0] (0xa019980 when null)
  virtual int32_t MoverMode() = 0;     // 0x10bac40([cache+0xf0])
  // [cache+0x130]+0x50 input, its 0x29e1050 binding of kSprint 0x83646ce7 and Input_AnalogAbove 0x29df9b0; false
  // without either.
  virtual bool Sprint() = 0;
  virtual bool SameEntity(uint64_t a, uint64_t b) = 0;  // 0x34d2b70(&a, &b)
  // 0xf93d70(finder 0x29bd7b0(+0x148), 3, 1): the path entry 3 m ahead, or null.
  virtual const ledge::Entry* FinderAhead() = 0;
  virtual bool FinderEnd() = 0;        // 0xf93c60(finder, &0xfa5480 entry, 2)
  virtual float CameraYawDelta() = 0;  // [cache+0x108] vf+0x90
  virtual bool EnvironmentAllows() = 0;  // 0x144ec00(actor, &tm +0x760), as BeamMoveEnv
};

// The stick (dead zone 0.14; the raw one when that is zero, then lastDir), its magnitude, the actor block, the walk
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

// The facing: the actor's forward while +0x1ca bit 0 (cleared here) or +0x2ae bit 0 hold it outside phase 2;
// otherwise the beam tangent (platform turn taken out) the way the walk goes, while blending turned from the actor's
// forward toward next's by (1 - cos(blend pi)) / 2, flattened. Outside phase 2 the graph's facing request (+0x2ad
// bit 7, +0x208) replaces it when it turns; a turning start clip in phase 1 (and the frame after, +0x2ac bit 0)
// rotates startFacing toward it by the clip's progress * 5/3, with the actor briefly set facing graphFacing for
// the request.
Vec3 BeamMoveFacing(BeamMoveLocal& L, BeamMoveFacingEnv& env);

}  // namespace msm2::state

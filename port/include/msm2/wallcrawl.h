// MSM2 wall crawl (Hero::HeroStateWallCrawl*). RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/stick.h"
#include "msm2/wallrun.h"

namespace msm2::wallcrawl {

// HeroStateWallCrawlBaseLocal (0x1e8 bytes): the start of every crawl Local.
struct BaseLocal {
  uint8_t pad0[0x18];
  float timeScale;      // +0x18
  uint8_t pad1c[0x140 - 0x1c];
  uint32_t entity;      // +0x140: handle of the entity the hero crawls on (OnEnter, from the transition data)
  Mat4 wall;            // +0x144: world matrix of the entity the hero crawls on (identity when none)
  Mat4 base;            // +0x184: Inverse(wall); the frame is built on its rows
  Vec3 look;            // +0x1c4: look direction (sent by phase B, set on [cache+0x2c8])
  float stickMag;       // +0x1d0
  float stickAng;       // +0x1d4
  float savedFade;      // +0x1d8: [actor] +0x9c / 16384 kept while the camera hides the hero
  uint8_t hidden;       // +0x1dc
  uint8_t pad1dd[0xb];
};
static_assert(offsetof(BaseLocal, timeScale) == 0x18 && offsetof(BaseLocal, entity) == 0x140 &&
              offsetof(BaseLocal, wall) == 0x144 &&
              offsetof(BaseLocal, base) == 0x184 && offsetof(BaseLocal, look) == 0x1c4 &&
              offsetof(BaseLocal, savedFade) == 0x1d8 && offsetof(BaseLocal, hidden) == 0x1dc &&
              sizeof(BaseLocal) == 0x1e8);

// HeroStateWallCrawlIdleLocal (0x1f0 bytes).
struct IdleLocal {
  BaseLocal b;
  uint8_t retry;        // +0x1e8: activation sets it while the gate byte is 0; CheckTransitions then tries TM +0x660
  uint8_t pad1e9[7];
};
static_assert(offsetof(IdleLocal, retry) == 0x1e8 && sizeof(IdleLocal) == 0x1f0);

// HeroStateWallCrawlMoveLocal (0x2a8 bytes), the fields the motion reads and writes.
struct MoveLocal {
  BaseLocal b;
  int32_t speedMode;    // +0x1e8: 0x17 slow, 0x18 fast, 0x19 boost
  int32_t prevMode;     // +0x1ec: speedMode after the last frame
  float modeTime;       // +0x1f0: time a lower requested mode has waited
  uint8_t slowOnly;     // +0x1f4
  uint8_t boostOk;      // +0x1f5
  uint8_t pad1f6[2];
  uint32_t clipHash;    // +0x1f8: anim hash sent with the frame (0 = none)
  uint32_t f1fc;        // +0x1fc
  float clipPhase;      // +0x200: 1e30 = none
  Vec3 disp;            // +0x204: displacement of this frame (world)
  Vec3 dir;             // +0x210: facing sent with the frame (world)
  Mat3 frame;           // +0x21c: BasisFromDirY(mover up, side) * base
  Vec3 moveDir;         // +0x240: move direction in wall-frame coordinates
  Vec3 faceDir;         // +0x24c: facing in wall-frame coordinates
  Vec3 forcedDir;       // +0x258: forced move direction in frame coordinates (0 = none yet)
  Vec3 forcedDir2;      // +0x264
  float heldAng;        // +0x270: stick angle kept while the stick is released
  float heldMag;        // +0x274
  float releaseTime;    // +0x278: time the stick has been below 0.02
  float angle;          // +0x27c: stick angle of the current steer (1e30 = none)
  float mag;            // +0x280
  float angVel;         // +0x284: RotateToward angular velocity
  float animLimit;      // +0x288
  float endPhase;       // +0x28c: clip time the forced facing aims at
  float forceEnd;       // +0x290: anim time at which the forced facing has ended (CheckTransitions)
  float altTime;        // +0x294: time left to prefer the previous steer angle
  float altAngle;       // +0x298
  uint32_t f29c;        // +0x29c
  uint8_t resteer;      // +0x2a0
  uint8_t keepDir;      // +0x2a1
  uint8_t forceFace;    // +0x2a2
  uint8_t animForce;    // +0x2a3
  uint8_t objFlip;      // +0x2a4
  uint8_t reversed;     // +0x2a5
  uint8_t pad2a6[2];
};
static_assert(offsetof(MoveLocal, speedMode) == 0x1e8 &&
              offsetof(MoveLocal, clipHash) == 0x1f8 && offsetof(MoveLocal, disp) == 0x204 &&
              offsetof(MoveLocal, frame) == 0x21c && offsetof(MoveLocal, endPhase) == 0x28c &&
              offsetof(MoveLocal, f29c) == 0x29c &&
              offsetof(MoveLocal, moveDir) == 0x240 && offsetof(MoveLocal, forcedDir2) == 0x264 &&
              offsetof(MoveLocal, animLimit) == 0x288 && offsetof(MoveLocal, altTime) == 0x294 &&
              offsetof(MoveLocal, resteer) == 0x2a0 && sizeof(MoveLocal) == 0x2a8);

// Crawl speeds: hero config block of type 7 (driver vf30 0x13ed0b0, through cache+0x80), from +0x20.
struct SpeedConfig {
  float slowMag;     // +0x20: stick magnitude where the fast mode starts
  float slowMin;     // +0x24
  float slowMax;     // +0x28
  float fastMin;     // +0x2c
  float f30;
  float maxSpeed;    // +0x34: fast mode top speed and the clamp of the measured speed
  float boostMin;    // +0x38
  float f3c, f40;
  float boostMax;    // +0x44
};

// Memory the motion reads outside the driver.
struct MoveEnv {
  Vec3 moverUp;      // [[cache+0xf8]] mover +0x60c
  Vec3 mover2f8;     // mover +0x2f8
  Vec3 moverRates;   // mover +0x5c8, +0x5cc, +0x5d0: RotateToward c1, c2, max rate
  Vec3 moverPos;     // mover +0x2d4
  Vec3 moverNormal;  // mover +0x2e0: the measured velocity is projected off it
  Vec3 moverStep;    // mover +0x304: subtracted with +0x3c4 from the position for the velocity
  Vec3 moverPrev;    // mover +0x3c4
  float moverDt;     // mover +0x44c
  SpeedConfig cfg;
  uint32_t tm7c0;    // [driver+0x110] +0x7c0 (bit 21 blocks the boost)
  bool altClip;      // .data byte 0x99e8375: crawl clip hash 0xd767df82 instead of 0x428afc8e
  Mat4 xform;        // [actor]: the actor transform, identity (0xa019980) when it has none
  double gameTimeScale;  // .data 0xc10e6a0: the game time scale (1 outside slow motion; eased by 0x2dafaf0)
  int32_t mode;      // .data 0xb25ad30: camera steer mode (0 blend, 1 pick, 2 stick only)
  bool hasObj;       // driver +0x118 non-null
  bool hasTracker;   // [cache+0x250] non-null
  bool animA0;       // [driver+0x120]+0xa0 bit 0
  bool animA8;       // [driver+0x120]+0xa8 bit 0
  float tracker50;   // WallCrawlTracker (component 0xb1f4bb0) +0x50
  uint32_t tm7c8;    // [driver+0x110] +0x7c8 (bit 9 with +0x7c0 bit 30: locked)
  uint8_t tm7ff;     // [driver+0x110] +0x7ff (bit 6 zip, bit 5 0x1138980)
  bool mover460;     // mover +0x460
  Vec3 mover394;     // mover +0x394
  uint32_t actorId;  // 0x29ba730(driver): ([actor+8] & 0x7ff) << 20 | ([actor+0xc] & 0xfffff)
  bool hasXform;     // [actor] non-null (0x378800 gives -1048576 without it)
  bool idleGate;     // byte .data 0xb69b7b5 (0x34c9f30(.data 0xb26b150))
};

// OnExit arguments: the next state's ClassInfo (an RVA, 0 = none) and the transition data's +0x24 (read only
// when the next state is a HeroStateObserveLocal).
struct ExitArgs {
  uint32_t next;
  int32_t data24;
};
constexpr uint32_t kCornerLocal = 0xb25a2d0;  // HeroStateWallCrawlCornerLocal ClassInfo

// Engine calls of the HeroStateWallCrawlBaseLocal code shared by the crawl states.
class BaseWorld {
 public:
  virtual ~BaseWorld() = default;
  virtual void StateCallback(float dt) = 0;               // 0x29ba030(driver, state descriptor, 3, dt)
  virtual bool WallMatrix(Mat4* m) = 0;                   // entity 0x28a8970(driver+0x140), matrix 0x3967b0
  virtual float TimeSinceMessage() = 0;                   // StateDriver_TimeSinceMessage 0x3678de0
  virtual float TimeInState() = 0;                        // State_TimeInState 0x3673d70
  virtual void MessageField(uint32_t hash, const void* v, uint32_t size) = 0;  // 0x3093b20 + 0x3505730
  // Phase B message: descriptor [driver+0xf0], actor 0x3536d00, 0x3678d40(driver, msg, 0.05), 0x3678e20.
  virtual void SendPhaseMessage() = 0;
  virtual void SetLook(const Vec3& dir) = 0;              // [cache+0x2c8] +0x1e1 = 1 (0x1098320), +0x1d4 (0x1098300)
  virtual Mat4 ViewXform() = 0;                           // [cache+0x108] vf+0x80
  virtual Mat4 Bone(uint32_t hash) = 0;                   // 0x2b15dc0([actor], buf, hash)
  virtual int16_t Fade() = 0;                             // [actor] +0x9c
  virtual void SetFade(int16_t v) = 0;                    // [actor] +0x9c = v, 0x2cf6400([actor], -1)
  virtual void SetFacing(const Vec3& v) = 0;              // 0x10bb390([cache+0xf0], v, 0)

  // Base motion 0x13dbf30.
  virtual Vec3 MoverUp() = 0;                             // [cache+0xf8] +0x60c
  virtual Vec3 Facing() = 0;                              // 0x10bace0([cache+0xf0], buf)
  // With the actor's components 0xc22ae20 and 0xb1e7120 and [B+0x50] non-null: 0x348a940([B+0x50],
  // 0x4453c00, 0x73420c96, 0.02, mag, ang), true. False otherwise, mag and ang untouched.
  virtual bool StickPolar(float* mag, float* ang) = 0;

  // Base activation vf10 0x13dbb10.
  virtual void DriverActivate() = 0;                      // HeroStateBaseLocal activation 0x119f2a0 (driver pointers)
  // [cache+0xd0] when non-null: +0x744 |= 0x5014, then 0x115cb90(it, 3) when zip, else +0x744 |= 1.
  virtual void ActivateFlags(bool zip) = 0;

  // Base OnEnter 0x13dbc90.
  virtual void DriverOnEnter() = 0;                       // StateDriverBase vf11 0x3678b70(driver, arg)
  virtual uint32_t EnterHandle() = 0;                     // 0x34d2e50(arg+0x24): entity handle, 0 if unresolved

  // Base OnExit 0x13dbd60.
  virtual void StateOnExit() = 0;                         // HeroStateBaseLocal_OnExit 0x119f330(driver, next, data)
  virtual bool NextIsA(uint32_t classInfo) = 0;           // ClassInfo_IsA 0x29ba530(next, classInfo)
  virtual void CameraExit() = 0;                          // camera component 0xb21fd70: 0xf7e040(c+0x3a8), 0x105c2e0(c)
  virtual void ResetLook() = 0;                           // component 0xb220880: 0x1098320(c, 0), 0x1098300(c, (0,1,0))
  virtual void TrackerRelease() = 0;                      // component 0xb1f4bb0: 0x29ba570(c, 0) when present
};

// Calls the motion makes, in the order the original makes them.
class MoveWorld : public BaseWorld {
 public:
  virtual Vec3 PlatformUp() = 0;                                        // 0x13dc6a0(actor)
  virtual Vec3 Stick(const stick::Args& a, float* mag, float* ang) = 0;  // 0x144e060(actor, mag, ang, ...)
  virtual Vec3 StickAt(float ang, const Vec3& up) = 0;                   // 0x144e4f0(actor, 1, ang, 1, &up, 1)
  virtual float ObjHold() = 0;                                          // [driver+0x118] vf+0xb0(0)
  virtual Mat4 ObjXform() = 0;                                          // [driver+0x118] vf+0x80
  virtual float AnimTime() = 0;                                         // 0x28cc750([driver+0x120], 0)
  virtual void RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30
  virtual bool TrackerReady() = 0;                                      // 0xf310a0([cache+0x250])
  // 0xf31670(actor, dir, mag, 0, k, &v2f8, &ang): dir and mag in/out.
  virtual void TrackerSteer(Vec3* dir, float* mag, float k, const Vec3& v2f8, float ang) = 0;
  virtual Mat4 CameraXform() = 0;                                       // HeroCameraManager vf+0x80
  virtual uint32_t Random() = 0;                                        // 0x307ec20

  // Batch 0x13ee5e0 after the motion.
  virtual bool AnimLayer(uint32_t hash) = 0;              // 0x28cc1a0([driver+0x120], hash) != 0
  // First entity of layers 0 and 0x17 of the actor's component 0xba9e3a0 (0x28d2480 + 0x28b6720): its hash
  // and +0x3d0, +0x3d4, +0x3d8. False when neither layer has one.
  virtual bool PhaseClip(uint32_t* hash, Vec3* f3d0) = 0;
  virtual void ClipParam(uint32_t hash, float* v) = 0;    // 0x28d8c00(entity, v, hash): v unchanged if absent
  // Layer 0 entity of [driver+0x120]+0x70: +0x3f4 phase, +0x400 length. False when there is none.
  virtual bool Layer0(float* phase, float* len) = 0;
  // 0x28cbdd0([driver+0x120], layer 0 entity, out, t0, t1): rotation (out +4) and translation (out +0x14).
  virtual void Root(float t0, float t1, Quat* q, Vec3* t) = 0;
  virtual Vec3 ObjPos() = 0;                              // [driver+0x118] vf+0x120(out, 0) row 3
  virtual void ObjMode(uint32_t m) = 0;                   // [driver+0x118] +0x84 = 2, +0x80 = m
  virtual void ObjTarget(const Vec3& p) = 0;              // 0x1061090([driver+0x118], 0, &p, 0)
  virtual uint32_t FaceMode() = 0;                        // 0x10bac40([cache+0xf0])
  virtual bool TmBit802_6() = 0;                          // 0x1138aa0([driver+0x110])
  virtual Vec3 RootMotion() = 0;                          // 0x425ee0([driver+0x120], buf): buf+0x14
  virtual Vec3 ActorPosition() = 0;                       // 0x29ba760(driver)
  // 0xf31e30(actor, disp, dir, 0, target, offset, 1, 0.3, &v2f8): dir in/out, target and offset out.
  virtual bool TrackerQuery(Vec3* disp, Vec3* dir, Vec3* target, Vec3* offset, const Vec3& v2f8) = 0;
  virtual void SendMessage() = 0;                         // StateDriver_SendMessageA 0x3678bf0

  // CheckTransitions 0x13ea460. TM is HeroTransitionManager [driver+0x110] (vtable 0x542ebe0); the Tm calls
  // are its slots by byte offset, true when the transition was taken.
  virtual bool AnimNearEnd() = 0;                    // 0x28cb900([cache+0x50], 0.05, 0)
  virtual const uint8_t* Contacts(int32_t* n) = 0;   // 0x351f060(component 0xc22b880, &n); null without it
  virtual bool ActorQuery(uint32_t rva) = 0;         // rva(actor): 0x1454640(actor, fn) != 0 (0x1454190, ...)
  virtual bool Tm1138880() = 0;                      // 0x1138880(TM)
  virtual void PostEvent(uint32_t actorId) = 0;      // 0x2a3eea0(0xbb51c20, 0x9d2744ef, id, 0,0,0,0,0, 1, 0,0, 0,0)
  virtual bool Tm68(bool a, uint32_t hash) = 0;      // +0x68 (1, 0, 0, a, hash, 0, 1.0f, 0,0,0,0, 0.0f, 0)
  virtual bool TmJump() = 0;                         // +0xe0 (0.2f, 0, 0, 0, 0, 0, -1.0f, -1)
  virtual bool Tm250() = 0;                          // +0x250 ()
  virtual bool Tm260() = 0;                          // +0x260 (0, 2)
  virtual bool Tm280() = 0;                          // +0x280 (0)
  virtual bool TmGroundJump() = 0;                   // +0x2a8 (0x18, 0, 0, 0, 0.2f)
  virtual bool TmWebZip() = 0;                       // +0x3e0 (0x802, 0, 0)
  virtual bool Tm450() = 0;                          // +0x450 (1, 0, 0)
  virtual bool Tm4c8() = 0;                          // +0x4c8 (0)
  virtual bool Tm530(bool a) = 0;                    // +0x530 (-1.0f, 0, 0, 0x942cec71, a, 0)
  virtual bool Tm538() = 0;                          // +0x538 (0, 0)
  virtual bool Tm560(const Vec3& dir) = 0;           // +0x560 (&dir)
  virtual bool Tm570(float t) = 0;                   // +0x570 (t, 0, 1)
  virtual bool Tm598() = 0;                          // +0x598 (0, 0)
  virtual bool Tm5a0(bool a, bool b) = 0;            // +0x5a0 (a, b, 0)
  virtual bool Tm5a8(const Vec3& dir) = 0;           // +0x5a8 (&dir)
  virtual bool TmWallRun(const Vec3& dir) = 0;       // +0x5c8 (0x200, &dir, 0, 0.0f)
  virtual bool Tm6c0() = 0;                          // +0x6c0 (0, .rdata 0x837c640, 0, 0)
  virtual bool Tm728() = 0;                          // +0x728 ()
  virtual bool Tm7a0(const Vec3& up) = 0;            // +0x7a0 (1, &up)
  virtual bool Tm113bab0(uint32_t hash) = 0;         // 0x113bab0(TM, hash, entity 0x28a8970(driver+0x140))
  // Object [cache+0x258] with +0x15040 set and target t = 0x1148a40(obj) non-null: RequestTransition(driver,
  // HeroStateEnterPortal .data 0xb232b60, req) with req from 0x11d3400, +0x24 = obj+0x15024, +0x30 = t+4, +0x3c = 1. False without.
  virtual bool TargetTransition() = 0;
  // 0xf58b20([cache+0x298], 0): point +0x134, normal +0x158, flip +0x225. False when [cache+0x298] is null
  // or the record's +0x227 is 0.
  virtual bool EdgeRecord(Vec3* p, Vec3* n, bool* flip) = 0;

  // OnEnter 0x13e9ff0 and its clip setup 0x13ed5f0. Entities are opaque registry entries.
  virtual uint32_t AnimHandle(uint32_t hash) = 0;         // 0x28ce180([driver+0x120], &h, hash, 0)
  virtual uint32_t Layer0Handle() = 0;                    // Handle_Get 0x28d2480([driver+0x120]+0x70, &h, 0)
  virtual const void* Entity(uint32_t h) = 0;             // EntityRegistry_Lookup 0x28b6720(.data 0xba9da60, h)
  virtual uint8_t EntityFlags(const void* ent) = 0;       // ent +4
  virtual float EntityLength(const void* ent) = 0;        // ent +0x400
  virtual float EntityRange(const void* ent, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, ent, hash)
  virtual void AnimActivate(uint32_t h) = 0;              // 0x28cc150([driver+0x120], h)
  // 'HeroStateWallCrawlMoveAction' message (0x3505f00) with 0x8011f4c8 = speedMode, applied by 0x13e9710 to
  // the action state 0x3674340([driver+0x48]) (+0x194 = speedMode).
  virtual void ActionMessage(int32_t speedMode) = 0;
  virtual bool TrackerReset() = 0;                        // component 0xb1f4bb0: +0x58 &= ~2; false without it
  virtual void ObjSetup(bool en) = 0;                     // 0x1060870([driver+0x118], en, 1, 0)

  // Move OnExit 0x13eadf0.
  virtual void TrackerStop() = 0;                         // component 0xb1f4bb0: +0x58 |= 2, +0x50 = 0 when present

  // Idle activation 0x13e7e60, OnExit 0x13e7ee0, CheckTransitions 0x13e7f10, batch B 0x13e8960. The graph is
  // the anim graph [cache+0x50] (= [driver+0x120]); aim is AimAngleGeneratorLocal [cache+0x118].
  virtual void GraphHold(bool on) = 0;                    // graph +0x48 bit 1
  virtual void GraphUpdate() = 0;                         // 0x28ce350(graph, 1)
  virtual void AimUpdate() = 0;                           // 0xf68eb0(aim, 0)
  virtual float AimYaw() = 0;                             // aim vf11 (+0x17c)
  virtual float AimPitch() = 0;                           // aim vf10 (+0x180)
  virtual int32_t ActionBusy() = 0;                       // action state 0x3674340([driver+0x48]) +0x1f0
  virtual bool Tm70() = 0;   // +0x70 (1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, 0, 0, 0.0f)
  virtual bool Tm660() = 0;  // +0x660 (1)
};

// HeroStateWallCrawlMoveLocal vf19 0x13eb1f0: rebuilds the frame, steers the move direction from the stick or
// the camera, turns the facing toward it and writes moveDir/faceDir.
void Move(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// 0x13eec30: stick steer. Sets moveDir from the stick relative to the frame up; returns it in world space.
Vec3 SteerStick(MoveLocal& d, MoveWorld& w);
// 0x13ef150: camera-relative steer through CameraSteer; returns moveDir in world space.
Vec3 SteerCamera(MoveLocal& d, const MoveEnv& e, MoveWorld& w);
// 0x13edb70(actor, frame, ang): steer direction for stick angle ang (radians) relative to the camera, on the
// frame L = frame * wall.
Vec3 CameraSteer(const Mat4& cam, const Mat3& L, float ang, int32_t mode);

// Base OnEnter 0x13dbc90 (all crawl states): driver OnEnter, entity handle into +0x140, wall and base.
void BaseOnEnter(BaseLocal& d, BaseWorld& w);
// vf26 0x13eae80: frame = BasisFromDirY(moverUp, Norm(ref x moverUp)) * Inverse(wall 3x3); ref = the actor's
// row 0 when the platform up and mover up are within 0.95 of parallel, else moverUp x platform up.
void RebuildFrame(MoveLocal& d, const MoveEnv& e, MoveWorld& w);
// vf11 0x13e9ff0: base OnEnter, frame, moveDir from the actor's row 2 in wall coordinates, field reset, clip
// setup 0x13ed5f0 (flags = transition data +0x54), Speed(0), action message, tracker reset, object setup and
// objFlip, object mode 1.
void OnEnter(MoveLocal& d, uint8_t flags, const MoveEnv& e, MoveWorld& w);
// 0x13ed5f0: animLimit, endPhase, forceEnd and forceFace from the clip configs (0x3bff28c9 end, 0x372bbe14
// force end) of the anim 0x942cec71, the layer 0 clip (flags bit 4) or the clip picked by flags bits 0-3.
void ClipSetup(MoveLocal& d, uint8_t flags, const MoveEnv& e, MoveWorld& w);
// 0x13ee820: root motion of layer 0 from now to endPhase in world space; object +0x118 aims at it.
void AimEnd(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);

// Base OnExit 0x13dbd60 (all crawl states): state OnExit; unless the next state is a crawl, enter, enviro
// crawl, interact crawl, proximity pickup, scripted anim or (with data +0x24 == 3) observe state: camera exit,
// look reset to (0,1,0), tracker release.
void BaseOnExit(const ExitArgs& x, BaseWorld& w);
// vf13 0x13eadf0: tracker stop unless the next state is exactly the corner, object setup on, base OnExit.
void OnExit(const ExitArgs& x, MoveWorld& w);

// vf12 0x13ea460: the Move state's transitions, in priority order; true when one was taken.
bool CheckTransitions(const MoveLocal& d, const MoveEnv& e, MoveWorld& w);
// vf21 0x13dc300: a contact whose normal points down (n.y < 0) with the hit past the probe start along it.
bool CeilingContact(MoveWorld& w);
// 0x13dc960: mover up with y > 0 and |dot with the world up| not under 0.75 (0.85 for a negative dot).
bool Upright(const Vec3& moverUp);
// 0x13ee1f0: the hero is within 0.755 of the edge record's plane and steers (camera, or the stick about m.r1
// signed toward the platform up, raw with flip) across it, within limitDeg of the edge normal, toward its side.
bool EdgeTurn(const Mat3& m, float stickAng, float limitDeg, bool flip, const MoveEnv& e, MoveWorld& w);

// Base activation vf10 0x13dbb10 (all crawl states; the state machine calls it right before OnEnter): driver
// activation, stickMag/stickAng 0, look = facing, entity 0, wall and base identity, fade state 0, flags.
// Move's vf10 0x13e9fc0 is this plus its message type.
void BaseActivate(BaseLocal& d, bool zip, BaseWorld& w);
// Idle vf10 0x13e7e60: base activation, graph hold off, retry = !idleGate.
void IdleActivate(IdleLocal& d, const MoveEnv& e, MoveWorld& w);
// Idle vf11 0x13e7eb0: base OnEnter and the base motion. Batch A 0x13e88e0 is the base motion.
void IdleOnEnter(IdleLocal& d, MoveWorld& w);
// Idle vf13 0x13e7ee0: base OnExit, graph hold on.
void IdleOnExit(const ExitArgs& x, MoveWorld& w);
// Idle vf12 0x13e7f10: the Idle state's transitions; true when one was taken.
bool IdleCheckTransitions(IdleLocal& d, const MoveEnv& e, MoveWorld& w);
// Idle batch B 0x13e8960 (per active driver): aim update, message (aim yaw 0x3cb31d7d, pitch 0x3ecc7218),
// graph update under the hold bit, CameraFade.
void IdleFrame(IdleLocal& d, const Mat4& xform, MoveWorld& w);

// Argument of 0x13ed250.
struct BlendArgs {
  float angle;   // degrees
  Vec3 a, b;
  float t0, t1, t2;
};
// 0x13ed250: a for |angle| < t0, +-b within t1 of 90 degrees, cosine-eased slerps in between (toward -a past 90).
Vec3 Blend(const BlendArgs& s);

// Move batch 0x13ee5e0: Move (vf19), Clip (vf28), Displace (vf29), then the frame message (disp, dir, clipHash,
// clipPhase, speedMode, f29c, f1fc) to the state and prevMode = speedMode.
void Frame(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// vf28 0x13ec700: picks the crawl clip phase (0x13e7c20) when the stick is idle and ends the forced facing
// (0x13ee820 aims object +0x118 at the clip's end).
void Clip(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// vf29 0x13ec820: speed from Speed and the mover's measured speed, displacement and facing (root motion when
// forced, else the tracker's target).
void Displace(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// 0x13ed940: speed mode with a 0.1 s delay to drop to a lower mode; speed for the stick magnitude.
float Speed(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// 0x3113e30: moves cur toward tgt at acc (away from 0) or dec (toward 0) per second.
float Approach(float cur, float tgt, float acc, float dec, float dt);

// Phase B step 0x13dca40 (Move's batch B 0x13ed1e0): state callback, vf23 0x13dc3f0 (wall = entity matrix,
// base = its inverse), every 0.1 s (or in the first frame) the look message (look, stickMag), the look
// direction (Norm(look), or xform row 2 when every |component| <= 0.01) and vf20 0x13dc060.
void PhaseB(BaseLocal& d, float dt, const Mat4& xform, BaseWorld& w);
// vf23 0x13dc3f0: wall = the crawl entity's matrix (identity without one), base = Inverse(wall).
void UpdateWall(BaseLocal& d, BaseWorld& w);
// vf20 0x13dc060 (all crawl states): distance from the view to 7 hero bones; under 1 the hero's fade is saved
// and zeroed, over 1.1 it is restored.
void CameraFade(BaseLocal& d, const Mat4& xform, BaseWorld& w);

// Output of 0x144dd70.
struct StickFacing {
  Vec3 dir;
  float mag, ang;
};
// 0x144dd70(actor, &face, &up, &camFwd, &out): stick magnitude/angle (angle snapped to the 4 axes); above 0.4
// the direction at that angle from camFwd projected on the plane of up, else face.
StickFacing StickRelative(const Vec3& face, const Vec3& up, const Vec3& camFwd, BaseWorld& w);
// vf19 0x13dbf30 (Idle, Perch, Corner, ToZip, WallRunToWallCrawl): look/stickMag/stickAng from StickRelative
// with the view's row 2 and the mover up; the look becomes the facing.
void BaseMotion(BaseLocal& d, BaseWorld& w);

}  // namespace msm2::wallcrawl

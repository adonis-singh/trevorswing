// Air motion of the airborne hero states: HeroStateJumpLocal vf41 0x12eb300 (driver +0x148), called from
// HeroStateJumpLocal_Motion 0x12f0380 by every HeroStateJumpLocal child (Jump, Fall, SwingJump, JumpOverLedge,
// WallRunTopCrest, JumpDismount), and the driver virtuals it calls. Layouts of MSM2 v1.131.0.0; only the
// fields the port reads or writes are named. Formulas: docs/re/swing-state-machine.md ("Air motion vf41
// 0x12eb300").
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_air.h"

namespace msm2::state {

// HeroStateJumpLocal (0x3a0) with the HeroStateFallLocal tail (0x3c0).
struct AirMotionDriver {
  uint64_t vtable;
  uint8_t pad8[0xe0 - 0x8];
  double enterTime;     // +0xe0 State: actor time at OnEnter
  uint8_t pade8[0x144 - 0xe8];
  Vec3 facing;          // +0x144 facing kept while vf58 holds
  Vec3 stickDir;        // +0x150 stick direction when vf46 or the stick gate is off
  Vec3 airVel;          // +0x15c horizontal air velocity target (vf56)
  uint8_t pad168[0x174 - 0x168];
  Vec3 f174;            // +0x174 vf57 facing source when +0x379
  Vec3 vel;             // +0x180 extra velocity (platform, decays by +0x280)
  Vec3 velPrev;         // +0x18c +0x180 before the decay
  Vec3 f198;            // +0x198 initial air velocity direction (vf56, vf58)
  Vec3 corr;            // +0x1a4 displacement correction toward +0x1b0
  Vec3 hvel;            // +0x1b0 last horizontal velocity (res / dt)
  uint8_t corrCount;    // +0x1bc
  uint8_t pad1bd[0x1cc - 0x1bd];
  Quat animRot;         // +0x1cc anim root rotation at the current time
  Quat animRotPrev;     // +0x1dc previous +0x1cc (rotation at time 0 on the first frame)
  Quat animRotDelta;    // +0x1ec conj(+0x1cc)/|q|^2 * +0x1dc
  uint8_t pad1fc[0x248 - 0x1fc];
  float stickMag;       // +0x248 stick magnitude paired with +0x150
  float gravity;        // +0x24c
  float gravityTarget;  // +0x250
  float descendTime;    // +0x254 time with vy < 0
  float prevVy;         // +0x258
  float vy;             // +0x25c vertical velocity
  float drag;           // +0x260 quadratic drag coefficient (vf53: cfg3 +0x58)
  float terminal;       // +0x264 terminal speed (0xf2fd50)
  uint8_t pad268[0x26c - 0x268];
  float gravityDelay;   // +0x26c descend time before gravity switches to +0x250
  uint8_t pad270[0x274 - 0x270];
  float f274;           // +0x274 >= 0: root-motion branch
  uint8_t pad278[0x280 - 0x278];
  float velDecay;       // +0x280 ExpLerpV rate of +0x180
  float f284;           // +0x284
  uint8_t pad288[0x290 - 0x288];
  uint8_t trackerGravity;  // +0x290 gravity from 0xf2fce0
  uint8_t stickTurn;       // +0x291 limit stick turns to 45 degrees of the camera (0x1457950)
  uint8_t pad292[0x2a4 - 0x292];
  float f2a4;           // +0x2a4 0x12efda0 entity speed threshold
  uint8_t pad2a8[0x2e4 - 0x2a8];
  float lift;           // +0x2e4 held-jump lift (cfg +0x2c)
  float liftGravity;    // +0x2e8 held-jump gravity change (cfg +0x30)
  float liftTime;       // +0x2ec time of this frame spent lifting
  float speed;          // +0x2f0 horizontal speed (vf53)
  uint8_t pad2f4[0x2f8 - 0x2f4];
  float accel;          // +0x2f8 vf22 speed limit
  float accelRate;      // +0x2fc
  float startY;         // +0x300 highest y in the air
  uint8_t pad304[0x308 - 0x304];
  float f308;           // +0x308 initial air speed (vf56)
  uint32_t h30c;        // +0x30c handle: 0xf14c70 target when +0x367
  uint8_t pad310[0x354 - 0x310];
  uint32_t type;        // +0x354 jump type (0xb/0xc dive, 0x38 air trick)
  uint32_t f358;        // +0x358
  uint8_t pad35c[0x361 - 0x35c];
  uint8_t f361;         // +0x361 still in the start phase
  uint8_t pad362;
  uint8_t f363;         // +0x363 air control active (= !+0x361 after each frame)
  uint8_t pad364[0x367 - 0x364];
  uint8_t f367;         // +0x367
  uint8_t pad368;
  uint8_t liftDone;     // +0x369 held-jump lift over
  uint8_t pad36a[0x370 - 0x36a];
  uint8_t f370;         // +0x370 lift without the button
  uint8_t f371;         // +0x371 start phase from root motion
  uint8_t pad372[0x374 - 0x372];
  uint8_t f374;         // +0x374 extra gravity (35/s)
  uint8_t f375;         // +0x375 vf62 steering
  uint8_t f376;         // +0x376 vf62 steering with 0x12efda0
  uint8_t pad377[0x379 - 0x377];
  uint8_t f379;         // +0x379
  uint8_t pad37a[0x37c - 0x37a];
  float liftClock;      // +0x37c
  float boost;          // +0x380 extra distance still to add along +0x15c
  float boostTime;      // +0x384
  float boostRate;      // +0x388
  float stickTime;      // +0x38c time with stick input (5 on first input)
  float f390;           // +0x390 stick magnitude sent with the move
  uint8_t jumpHeld;     // +0x394
  uint8_t turnSign;     // +0x395 vf57 turn side
  uint8_t pad396[0x398 - 0x396];
  float facingBlend;    // +0x398 vf57 blend of the last frame
  uint8_t pad39c[0x3a8 - 0x39c];
  uint8_t fall3a8;      // +0x3a8 HeroStateFallLocal: halve the vf61 turn rate
  uint8_t fall3a9;      // +0x3a9 vf53 rate 15
  uint8_t fall3aa;      // +0x3aa vf49 normalises the platform displacement
  uint8_t pad3ab[0x3bc - 0x3ab];
  uint32_t fall3bc;     // +0x3bc handle: 0xfaa7b0 vertical override
};
static_assert(sizeof(AirMotionDriver) == 0x3c0 && offsetof(AirMotionDriver, enterTime) == 0xe0 &&
              offsetof(AirMotionDriver, facing) == 0x144 && offsetof(AirMotionDriver, f174) == 0x174 &&
              offsetof(AirMotionDriver, corrCount) == 0x1bc && offsetof(AirMotionDriver, animRot) == 0x1cc &&
              offsetof(AirMotionDriver, animRotDelta) == 0x1ec && offsetof(AirMotionDriver, stickMag) == 0x248 &&
              offsetof(AirMotionDriver, terminal) == 0x264 && offsetof(AirMotionDriver, gravityDelay) == 0x26c &&
              offsetof(AirMotionDriver, f274) == 0x274 && offsetof(AirMotionDriver, velDecay) == 0x280 &&
              offsetof(AirMotionDriver, trackerGravity) == 0x290 && offsetof(AirMotionDriver, f2a4) == 0x2a4 &&
              offsetof(AirMotionDriver, lift) == 0x2e4 && offsetof(AirMotionDriver, accel) == 0x2f8 &&
              offsetof(AirMotionDriver, startY) == 0x300 && offsetof(AirMotionDriver, h30c) == 0x30c &&
              offsetof(AirMotionDriver, type) == 0x354 && offsetof(AirMotionDriver, f361) == 0x361 &&
              offsetof(AirMotionDriver, f367) == 0x367 && offsetof(AirMotionDriver, liftDone) == 0x369 &&
              offsetof(AirMotionDriver, f370) == 0x370 && offsetof(AirMotionDriver, f374) == 0x374 &&
              offsetof(AirMotionDriver, f379) == 0x379 && offsetof(AirMotionDriver, liftClock) == 0x37c &&
              offsetof(AirMotionDriver, jumpHeld) == 0x394 && offsetof(AirMotionDriver, facingBlend) == 0x398 &&
              offsetof(AirMotionDriver, fall3a8) == 0x3a8 && offsetof(AirMotionDriver, fall3bc) == 0x3bc);

// MoverStandard (HeroPointerCache+0xf8) fields read here. vf16 0x350f0e0 GetVelocity and vf17 0x350f180 are
// ported inline.
struct AirMotionMover {
  uint8_t pad0[0x74];
  float f74;       // +0x74 HeroStateJumpOverLedgeLocal vf56: with +0x78, the height over the hero position
  float f78;       // +0x78 HeroStateJumpOverLedgeLocal vf56: push margin and launch speed term
  uint8_t pad7c[0x1cc - 0x7c];
  Vec3 f1cc;       // +0x1cc HeroStateFallLocal vf56 removes this axis when vf18 returns 1
  uint8_t pad1d8[0x2bc - 0x1d8];
  Vec3 f2bc;       // +0x2bc (vf56: scaled by 1/+0x450)
  uint8_t pad2c8[0x2d4 - 0x2c8];
  Vec3 pos;        // +0x2d4
  Vec3 f2e0;       // +0x2e0 HeroStateJumpDodgeLocal vf57 removes this axis from the mover's velocity
  Vec3 up;         // +0x2ec
  Vec3 f2f8;       // +0x2f8 vf17
  Vec3 platDisp;   // +0x304
  uint8_t pad310[0x398 - 0x310];
  float ceilY;     // +0x398
  uint8_t pad39c[0x3c4 - 0x39c];
  Vec3 prevPos;    // +0x3c4
  uint8_t pad3d0[0x3f4 - 0x3d0];
  Vec3 normal;     // +0x3f4 contact normal
  uint8_t pad400[0x44c - 0x400];
  float dt;        // +0x44c
  float f450;      // +0x450
  uint8_t pad454[0x45d - 0x454];
  uint8_t contact;  // +0x45d
  uint8_t pad45e[0x460 - 0x45e];
  uint8_t ceiling;  // +0x460
  uint8_t pad461[0x680 - 0x461];
  Vec3 f680;       // +0x680 last facing
  uint8_t pad68c[0x690 - 0x68c];
};
static_assert(offsetof(AirMotionMover, f74) == 0x74 && offsetof(AirMotionMover, f1cc) == 0x1cc && offsetof(AirMotionMover, f2bc) == 0x2bc &&
              offsetof(AirMotionMover, pos) == 0x2d4 && offsetof(AirMotionMover, up) == 0x2ec &&
              offsetof(AirMotionMover, platDisp) == 0x304 && offsetof(AirMotionMover, ceilY) == 0x398 &&
              offsetof(AirMotionMover, prevPos) == 0x3c4 && offsetof(AirMotionMover, normal) == 0x3f4 &&
              offsetof(AirMotionMover, dt) == 0x44c && offsetof(AirMotionMover, contact) == 0x45d &&
              offsetof(AirMotionMover, ceiling) == 0x460 && offsetof(AirMotionMover, f680) == 0x680 &&
              sizeof(AirMotionMover) == 0x690);

// Jump config from driver vf20 0x12e99e0 (0xf301a0 tracker config or 0xf3c0d0 per type).
struct AirCfg {
  uint8_t pad0[0x20];
  float f20;           // +0x20 HeroStateJumpOverLedgeLocal vf56: added to the processor's +0x4a8
  uint8_t pad24[0x2c - 0x24];
  float lift;          // +0x2c
  float liftGravity;   // +0x30
  float liftDuration;  // +0x34
  float turn0, turn1;  // +0x38, +0x3c vf61/vf62 turn rate range
  float turnT0, turnT1;  // +0x40, +0x44 air time range of the turn rate
  uint8_t pad48[4];
  float faceT0, faceT1;  // +0x4c, +0x50 vf57 air time range of the facing blend
  uint8_t pad54[0x68 - 0x54];
  float controlTime;   // +0x68 vf46: air control after this air time
  uint8_t pad6c[4];
};
static_assert(offsetof(AirCfg, f20) == 0x20 && offsetof(AirCfg, turn0) == 0x38 && offsetof(AirCfg, faceT0) == 0x4c &&
              offsetof(AirCfg, controlTime) == 0x68 && sizeof(AirCfg) == 0x70);

// Speed limit config from driver vf21 0x12e9a80.
struct AirCfg2 {
  uint8_t pad0[8];
  float f08, lo, hi, f14, f18, rate, t20, accel;  // +0x08..+0x24
};
static_assert(offsetof(AirCfg2, lo) == 0xc && offsetof(AirCfg2, accel) == 0x24 && sizeof(AirCfg2) == 0x28);

// Speed config from 0xf3c540(actor, vf20 config).
struct AirCfg3 {
  uint8_t pad0[0x18];
  float len0, len1;    // +0x18, +0x1c
  float rate0, rate1;  // +0x20, +0x24
  float power;         // +0x28
  float c2c, c30, c34;  // +0x2c..+0x34
  float scaleT0, scaleT1, scale0;  // +0x38, +0x3c, +0x40
  float blendT0, blendT1;          // +0x44, +0x48
  float dot1, dot0, dotMin;        // +0x4c, +0x50, +0x54
  float drag;          // +0x58
  uint8_t pad5c[4];
};
static_assert(offsetof(AirCfg3, len0) == 0x18 && offsetof(AirCfg3, drag) == 0x58 && sizeof(AirCfg3) == 0x60);

// HeroStateJump processor bytes read by HeroStateFallLocal vf70 (0x119f3f0(drv)).
struct AirMotionProc {
  uint8_t pad0[0x4a8];
  float f4a8;       // +0x4a8 HeroStateJumpOverLedgeLocal vf56
  uint8_t pad4ac[0x4d9 - 0x4ac];
  uint8_t push;     // +0x4d9
  uint8_t pad4da[2];
  Vec3 pushDir;     // +0x4dc
};
static_assert(offsetof(AirMotionProc, f4a8) == 0x4a8 && offsetof(AirMotionProc, pushDir) == 0x4dc &&
              sizeof(AirMotionProc) == 0x4e8);

// .data globals. facingBlend (0xb247134) is written by vf57.
struct AirMotionGlobals {
  float airTime;        // 0xb24710c
  float stickMin;       // 0x99c181c
  float stickDeadzone;  // 0x99c1824
  float ceilMargin;     // 0x99e81d0
  double frameDt;       // 0xc10e6e8
  float facingBlend;    // 0xb247134
};

// vf22: the speeds vf52 maps the stick magnitude onto: a at no stick, b at magnitude d, c at full stick.
struct Speeds {
  float a, b, c, d;
};

// 0x425ee0(anim, &out): root motion sample.
struct RootMotion {
  uint8_t pad0[4];
  Quat rot;   // +0x04
  Vec3 disp;  // +0x14
};
static_assert(offsetof(RootMotion, disp) == 0x14 && sizeof(RootMotion) == 0x20);

// Everything vf41 obtains from other systems. Comments: the MSM2 call and its arguments.
struct AirMotionEnv {
  // Entry and exit of each ported driver function (RVA), with the bytes of its result at exit (none for
  // vf40 and vf24). No effect on the result.
  virtual void Enter(uint32_t rva) = 0;
  virtual void Leave(uint32_t rva, const void* out, uint32_t size) = 0;
  virtual const AirMotionMover& Mover() = 0;          // HeroPointerCache+0xf8
  virtual const AirCfg& Cfg() = 0;                    // driver vf20 0x12e99e0
  virtual const AirCfg2& Cfg2() = 0;                  // driver vf21 0x12e9a80
  virtual float TimeInState() = 0;                    // 0x3673d70(drv)

  // vf41
  virtual RootMotion Root() = 0;                      // 0x425ee0([cache+0x50], &out)
  virtual float StickInput() = 0;                     // 0x144da50(actor, 0, 0x4453c00, 0x73420c96, 0)
  virtual bool StickBlocked() = 0;                    // (tm+0x7c0 >> 4) & 1: StickInput reads as 0
  virtual float AnimDuration() = 0;                   // 0x28cc330([cache+0x50], 0)
  virtual float AnimTime() = 0;                       // 0x28cc750([cache+0x50], 0)
  virtual Quat AnimRot(float t0, float t1) = 0;       // 0x28cbd60([cache+0x50], &out, t0, t1) -> out+4
  virtual Vec3 StickWorldDir(float deadzone) = 0;     // 0x144e060(&out, actor, 0, 0, 1, 0.02, deadzone, 0, 0x4453c00, 0x73420c96, 0, 1, 0)
  virtual Mat4 CameraMatrix() = 0;                    // HeroCameraManager vf16 0x1059030
  virtual Vec3 StickTurn(const Vec3& dir, const Mat4& cam) = 0;  // 0x1457950(&out, &dir, &cam, 0.785398)
  virtual void StickOverride(Vec3* dir) = 0;          // 0x145e9d0(actor, dir)
  virtual void Track(const Vec3& pos, Vec3* dir, float* mag) = 0;  // 0xf31190(tracker, &pos, dir, mag, 0, 0.7, 0, 0)
  virtual void CameraAirVel(const Vec3& v) = 0;       // HeroCameraManager +0x15c = v
  virtual uint64_t Platform() = 0;                    // 0x35135e0(mover)
  virtual uint64_t PlatformRef() = 0;                 // 0x28a8970(mover+0x1b0)
  virtual uint64_t PlatformBody(uint64_t p) = 0;      // 0x3535590(p)
  virtual void PlatformUpdate() = 0;                  // 0x3512df0(mover); may change Mover()
  virtual Vec3 PlatformVel(uint64_t body) = 0;        // 0x352f6f0(body, &out)
  virtual bool HasTarget367(uint32_t handle) = 0;     // 0x29bd7b0(drv+0x30c) != 0
  virtual void Target367(Vec3* res) = 0;              // 0xf14c70(target, res)
  virtual bool TrackerGravityOn() = 0;                // 0xf30e80(tracker)
  virtual float TrackerGravity() = 0;                 // 0xf2fce0(tracker)
  virtual void FacingUpdate(const Vec3& res, Vec3* fac, bool a7) = 0;  // 0xf31e30(actor, &res, fac, 0, 0, 0, a7, 0.7, 0)
  virtual bool FacingOverride() = 0;                  // 0xf31080(tracker)
  virtual void MsgSet(uint32_t key, const void* v, uint32_t size) = 0;  // 0x3505730(&msg, index(key), v, size)
  virtual void MsgSend() = 0;                         // 0x3678bf0(drv, &msg)
  // vf49 0x12ed340
  virtual Vec3 MoverDisp() = 0;                       // 0x1137960(mover+0x2bc, &out, 0, 1)
  virtual Quat PlatformRot() = 0;                     // 0x3534300(0x35139d0(mover), &out)
  // vf24 0x12e9c30
  virtual bool JumpButton() = 0;                      // 0x29e1050 + 0x29df9b0 on [drv+0x130]+0x50 (false unbound)
  // vf53 0x12ed550
  virtual const AirCfg3& Cfg3(const AirCfg& c) = 0;   // 0xf3c540(actor, &c)
  virtual float TrackerSpeedScale() = 0;              // 0xf2f5e0(tracker): the aero meter +0x398
  virtual bool TmAssist() = 0;                        // 0x1138620(tm)
  virtual uint32_t SpeedStacks() = 0;                 // 0x1161fd0([cache+0x260])
  // vf56 0x12ed990
  virtual void Touch107ddd0() = 0;                    // 0x107ddd0([cache+0x80]), result unused
  virtual bool TypeKeepsDir(uint32_t type) = 0;       // 0xf3caa0(type)
  virtual bool HasEnvironment() = 0;                  // [cache+0x2f8] != 0
  virtual Vec3 EnvVel(const Vec3& pos, const Vec3& v) = 0;   // 0x145d7f0(&out, env, &pos, &v)
  virtual Vec3 EnvDisp(const Vec3& pos, const Vec3& d) = 0;  // 0x145e2e0(&out, env, &pos, &d)
  virtual uint32_t MoverMode() = 0;                   // MoverStandard vf18 0x350ec00 (HeroStateFallLocal vf56)
  virtual const AirMotionProc& Proc() = 0;            // 0x119f3f0(drv) (HeroStateFallLocal vf70)
  virtual float TraversalCfg1fe0() = 0;               // GetHeroTraversalConfig([cache+0x80]) +0x1fe0
  virtual const AirEntity* Entity() = 0;              // 0x28b6720(0xba9da60, 0x28d2480([cache+0x50]+0x70, 0)) or null
  // vf57 0x12ee4e0
  virtual bool TrackerFacingOn() = 0;                 // 0xf30e90(tracker)
  virtual Vec3 TrackerFacing() = 0;                   // 0xf30380(tracker, &out)
  // vf60 0x12eea60
  virtual bool TmNoCeiling() = 0;                     // 0x1138880(tm)
  virtual float Terminal() = 0;                       // 0xf2fd50(actor)
  virtual bool HasVertical(uint32_t handle) = 0;      // 0x29bd7b0(drv+0x3bc) != 0 (HeroStateFallLocal vf60)
  virtual bool Vertical(float gravity, float vy, float dt, float* h) = 0;  // 0xfaa7b0(obj, h, gravity, vy, dt)
  // vf62 0x12ef300
  virtual float TmTurnScale() = 0;                    // 0x1136980(tm)
};

// vf41 0x12eb300(drv, dt). fall: the driver is a HeroStateFallLocal (vtable 0x5454e08), whose vf49, vf54,
// vf55, vf56 and vf60 override the base. xf: the actor transform ([drv+0x10] -> [0], default 0xa019980).
void AirMotion(AirMotionDriver& d, bool fall, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env);

// HeroStateJumpOverLedgeLocal (vtable 0x5457808, 0x498 bytes) after its HeroStateJumpLocal record (+0x3a0). Set by
// OnEnter 0x12f35c0; HeroStateWallRunTopCrestLocal (0x546db90, 0x4f8 bytes) extends it. The platform-space copies
// (+0x430, +0x448, +0x460, +0x478) are 0x12f4610's.
struct OverLedgeTail {
  uint32_t platform;  // +0x3a0 handle of the ledge's entity (0x34d2e50)
  Mat4 plat;          // +0x3a4 platform transform at OnEnter
  Mat4 platInv;       // +0x3e4
  Vec3 f424;          // +0x424 ledge point - 2 * normal
  Vec3 f430;          // +0x430
  Vec3 inward;        // +0x43c -normal
  Vec3 f448;          // +0x448
  Vec3 ledge;         // +0x454 ledge point
  Vec3 f460;          // +0x460
  Vec3 normal;        // +0x46c ledge normal (out of the wall)
  Vec3 f478;          // +0x478
  float margin;       // +0x484 extra push distance (TopCrest OnEnter: 0.6)
  float height;       // +0x488 transition data +0xac
  uint32_t kind;      // +0x48c 2 when the transition type hash is 0xbbf6fd08, else 1
  uint8_t above;      // +0x490 has been above the ledge top
  uint8_t launch;     // +0x491 transition data +0xa9: launched over the ledge (vf56 ballistic branch)
  uint8_t camHint;    // +0x492 HeroCameraManager +0x14c hint set by OnEnter
  uint8_t pad493[5];
};
static_assert(sizeof(OverLedgeTail) == 0x498 - 0x3a0 && offsetof(OverLedgeTail, plat) == 0x4 &&
              offsetof(OverLedgeTail, f424) == 0x424 - 0x3a0 && offsetof(OverLedgeTail, ledge) == 0x454 - 0x3a0 &&
              offsetof(OverLedgeTail, margin) == 0x484 - 0x3a0 && offsetof(OverLedgeTail, above) == 0x490 - 0x3a0);

// What the OverLedge/TopCrest overrides vf56 0x12f3ab0 and vf57 0x12f4030 obtain beyond AirMotionEnv.
struct AirCrestCalls {
  virtual Vec3 ActorPosition() = 0;   // Driver_ActorPosition 0x29ba760(drv)
  virtual void CameraHintClear() = 0;  // [cache+0x108] when set: +0x14c = 0 (8 bytes), +0x154 = 0, +0x158 = 0
};

// The calls of the vf56 override 0x12f3ab0.
struct OverLedgeVf56Calls {
  virtual const AirMotionMover& Mover() = 0;  // [[drv+0x128]+0xf8]
  virtual const AirMotionProc& Proc() = 0;    // 0x119f3f0(drv)
  virtual const AirCfg& Cfg() = 0;            // driver vf20 0x12e99e0
  virtual Vec3 ActorPosition() = 0;           // Driver_ActorPosition 0x29ba760(drv)
  virtual void CameraHintClear() = 0;         // as AirCrestCalls
  virtual Vec3 Base(const Vec3& dir, float spd, float cp) = 0;  // vf56 0x12ed990(drv, &out, &dir, mag, disp, spd, cp, dt)
};
// HeroStateJumpOverLedgeLocal vf56 0x12f3ab0(drv, &out, &dir, mag, disp, spd, cp, dt) on the driver `d` and its tail
// `o`. posY: the actor transform's row 3 y. airTime: global 0xb24710c (0x12f01e0 clears it).
Vec3 OverLedgeVf56(AirMotionDriver& d, OverLedgeTail& o, const Vec3& dir, const Vec3& disp, float spd, float cp,
                   float dt, float posY, float& airTime, OverLedgeVf56Calls& calls);

// vf41 0x12eb300 of a HeroStateJumpOverLedgeLocal or HeroStateWallRunTopCrestLocal: `d` is the start of a
// driver of at least 0x498 bytes, its OverLedgeTail at +0x3a0.
void AirMotionOverLedge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                        AirCrestCalls& crest);

// HeroStateTraversalDodgeLocal (vtable 0x5463180, 0x3d0 bytes) after its HeroStateJumpLocal record (+0x3a0). Set by
// OnEnter 0x1388420 from the request +0xa4..+0xc0 (docs/re/abilities/traversal-dodge.md).
struct DodgeTail {
  Vec3 dir;          // +0x3a0
  float speed;       // +0x3ac
  float target;      // +0x3b0
  float target2;     // +0x3b4 next target once +0x3b0 is reached (with +0x3cd)
  float rate;        // +0x3b8
  float rate2;       // +0x3bc
  Vec3 vel;          // +0x3c0 speed * dir
  uint8_t moved;     // +0x3cc vf41 has set the facing from +0x150
  uint8_t twoStage;  // +0x3cd
  uint8_t pad3ce[2];
};
static_assert(sizeof(DodgeTail) == 0x3d0 - 0x3a0 && offsetof(DodgeTail, speed) == 0xc &&
              offsetof(DodgeTail, vel) == 0x20 && offsetof(DodgeTail, moved) == 0x2c);

// What the dodge overrides vf56 0x1388670 and vf60 0x13888e0 obtain beyond AirMotionEnv.
struct TraversalDodgeCalls {
  virtual void CameraVelHint(const Vec3& v) = 0;  // [cache+0x108]: +0x14c = v, +0x158 = 1
  virtual void Push(const Vec3& p) = 0;           // 0xf4a6a0([cache+0x280], &p)
  virtual Vec3 FloorClamp(const Vec3& r) = 0;     // *0x145a970(&out, actor, &r, 1)
};

// vf41 0x1388630's prologue before the base vf41 0x12eb300: the first call after OnEnter (which clears +0x3cc)
// copies the stick direction +0x150 to the facing +0x144.
void DodgeFaceStick(Vec3& facing, const Vec3& stickDir, uint8_t& moved);

// vf41 0x1388630 of a HeroStateTraversalDodgeLocal: `d` is the start of a 0x3d0-byte driver, its DodgeTail at
// +0x3a0. Overrides: vf46 0x1388960 (no air control), vf49 0x13885d0, vf56 0x1388670, vf60 0x13888e0.
void AirMotionDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                    TraversalDodgeCalls& dodge);

}  // namespace msm2::state

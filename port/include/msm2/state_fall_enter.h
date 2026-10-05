// Fall entry on the driver side: HeroTransitionManager::TransitionFall 0x1103dc0 (vf22), HeroStateJumpLocal
// OnEnter 0x12e82d0 and HeroStateFallLocal OnEnter 0x12d2db0 (docs/re/swing-state-machine.md, "Host seeding of
// a Fall entry"). Layouts of MSM2 v1.131.0.0; only the fields these functions read or write are named.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state.h"

namespace msm2::state {

// TransitionFall request (4th argument; constructor 0x1134e30, built inline when the argument is null).
struct FallRequest {
  uint32_t anim;            // +0x00 -> data +0x2c
  uint32_t f04, f08, f0c;   // +0x04 -> data +0x9c, +0xa0, +0xa4
  uint32_t f10;             // +0x10
  uint8_t f14[0x34];        // +0x14 sub-block (0xfa5480): zero
  uint64_t animRef;         // +0x48 8-byte reference, resolved into data +0x24
  float f50;                // +0x50 -> data +0x68
  uint8_t f54;              // +0x54 -> data +0x96 (!= 0)
  uint8_t pad55[3];
  uint32_t f58;             // +0x58 0x3e; low byte -> data +0x92
  float minStartY;          // +0x5c -1e30 -> data +0x70
  float f60;                // +0x60 -> data +0x6c
  float gravity;            // +0x64 used when > 0.0001 (only with a caller's request) -> data +0x60
  float jumpGravity;        // +0x68 used when |x| >= 0.0001, else the hero gravity 0xf2fcf0 -> data +0x64
  float f6c, f70;           // +0x6c not read
  Vec3 f74;                 // +0x74 -> data +0x40 unless all components == 0
  Vec3 f80;                 // +0x80 -> data +0x4c unless all components == 0
  Vec3 dir;                 // +0x8c normalised fall direction when some |component| > 0.01
  uint8_t flags98;          // +0x98 bit 1: clear data flag 2 (set otherwise); bit 2 -> +0xa8; bit 3: flag 0x20;
                            //       bit 4: flag 0x40; bit 5: data +0x74 = TM +0x7d4; bit 6 -> +0xa9; bit 7 -> +0x99
  uint8_t flags99;          // +0x99 bit 0: dive (type 0xc) -> +0xaa; bit 2 -> +0xab; bit 3 -> +0xac
  uint8_t pad9a[6];
};
static_assert(offsetof(FallRequest, animRef) == 0x48 && offsetof(FallRequest, f58) == 0x58 &&
              offsetof(FallRequest, gravity) == 0x64 && offsetof(FallRequest, f74) == 0x74 &&
              offsetof(FallRequest, dir) == 0x8c && offsetof(FallRequest, flags99) == 0x99 && sizeof(FallRequest) == 0xa0);

// 0x1134e30 (and the inline copy in TransitionFall): zero except +0x58 = 0x3e, +0x5c = -1e30, +0x98 = 2.
FallRequest DefaultFallRequest();

// HeroStateFall transition data (0x12d2720 = jump data base 0x12dec80 + Fall fields, 0xb0 bytes). The
// HeroStateJumpLocal OnEnter reads the jump base +0x00..+0x9b; the Fall OnEnter also +0xa0, +0xa9..+0xac.
struct FallData {
  uint32_t typeId;       // +0x00 global 0xb244f1c (jump base: 0xb245f0c)
  uint8_t size;          // +0x04 0xb0 (jump base 0x9c)
  uint8_t base05[0x1c];  // +0x05 TransitionData base 0x3674cd0: zero, except +0x1d..+0x20 not written
  uint8_t f21;           // +0x21 State::OnEnter -> driver +0xe9 and +0x100
  uint8_t f22;
  uint8_t f23;           // not written
  uint8_t animRef[8];    // +0x24 anim reference (-> driver +0x344)
  uint32_t anim;         // +0x2c
  uint32_t f30;          // +0x30
  Vec3 dir;              // +0x34 horizontal direction (0x12ded50 JumpData_SetDirection)
  Vec3 f40;              // +0x40 -> driver +0x180, +0x18c
  Vec3 f4c;              // +0x4c -> driver +0x150, +0x198 unless every |component| <= 0.0001
  float vy;              // +0x58 velocity along the mover up normal -> driver +0x25c
  float hspeed;          // +0x5c speed in the mover plane -> driver +0x308, +0x2f0, +0x2f8, +0x380
  float gravity;         // +0x60 -> driver +0x24c
  float jumpGravity;     // +0x64 1e30 unset; -> driver +0x250 (gravity when >= 10000)
  float f68;             // +0x68 -> driver +0x34c
  float f6c;             // +0x6c
  float minStartY;       // +0x70 -1e30; driver +0x300 = max(hero y, this)
  float f74;             // +0x74 -> driver +0x248
  float f78;             // +0x78 -> driver +0x384
  float f7c;             // +0x7c -1 -> driver +0x26c
  float f80;             // +0x80 -1 -> driver +0x284
  float f84;             // +0x84 1e30
  float f88;             // +0x88 -1 -> driver +0x288
  float f8c;             // +0x8c -> driver +0x28c
  uint8_t f90;           // +0x90 -> driver +0x140
  uint8_t type;          // +0x91 jump type (0x12df2d0) -> driver +0x354
  uint8_t f92;           // +0x92 0x3e -> driver +0x358
  uint8_t f93;           // not written
  uint16_t flags;        // +0x94 bits 0, 1, 2, 5, 6, 7, 8 (+0x95 bit 0), 11 read by OnEnter
  uint8_t f96;           // +0x96 -> driver +0x350
  uint8_t trk97;         // +0x97 0xf2fcd0(tracker)
  uint8_t trk98;         // +0x98 0xf2fcb0(tracker)
  uint8_t f99;           // +0x99 -> driver +0x372 (!= 0)
  uint8_t f9a;           // +0x9a bits 0..1 cleared by the constructor; bit 1 -> +0x378, bit 2 -> +0x37b
  uint8_t f9b;           // not written
  uint32_t f9c, fa0, fa4;  // +0x9c FallRequest +0x04, +0x08 (-> Fall driver +0x3ac), +0x0c
  uint8_t fa8, fa9, faa, fab, fac;  // +0xa8 FallRequest flag bits; +0xa9 blocks driver +0x15c; +0xaa..+0xac -> +0x3b6, +0x3ba, +0x3bb
  uint8_t padad[3];      // not written
};
static_assert(offsetof(FallData, f21) == 0x21 && offsetof(FallData, animRef) == 0x24 && offsetof(FallData, dir) == 0x34 &&
              offsetof(FallData, vy) == 0x58 && offsetof(FallData, minStartY) == 0x70 && offsetof(FallData, f90) == 0x90 &&
              offsetof(FallData, flags) == 0x94 && offsetof(FallData, f9c) == 0x9c && offsetof(FallData, fa8) == 0xa8 &&
              sizeof(FallData) == 0xb0);

// MoverStandard (HeroPointerCache+0xf8) fields read by TransitionFall.
struct TransitionFallMover {
  uint8_t pad0[0x60c];
  Vec3 up;          // +0x60c ground/up normal: the velocity is split along it
  uint8_t pad618[0x680 - 0x618];
  Vec3 lastDir;     // +0x680 direction used when the planar velocity is ~0
  uint8_t pad68c[0x6dc - 0x68c];
  float groundGap;  // +0x6dc TransitionFall requires < -0.07 unless forced
};
static_assert(offsetof(TransitionFallMover, up) == 0x60c && offsetof(TransitionFallMover, lastDir) == 0x680 &&
              offsetof(TransitionFallMover, groundGap) == 0x6dc && sizeof(TransitionFallMover) == 0x6e0);

struct TransitionFallEnv {
  virtual float JumpConfigF10(uint32_t type) = 0;  // 0xf3c610(actor, type): jump config for the type, float +0x10
  virtual float HeroGravity() = 0;                 // 0xf2fcf0(actor)
  virtual uint64_t ResolveRef(uint64_t ref) = 0;   // 0x34d2ea0(&out, 0x34d2d20(&ref)): 0 when unresolved
  virtual uint8_t TrackerFcd0() = 0;               // 0xf2fcd0(tracker)
  virtual uint8_t TrackerFcb0() = 0;               // 0xf2fcb0(tracker)
  virtual bool TrackerFcc0() = 0;                  // 0xf2fcc0(tracker)
  virtual bool RequestFall(const FallData& d) = 0;  // [tm+0x50] vf+0x50 RequestState(HeroStateFall 0xb244ea0, &d)
};

// 0x1103dc0(tm, vel, force, p). p null: the default request. typeId: global 0xb244f1c.
bool TransitionFall(const TransitionManager& tm, const Vec3& vel, bool force, const FallRequest* p, const TransitionFallMover& m,
                    uint32_t typeId, TransitionFallEnv& env);

// ---- HeroStateJumpLocal / HeroStateFallLocal driver (0x3a0 / 0x3c0) -----------------------------------

struct FallDriver {
  uint8_t pad0[0x1c];
  uint32_t f1c;         // +0x1c passed to 0xfaac60 by the Fall OnEnter
  uint8_t pad20[0xe8 - 0x20];
  uint8_t stateFlags;   // +0xe8 State::OnEnter |= 4
  uint8_t stateE9;      // +0xe9 data +0x21
  uint8_t padea[0x100 - 0xea];
  uint8_t driverF100;   // +0x100 data +0x21
  uint8_t pad101[0x140 - 0x101];
  uint8_t f140;         // +0x140 data +0x90
  uint8_t pad141[3];
  Vec3 dir;             // +0x144 Norm(data dir), or the actor forward when every |component| <= 0.0001
  Vec3 f150;            // +0x150 dir, or data +0x4c
  Vec3 enterVel;        // +0x15c Fall: mover velocity at entry (unless data +0xa9 or +0x358 == 0x3e)
  uint8_t pad168[0x180 - 0x168];
  Vec3 f180, f18c;      // +0x180 data +0x40 (twice)
  Vec3 f198;            // +0x198 data +0x4c when set
  uint8_t pad1a4[0x1c0 - 0x1a4];
  Vec3 f1c0;            // +0x1c0 HeroCameraManager vf36 output +0x30
  Vec3 f1cc;            // +0x1cc 0
  float m1d8[9];        // +0x1d8 identity 3x3
  Vec3 f1fc;            // +0x1fc globals 0xb247100 for dive / air trick types
  Mat4 camMatrix;       // +0x208 the camera callback's target matrix while camMatrixOn (0x12ec760)
  float f248;           // +0x248 data +0x74
  float gravity;        // +0x24c data +0x60
  float jumpGravity;    // +0x250 0x12dee40(data)
  uint8_t pad254[0x25c - 0x254];
  float vy;             // +0x25c data +0x58
  uint8_t pad260[0x264 - 0x260];
  float f264;           // +0x264 0xf2fd50: HeroTraversalTracker +0x154 (50 without)
  uint8_t pad268[0x26c - 0x268];
  float f26c;           // +0x26c data +0x7c
  uint8_t pad270[0x274 - 0x270];
  float f274;           // +0x274 -1
  uint8_t pad278[0x27c - 0x278];
  float f27c;           // +0x27c -1e30
  uint8_t pad280[0x284 - 0x280];
  float f284, f288, f28c;  // +0x284 data +0x80, +0x88, +0x8c
  uint8_t pad290;
  uint8_t aimAssist;    // +0x291 0xf310d0(tracker, 0)
  uint8_t pad292[0x2e1 - 0x292];
  uint8_t f2e1;         // +0x2e1 Fall: 0xf2fcd0(tracker) in {4, 5}
  uint8_t pad2e2[0x2f0 - 0x2e2];
  float f2f0;           // +0x2f0 data +0x5c
  uint8_t pad2f4[4];
  float f2f8;           // +0x2f8 data +0x5c
  float f2fc;           // +0x2fc 0
  float startY;         // +0x300 max(hero y, data +0x70)
  float f304;           // +0x304 0
  float hspeed;         // +0x308 data +0x5c
  uint32_t h30c;        // +0x30c handle; OnExit: 0x29ba570(resolved, 0)
  uint8_t anim310[0x28];  // +0x310 anim block (0xfaa0a0)
  Vec3 anim338;         // +0x338 0
  uint8_t animRef[8];   // +0x344 data +0x24
  float anim34c;        // +0x34c data +0x68
  uint8_t anim350;      // +0x350 data +0x96 != 0
  uint8_t pad351[3];
  uint32_t type;        // +0x354 data +0x91
  uint32_t f358;        // +0x358 data +0x92
  uint8_t pad35c[0x363 - 0x35c];
  uint8_t f363;         // +0x363 0; Fall: 1 with enterVel
  uint8_t f364;         // +0x364 !(flags bit 1)
  uint8_t f365;         // +0x365 !(flags bit 2)
  uint8_t pad366[2];
  uint8_t f368;         // +0x368 1
  uint8_t pad369;
  uint8_t f36a;         // +0x36a flags bit 0
  uint8_t pad36b;
  uint8_t noWallRun;    // +0x36c 0
  uint8_t swingHeld;    // +0x36d f36e || f36f
  uint8_t f36e;         // +0x36e flags bit 5
  uint8_t f36f;         // +0x36f flags bit 6
  uint8_t f370;         // +0x370 flags bit 7
  uint8_t f371;         // +0x371 flags bit 8
  uint8_t f372;         // +0x372 data +0x99 != 0
  uint8_t pad373[0x378 - 0x373];
  uint8_t f378;         // +0x378 data +0x9a bit 1
  uint8_t f379;         // +0x379 flags bit 11
  uint8_t f37a;         // +0x37a OnExit: TransitionManager +0xae0 = 3 when the next state is WebZip
  uint8_t f37b;         // +0x37b data +0x9a bit 2
  uint8_t pad37c[4];
  float f380;           // +0x380 data +0x5c
  float f384;           // +0x384 data +0x78
  float f388;           // +0x388 max(f380 - mover horizontal speed, 0) / f384
  uint8_t pad38c[0x398 - 0x38c];
  float f398;           // +0x398 global 0xb247134 for dive / air trick types
  uint8_t pad39c;
  uint8_t camMatrixOn;  // +0x39d cleared after every camera callback (0x12ec730)
  uint8_t pad39e[2];
  // HeroStateFallLocal only.
  float diveTime;       // +0x3a0 0; OnExit: tracker dive update 0xf2d500 when > 0.0001
  uint32_t f3a4;        // +0x3a4 0
  uint8_t dive;         // +0x3a8 1 after the first dive entry
  uint8_t diveType;     // +0x3a9 1 for type 0xc
  uint8_t f3aa;         // +0x3aa 0
  uint8_t pad3ab;
  uint32_t f3ac;        // +0x3ac data +0xa0
  float f3b0;           // +0x3b0 1e30
  uint8_t f3b4, f3b5;   // +0x3b4 1, 0
  uint8_t f3b6;         // +0x3b6 data +0xaa
  uint8_t f3b7;         // +0x3b7 0; OnExit: landing event on the mover surface
  uint8_t f3b8;         // +0x3b8 0
  uint8_t pitchSet;     // +0x3b9 0; OnExit: camera pitch limits
  uint8_t f3ba;         // +0x3ba data +0xab
  uint8_t f3bb;         // +0x3bb data +0xac
  uint32_t f3bc;        // +0x3bc AirCombatMotion component +0x1c
};
static_assert(offsetof(FallDriver, f1c) == 0x1c && offsetof(FallDriver, stateFlags) == 0xe8 &&
              offsetof(FallDriver, driverF100) == 0x100 && offsetof(FallDriver, f140) == 0x140 &&
              offsetof(FallDriver, dir) == 0x144 && offsetof(FallDriver, enterVel) == 0x15c &&
              offsetof(FallDriver, f180) == 0x180 && offsetof(FallDriver, f198) == 0x198 &&
              offsetof(FallDriver, f1c0) == 0x1c0 && offsetof(FallDriver, m1d8) == 0x1d8 &&
              offsetof(FallDriver, f1fc) == 0x1fc && offsetof(FallDriver, camMatrix) == 0x208 &&
              offsetof(FallDriver, f248) == 0x248 && offsetof(FallDriver, camMatrixOn) == 0x39d &&
              offsetof(FallDriver, vy) == 0x25c && offsetof(FallDriver, f264) == 0x264 &&
              offsetof(FallDriver, f26c) == 0x26c && offsetof(FallDriver, f274) == 0x274 &&
              offsetof(FallDriver, f27c) == 0x27c && offsetof(FallDriver, f284) == 0x284 &&
              offsetof(FallDriver, aimAssist) == 0x291 && offsetof(FallDriver, f2e1) == 0x2e1 &&
              offsetof(FallDriver, f2f0) == 0x2f0 && offsetof(FallDriver, f2f8) == 0x2f8 &&
              offsetof(FallDriver, startY) == 0x300 && offsetof(FallDriver, hspeed) == 0x308 && offsetof(FallDriver, h30c) == 0x30c &&
              offsetof(FallDriver, anim310) == 0x310 && offsetof(FallDriver, anim338) == 0x338 &&
              offsetof(FallDriver, animRef) == 0x344 && offsetof(FallDriver, anim350) == 0x350 &&
              offsetof(FallDriver, type) == 0x354 && offsetof(FallDriver, f363) == 0x363 &&
              offsetof(FallDriver, f368) == 0x368 && offsetof(FallDriver, f36a) == 0x36a &&
              offsetof(FallDriver, swingHeld) == 0x36d && offsetof(FallDriver, f372) == 0x372 &&
              offsetof(FallDriver, f378) == 0x378 && offsetof(FallDriver, f37a) == 0x37a && offsetof(FallDriver, f37b) == 0x37b &&
              offsetof(FallDriver, f380) == 0x380 && offsetof(FallDriver, f388) == 0x388 &&
              offsetof(FallDriver, f398) == 0x398 && offsetof(FallDriver, diveTime) == 0x3a0 &&
              offsetof(FallDriver, dive) == 0x3a8 && offsetof(FallDriver, f3ac) == 0x3ac &&
              offsetof(FallDriver, f3b0) == 0x3b0 && offsetof(FallDriver, f3b6) == 0x3b6 && offsetof(FallDriver, pitchSet) == 0x3b9 &&
              offsetof(FallDriver, f3ba) == 0x3ba && offsetof(FallDriver, f3bc) == 0x3bc && sizeof(FallDriver) == 0x3c0);

// Objects outside the driver that the OnEnters write directly.
struct JumpEnterGlobals {  // image 0xb247100
  Vec3 carry;             // 0xb247100 -> driver +0x1fc for dive / air trick types, else zeroed
  float lead;             // 0xb24710c zeroed unless dive / air trick (LandingLead 0x12effa0 reads it)
};
struct CameraEnterBytes {  // HeroCameraManager +0x1258 (0xf7dea0 on +0x3a8 writes +0xeb0 / +0xebb)
  float f1258;
  uint8_t pad125c[7];
  uint8_t f1263;          // 0xf3d150 third argument; 0xf7dea0 sets it
  uint8_t pad1264[4];
};
static_assert(sizeof(CameraEnterBytes) == 0x10 && offsetof(CameraEnterBytes, f1263) == 0xb);
struct WeaponD8Bytes {     // [HeroPointerCache+0xd8] +0x878 (0x115cb90)
  uint32_t f878, f87c, f880, f884;
};
struct AirCombatMotionBytes {  // component ClassInfo 0xb215ce0 (0xfaac60)
  uint8_t pad0[0x1c];
  uint32_t f1c;           // -> Fall driver +0x3bc
  uint8_t pad20[0x4c - 0x20];
  uint32_t f4c;           // driver +0x1c when +0xcc
  uint8_t pad50[0xcc - 0x50];
  uint8_t fcc;
  uint8_t padcd[0xe0 - 0xcd];
  uint32_t fe0;
  uint8_t pade4;
  uint8_t fe5;
  uint8_t pade6[2];
};
static_assert(offsetof(AirCombatMotionBytes, f4c) == 0x4c && offsetof(AirCombatMotionBytes, fcc) == 0xcc &&
              offsetof(AirCombatMotionBytes, fe5) == 0xe5 && sizeof(AirCombatMotionBytes) == 0xe8);

struct JumpEnterEnv {
  virtual Vec3 Position() = 0;                  // 0x378800(actor): [actor+0]+0x30
  virtual Vec3 Forward() = 0;                   // actor transform row 2 (default 0xa019980 without one)
  // 0x34d2d20(&ref) resolves to an object with byte +0x5f == 4: 0xfa9d80(driver+0x310).
  virtual void AnimRefStart(uint64_t ref) = 0;
  virtual JumpEnterGlobals& Globals() = 0;
  virtual float Global134() = 0;                // 0xb247134
  virtual uint32_t& WeaponFlags() = 0;          // [HeroPointerCache+0xd0] HeroWeaponManager +0x744
  virtual void WeaponVf25() = 0;                // HeroWeaponManager vf25 0x115a910
  virtual WeaponD8Bytes& WeaponD8() = 0;        // [HeroPointerCache+0xd8]
  virtual uint32_t FrameValue() = 0;            // dword 0xc10e708
  virtual float TrackerF154() = 0;              // 0xf2fd50(actor)
  virtual Vec3 CameraVf36() = 0;                // HeroCameraManager vf36 0x1059a40(cam, &out, 0): out +0x30
  virtual uint32_t* CameraModes() = 0;          // HeroCameraManager +0x80, +0x84
  virtual void Camera1061090(const Vec3& v) = 0;  // 0x1061090(cam, 0, &v, 0)
  virtual CameraEnterBytes& CameraBytes() = 0;  // HeroCameraManager +0x1258
  virtual bool F3d150(uint32_t type, bool cam1263) = 0;  // 0xf3d150(actor, type, cam+0x1263 != 0)
  virtual Vec3 MoverVelocity() = 0;             // mover vf16 0x350f0e0(excludePlatform = 1)
  virtual void CombatCameraJump() = 0;          // 0x103b120([HeroPointerCache+0x110], 0)
  virtual void StuckFallTracker() = 0;          // 0xf26a90(0x28a42c0(actor, HeroStuckFallTracker 0xb1f2ed0, 0))
  virtual void TrackerF33570() = 0;             // 0xf33570(tracker): types 1, 2, 0x33
  virtual void TrackerF33690() = 0;             // 0xf33690(tracker): type 0x3a, then the event below
  virtual void Event3c6ac348() = 0;             // 0x2a3eea0(0xbb51c20, 0x3c6ac348, actor handle, ...)
  virtual bool AimAssist() = 0;                 // 0xf310d0(tracker, 0)
};

struct FallEnterEnv : JumpEnterEnv {
  virtual AirCombatMotionBytes* AirCombatMotion() = 0;  // component ClassInfo 0xb215ce0 or null
  virtual uint8_t& CameraShakerF7c() = 0;       // component HeroTraversalCameraShaker 0xb1f6f00 +0x7c (0xf81160)
  virtual void Tm1136110() = 0;                 // 0x1136110(tm)
  virtual uint8_t TrackerFcd0() = 0;            // 0xf2fcd0(tracker)
};

// 0x12e82d0 HeroStateJumpLocal::OnEnter (vf11), shared by the HeroStateJumpLocal family.
// 0xf3d150(actor, type, latched): whether the jump OnEnter holds the camera's airborne latch (0xf7dea0): jump types 6,
// 7 and 0x13 always, 0x11, 0x12, 0x3a and 0x3b outside interiors (indoor: 0x14543b0(actor)), else `latched` (cm+0x1263).
bool JumpCameraLatch(uint32_t type, bool latched, bool indoor);
void JumpOnEnter(FallDriver& s, const FallData& d, JumpEnterEnv& env);
// 0x12d2db0 HeroStateFallLocal::OnEnter: JumpOnEnter, then the Fall fields.
void FallOnEnter(FallDriver& s, const FallData& d, FallEnterEnv& env);

}  // namespace msm2::state

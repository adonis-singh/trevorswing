// Airborne hero states: HeroStateJumpLocal::CheckTransitions 0x12e8950, shared by every HeroStateJumpLocal
// child (Jump, Fall via 0x12d3260, SwingJump, JumpOverLedge, WallRunTopCrest). Layouts of MSM2 v1.131.0.0;
// only the fields the port reads or writes are named. Order and conditions: docs/re/swing-state-machine.md
// ("Airborne CheckTransitions 0x12e8950").
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "msm2/state.h"

namespace msm2::state {

// Swing request source block: the driver's cached request (+0x2b4) or the global block 0xb247110.
struct SwingSource {
  uint32_t w[8];         // +0x00 copied to SwingRequest words 2, 3, 0, 1, 4, 5, 6, 7
  uint8_t f20, f21, f22;  // +0x20 -> SwingRequest +0x31, +0x33, +0x35
  uint8_t pad23;
};
static_assert(sizeof(SwingSource) == 0x24);

// Global block at image 0xb247110: used while game time <= expiry.
struct GlobalSwingSource {
  SwingSource src;  // 0xb247110
  uint8_t pad24[4];
  double expiry;    // 0xb247138
};
static_assert(sizeof(GlobalSwingSource) == 0x30 && offsetof(GlobalSwingSource, expiry) == 0x28);

// HeroStateJumpLocal (0x3a0; HeroStateFallLocal 0x3c0).
struct JumpLocal {
  uint64_t vtable;
  uint8_t pad8[0x18 - 0x8];
  float dtScale;     // +0x18 0x29ba820: driver dt = (float)frame dt * dtScale
  uint8_t pad1c[0xe0 - 0x1c];
  double enterTime;  // +0xe0 State: actor time at OnEnter
  uint8_t pade8[0x180 - 0xe8];
  Vec3 f180;         // +0x180 vf29: fall request +0x74
  uint8_t pad18c[0x24c - 0x18c];
  float gravity;     // +0x24c
  float f250;        // +0x250 vf29: fall request +0x68 (jump gravity)
  float f254;        // +0x254 vf29: fall request +0x60
  uint8_t pad258[0x25c - 0x258];
  float vy;          // +0x25c vertical velocity
  uint8_t pad260[0x268 - 0x260];
  float f268;        // +0x268 vf27: clip time from which the state may leave for Fall
  uint8_t pad26c[0x270 - 0x26c];
  float f270;        // +0x270 early TransitionIdle branch: minimum of 0x28cc750([cache+0x50], 0)
  float f274;        // +0x274 >= 0: the early TransitionIdle branch replaces every other check
  float f278;        // +0x278 vf27: clip end time when > 0 (else the clip's duration)
  uint8_t pad27c[0x284 - 0x27c];
  float f284;        // +0x284 >= 0.0001: no transition at all
  float f288;        // +0x288 wingsuit timer start (>= 0: after this time in state; < 0: vf27 branch)
  float f28c;        // +0x28c wingsuit argument (TM +0x468 r9 points here)
  uint8_t pad290[0x294 - 0x290];
  float f294;        // +0x294 vf27: max(+0x2a0, +0x294) is the clip time the exit waits for
  float f298;        // +0x298 vf27: with +0x374, clip time from which the exit skips the landing-clip waits
  uint8_t pad29c[0x2a0 - 0x29c];
  float f2a0;        // +0x2a0
  float f2a4;        // +0x2a4 vf32 requires entity speed product >= this
  float f2a8;        // +0x2a8 wingsuit requires entity speed product >= this
  uint32_t f2ac;     // +0x2ac == 1 with TM +0xae0: wingsuit flag 3 instead of 2
  uint32_t f2b0;     // +0x2b0 wingsuit 5th argument (first wingsuit call)
  SwingSource swingReq;  // +0x2b4 cached swing request
  float f2d8;        // +0x2d8 cached request valid while entity speed product < this
  uint32_t f2dc;     // +0x2dc entity id the cached request belongs to
  uint8_t f2e0, f2e1;  // +0x2e0 cached request flags (both needed)
  uint8_t pad2e2[0x300 - 0x2e2];
  float startY;      // +0x300 height the fall distance is measured from
  float f304;        // +0x304 > 0.5: TransitionGroundJump (0, 4)
  uint8_t pad308[0x344 - 0x308];
  uint32_t anim344[2];  // +0x344 8-byte reference resolved by 0x34d2e50 -> TM +0x2b0 third argument
  uint8_t pad34c[0x354 - 0x34c];
  uint32_t type;     // +0x354 jump type (0xb/0xc dive, 0x11/0x12 swing jump, 0x27 no re-jump, 0x38 air trick)
  uint8_t pad358[0x364 - 0x358];
  uint8_t f364;      // +0x364 vf29: bit 0 -> fall request +0x98 bit 1
  uint8_t f365;      // +0x365 mover +0x461 / +0x448 gate on the apex test
  uint8_t pad366[0x36b - 0x366];
  uint8_t f36b;      // +0x36b vf27 on its exit: the clip does not end within 0.1 s
  uint8_t noWallRun;  // +0x36c
  uint8_t swingHeld;  // +0x36d swing trigger still held from before this state: no TransitionSwing
  uint8_t pad36e;
  uint8_t f36f;      // +0x36f
  uint8_t pad370[0x373 - 0x370];
  uint8_t f373;      // +0x373 vf29: bit 0 -> fall request +0x98 bit 6
  uint8_t f374;      // +0x374 enables the +0x298 clip time in vf27; vf29: vy at most -4, fall request +0x99 bit 0
  uint8_t swingAuto;  // +0x375 SwingRequest +0x34 (start without the hold time)
  uint8_t f376;      // +0x376 enables vf32
  uint8_t landed;    // +0x377 landing event sent
  uint8_t pad378[0x3a0 - 0x378];
};
static_assert(sizeof(JumpLocal) == 0x3a0 && offsetof(JumpLocal, dtScale) == 0x18 && offsetof(JumpLocal, enterTime) == 0xe0 &&
              offsetof(JumpLocal, gravity) == 0x24c && offsetof(JumpLocal, vy) == 0x25c && offsetof(JumpLocal, f270) == 0x270 &&
              offsetof(JumpLocal, f284) == 0x284 && offsetof(JumpLocal, f28c) == 0x28c && offsetof(JumpLocal, f2a4) == 0x2a4 &&
              offsetof(JumpLocal, f2b0) == 0x2b0 && offsetof(JumpLocal, swingReq) == 0x2b4 && offsetof(JumpLocal, f2d8) == 0x2d8 &&
              offsetof(JumpLocal, f2e0) == 0x2e0 && offsetof(JumpLocal, startY) == 0x300 && offsetof(JumpLocal, f304) == 0x304 &&
              offsetof(JumpLocal, anim344) == 0x344 && offsetof(JumpLocal, type) == 0x354 && offsetof(JumpLocal, f365) == 0x365 &&
              offsetof(JumpLocal, noWallRun) == 0x36c && offsetof(JumpLocal, f36f) == 0x36f &&
              offsetof(JumpLocal, swingAuto) == 0x375 && offsetof(JumpLocal, landed) == 0x377 &&
              offsetof(JumpLocal, f268) == 0x268 && offsetof(JumpLocal, f278) == 0x278 && offsetof(JumpLocal, f294) == 0x294 &&
              offsetof(JumpLocal, f2a0) == 0x2a0 && offsetof(JumpLocal, f36b) == 0x36b && offsetof(JumpLocal, f374) == 0x374 &&
              offsetof(JumpLocal, f180) == 0x180 && offsetof(JumpLocal, f250) == 0x250 && offsetof(JumpLocal, f364) == 0x364 &&
              offsetof(JumpLocal, f373) == 0x373);

// HeroStateJump processor fields read here (0x119f3f0(drv); shared vf28 0x12dce10).
struct JumpProcessor {
  uint64_t vtable;
  uint8_t pad8[0x354 - 0x8];
  Vec3 start;   // +0x354
  uint8_t pad360[0x3a4 - 0x360];
  float f3a4, f3a8;
};
static_assert(offsetof(JumpProcessor, start) == 0x354 && offsetof(JumpProcessor, f3a8) == 0x3a8 && sizeof(JumpProcessor) == 0x3b0);

// 0x12dce10 HeroStateJump vf28.
inline float JumpProcessorVf28(const JumpProcessor& p) { return p.f3a8 > 0.0f ? fmin_sse(p.f3a8, p.f3a4) : p.f3a4; }

// Entity from 0x28b6720(registry 0xba9da60, 0x28d2480([cache+0x50]+0x70, 0)).
struct AirEntity {
  uint32_t id;     // +0x00 compared with driver +0x2dc
  uint8_t flags;   // +0x04 bit 2
  uint8_t pad5[0x3f4 - 0x5];
  float f3f4;      // +0x3f4
  uint8_t pad3f8[0x400 - 0x3f8];
  float f400;      // +0x400 (f400 * f3f4 = the entity speed product)
};
static_assert(offsetof(AirEntity, f3f4) == 0x3f4 && offsetof(AirEntity, f400) == 0x400 && sizeof(AirEntity) == 0x404);

// [HeroPointerCache+0x50], bytes read by the early TransitionIdle branch.
struct HeroObj50 {
  uint8_t pad0[0xa0];
  uint8_t fa0;
  uint8_t pada1[7];
  uint8_t fa8;
  uint8_t pada9[7];
};
static_assert(offsetof(HeroObj50, fa8) == 0xa8 && sizeof(HeroObj50) == 0xb0);

// MoverStandard (HeroPointerCache+0xf8) fields read here.
struct AirMover {
  uint8_t pad0[0x2d4];
  Vec3 pos;       // +0x2d4
  uint8_t pad2e0[0x304 - 0x2e0];
  Vec3 platDisp;  // +0x304
  uint8_t pad310[0x3c4 - 0x310];
  Vec3 prevPos;   // +0x3c4
  uint8_t pad3d0[0x448 - 0x3d0];
  float f448;     // +0x448
  float dt;       // +0x44c
  uint8_t pad450[0x461 - 0x450];
  uint8_t b461;   // +0x461
  uint8_t pad462[0x470 - 0x462];
};
static_assert(offsetof(AirMover, platDisp) == 0x304 && offsetof(AirMover, prevPos) == 0x3c4 &&
              offsetof(AirMover, f448) == 0x448 && offsetof(AirMover, b461) == 0x461 && sizeof(AirMover) == 0x470);

// HeroTransitionManager fields outside the TransitionManager view.
inline constexpr uint32_t kTmA98 = 0xa98;  // float: > 0.0001 enables TransitionGroundJump (1, 4)
inline constexpr uint32_t kTmAe0 = 0xae0;  // uint32: nonzero with driver +0x2ac == 1: wingsuit flag 3
inline constexpr uint32_t kTmB68 = 0xb68;  // uint32: 0x113df90 stores the frame value 0xc10e708
template <class T>
T TmGet(const TransitionManager& tm, uint32_t off) {
  T v;
  std::memcpy(&v, (const uint8_t*)&tm + off, sizeof v);
  return v;
}
template <class T>
void TmSet(TransitionManager& tm, uint32_t off, T v) {
  std::memcpy((uint8_t*)&tm + off, &v, sizeof v);
}

// Mutable .data globals read by the function.
struct AirGlobals {
  float stickDeadzone;  // 0x99c1824 (0.12): StickWorldDirection 7th argument
  float f7a94;          // 0x99e7a94 (2.2): mover +0x448 limit
  float apexRatio;      // 0x99e8150 (0.2): vy / gravity limit
  GlobalSwingSource swing;  // 0xb247110
};

// Everything CheckTransitions obtains from other systems. Transitions return true when the target state
// accepted (the driver then returns 1). Comments: the MSM2 call and its arguments.
struct AirExitEnv {
  virtual void StickDirection(Vec3* dir, float* mag, float deadzone) = 0;  // 0x144e060(dir, actor, &mag, 0, 1, 0.02f, deadzone)
  virtual Vec3 Forward() = 0;                           // actor transform row 2 (default 0xa019980)
  virtual void StickTrack(const Vec3& dir, float mag) = 0;  // 0xf31670(actor, &dir, &mag, 0, 0.7f, 0, 0)
  virtual const JumpProcessor& Processor() = 0;         // 0x119f3f0(drv)
  virtual const AirEntity* Entity() = 0;                // 0x28b6720(0xba9da60, 0x28d2480([cache+0x50]+0x70, 0)) or null
  virtual const HeroObj50* Hero50() = 0;                // [cache+0x50] or null
  virtual float Hero50Time() = 0;                       // 0x28cc750([cache+0x50], 0)
  virtual float TimeInState() = 0;                      // 0x3673d70(drv)
  // 0x29e1050 + 0x29df9b0 on [drv+0x130]+0x50, binding 0xcd07a28: |analog| > |g 0x9f0c740|; false unbound.
  virtual bool SwingHeld() = 0;
  virtual bool AssistMode() = 0;                        // 0x1138d30(tm)
  virtual Vec3 Position() = 0;                          // 0x29ba760 / 0x378800: actor transform translation
  virtual float StateMinTime(uint32_t type) = 0;        // 0xf3c5c0(cache, type)
  virtual uint32_t Anim344(uint64_t ref) = 0;           // 0x34d2e50(&ref, &out)
  virtual const AirMover& Mover() = 0;                  // HeroPointerCache+0xf8
  virtual uint8_t TrackerF76f() = 0;                    // [cache+0x250]+0x76f
  virtual bool FallGate() = 0;                          // 0x113af90(tm) (HeroStateFallLocal only)
  virtual void LandedEvent() = 0;  // 0x29ba730 + 0x2a3eea0(0xbb51c20, 0xb47a06a, handle, ...) + driver vf37 (+0x128)
  virtual void FallDistanceStat(float dist) = 0;  // 0x2d38870(stats component, id 'Fall_Distance_On_Land', dist, ...)

  // Driver virtuals (HeroStateJumpLocal vtable offset, index).
  virtual bool Vf25() = 0;        // +0xc8
  virtual bool Vf26() = 0;        // +0xd0
  virtual bool Vf27() = 0;        // +0xd8
  virtual bool Landing() = 0;     // +0xe0 vf28
  virtual bool Vf29() = 0;        // +0xe8
  virtual void Vf31(SwingRequest& p) = 0;  // +0xf8
  virtual bool Vf32(bool a) = 0;  // +0x100
  virtual bool Vf33() = 0;        // +0x108
  virtual bool Vf34() = 0;        // +0x110
  virtual bool Vf35() = 0;        // +0x118
  virtual bool Vf36() = 0;        // +0x120
  virtual uint32_t Vf38() = 0;    // +0x130
  virtual bool Vf64() = 0;        // +0x200
  virtual bool Vf66() = 0;        // +0x210
  virtual bool Vf67() = 0;        // +0x218
  virtual bool Vf68() = 0;        // +0x220

  // HeroTransitionManager slots, in the order the driver tries them.
  virtual bool Pickup() = 0;      // +0x758 (1)
  virtual bool Idle() = 0;        // +0x68 (1, 0, 0, 0, -1, 0, 1.0f, 0, 0, 0, 0, 0.0f, 0)
  virtual bool Tm308(const Vec3& fwd, bool apex) = 0;  // +0x308 (0, &fwd, 0.785398f, 1, apex)
  virtual bool WallVault(bool early) = 0;              // +0x4a0 (0, early, 0)
  virtual bool Tm2b0(uint32_t a, uint32_t anim) = 0;   // +0x2b0 (a, anim)
  virtual bool Jump(const SwingJumpData& d) = 0;       // +0xe0 (0.2f, 0, 0, 0, &d, 0, -1.0f, -1)
  virtual bool Tm6d0() = 0;       // +0x6d0 (0)
  virtual bool Tm1c0() = 0;       // +0x1c0
  virtual bool TmF8() = 0;        // +0xf8 (0)
  virtual bool Tm1f8() = 0;       // +0x1f8
  virtual bool Tm170() = 0;       // +0x170 (0.2f)
  virtual bool WebYank() = 0;     // +0x270
  virtual bool Tm130() = 0;       // +0x130
  virtual bool Tm688() = 0;       // +0x688 (2, 0, 0)
  virtual bool Tm140() = 0;       // +0x140 (0, 0, 0)
  virtual bool Tm490() = 0;       // +0x490 (0, 0, 0, 1, 0, 0)
  virtual bool Tm128() = 0;       // +0x128
  virtual bool WebLineFire() = 0;  // +0x260 (0, 1)
  virtual bool WingsuitGlide(uint32_t flags, const float* arg, uint32_t a5) = 0;  // +0x468 (flags, 0, arg, a5)
  virtual bool SwingCorner() = 0;  // +0x3c8 (0, 0)
  virtual bool ChaseZip(const Vec3& v, float gravity) = 0;  // +0x258 (&v, gravity)
  virtual bool WallRun(uint32_t flags) = 0;  // +0x5c8 (flags, 0, 0, 0.0f)
  virtual bool Tm658(const Vec3& v) = 0;     // +0x658 (&v)
  virtual bool LedgeCrest() = 0;   // +0x408 (0)
  virtual bool Slipstream() = 0;   // +0x488
  virtual bool Swing(const SwingRequest& p) = 0;  // +0x3b8 TransitionSwing (&p)
  virtual bool GroundJump(bool a, const Vec3* dir) = 0;  // +0x2a8 (a, 4, dir, 0, 0.2f)
  virtual bool Tm98() = 0;         // +0x98
  virtual bool PointLaunch() = 0;  // +0x400 (0x100010, 0)
  virtual bool Tm448() = 0;        // +0x448 (0)
};

// 0x12e8950. Returns true when a transition was taken. Writes driver +0x36d and +0x377 and TM +0xb68.
bool AirCheckTransitions(JumpLocal& d, TransitionManager& tm, const FrameClock& clk, const AirGlobals& g, AirExitEnv& env);
// 0x12d3260 HeroStateFallLocal::CheckTransitions: 0x113af90(tm), then 0x12e8950.
bool FallCheckTransitions(JumpLocal& d, TransitionManager& tm, const FrameClock& clk, const AirGlobals& g, AirExitEnv& env);

// HeroStateTraversalDodgeLocal's overrides of the AirExitEnv slots +0xd0 and +0xe8.
struct DodgeExitCalls {
  virtual bool AnimDone() = 0;      // 0x3673dc0(this, 0)
  virtual float JumpGravity() = 0;  // 0xf2fcf0(actor)
  virtual bool JumpVf26() = 0;      // JumpLocal vf26 0x12e9dc0
  virtual bool JumpVf29() = 0;      // JumpLocal vf29 0x12ea620
};
// vf26 0x13889a0.
bool DodgeVf26(DodgeExitCalls& c);
// vf29 0x1388970: +0x250 = jump gravity, +0x373 = 1, then JumpLocal vf29.
bool DodgeVf29(JumpLocal& d, DodgeExitCalls& c);

}  // namespace msm2::state

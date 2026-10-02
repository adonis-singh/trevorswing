// HeroStateJumpLandIdle: the standing landing, Idle with overrides (docs/re/abilities/landing.md).
// Processor 0xb250bc0 (0x188), vtable 0x544a350; driver JumpLandIdleLocal 0xb250cc0 (0x1c8), vtable 0x544a588.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_jump_land.h"

namespace msm2::state {

struct JumpLandIdleProc {
  uint8_t idle[0x170];   // HeroStateIdle processor
  uint32_t type;         // +0x170 data +0x4c
  uint32_t anim;         // +0x174 data +0x48; vf25's choice once read
  uint32_t chosen;       // +0x178 vf25's last answer
  float fallDist;        // +0x17c data +0x44
  uint8_t noAnim;        // +0x180 data +0x4d: vf25 answers 0
  uint8_t slowed;        // +0x181 the graph runs at 0.001 until the first vf28
  uint8_t animRead;      // +0x182 vf25 has looked the default anim up in the graph
  uint8_t soft;          // +0x183 within the run-landing limits: graph 0x7e41973b = 0xbe49abbe, else 0x3b482ae0
  uint8_t move;          // +0x184 data +0x4f: vf20 moves by the graph's root motion, else stops the mover
  uint8_t pad185[3];
};
static_assert(offsetof(JumpLandIdleProc, type) == 0x170 && offsetof(JumpLandIdleProc, noAnim) == 0x180 &&
              offsetof(JumpLandIdleProc, move) == 0x184 && sizeof(JumpLandIdleProc) == 0x188);

// Callees of the processor overrides; [cache] is the processor's +0xf0.
struct JumpLandIdleProcEnv {
  virtual void IdleOnEnter(const JumpLandIdleData& d) = 0;  // HeroStateIdle vf11 0x1360320
  virtual void IdleReset() = 0;                             // vf10 0x1360230
  virtual void IdleOnExit() = 0;                            // vf13 0x1360860
  virtual uint32_t IdleAnim(uint32_t arg) = 0;              // vf25 0x1360fb0
  virtual void IdleEvent() = 0;                             // vf28 0x13615e0 on the same message
  virtual bool Flag(uint32_t bit) = 0;                      // [cache+0xa8] vf12 (+0x60); false without
  virtual void SetFlag(uint32_t bit) = 0;                   // [cache+0xa8] vf10 (+0x50), unchecked
  virtual void ClearFlag(uint32_t bit) = 0;                 // [cache+0xa8] vf11 (+0x58), when it exists
  virtual float RunLandMaxFall() = 0;                       // 0x144c000([cache+0x80], &h = 0.0, null)
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;  // 0x28ce990(graph, name, value)
  virtual bool GraphHas(uint32_t anim) = 0;                 // 0x28cd810(graph, anim)
  virtual void SetGraphRate(float rate) = 0;                // 0x28ce590(graph, rate, 0)
  virtual void ClipFlag() = 0;                              // the graph's current clip: 0x28daca0(clip, 0x5398d53b, 1)
  virtual int32_t Mode2a8() = 0;                            // [cache+0x2a8] +0x50, 0 without
  virtual void Blend2a8() = 0;                              // 0xf09eb0([cache+0x2a8], 0.25, 1)
  virtual void MoverStop() = 0;                             // 0x3514aa0([cache+0xf8])
  virtual bool StickMag(float* mag) = 0;                    // 0xf0c660(actor, &mag, &out, 2.0, 11.5)
  virtual const Mat4& Transform() = 0;                      // [actor], the identity 0xa019980 without
  virtual void GraphRoot(Quat* q, Vec3* t) = 0;             // graph +0x538 root motion: +0x4 rotation, +0x14 move
  virtual void Move(const Vec3& disp, const Vec3& facing) = 0;  // MoverStandard_Move 0x35145b0(mover, .., 0, 0)
};

void JumpLandIdleProcOnEnter(JumpLandIdleProc& p, const JumpLandIdleData& d, JumpLandIdleProcEnv& env);  // vf11 0x1365b40
void JumpLandIdleProcReset(JumpLandIdleProc& p, JumpLandIdleProcEnv& env);    // vf10 0x1365b20
void JumpLandIdleProcOnExit(JumpLandIdleProcEnv& env);                        // vf13 0x1365cc0
void JumpLandIdleProcMove(const JumpLandIdleProc& p, JumpLandIdleProcEnv& env);  // vf20 0x1365d00 -> 0x1365f20
uint32_t JumpLandIdleProcAnim(JumpLandIdleProc& p, uint32_t arg, JumpLandIdleProcEnv& env);  // vf25 0x1365d10
void JumpLandIdleProcEvent(JumpLandIdleProc& p, JumpLandIdleProcEnv& env);    // vf28 0x1365dd0

struct JumpLandIdleDriver {
  uint8_t idle[0x17d];   // HeroStateIdleLocal (0x180)
  uint8_t f17d;          // +0x17d bit 1: data +0x50 (the landing turned the hero to his velocity)
  uint8_t idle17e[2];
  uint8_t window[0x1c];  // +0x180 anim transition window (0x1456b20 init, 0x14563e0 reset, read by 0x11a0420)
  float windowTime;      // +0x19c
  uint8_t window1a0[0x10];
  uint32_t clip;         // +0x1b0 the current clip (+0x3c8) the ranges were read for
  float vy;              // +0x1b4 data +0x40
  float jumpFrom;        // +0x1b8 clip range 0x1f2f2bea (windowTime when negative)
  float runFrom;         // +0x1bc clip range 0x4e54fa8f (windowTime when negative)
  uint8_t clipWindows;   // +0x1c0 data +0x4e: the exits wait for the clip's ranges
  uint8_t hard;          // +0x1c1 data +0x51 hard landing
  uint8_t f1c2;
  uint8_t comp2d8;       // +0x1c3 0xf1ec40 ran on [cache+0x2d8] at the enter
  uint8_t pad1c4[4];
};
static_assert(offsetof(JumpLandIdleDriver, windowTime) == 0x19c && offsetof(JumpLandIdleDriver, clip) == 0x1b0 &&
              offsetof(JumpLandIdleDriver, clipWindows) == 0x1c0 && offsetof(JumpLandIdleDriver, comp2d8) == 0x1c3 &&
              sizeof(JumpLandIdleDriver) == 0x1c8);

// 0x14563b0 data for 0x11a0420; +0x10..0x13 and +0x25 bits 1..7 are left unwritten.
struct AnimTransitionRequest {
  uint32_t anim = 0;      // +0x00
  uint32_t f04 = 0x3e;    // +0x04
  float f08 = -1.0f;      // +0x08
  float f0c = -1.0f;      // +0x0c
  uint32_t pad10 = 0;
  uint32_t f14 = 0;       // +0x14
  uint32_t f18 = 0;
  uint8_t f1c[8] = {};
  uint8_t f24 = 0;
  uint8_t f25 = 0;        // bit 0 cleared
};
static_assert(offsetof(AnimTransitionRequest, f14) == 0x14 && offsetof(AnimTransitionRequest, f1c) == 0x1c &&
              offsetof(AnimTransitionRequest, f25) == 0x25);

struct JumpLandIdleEnv : LandTmEnv {
  virtual void IdleOnEnter(const JumpLandIdleData& d) = 0;  // HeroStateIdleLocal vf11 0x1363450
  virtual void IdleOnExit() = 0;                            // vf13 0x13635d0
  virtual bool IdleVf23() = 0;                              // vf23 0x13642f0
  virtual void WindowInit() = 0;                            // 0x1456b20(driver +0x180, -1.0)
  virtual void Lock60Hold() = 0;                            // [cache+0x60] vf10 (+0x50)(0, 2, 0.0), unchecked
  virtual bool Begin2d8() = 0;                              // 0xf1ec40([cache+0x2d8]); false without the component
  virtual bool HasGraph() = 0;                              // [cache+0x50]
  // The graph's current clip (+0x70 handle's instance): its +0x3c8; false without.
  virtual bool CurrentClip(uint32_t* id) = 0;
  virtual float ClipRange(uint32_t key) = 0;  // EntityConfig_Range 0x3257000(actor, the current clip, key)
  virtual void WindowReset() = 0;             // 0x14563e0(actor, driver +0x180, 0)
  virtual float GraphTime() = 0;              // 0x28cc750(graph, 0)
  virtual bool GraphA0() = 0;                 // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                 // graph +0xa8 bit 0
  virtual bool GraphEvent() = 0;              // 0x28cb8c0(graph, 0)
  virtual float TimeInState() = 0;            // 0x3673d70
  virtual void Lock60Release() = 0;           // [cache+0x60] vf11 (+0x58)(0, 2), when it exists
  virtual bool Actor3471260() = 0;            // 0x3471260(actor): 0x3471e50, then a component's vf10
  virtual bool End2d8() = 0;                  // 0xf20c50([cache+0x2d8]); false without the component
  virtual int32_t TrackerMode() = 0;          // 0xf30370([cache+0x250])
  virtual bool AnimTransition(const AnimTransitionRequest& q) = 0;  // 0x11a0420(driver, +0x180, -1, &q)
  virtual bool DriverVf20() = 0;              // driver +0xa0

  virtual bool Tm398() = 0;                   // 0x1118dc0 Death / SyncedHitReact (0, 1, 1)
  virtual bool Tm728() = 0;                   // 0x112fb30 ProximityPickup / Interact
  virtual bool Tm2a8() = 0;                   // 0x110f620 TransitionGroundJump (3, 0x22, no direction, no data, 0.2)
};

void JumpLandIdleDriverOnEnter(JumpLandIdleDriver& d, const JumpLandIdleData& data, JumpLandIdleEnv& env);  // vf11 0x1366250
bool JumpLandIdleCheckTransitions(JumpLandIdleDriver& d, JumpLandIdleEnv& env);  // vf12 0x1366330
void JumpLandIdleDriverOnExit(JumpLandIdleDriver& d, JumpLandIdleEnv& env);      // vf13 0x13667d0
bool JumpLandIdleDriverVf23(JumpLandIdleEnv& env);                               // vf23 0x1366840: false while a clip plays

}  // namespace msm2::state

// MSM2 HeroStateWallCrawlToFall: letting go of the wall. The shared state (HeroStateWallCrawlToFall, 0x250) plays
// a drop clip like ToJump plays its jump: the actor's pose is rotated from the entry pose to a target basis over
// the clip, and an end-point offset the clip's root motion leaves out is added in proportion; the target end
// point of the turning drop is raised to the floor found by a ray below it. The driver
// (HeroStateWallCrawlToFallLocal, 0x150) points the camera and asks the TM for a fall once the clip is done.
// RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_fall_enter.h"
#include "msm2/wallcrawl_exit.h"

namespace msm2::wallcrawl {

struct ToFallShared {
  uint8_t base[0x100];  // HeroStateBase
  uint32_t entity;      // +0x100 wall entity handle (request +0x24)
  Mat4 ent;             // +0x104 wall entity world matrix (identity without the entity), refreshed every frame
  Mat4 inv;             // +0x144 Inverse(ent), refreshed with it
  Mat4 start;           // +0x184 actor transform at entry, entity space
  Mat4 target;          // +0x1c4 target pose, entity space (not read by the state)
  Vec3 posOff;          // +0x204 end-point offset the clip's root motion leaves out, entity space
  Mat3 rotOff;          // +0x210 rotation the clip's root motion leaves out
  Vec3 vel;             // +0x234 velocity, entity space
  float param;          // +0x240 clip variable 0xddb2b88c (not written for clip 0xaf59eb07)
  uint32_t anim;        // +0x244 clip hash (0 without the clip)
  float length;         // +0x248 event 0x3bff28c9 of the clip; 1e30 without the clip or the event
  uint8_t pad24c[4];
};
static_assert(sizeof(ToFallShared) == 0x250 && offsetof(ToFallShared, rotOff) == 0x210 &&
              offsetof(ToFallShared, vel) == 0x234 && offsetof(ToFallShared, length) == 0x248);

using ToFallLocal = ExitLocal;

struct ToFallWorld : ExitWorld {
  // Collision ray: request 0x2bcdee0(&q, 6), 0x2bd6cd0(&q, 0), 0x2bd6bc0(&q, actor), q +0x14 &= ~1;
  // 0x2c00950([0x9f57530], &q, &from, &to, 0.1, "GatherAnimData"); on a hit *y = CollResult_HitPosition(r, 0).y;
  // 0x2bd6b90(&q).
  virtual bool FloorProbe(const Vec3& from, const Vec3& to, float* y) = 0;
  // 0xf7e5f0(cam+0x3a8, &point); +0x80 = 1; +0x84 = 2; component 0xc1fe940 of the entity of cam +0x1a8 when
  // present: 0x33341a0(c, 0.33); 0x29b9ef0(driver, {0x1400480, key [0xba5b4d0], flags 0x10101}).
  virtual void CameraEnter(const Vec3& point) = 0;
  // When present: 0xf7e040(cam+0x3a8); component 0xc1fe940 of the entity of cam +0x1a8 when present:
  // 0x33336a0(c), 0x3333fe0(c, 0.1, 1.0).
  virtual void CameraExit() = 0;
  // HeroMoverManager vf22 0x350b810(&out, window, 1): the mover history's average velocity off the platform.
  virtual Vec3 MoverAverageVelocity(float window) = 0;
  // TM vf+0xb0 TransitionFall(&vel, 1, &r).
  virtual bool TransitionFall(const Vec3& vel, const state::FallRequest& r) = 0;
};

void ToFallOnEnter(ToFallShared& s, uint32_t entity, ToFallWorld& w);  // 0x13fe370 (setup 0x13fea10)
void ToFallMotion(ToFallShared& s, ToFallWorld& w);                    // 0x13ff8c0 (batch 0x13fe820)
void ToFallRefresh(ToFallShared& s, ToFallWorld& w);                   // batch 0x13fe890
bool ToFallDone(const ToFallShared& s, ToFallWorld& w);                // vf16 0x13fe5c0
void ToFallOnExit(ToFallShared& s, ToFallWorld& w);                    // 0x13fe630

void ToFallLocalOnEnter(ToFallLocal& d, ToFallWorld& w);                   // 0x13fffa0
bool ToFallLocalCheckTransitions(const ToFallShared& s, ToFallWorld& w);  // 0x1400170
void ToFallLocalOnExit(ToFallWorld& w);                                    // 0x1400350

}  // namespace msm2::wallcrawl

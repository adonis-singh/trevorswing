// MSM2 HeroStateWallCrawlToJump: the jump off the wall. The shared state (HeroStateWallCrawlToJump, 0x240) plays
// the jump-off clip with the actor's pose rotated from the entry pose to a target basis over the clip, and keeps
// a velocity in the wall entity's space that it hands to the hero mover every frame; the per-hero driver
// (HeroStateWallCrawlToJumpLocal, 0x150) points the camera and asks the TM for the jump once the clip is done.
// RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/wallcrawl_exit.h"

namespace msm2::wallcrawl {

struct ToJumpShared {
  uint8_t base[0x100];  // HeroStateBase
  uint32_t entity;      // +0x100 wall entity handle (request +0x24)
  Mat4 ent;             // +0x104 wall entity world matrix (identity without the entity), refreshed every frame
  Mat4 inv;             // +0x144 Inverse(ent), refreshed with it
  Mat4 start;           // +0x184 actor transform at entry, entity space
  Mat4 target;          // +0x1c4 target pose, entity space (not read by the state)
  Mat3 rotOff;          // +0x204 rotation the clip's root motion leaves out
  uint32_t anim;        // +0x228 clip hash (0 without the clip)
  float param;          // +0x22c clip variable 0xddb2b88c
  float length;         // +0x230 event 0x7eff416 of the clip; 1e30 without the clip or the event
  Vec3 vel;             // +0x234 velocity, entity space
};
static_assert(sizeof(ToJumpShared) == 0x240 && offsetof(ToJumpShared, rotOff) == 0x204 &&
              offsetof(ToJumpShared, vel) == 0x234);

using ToJumpLocal = ExitLocal;

struct ToJumpWorld : ExitWorld {
  // 0xf7e5f0(cam+0x3a8, &point); 0xf7dee0(cam+0x3a8, 1); +0x80 = 1; +0x84 = 2; 0x1061ad0(cam, 0);
  // 0x29b9ef0(driver, {0x14021a0, key [0xba5b4d0], flags 0x10101}).
  virtual void CameraEnter(const Vec3& point) = 0;
  // When present: 0xf7e220(cam+0x3a8, 1); 0xf7dee0(cam+0x3a8, 0); 0x1060f20(cam, 0.25); component 0xc1fe940
  // of the entity of cam +0x1a8 when present: 0x3333fe0(c, 0.05, 0.45).
  virtual void CameraExit() = 0;
  virtual bool Tm2d0(const Vec3& up) = 0;         // tm vf+0x2d0(&up)
};

void ToJumpOnEnter(ToJumpShared& s, uint32_t entity, ToJumpWorld& w);  // 0x1400760 (setup 0x1400e00)
void ToJumpMotion(ToJumpShared& s, ToJumpWorld& w);                    // 0x1401800 (batch 0x1400c00)
void ToJumpRefresh(ToJumpShared& s, ToJumpWorld& w);                   // batch 0x1400c70
bool ToJumpDone(const ToJumpShared& s, ToJumpWorld& w);                // vf16 0x14009b0
void ToJumpOnExit(ToJumpShared& s, ToJumpWorld& w);                    // 0x1400a10

void ToJumpLocalOnEnter(ToJumpLocal& d, ToJumpWorld& w);                                // 0x1401e30
bool ToJumpLocalCheckTransitions(const ToJumpShared& s, ToJumpWorld& w);               // 0x1401fc0
void ToJumpLocalOnExit(ToJumpWorld& w);                                                 // 0x1402060

}  // namespace msm2::wallcrawl

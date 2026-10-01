// MSM2 HeroStateWallCrawlToJump: the jump off the wall. The shared state (HeroStateWallCrawlToJump, 0x240) plays
// the jump-off clip with the actor's pose rotated from the entry pose to a target basis over the clip, and keeps
// a velocity in the wall entity's space that it hands to the hero mover every frame; the per-hero driver
// (HeroStateWallCrawlToJumpLocal, 0x150) points the camera and asks the TM for the jump once the clip is done.
// RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcrawl_enterstate.h"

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

struct ToJumpLocal {
  uint8_t base[0x140];  // HeroStateBaseLocal
  Vec3 camPoint;        // +0x140 camera point at entry, world
  uint8_t pad14c[4];
};
static_assert(sizeof(ToJumpLocal) == 0x150);

// Engine calls. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8],
// hero = [cache+0xf0], cam = [cache+0x108], TM = [driver+0x110]. "When present" calls do nothing when the
// object is null. Entity lookups go through 0x28a8970 (null for a stale handle).
struct ToJumpWorld {
  // ---- shared state
  virtual void SharedBaseOnEnter() = 0;          // 0x3673ab0(state, data)
  virtual void SharedBaseOnExit() = 0;           // 0x3674a80(state, next, data)
  virtual uint32_t HandleCopy(uint32_t h) = 0;   // 0x34d2e50(&h, &out)
  virtual Mat4 ActorTransform() = 0;             // [[state+0x10]], identity .data 0xa019980
  virtual Vec3 ActorPosition() = 0;              // 0x29ba760(state)
  virtual bool PrevIsPerch() = 0;                // [[state+0x48]+0x50] == HeroStateWallCrawlPerch (0xb25b030)
  virtual Mat4 EntityMatrix(uint32_t h) = 0;     // 0x3967b0(entity, &out), identity without
  virtual void MoverJumpFlags() = 0;             // mover +0x77c |= 0xa0
  virtual void SetPlatform(uint32_t h) = 0;      // 0x119f190(state, &tmp, h)
  // Clip by hash: 0x28ce180(graph, &h, hash, 0), then 0x28b6720(0xba9da60, h); false without.
  virtual bool SelectClip(uint32_t hash) = 0;
  virtual void ClipVar(float v) = 0;             // 0x28db050(clip, v, 0xddb2b88c)
  virtual RootMotion ClipRootMotion() = 0;       // 0x28d7b20(clip, &out, 0)
  virtual float ClipEvent(uint32_t ev) = 0;      // 0x3257000(actor, clip, ev)
  virtual void ClipRelease() = 0;                // 0x28cc150(graph, clip +0x42c)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  virtual void GraphRequest(uint32_t anim) = 0;  // 0x28c7080(graph, &h, anim, 0, -1.0, 0)
  virtual float AnimTime() = 0;                  // 0x28cc750(graph, 0)
  virtual float AnimLength() = 0;                // 0x28cc330(graph, 0)
  virtual RootMotion GraphRootMotion() = 0;      // graph +0x5b0
  virtual bool GraphA0() = 0;                    // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                    // graph +0xa8 bit 0
  virtual void Hero10ba850() = 0;                // 0x10ba850(hero)
  // 0x350d190(hero, &v, 1, 0.0, 1, 0), 0x350d2f0(hero, &v, 1, 0.0, 1), 0x350d030(hero, &v, 1, 0.0, 1).
  virtual void HeroVelocity(const Vec3& v) = 0;
  // When present: 0x350c8e0(hero, s), 0x350cab0(hero, s), 0x350c7e0(hero, s).
  virtual void HeroSpeed(float s) = 0;
  virtual bool HasHero() = 0;
  virtual void MoverUp(const Vec3& up) = 0;                       // 0x3509be0(mover+0x5f4, &up)
  virtual void MoverModes(int32_t m628, int32_t m624) = 0;        // mover +0x628, +0x624
  virtual void MoverPose(const Vec3& disp, const Mat3& rot) = 0;  // 0x3514690(mover, &disp, &rot)
  // When present: +0x77c &= ~0xa0, +0x154 &= ~1, +0x104 = (0,1,0), MoverUp((0,1,0)), MoverModes(2, 0),
  // 0x3533ce0(0x35139d0(mover), 1).
  virtual void MoverRelease() = 0;
  // ---- driver
  virtual void DriverOnEnter() = 0;               // 0x3678b70(driver, data)
  virtual void DriverOnExit() = 0;                // 0x119f330(driver, next, data)
  virtual Vec3 CamOffset() = 0;                   // 0xf7c1c0(cam+0x3a8, &out)
  virtual Mat4 CamMatrix() = 0;                   // cam vf+0x120(&out, 0)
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

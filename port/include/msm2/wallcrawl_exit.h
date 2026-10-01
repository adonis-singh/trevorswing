// MSM2 wall crawl exit states (HeroStateWallCrawlToJump, HeroStateWallCrawlToFall): the engine calls they share.
// Both shared states keep the wall entity's matrix and a velocity in its space, play an exit clip with the actor
// rotated from the entry pose to a target basis, and hand the mover the pose every frame; both drivers point the
// camera at entry. RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcrawl_enterstate.h"

namespace msm2::wallcrawl {

// HeroStateWallCrawlToJumpLocal / HeroStateWallCrawlToFallLocal (0x150).
struct ExitLocal {
  uint8_t base[0x140];  // HeroStateBaseLocal
  Vec3 camPoint;        // +0x140 camera point at entry, world
  uint8_t pad14c[4];
};
static_assert(sizeof(ExitLocal) == 0x150);

// Engine calls. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8],
// hero = [cache+0xf0], cam = [cache+0x108], TM = [driver+0x110]. "When present" calls do nothing when the
// object is null. Entity lookups go through 0x28a8970 (null for a stale handle).
struct ExitWorld {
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
};

}  // namespace msm2::wallcrawl

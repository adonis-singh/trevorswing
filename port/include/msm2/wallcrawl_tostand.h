// MSM2 HeroStateWallCrawlToStand: standing up from the wall onto the floor it meets (clip 0x43c59335
// Crawl_To_Floor; TransitionToStand takes only WallCornerHunter records whose edge came from the ray on the hero's
// up side, a concave corner). The shared state (HeroStateWallCrawlToStand, 0x250) plays the clip from the entry pose
// to a standing basis over the edge point the transition request carries; the rotation and end-point offset the clip's root motion leaves out
// are blended in over the clip window [t0, t1]. The driver (HeroStateWallCrawlToStandLocal, 0x1d8) asks the TM
// for Move once the clip may be left and for Idle once it is done.
// RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/wallcrawl_exit.h"

namespace msm2::wallcrawl {

struct ToStandShared {
  uint8_t base[0x100];  // HeroStateBase
  uint32_t graphId;     // +0x100 anim graph component handle ([graph+0x1c]), resolved by 0x29bd7b0
  uint32_t moverId;     // +0x104 mover component handle ([mover+0x1c])
  uint32_t entity;      // +0x108 wall entity handle (request +0x24)
  Mat4 ent;             // +0x10c wall entity world matrix (identity without the entity), refreshed every frame
  Mat4 inv;             // +0x14c Inverse(ent), refreshed with it
  Mat4 start;           // +0x18c actor transform at entry, entity space
  Mat4 target;          // +0x1cc target pose, entity space (not read by the state)
  Vec3 posOff;          // +0x20c end-point offset the clip's root motion leaves out, entity space
  Mat3 rotOff;          // +0x218 rotation the clip's root motion leaves out
  float t0;             // +0x23c blend window start: event 0x3425fd39 (at least 0)
  float t1;             // +0x240 blend window end: event 0xa2db0e32, clip +0x400 when negative; 1000 at entry
  float length;         // +0x244 event 0x3bff28c9; 1e30 when negative
  float param;          // +0x248 clip variable 0xddb2b88c
  uint32_t anim;        // +0x24c clip hash
};
static_assert(sizeof(ToStandShared) == 0x250 && offsetof(ToStandShared, ent) == 0x10c &&
              offsetof(ToStandShared, rotOff) == 0x218 && offsetof(ToStandShared, anim) == 0x24c);

struct ToStandLocal {
  uint8_t base[0x140];  // HeroStateBaseLocal
  uint32_t entity;      // +0x140 wall entity handle (request +0x24)
  Mat4 ent;             // +0x144 wall entity world matrix at entry
  Mat4 inv;             // +0x184 Inverse(ent)
  uint8_t pad1c4[0xc];
  uint8_t f1d0;         // +0x1d0 cleared at entry
  uint8_t pad1d1[7];
};
static_assert(sizeof(ToStandLocal) == 0x1d8 && offsetof(ToStandLocal, f1d0) == 0x1d0);

// The graph and mover the shared state uses after OnEnter are the components its handles resolve to.
struct ToStandWorld : ExitWorld {
  virtual uint32_t GraphId() = 0;                   // [graph+0x1c]
  virtual uint32_t MoverId() = 0;                   // [mover+0x1c]
  virtual void MoverHold() = 0;                     // mover +0x154 |= 1
  // When 0x35357e0(): 0x3534390(0x35139d0(mover), h, 1, 0).
  virtual void MoverPlatform(uint32_t h) = 0;
  // GraphRequest(anim), then the clip 0x28b6720(0xba9da60, h) of the returned handle; false without.
  virtual bool RequestClip(uint32_t anim) = 0;
  virtual float ClipLength() = 0;                   // clip +0x400
  virtual bool GraphHasAnim(uint32_t anim) = 0;     // 0x28cc1a0(graph, anim) != null
  virtual bool TmMove() = 0;  // TM vf+0x70 0x1103340(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool TmIdle() = 0;  // TM vf+0x68 0x1103080(0, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  // When present: 0xf7bfc0(cam+0x3a8, 1), 0xf7e040(cam+0x3a8).
  virtual void CameraExit() = 0;
};

// 0x1402360 (setup 0x1402960): point = request +0x2c, entity space.
void ToStandOnEnter(ToStandShared& s, uint32_t entity, const Vec3& point, ToStandWorld& w);
void ToStandMotion(ToStandShared& s, ToStandWorld& w);           // 0x1402ff0 (batch 0x1402750)
void ToStandRefresh(ToStandShared& s, ToStandWorld& w);          // batch 0x14027c0
bool ToStandDone(const ToStandShared& s, ToStandWorld& w);       // vf16 0x1402690
bool ToStandCanLeave(const ToStandShared& s, ToStandWorld& w);   // vf20 0x14026c0
void ToStandOnExit(ToStandShared& s, ToStandWorld& w);           // 0x14025c0

void ToStandLocalOnEnter(ToStandLocal& d, uint32_t entity, ToStandWorld& w);  // 0x1403620
bool ToStandLocalCheckTransitions(const ToStandShared& s, ToStandWorld& w);   // 0x1403760
void ToStandLocalOnExit(ToStandWorld& w);                                     // 0x14036f0

}  // namespace msm2::wallcrawl

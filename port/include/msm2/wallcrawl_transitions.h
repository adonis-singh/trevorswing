// MSM2 HeroTransitionManager transitions between the wall crawl states: TransitionWallCrawlIdle 0x1123360 (HTM
// slot +0x530), TransitionWallCrawlMove 0x1123510 (+0x538), ToJump 0x1125ff0 (+0x598), ToFall 0x1126250
// (+0x5a0), ToStand 0x11266f0 (+0x5a8), Corner 0x1124820 (+0x560) and the wall run's way in, 0x1123280
// (+0x520). Each builds its state's request and asks the state machine for it. RE notes:
// docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcorner.h"
#include "msm2/wallcrawl_corner.h"
#include "msm2/wallcrawl_entry.h"
#include "msm2/wallcrawl_fromwallrun.h"
#include "msm2/wallcrawl_shared.h"

namespace msm2::wallcrawl {

// HeroTransitionManager fields the transitions read.
struct TransInput {
  double now;         // f64 .data 0xc10e6e0
  double fac8, fad0;  // +0xac8, +0xad0: button window (start, end)
  float f7d4;         // +0x7d4
  float f7d8;         // +0x7d8 stick magnitude
  float f7e0;         // +0x7e0 stick angle
  uint32_t f7c0;      // +0x7c0, bit 5 blocks ToJump
  uint32_t f7d0;      // +0x7d0, bit 18 swing jump, bits 0x50000 perch
  uint8_t f7ff;       // +0x7ff, bit 6 blocks ToStand
  uint8_t f802;       // +0x802, bit 0 zip
  Vec3 f6f0;          // +0x6f0 move direction
  Vec3 f700;          // +0x700
  Vec3 pos;           // +0x710
};

// Wall crawl request base (0x13da650, 0x54 bytes).
struct CrawlRequest {
  uint32_t entity;  // +0x24 handle (0 = none)
  Vec3 dir;         // +0x2c entity space
  Vec3 point;       // +0x38 entity space
  float f50;        // +0x50 perch velocity along the actor up
};
// HeroStateWallCrawlMove request (0x13e9380): bit 4 forced, bits 0-3 the start clip (1/2 behind left/right, 4/8
// to the side left/right).
struct MoveRequest {
  CrawlRequest b;
  uint8_t flags;  // +0x54
};
// HeroStateWallCrawlIdle request (0x13e7b70): the base's entity, then IdleRequest (whose f50 is the base's +0x50).
struct IdleTransRequest {
  uint32_t entity;
  IdleRequest r;
};

// WallCornerHunter record (0xf58b20); ToStand reads +0x225 (edge on the up side), +0x214, +0x20c, +0x210, +0x220.
using CornerRecord = msm2::wallcorner::Record;

// Engine calls. actor = [tm+0x10], cache = [tm+0x658], mover = [cache+0xf8], buttons = [tm+0x60], the state
// machine [tm+0x50]. Components are the actor's (Actor_FindComponent).
struct TransCalls {
  // [actor] transform with its row scales +0x70/+0x74/+0x78; false when the actor has none.
  virtual bool ActorXform(Mat4* m, Vec3* scale) = 0;
  // WallCrawlPerchToWallCrawlCustomIKTargets (component 0xb21dc00): 0x1023b90(c, &v). False without it.
  virtual bool PerchVelocity(Vec3* v) = 0;
  virtual uint32_t EntityHandle(uint32_t entity) = 0;  // EntityHandle_FromEntity 0x34d2ea0

  // Move.
  virtual uint32_t CrawlEntity() = 0;                   // 0x28a8970([cache+0x100] + 0x88): handle, 0 for none
  // 0x28a8970, 0x35357e0 and 0x3967b0 of the entity: false without the entity or its transform.
  virtual bool EntityMatrix(uint32_t h, Mat4* m) = 0;
  virtual uint32_t ResolveHandle(uint32_t h) = 0;      // 0x34d2ae0
  virtual bool Tracker(float* f50) = 0;                // WallCrawlTracker (component 0xb1f4bb0) +0x50; false without
  virtual Vec3 PlatformUp() = 0;                       // 0x13dc6a0(actor)
  virtual Vec3 MoverUp() = 0;                          // mover +0x60c
  virtual Vec3 Mover2f8() = 0;                         // mover +0x2f8
  virtual bool CameraRow2(Vec3* r2) = 0;               // [cache+0x108] vf+0x80 row 2; false without the manager
  // StickWorldDirection 0x144e060(actor, 0, 0, 1, 0.02, 0.0, &up, kMoveX, kMoveY, 0, 1, 0).
  virtual Vec3 Stick(const Vec3& up) = 0;
  virtual Vec3 CameraSteer(const Mat3& frame, float ang) = 0;  // 0x13edb70(actor, &frame, ang)
  virtual bool TrackerReady() = 0;                     // [cache+0x250] non-null and 0xf310a0
  // 0xf31190([cache+0x250], &pos, dir, mag, 0, 0.3, &v2f8, ang): dir, mag and ang in/out.
  virtual bool TrackerSteer(const Vec3& pos, Vec3* dir, float* mag, const Vec3& v2f8, float* ang) = 0;
  virtual Mat4 ActorMatrix() = 0;                      // 0x3967b0(actor)

  // ToJump, ToFall.
  virtual bool Pressed(uint32_t hash, float window) = 0;  // HeroButtonCache_Pressed 0x1056720(buttons, hash, w, 0, 0)
  virtual void Consume(uint32_t hash) = 0;                // HeroButtonCache_Consume 0x1056b90(buttons, hash, 0.0, 0, 0)
  virtual bool SsmE38() = 0;                              // state machine byte +0xe38
  virtual bool BodyProc(float* f160) = 0;  // MoveProcessorBodyWallCrawl (component 0xb6a8a60) +0x160; false without
  virtual bool GroundProc() = 0;           // MoveProcessorGroundWallCrawl (component 0xb6a8850) present
  virtual float MoverF6dc() = 0;           // mover +0x6dc
  virtual Vec3 MoverNormal() = 0;          // mover +0x600
  virtual bool NoCrawlVolume(const Vec3& p, const Vec3& n) = 0;  // 0x146ad80(&p, &n)
  virtual float HeroGravity() = 0;                               // 0xf2fcf0(actor)
  // tm vf+0x3c0(&(-0, -1, -0), &jd, 0xff, 0) with jd = SwingJumpData_Ctor 0xf3b840, +0 = 0xaa782917, +0x18 and
  // +0x1c = gravity.
  virtual bool SwingJump(float gravity) = 0;
  // The current state (0x36743a0(sm, 0)) IsA HeroStateWallCrawlPerch: its wall normal 0x13f0d50.
  virtual bool PerchNormal(Vec3* n) = 0;
  virtual Vec3 EntityPoint(uint32_t h, const Vec3& p) = 0;  // 0x35361d0
  virtual Vec3 EntityDir(uint32_t h, const Vec3& d) = 0;    // 0x3535ac0

  // From the wall run.
  virtual bool NoCrawlVolumeAt(const Vec3& p) = 0;  // 0x146ad80(&p, null): every volume, no normal filter
  // A WallRunShaftLane volume (0x145e650(&pos)) whose config byte +0x1a is set (0x145e600).
  virtual bool ShaftLane(const Vec3& pos) = 0;
  // EntityHandle_Resolve 0x34d2d20(&h), then 0x3967b0: false without the entity.
  virtual bool HandleMatrix(uint32_t h, Mat4* m) = 0;

  // ToStand. Hunter = [cache+0x298] (WallCornerHunter, no null test).
  virtual const CornerRecord& Corner(uint32_t id) = 0;  // 0xf58b20(hunter, id)
  virtual Vec3 CornerUp() = 0;                          // hunter +0x2344 (latched by 0xf58b20)
  virtual float CornerMaxDeg() = 0;                     // hunter +0x2350

  // Corner.
  virtual bool Tm568() = 0;                             // tm vf+0x568(): TransitionWallCrawlMountToRail 0x1125130
  virtual bool CornerVolume(const Vec3& p) = 0;         // 0x14541d0(&p)
  virtual bool PromptBusy() = 0;                        // [cache+0x1a0] non-null with +0x14a4 > 0
  // 0x28a8970(&e): the handle ((+8 & 0x7ff) << 20 | (+0xc & 0xfffff)), 0 without the entity; *moving =
  // 0x35357e0(entity) is non-null.
  virtual uint32_t EdgeEntity(uint32_t e, bool* moving) = 0;
  virtual Vec3 MovingPoint(const Vec3& p) = 0;               // that component's vf+0x50(&out, &p, -1)
  virtual Vec3 MovingDir(const Vec3& p, const Vec3& n) = 0;  // its vf+0x58(&out, &p, &n, -1)

  // [tm+0x50] vf+0x50(classInfo, &request).
  virtual bool RequestIdle(const IdleTransRequest& q) = 0;     // 0xb25aa00
  virtual bool RequestMove(const MoveRequest& q) = 0;          // 0xb25ac30
  virtual bool RequestToJump(uint32_t entity) = 0;             // 0xb25c0a0 (request 0x1400d70, +0x24)
  virtual bool RequestToFall(uint32_t entity) = 0;             // 0xb25bea0 (request 0x13fe990, +0x24)
  virtual bool RequestToStand(uint32_t entity, const Vec3& point) = 0;  // 0xb25c2a0 (0x14028c0, +0x24, +0x2c)
  virtual bool RequestEnter(const CrawlEnterRequest& q) = 0;   // 0xb25a3d0
  virtual bool RequestFromWallRun(const FromWallRunData& q) = 0;  // 0xb25c8a0 (request 0x14066b0)
  virtual bool RequestCorner(const CornerData& q) = 0;            // 0xb25a1d0 (request 0x13dd7c0)
};

// 0x144eaf0(a, b): a . b < 0 and |a . b| >= 0.85.
bool Opposed(const Vec3& a, const Vec3& b);
// 0x144eba0(a, b): |a . b| < 0.75 (0.85 when a . b < 0).
bool Across(const Vec3& a, const Vec3& b);

// 0x1123360(tm, rate, entity, pose, clip, any, constrain): false when TM +0x7d4 >= 0.02 without a pose or `any`.
bool TransitionIdle(const TransInput& in, float rate, uint32_t entity, const Mat4* pose, uint32_t clip, bool any,
                    bool constrain, TransCalls& c);
// 0x1123510(tm, force, 0): false without force when the stick is at most 0.04.
bool TransitionMove(const TransInput& in, bool force, TransCalls& c);
// 0x1125ff0(tm, force, jump).
bool TransitionToJump(const TransInput& in, bool force, bool jump, TransCalls& c);
// 0x1126250(tm, force, noGate, any).
bool TransitionToFall(const TransInput& in, bool force, bool noGate, bool any, TransCalls& c);
// 0x11266f0(tm, &dir): dir, or TM +0x700 when no component of dir is above 1e-4.
bool TransitionToStand(const TransInput& in, const Vec3& dir, TransCalls& c);
// 0x1124820(tm, &dir): the mount onto a rail first; then the hunter record among 0, 1, 7 most along dir (or TM
// +0x700) that is an edge onto a walkable top (not same-side, next normal within 0.75 of up, outside the 0x14541d0
// volumes) or carries surface flag 0x200, within 1.15, sharper than the hunter's limit and within 45 degrees.
bool TransitionCorner(const TransInput& in, const Vec3& dir, TransCalls& c);
// 0x1123280(tm, &point, &normal, entity, &dir): false with TM +0x7c0 bit 30, in a no-crawl volume or a shaft lane.
bool TransitionFromWallRun(const TransInput& in, const Vec3& point, const Vec3& normal, uint32_t entity,
                           const Vec3& dir, TransCalls& c);

}  // namespace msm2::wallcrawl

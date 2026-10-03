// MSM2 HeroStateWallRunToWallCrawl: the anim-driven move from a wall run onto the crawl, requested by the HTM
// slot +0x520 (0x1123280, msm2/wallcrawl_transitions.h). The shared state (0x2c8, vtable 0x546ab28) blends the
// actor from its pose at entry to a pose on the wall point over the clip and drives the mover; the driver
// (HeroStateWallRunToWallCrawlLocal, 0x1e8, vtable 0x546ac98) only hands over to the crawl when the clip ends.
// Poses are kept in the wall entity's space between frames. RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcrawl_enterstate.h"
#include "msm2/wallcrawl_shared.h"

namespace msm2::wallcrawl {

struct FromWallRunShared {
  CrawlShared base;  // entity +0x100, ent +0x104, inv +0x144
  Mat4 start;        // +0x188 actor transform at entry, world (refreshed from startLocal)
  Mat4 startLocal;   // +0x1c8
  Mat4 target;       // +0x208 pose on the wall point: rows side, up (wall normal), forward, position
  Mat4 targetLocal;  // +0x248
  Vec3 rest;         // +0x288 part of target - start across the target up still to cover, world
  Vec3 restLocal;    // +0x294
  Vec3 lift;         // +0x2a0 HMM +0xd24 (the capsule lift) at entry, world
  Vec3 liftLocal;    // +0x2ac
  float clearance;   // +0x2b8 body height free above the target point; 1e30 until measured
  float end;         // +0x2bc event 0x3bff28c9 (1e30 when negative): the state ends after this time in phase
  float blendEnd;    // +0x2c0 event 0xafea2dde, else `end`, else 0.8 of the clip
  float prevTime;    // +0x2c4 clip time of the last motion step
};
static_assert(sizeof(FromWallRunShared) == 0x2c8 && offsetof(FromWallRunShared, start) == 0x188 &&
              offsetof(FromWallRunShared, rest) == 0x288 && offsetof(FromWallRunShared, clearance) == 0x2b8);

// Request (0x14066b0 over the crawl base 0x13da650): +0x24 entity, +0x2c normal and +0x38 point in its space
// (0x13db530), +0x44 the run direction in its space (0x13db7c0).
struct FromWallRunData {
  uint32_t entity;
  Vec3 normal, point, dir;
};

// Engine calls. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8],
// HMM = [cache+0xf0], cam = [cache+0x108], TM = [driver+0x110]. Mover and HMM are not null-tested unless noted.
struct FromWallRunWorld {
  // ---- shared state
  virtual void BaseOnEnter() = 0;                  // 0x13da200(state, data)
  virtual void BaseOnExit() = 0;                   // 0x13da330(state, next, data)
  virtual void BaseRefresh() = 0;                  // vf20 0x13da480
  virtual Mat4 ActorTransform() = 0;               // [[state+0x10]], identity .data 0xa019980 without
  virtual Vec3 ActorPosition() = 0;                // Driver_ActorPosition 0x29ba760(state)
  virtual Vec3 HmmCapsuleLift() = 0;               // HMM +0xd24
  virtual void MoverCrawlFlags() = 0;              // mover +0x77c |= 0xa0
  virtual void MoverClearFlags() = 0;              // when the mover: +0x77c &= ~0xa0, +0x154 &= ~0x4000
  virtual bool HasMover() = 0;
  virtual void InputMode(bool on) = 0;  // when present: [cache+0x60] vf+0x50(1, 3, 0.0) / vf+0x58(1, 3)
  virtual void GraphRestart() = 0;                 // 0x28cb150(graph, 0)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0, 0); the clip 0x28b6720(0xba9da60, h) is not null-tested.
  virtual void GraphRequest(uint32_t anim) = 0;
  virtual float ClipLength() = 0;                  // the requested clip's +0x400
  virtual float ActorEvent(uint32_t ev) = 0;       // 0x3256ed0(actor, ev, 0)
  virtual void PostEnter() = 0;  // 0x2a3eea0(0xbb51c20, 0xd3d581ab, *0x29ba730(state), 0, 0, 0, 0, 0, 1, 0, 0)
  virtual float TimeInState() = 0;                 // State_TimeInState 0x3673d70
  virtual bool StateDone() = 0;                    // 0x3673dc0(state, 0)
  virtual float TimeInPhase() = 0;                 // State_TimeInPhase 0x3673d20(state, 0)
  // 0x2c00950([0x9f57530], &q, &from, &to, radius, "...UpdateBodyClearance(void)") with q from 0x2bcdee0(3),
  // 0x2bd6cd0(0), 0x2bd6bc0(actor); on a hit *hit = CollResult_HitPosition(hit, 0).
  virtual bool Sweep(const Vec3& from, const Vec3& to, float radius, Vec3* hit) = 0;
  // MoverBodySize (0x39361d0, 0x3936970) with +0x8 = bottom, +0xc = top, +0x10 = radius: 0x10bb290(HMM, &b),
  // HMM vf+0x80(&b, 1.0, 0, 1).
  virtual void BodySize(float bottom, float top, float radius) = 0;
  virtual void HmmCapsule(float radius) = 0;       // HMM +0xd98/+0xd9c/+0xda0 = radius, +0xda4 = 1000, +0xdac = 1
  virtual void HeroMove(const Vec3& v) = 0;        // HeroMoverManager_LiftFeet 0x350d190(HMM, &v, 1, 0.0, 1, 0)
  virtual float AnimTime() = 0;                    // 0x28cc750(graph, 0)
  virtual RootMotion GraphRootMotion(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1)
  virtual void MoverF104(const Vec3& v) = 0;       // mover +0x104
  virtual void MoverUp(const Vec3& up) = 0;        // 0x3509be0(mover+0x5f4, &up)
  virtual void MoverMode(int32_t m628) = 0;        // mover +0x628
  virtual void MoverPose(const Vec3& disp, const Mat3& rot) = 0;  // +0x77c |= 4, 0x3514690(mover, &disp, &rot)
  virtual void MoverFacing(const Vec3& f) = 0;     // 0x3514d60(mover, &f)
  virtual void HmmFacing(const Vec3& f) = 0;       // 0x10bb390(HMM, &f, 1)
  virtual bool NextIsCrawl() = 0;                  // next state IsA HeroStateWallCrawlBase 0xb259ed0
  virtual void GroundProcClear() = 0;  // MoveProcessorGroundWallCrawl (component 0xb6a8850) +0x778 = 0 when present
  virtual void HmmExit() = 0;                      // when HMM: 0x10ba890(HMM)
  // ---- driver
  virtual void DriverOnEnter() = 0;                // HeroStateWallCrawlBaseLocal::OnEnter 0x13dbc90
  virtual void CameraFromWallRun() = 0;            // 0xf7e220(cam+0x3a8, 0), cam +0x80 = 1, +0x84 = 2
  virtual bool Tm538() = 0;                        // tm vf+0x538(0, 0)
  virtual bool Tm530() = 0;                        // tm vf+0x530(-1.0, 0, 0, 0, 0, 0)
};

void FromWallRunOnEnter(FromWallRunShared& s, const FromWallRunData& d, FromWallRunWorld& w);  // vf11 0x1405d50
void FromWallRunOnExit(FromWallRunShared& s, FromWallRunWorld& w);                             // vf13 0x1406220
// Batch A 0x1406550 per instance: world poses (vf21 0x1406360), body clearance 0x1406a90, body 0x1406d50,
// motion 0x1407060 (its dt argument is unused), local poses 0x14068e0.
void FromWallRunFrame(FromWallRunShared& s, FromWallRunWorld& w);
// Batch B 0x1406610 per instance: BaseRefresh then the world poses from the local ones (vf21 0x1406360) twice.
void FromWallRunFrameB(FromWallRunShared& s, FromWallRunWorld& w);
bool FromWallRunDone(const FromWallRunShared& s, FromWallRunWorld& w);                       // 0x14068a0

void FromWallRunLocalOnEnter(FromWallRunWorld& w);                                       // 0x14077d0
bool FromWallRunLocalCheckTransitions(const FromWallRunShared& s, FromWallRunWorld& w);  // 0x1407820

}  // namespace msm2::wallcrawl

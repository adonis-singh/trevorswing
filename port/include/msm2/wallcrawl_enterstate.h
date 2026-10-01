// MSM2 HeroStateWallCrawlEnter: the anim-driven move from the entry pose onto the wall. The shared state
// (HeroStateWallCrawlEnter, 0x2a0) blends the actor from its pose at entry to the target pose over the clip's
// window and drives the mover; the per-hero driver (HeroStateWallCrawlEnterLocal, 0x160) runs the camera, the
// buttons and the transitions. Poses are kept in the wall entity's space. RE notes:
// docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcrawl_entry.h"

namespace msm2::wallcrawl {

// Root motion of a clip over a time range (0x28d79e0 output).
struct RootMotion {
  uint8_t valid;  // +0x00
  uint8_t pad1[3];
  Quat q;  // +0x04
  Vec3 t;  // +0x14
};
static_assert(sizeof(RootMotion) == 0x20);

struct EnterShared {
  uint8_t base[0x100];  // HeroStateBase
  RootMotion rm;        // +0x100 root motion of the clip from 0 to `end`
  uint32_t u120;        // +0x120..+0x177: cleared to identity transforms by OnEnter, not read here
  Quat q124;
  Vec3 v134;
  Quat q140;
  Vec3 v150;
  Quat q15c;
  Vec3 v16c;
  uint32_t entity;  // +0x178 wall entity handle
  Mat4 ent;         // +0x17c wall entity world matrix (identity without the entity), refreshed every frame
  Mat4 start;       // +0x1bc actor transform at entry, entity space
  Mat4 target;      // +0x1fc target pose, entity space
  Mat3 rotOff;      // +0x23c rotation the clip's root motion leaves out
  Vec3 posOff;      // +0x260 translation the clip's root motion leaves out, entity space
  Vec3 targetPos;   // +0x26c end of the clip's root motion, entity space
  uint32_t anim;    // +0x278 clip hash
  float param;      // +0x27c clip variable 0xddb2b88c
  float length;     // +0x280 event 0x3bff28c9 or the clip length; 0.2 without the clip
  float t0, t1;     // +0x284, +0x288 blend window (events 0x3425fd39, 0xa2db0e32)
  float end;        // +0x28c event 0xafea2dde or `length`; not written without the clip
  uint8_t type;     // +0x290 request type
  uint8_t perch;    // +0x291
  uint8_t pad292[2];
  Vec3 perchVel;  // +0x294
};
static_assert(sizeof(EnterShared) == 0x2a0 && offsetof(EnterShared, entity) == 0x178 &&
              offsetof(EnterShared, target) == 0x1fc && offsetof(EnterShared, posOff) == 0x260 &&
              offsetof(EnterShared, type) == 0x290);

struct EnterLocal {
  uint8_t base[0x140];  // HeroStateBaseLocal
  uint32_t cylinder;    // +0x140 cylinder entity handle (request +0x44)
  float f58;            // +0x144 request +0x58
  uint8_t type;         // +0x148
  uint8_t pad149[3];
  float evA, evB;          // +0x14c, +0x150 events 0x2ae5c33 / 0x4e54fa8f of the clip (10000 without); 1e30 unset
  uint8_t jump, zip, u63;  // +0x154..+0x156
  uint8_t camSet;          // +0x157
  uint8_t u158;
  uint8_t camOwned;  // +0x159 (not cleared by OnEnter)
  uint8_t pad15a[6];
};
static_assert(sizeof(EnterLocal) == 0x160 && offsetof(EnterLocal, evA) == 0x14c);

// Request record (HeroStateWallCrawlEnter transition data) as the states read it.
struct EnterData {
  Vec3 point;     // +0x24 in the space of `entity`
  Vec3 normal;    // +0x30
  uint32_t entity;    // +0x3c
  uint32_t cylinder;  // +0x44
  Vec3 up;        // +0x4c
  float f58;      // +0x58
  uint32_t anim;  // +0x5c
  uint8_t type, jump, zip, u63, perch;  // +0x60..+0x64
  Vec3 perchVel;  // +0x68
};

// The clip record at +0x3d0 of an anim entity.
struct ClipPhase {
  float f0, a, b, t;
};

// Engine calls. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8],
// hero = [cache+0xf0], cam = [cache+0x108], TM = [driver+0x110]. "When present" calls do nothing when the
// object is null. Entity lookups go through 0x28a8970 (null for a stale handle).
struct EnterWorld {
  // ---- shared state
  virtual void SharedBaseOnEnter() = 0;                     // 0x3673ab0(state, data)
  virtual void SharedBaseOnExit() = 0;                      // 0x3674a80(state, next, data)
  virtual uint32_t HandleCopy(uint32_t h) = 0;              // 0x34d2e50(&h, &out)
  virtual Mat4 ActorTransform() = 0;                        // [[state+0x10]], identity .data 0xa019980
  virtual Vec3 ActorPosition() = 0;                         // [[state+0x10]]+0x30, or .data 0xac3cc60
  virtual Mat4 EntityMatrix(uint32_t h) = 0;                // 0x3967b0(entity, &out), identity without
  virtual Mat4 EntityLocal(uint32_t h, const Mat4& m) = 0;  // 0x3535f40(&out, &m, entity)
  virtual Vec3 EntityPoint(uint32_t h, const Vec3& p) = 0;  // 0x35361d0(&out, &p, entity)
  virtual Vec3 EntityDir(uint32_t h, const Vec3& d) = 0;    // 0x3535ac0(&out, &d, entity)
  virtual Vec3 WorldPoint(uint32_t h, const Vec3& p) = 0;   // 0x3536b80(&out, &p, &h)
  virtual Vec3 WorldDir(uint32_t h, const Vec3& d) = 0;     // 0x3536740(&out, &d, &h)
  virtual void MoverFlags(bool set) = 0;  // set: +0x77c |= 0xa0, +0x154 |= 5; clear: &= ~0xa0, &= ~5
  // Clip of the graph: the current one (0x28d2480(graph+0x70, &h, 0)) or by hash (0x28ce180(graph, &h, hash,
  // 0)), then 0x28b6720(0xba9da60, h). Select* make it the clip of the Clip* calls; false without.
  virtual const ClipPhase* CurrentClipPhase() = 0;  // the current clip's +0x3d0, null without the clip
  virtual bool SelectCurrentClip() = 0;
  virtual bool SelectClip(uint32_t hash) = 0;
  virtual void ClipVar(float v) = 0;                            // 0x28db050(clip, v, 0xddb2b88c)
  virtual float ClipEvent(uint32_t ev) = 0;                     // 0x3257000(actor, clip, ev)
  virtual float ClipLength() = 0;                               // clip +0x400
  virtual RootMotion ClipRootMotion(float t0, float t1) = 0;    // 0x28d79e0(clip, &out, t0, t1, 0)
  virtual RootMotion CurrentRootMotion(float t1) = 0;           // 0x28d79e0(current clip, &out, 0, t1, 0)
  virtual void ClipRelease() = 0;                               // 0x28cc150(graph, clip +0x42c)
  virtual bool HasGraph() = 0;
  virtual float AnimTime() = 0;                                 // 0x28cc750(graph, 0)
  virtual float TimeInState() = 0;                              // 0x3673d70(state)
  virtual void GraphVar(uint32_t hash, float v) = 0;            // 0x28cebc0(graph, hash, v)
  virtual void GraphRequest(uint32_t anim) = 0;                 // 0x28c7080(graph, &h, anim, 0, -1.0, 0)
  virtual void GraphFlag(uint32_t hash) = 0;                    // 0x28ceaf0(graph, hash, 0)
  virtual void GraphRate(float r) = 0;                          // 0x28ce590(graph, r, 0)
  virtual void InputMode(bool on) = 0;  // when present: [cache+0x60] vf+0x50(1, 3, 0.0) / vf+0x58(1, 3)
  virtual void PostEnter() = 0;  // 0x2a3eea0(0xbb51c20, 0xd3d581ab, *0x29ba730(state), 0, 0, 0, 0, 0, 1, 0, 0)
  virtual void Hero1a0(bool on) = 0;  // [cache+0x1a0]: 0x10f8140(it, 4); off when present: 0x10f7600(it, 4)
  virtual void HeroFacing(const Vec3& r2) = 0;  // when present: 0x10bb390(hero, &r2, 1)
  virtual void SetPlatform(uint32_t h) = 0;     // 0x119f190(state, &tmp, h)
  // Actor component 0xb21dc00 when present: 0x1023bb0(c, &vel) / 0x29ba570(c, 0).
  virtual void PerchVelocity(const Vec3& v) = 0;
  virtual void PerchRelease() = 0;
  virtual void MoverUp(const Vec3& up) = 0;            // 0x3509be0(mover+0x5f4, &up)
  virtual void MoverModes(int32_t m628, int32_t m624) = 0;  // mover +0x628, +0x624
  virtual void MoverF104(const Vec3& v) = 0;           // mover +0x104
  virtual void HeroMove(const Vec3& d) = 0;            // 0x350d190(hero, &d, 1, 0.0, 1, 0)
  virtual void MoverPose(const Vec3& disp, const Mat3& rot) = 0;  // +0x77c |= 4, 0x3514690(mover, &disp, &rot)
  virtual void MoverFacing(const Vec3& r2) = 0;        // 0x3514d60(mover, &r2)
  virtual bool HasMover() = 0;
  virtual void Hunter2e8() = 0;                        // when present: 0x10ebec0([cache+0x2e8])
  virtual void State119e140() = 0;                     // 0x119e140(state, 1)
  virtual bool HasNext() = 0;                          // next state != null
  virtual bool NextKeepsCrawl() = 0;                   // 0x13db430(next, data)
  virtual void ActorReset() = 0;                       // 0x13da720(actor, 0, 0)
  virtual void HeroTimeScale() = 0;                    // when present: 0x350c8e0(hero, 0.0)
  // ---- driver
  virtual void DriverOnEnter() = 0;                    // 0x3678b70(driver, data)
  virtual void DriverOnExit() = 0;                     // 0x119f330(driver, next, data)
  virtual uint32_t ResolveHandle(uint32_t h) = 0;      // 0x34d2b10(&out, 0x34d2d20(&h))
  virtual void Look2f8(const Mat3& m) = 0;             // when present: 0x33ddd60([cache+0x2f8], &m)
  virtual void Look2f8Off() = 0;                       // when present: 0x33dd5b0([cache+0x2f8])
  virtual void Hero140(const Vec3& n) = 0;             // 0xf2b370([cache+0x140], &n)
  virtual void Hero140Off() = 0;                       // when present: 0xf2b220([cache+0x140])
  virtual void Tm113df90() = 0;                        // 0x113df90(TM)
  virtual bool GraphA0() = 0;                          // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                          // graph +0xa8 bit 0
  virtual bool CylinderValid() = 0;                    // entity of driver +0x140 != null
  virtual bool Tm550(uint32_t h) = 0;                  // tm vf+0x550(h, 2)
  virtual bool Tm538(bool a) = 0;                      // tm vf+0x538(a, 0)
  virtual bool Tm4c8() = 0;                            // tm vf+0x4c8(1)
  virtual bool Tm1138800() = 0;                        // 0x1138800(tm)
  virtual bool Tm7a0(const Vec3& up) = 0;              // tm vf+0x7a0(1, &up)
  virtual bool Tm5a0(bool zip) = 0;                    // tm vf+0x5a0(zip, 0, 0)
  virtual bool Tm598(bool jump) = 0;                   // tm vf+0x598(jump, 0)
  virtual bool Tm570() = 0;                            // tm vf+0x570(0.0, 0, 1)
  virtual bool Tm540(uint32_t h) = 0;                  // tm vf+0x540(h, 0, 0)
  virtual bool Tm530(float f, uint32_t entity) = 0;    // tm vf+0x530(f, entity of `entity`, 0, 0, 0, 0)
  virtual bool Pressed(uint32_t hash) = 0;             // 0x1056720([tm+0x60], hash, 0.2, 0, 0)
  // Camera manager. Enter: 0xf7de20(cam+0x3a8, &up, 0); +0x830 = up; +0x83c = point; +0x80 = 3; +0x84 = 2;
  // 0x1061090(cam, 0, &point, 0x24); 0xf7df50(cam+0x3a8, 2, 1); 0x105bf70(cam, time, &zero, 0, 1).
  virtual void CameraEnter(const Vec3& up, const Vec3& point, float time) = 0;
  // 0x29b9ef0(driver, {0x13e3100, key [0xba5b4d0], flags 0x10101}); +0x308 = 1; 0x1060870(cam, 0, 1, 0).
  virtual void CameraCylinder() = 0;
  // When present: owned ? 0xf7e040(cam+0x3a8); 0xf7bfc0(cam+0x3a8, 1); +0x830..+0x847 = 0; +0x308 = 0;
  // 0x1060870(cam, 1, 1, 0); 0x105c530(cam).
  virtual void CameraExit(bool owned) = 0;
  virtual void LookUp() = 0;       // [cache+0x2c8]: 0x1098320(look, 1), 0x1098300(look, &(0,1,0))
  virtual void Cam120() = 0;       // cam vf+0x120(&tmp, 0), result unused
  virtual bool NextIsCrawl() = 0;  // 0x13dc880(next, data)
  virtual void CrawlExit() = 0;    // 0x13dc5a0(actor, next, data)
};

void SharedOnEnter(EnterShared& s, const EnterData& d, EnterWorld& w);  // 0x13e0cd0 (setup 0x13e15e0)
void SharedMotion(EnterShared& s, EnterWorld& w);                       // 0x13e2380 (batch 0x13e1370)
void SharedRefresh(EnterShared& s, EnterWorld& w);                      // 0x13e28b0 (batch 0x13e13e0)
void SharedOnExit(EnterShared& s, EnterWorld& w);                       // 0x13e1110
Mat4 TargetWorld(const EnterShared& s);                                 // 0x13e21d0: target * ent
Vec3 TargetPointWorld(const EnterShared& s);                            // 0x13e20f0: targetPos * ent

void LocalOnEnter(EnterLocal& d, const EnterData& q, EnterWorld& w);             // 0x13e2960
bool LocalCheckTransitions(EnterLocal& d, const EnterShared& s, EnterWorld& w);  // 0x13e2ac0
void LocalFrame(EnterLocal& d, const EnterShared& s, EnterWorld& w);             // batch A 0x13e38e0
void LocalFrameB(EnterShared& s, EnterWorld& w);                                 // batch B 0x13e2f70
void LocalOnExit(EnterLocal& d, EnterWorld& w);                                  // 0x13e2db0

}  // namespace msm2::wallcrawl

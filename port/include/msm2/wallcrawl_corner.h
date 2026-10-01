// MSM2 HeroStateWallCrawlCorner: the anim-driven turn over an edge the crawl cannot bend across, requested by
// the HTM slot +0x560 (0x1124820, msm2/wallcrawl_transitions.h): around an outside wall corner, into an inside
// one, or over a roof edge onto the top (`roof`), after which the driver hands over to the ground states. The
// shared state (0x298, vtable 0x5468838) blends the actor from its entry pose to a pose on the next surface by
// the clip time and drives the mover; the driver (HeroStateWallCrawlCornerLocal, 0x208, vtable 0x5468938) sets
// the clip speed from the stick and picks the next state. Poses are kept in the wall entity's space. RE notes:
// docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcrawl.h"
#include "msm2/wallcrawl_enterstate.h"
#include "msm2/wallcrawl_shared.h"

namespace msm2::wallcrawl {

struct CornerShared {
  CrawlShared base;  // entity +0x100, ent +0x104, inv +0x144
  Mat4 startLocal;   // +0x188 actor transform at entry, entity space
  Mat4 targetLocal;  // +0x1c8 pose on the next surface, entity space
  Mat3 rotOff;       // +0x208 rotation the clip's root motion leaves out before the edge
  Mat3 rotOff2;      // +0x22c rotation from the edge basis to the next surface basis
  Vec3 posOff;       // +0x250 translation the clip's root motion leaves out, in the clip's frame
  Vec3 posOff2;      // +0x25c translation from the clip's end to the edge target (0 on a roof)
  Vec3 resid;        // +0x268 part of the last step the mover was not given (backward along the forward)
  uint32_t anim;     // +0x274 clip hash
  float speed;       // +0x278 graph variable 0x16753237, toward speedTarget at 6/s
  float speedTarget; // +0x27c set by the driver (0x13debf0)
  float param;       // +0x280 graph variable 0x9ddabf5c: the corner angle ramp
  float blendEnd;    // +0x284 event 0xbbdfd32d, else min(length, 0.25); at most groundTime
  float groundTime;  // +0x288 event 0x7dcdc7db (1e30 when negative or without the clip)
  float end;         // +0x28c event 0x3bff28c9 (1e30 likewise)
  uint8_t roof;      // +0x290 over a roof edge onto the top
  uint8_t leave;     // +0x291 the roof landing is done: batch B leaves the crawl
  uint8_t pad292[6];
};
static_assert(sizeof(CornerShared) == 0x298 && offsetof(CornerShared, rotOff) == 0x208 &&
              offsetof(CornerShared, posOff) == 0x250 && offsetof(CornerShared, anim) == 0x274 &&
              offsetof(CornerShared, roof) == 0x290);

struct CornerLocal {
  BaseLocal b;
  Vec3 camUp;      // +0x1e8 camera callback: the camera up at the first call
  Vec3 camFwd;     // +0x1f4 camera callback: the target camera direction
  float speed;     // +0x200 clip speed, never lowered
  uint8_t flags;   // +0x204 bit 0 inside corner, 1 camera set, 2 camera aligned, 3 turned, 4 across, 5 button,
                   // 6 along, 7 kept
  uint8_t pad205[3];
};
static_assert(sizeof(CornerLocal) == 0x208 && offsetof(CornerLocal, speed) == 0x200 &&
              offsetof(CornerLocal, flags) == 0x204);

// Request (0x13dd7c0 over the crawl base 0x13da650, 0x94 bytes): the base's entity, dir and point from the HTM
// (0x13db530), then the edge points and normals in the entity's space (0x13deb60, 0x13dec00, 0x13deb10).
struct CornerData {
  uint32_t entity;  // +0x24
  Vec3 dir;         // +0x2c HTM move direction
  Vec3 pos;         // +0x38 HTM position
  Vec3 point;       // +0x54 edge point
  Vec3 normal;      // +0x60 normal of the surface the hero is on
  Vec3 walkPoint;   // +0x6c
  Vec3 walkNormal;  // +0x78 normal of the next surface
  Vec3 last;        // +0x84 last clearance ground point
  uint8_t inside;   // +0x90 the edge was found on the hero's up side (an inside corner)
  uint8_t turn;     // +0x91 TM +0x7ff bit 6 clear
};

// Engine calls. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8],
// HMM = [cache+0xf0], cam = [cache+0x108], TM = [driver+0x110]. Mover and HMM are not null-tested unless noted.
struct CornerWorld {
  // ---- shared state
  virtual void BaseOnEnter() = 0;                  // 0x13da200(state, data)
  virtual void BaseOnExit() = 0;                   // 0x13da330(state, next, data)
  virtual void BaseRefresh() = 0;                  // vf20 0x13da480
  virtual Mat4 ActorTransform() = 0;               // [[state+0x10]], identity .data 0xa019980 without
  virtual Vec3 ActorPosition() = 0;                // [[state+0x10]]+0x30, or .data 0xac3cc60 (-1e6 x3)
  virtual float GraphGet(uint32_t hash, uint8_t mode) = 0;  // 0x28d2a10(graph+0x70, &v, hash, mode), v = 0 first
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  virtual bool AttitudeAlert() = 0;  // [[cache+0x2a8]+0x50] != 0: Hero::Attitude level (0xf09cf0: 0 relaxed, 1, 2)
  // The clip by hash (0x28ce180(graph, &h, anim, 0), 0x28b6720(0xba9da60, h)); false without it.
  virtual bool SelectClip(uint32_t hash) = 0;
  virtual void ClipVar(float v) = 0;                            // 0x28db050(clip, v, 0x9ddabf5c)
  virtual float ClipEvent(uint32_t ev) = 0;                     // 0x3257000(actor, clip, ev)
  virtual float ClipLength() = 0;                               // clip +0x400
  virtual RootMotion ClipRootMotion(float t0, float t1) = 0;    // 0x28d79e0(clip, &out, t0, t1, 0)
  // 0x28da300(clip, &out, actor (null unless its +0x5f is 0), 0.0, 0xbc899af4, 0x2af4760()).
  virtual Mat4 ClipBone() = 0;
  virtual void ClipRelease() = 0;                               // 0x28cc150(graph, clip +0x42c)
  virtual void MoverFlags(bool set) = 0;  // set: +0x77c |= 0xa0, +0x154 |= 1; clear: +0x77c &= ~0xa0, +0x154 &= ~1
  virtual void GroundProcOn() = 0;        // MoveProcessorGroundWallCrawl (component 0xb6a8850) +0x778 = 1
  virtual void GroundProcOff() = 0;       // the same = 0 when present
  virtual void GraphMode(bool exit) = 0;  // graph +0x74: enter (&= ~0x100) |= 4; exit (when present) |= 0x104
  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0, 0), then 0x28b6720(0xba9da60, h): false without.
  virtual bool GraphRequest(uint32_t anim) = 0;
  virtual float ActorEvent(uint32_t ev) = 0;       // 0x3257000(actor, the requested clip, ev)
  virtual bool HasGraph() = 0;
  virtual void GraphRestart() = 0;                 // 0x28cb150(graph, 0)
  virtual bool NextIsCrawl() = 0;                  // next state IsA HeroStateWallCrawlBase 0xb259ed0
  virtual void BodyProcExit() = 0;                 // component 0xb6a8a60 when present: 0x1531660(c)
  virtual void AudioOff() = 0;  // [cache+0x318] when present: +0x98 = 0, 0x325e720(a, 0x6c8e2082 / 0x96811de1, 0)
  virtual void MoverRelease() = 0;                 // 0x3533ce0(0x35139d0(mover), 1)
  virtual void MoverUp(const Vec3& up) = 0;        // 0x3509be0(mover+0x5f4, &up)
  virtual void MoverModes(int32_t m628, int32_t m624) = 0;  // mover +0x628, +0x624
  virtual void MoverF104(const Vec3& v) = 0;       // mover +0x104
  virtual void MoverFacing(const Vec3& f) = 0;     // 0x3514d60(mover, &f)
  virtual void MoverMove(const Vec3& d, const Mat3& rot) = 0;  // 0x3514690(mover, &d, &rot)
  virtual void HmmFacing(const Vec3& f) = 0;       // 0x10bb390(HMM, &f, 1)
  virtual bool HasMover() = 0;
  virtual bool ClipEnded() = 0;   // vf16 0x13dd460: 0x28cc1a0(graph, anim) null or its +7 bit 0 set
  // 0x28cc1a0(graph, anim): +0x400 length and +0x3f4 phase; false without the instance.
  virtual bool ClipInstance(float* len, float* phase) = 0;
  virtual float AnimTime() = 0;                    // 0x28cc750(graph, 0)
  virtual float AnimLength() = 0;                  // 0x28cc330(graph, 0)
  virtual RootMotion GraphFrameRoot() = 0;         // graph +0x5b0: root motion of the clip from its start
  // [cache+0xa8] vf+0x60(0x4000): HeroMacroState bit 0x4000, which LeaveCrawl clears; false without the object.
  virtual bool CrawlBit() = 0;
  virtual void LandAudio() = 0;  // with .data 0x99e6ed4 and [cache+0x318]: 0x325e780 x2 (0.45), 0x3260850
  virtual void MoverStop() = 0;                    // 0x3514aa0(mover) when present
  virtual void LeaveCrawl() = 0;                   // 0x13da720(actor, 0, 0)
  // ---- driver
  virtual void DriverOnEnter() = 0;                // HeroStateWallCrawlBaseLocal::OnEnter 0x13dbc90
  virtual void Tracker58(bool set) = 0;            // component 0xb1f4bb0 when present: +0x58 |= 2 / &= ~2
  virtual void CameraCallback() = 0;  // 0x29b9ef0(driver, {0x13e0010, key [0xba5b4d0], flags 0x10101})
  // When present: 0xf7dfa0(cam+0x3a8, -1.0, -30.0, 1.5); 0xf7bfc0(cam+0x3a8, 1); inside: cam +0xcc = 0.1.
  virtual void CameraExit(bool inside) = 0;
  virtual void TmWindow() = 0;                     // 0x113a490(TM, 1.0, 0.2): button window
  virtual void DriverOnExit() = 0;                 // HeroStateWallCrawlBaseLocal::OnExit 0x13dbd60
  virtual bool Pressed(uint32_t hash) = 0;         // 0x1056720([TM+0x60], hash, 0.2, 0, 0)
  virtual float StickMag() = 0;                    // 0x1136cb0(TM): TM +0x7d4
  virtual float StickFull() = 0;  // +0x20 of the crawl speed config 0x107d010([cache+0x80]) (SpeedConfig slowMag)
  virtual void GraphRate(float r) = 0;             // 0x28ce590(graph, r, 0)
  virtual bool Tm2a8() = 0;                        // tm vf+0x2a8(3, 0x22, 0, 0, 0.2)
  virtual bool TmC8() = 0;                         // tm vf+0xc8(0.2, 0, 0)
  virtual bool Tm70() = 0;   // tm vf+0x70(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool Tm68() = 0;   // tm vf+0x68(0, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Tm538() = 0;                        // tm vf+0x538(0, 0)
  virtual bool Tm530() = 0;                        // tm vf+0x530(-1.0, 0, 0, 0, 0, 0)
};

void CornerOnEnter(CornerShared& s, const CornerData& d, CornerWorld& w);  // vf11 0x13dd150 (setup 0x13dd8e0)
void CornerOnExit(CornerShared& s, CornerWorld& w);                         // vf13 0x13dd320
// Batch A 0x13dd4f0 per instance: the motion 0x13deea0 until the roof landing, then the landing; the speed.
void CornerFrame(CornerShared& s, float dt, CornerWorld& w);
// Batch B 0x13dd710 per instance: 0x13dbab0 (BaseRefresh; vf21 is the base's no-op), then the roof leave.
void CornerFrameB(CornerShared& s, CornerWorld& w);
bool CornerDone(const CornerShared& s, CornerWorld& w);  // 0x13dd820

void CornerLocalOnEnter(CornerLocal& d, const CornerData& q, CornerWorld& w);     // vf11 0x13df780
bool CornerLocalCheckTransitions(const CornerShared& s, CornerWorld& w);          // vf12 0x13df990
void CornerLocalFrame(CornerLocal& d, CornerShared& s, CornerWorld& w);           // batch A 0x13dfba0
void CornerLocalOnExit(const CornerLocal& d, CornerWorld& w);                     // vf13 0x13df890
// 0x13e9420(mag, layer): the clip speed for a stick magnitude, 1 to 2 above `full`, a curve below it.
float CornerSpeed(float mag, float full);

}  // namespace msm2::wallcrawl

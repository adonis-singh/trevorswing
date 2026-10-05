// MSM2 HeroStateWallCrawlPerch: the perch on a wall the crawl turns into after 8 s of Idle (TM +0x570 0x11257f0 ->
// +0x590 0x1125d20; .data 0x99e8374 on, 0x99e8370 = 8 s) or on the perch buttons in a stealth mode. The shared state
// (HeroStateWallCrawlPerch, 0x238, vtable 0x54693f0) blends the hero from his crawl pose into the perch clip
// 0xe94e5e66, then holds 0x50cf2567, and drives the mover; the driver (HeroStateWallCrawlPerchLocal, 0x220, vtable
// 0x5469540) aims the head at the camera, moves the camera to the perch view and picks the exit: back onto the wall
// (TM +0x500, TransitionWallCrawlEnter) when the stick is held, a jump (+0x2d8 / +0x2e0), web zip, beam or the
// stealth and interaction slots. WallCrawlPerchClearanceChecker (0xb25af40, a hero component while crawling: HMM
// 0x10bb120 adds it) sweeps for room to stand out from the wall; +0x590 needs its answer. RE notes:
// docs/re/abilities/wall-crawl.md "Perch".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcrawl.h"
#include "msm2/wallcrawl_enterstate.h"
#include "msm2/wallcrawl_shared.h"
#include "msm2/wallcrawl_transitions.h"

namespace msm2::wallcrawl {

// Timestamped byte state set by 0x3676910 (value, previous value, time source flags, clock at the last set).
struct PhaseValue {
  uint8_t value;    // +0x0
  uint8_t prev;     // +0x1 the value before the last set that changed it
  uint8_t flags;    // +0x2 bit 0 set by every set; time source bits 1, 2, 3 (3: the entity clock of `handle`)
  uint8_t pad3;
  float time;       // +0x4
  uint32_t handle;  // +0x8
};
static_assert(sizeof(PhaseValue) == 0xc);

struct PerchShared {
  CrawlShared base;  // entity +0x100, ent +0x104, inv +0x144
  int32_t f188;      // +0x188 (ctor 0)
  Mat3 startRot;     // +0x18c actor rotation at entry, entity space
  Mat3 targetRot;    // +0x1b0 perch rotation (forward along the wall, up off it), entity space
  Mat3 clipOff;      // +0x1d4 rotation the intro clip's root motion leaves out (identity within 0.05)
  uint32_t intro;    // +0x1f8 0xe94e5e66
  uint32_t idle;     // +0x1fc 0x50cf2567
  Vec3 point;        // +0x200 request +0x38 (entity space)
  Vec3 dir;          // +0x20c request +0x2c (entity space)
  float param;       // +0x218 graph variable 0xddb2b88c: the turn from the crawl pose, 0..1 of a full turn
  float ends[2];     // +0x21c events 0x3bff28c9 of the intro clip (1e30 unset)
  float introEnd;    // +0x224 config 0x54638a5f of the intro clip, its length when negative
  PhaseValue phase;  // +0x228 0 intro, 1 hold
  uint8_t flags;     // +0x234 bit 0 type 4, bit 1 IK swap due, bit 2 perch IK on
  uint8_t pad235[3];
};
static_assert(sizeof(PerchShared) == 0x238 && offsetof(PerchShared, startRot) == 0x18c &&
              offsetof(PerchShared, clipOff) == 0x1d4 && offsetof(PerchShared, point) == 0x200 &&
              offsetof(PerchShared, ends) == 0x21c && offsetof(PerchShared, phase) == 0x228 &&
              offsetof(PerchShared, flags) == 0x234);

struct PerchLocal {
  BaseLocal b;          // +0x1e0 is 1.0 from the ctor (0x13f2b70)
  uint32_t entity;      // +0x1e8 request entity (0x34d2e50)
  uint32_t line;        // +0x1ec entity of the last WebLineConnectedEvent (callback 0x13f2d80)
  Vec3 camFrom;         // +0x1f0 camera point at entry, entity space
  Vec3 camTo;           // +0x1fc camera point of the perch view, entity space
  float yaw, yawVel;    // +0x208 aim yaw 0..1 (message 0x3cb31d7d), spring velocity
  float pitch, pitchVel;  // +0x210 aim pitch 0..1 (message 0x3ecc7218)
  float hold;           // +0x218 time the stick has been above 0.04
  uint8_t flags;        // +0x21c bit 0 aim settled, 1 aim reset, 2 input mode, 3 jumped, 4 request bit 0, 5 camera
                        // blend done
  uint8_t pad21d[3];
};
static_assert(sizeof(PerchLocal) == 0x220 && offsetof(PerchLocal, entity) == 0x1e8 &&
              offsetof(PerchLocal, camFrom) == 0x1f0 && offsetof(PerchLocal, yaw) == 0x208 &&
              offsetof(PerchLocal, hold) == 0x218 && offsetof(PerchLocal, flags) == 0x21c);

// Request (0x13efea0 over the crawl base 0x13da650, 0x58 bytes; filled by 0x13db530). b.f50 is
// WallCrawlCustomIKTargets 0x10201a0 (0 without the component).
struct PerchRequest {
  CrawlRequest b;
  uint8_t type;  // +0x54 0 the crawl perch; 4/5 and 6 move the camera from the hero, others from the camera
  uint8_t bits;  // +0x56 bit 0 -> flags bit 4, bit 1 -> flags bit 2 (input mode)
};

// [actor+0], the actor's transform block: matrix, bounding sphere (+0x40 centre in the actor's frame, +0x4c radius),
// row scales +0x70..+0x78. has = false without it (identity .data 0xa019980; 0x378800 gives .data 0xac3cc60).
struct PerchActor {
  bool has;
  Mat4 m;
  Vec3 center;
  float radius;
  Vec3 scale;
};

// Engine calls. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8] (MoverStandard),
// HMM = [cache+0xf0], cm = [cache+0x108] (HeroCameraManager), TM = [driver+0x110]. "When present" calls do nothing
// when the object is null. The base calls (BaseWorld) are the driver's.
struct PerchWorld : BaseWorld {
  // ---- shared state
  virtual void SharedBaseOnEnter() = 0;   // HeroStateWallCrawlBase vf11 0x13da200(state, data): base +0x100..+0x183
  virtual void SharedBaseOnExit() = 0;    // HeroStateWallCrawlBase vf13 0x13da330(state, next, data)
  virtual void SharedRefresh() = 0;       // batch B 0x13dbab0 (vf20 0x13da480: entity matrix and inverse)
  virtual uint32_t ActorHandle() = 0;     // *0x29ba730(state)
  // The clock 0x3676910 reads with time source bit 3 and the handle: 0x28a5340(entity) or f64 .data 0xc10e6e0.
  virtual float PhaseClock() = 0;
  virtual PerchActor Actor() = 0;
  virtual Mat3 EntityRot(const Mat3& m) = 0;    // 0x3535e50(&out, &m, 0x28a8970(state+0x100)): into entity space
  // 0x28ce180(graph, &h, anim, 0), 0x28b6720(0xba9da60, h): false without the clip.
  virtual bool SelectClip(uint32_t anim) = 0;
  virtual void ClipEnds(float* ends) = 0;       // 0x3256bd0(actor, clip, 0x3bff28c9, ends, 2, 0)
  virtual float ClipRange() = 0;                // EntityConfig_Range 0x3257000(actor, clip, 0x54638a5f)
  virtual float ClipLength() = 0;               // clip +0x400
  virtual void ClipVar(float v) = 0;            // 0x28db050(clip, v, 0xddb2b88c)
  virtual RootMotion ClipRootMotion() = 0;      // 0x28d7b20(clip, &out, 0)
  virtual void ClipRelease() = 0;               // 0x28cc150(graph, clip +0x42c)
  virtual void MacroSet() = 0;                  // [cache+0xa8] vf+0x50(0x10000)
  virtual void MacroClear() = 0;                // when [cache+0xa8]: vf+0x58(0x10000)
  virtual bool HasHmm() = 0;                    // [cache+0xf0] != null
  // 0x350d190(HMM, &v, 1, 0.0, 1, 0), 0x350d2f0(HMM, &v, 1, 0.0, 1), 0x350d030(HMM, &v, 1, 0.0, 1).
  virtual void HmmFeet(const Vec3& v) = 0;
  virtual void HmmSpeed(float v) = 0;           // 0x350c8e0(HMM, v), 0x350cab0(HMM, v), 0x350c7e0(HMM, v)
  virtual void ZBias3() = 0;                    // when [cache+0x2d8]: +0x240 = 3
  // Mover +0x77c |= 0xa0, +0x154 |= 1, +0x628 = 4 (no null test).
  virtual void MoverEnter() = 0;
  // When the mover: +0x77c &= ~0xa0, +0x154 &= ~1, +0x628 = 2.
  virtual void MoverExit() = 0;
  virtual void Hmm115ca30() = 0;                // 0x115ca30([cache+0xd0], 1)
  // 0x13db330: 0x28a42c0(actor, WallCrawlPerchToWallCrawlCustomIKTargets 0xb21dc00, 0); when it returns the
  // component: 0x1023bb0(c, &v).
  virtual void PerchToCrawlIk(const Vec3& v) = 0;
  virtual void SubscribePreUpdate() = 0;        // 0x29b9ef0(state, {0x13f0f30, HeroPreUpdateEvent, 0x10101})
  // HeroPreUpdateEvent 0x13f0f30: component 0xb21dc00 -> 0x1023b90(c, &v); false without it.
  virtual bool PerchToCrawlIkTarget(Vec3* v) = 0;
  virtual void PerchToCrawlIkOff() = 0;         // 0x13dac20: component 0xb21dc00 when present: 0x29ba570(c, 0)
  // 0x13db1c0: with byte .data 0x99e6ed4: [cache+0x318] chains 0x6c8e2082, 0x96811de1, 0xbb15a07f, 0xa8a6e397 on
  // (0x325e780(.., 0, 1, 0, 0.45, 0.45, 0)), IKManager 0x3260310(.., 0) for the last two, 0x28a42c0(actor,
  // WallCrawlPerchCustomIKTargets 0xb21db00, 0).
  virtual void PerchIkOn() = 0;
  // 0x13dab40: the four chains off (0x325e720), [cache+0x310] 0x3260310(.., 1) for the last two, component 0xb21db00
  // when present: 0x29ba570(c, 0).
  virtual void PerchIkOff() = 0;
  virtual bool PerchIkPresent() = 0;            // component 0xb21db00 != null
  virtual void PerchIkWeight(float v) = 0;      // 0x10228b0(that component, v)
  virtual float AnimTime() = 0;                 // 0x28cc750(graph, 0)
  virtual float TimeInPhase() = 0;              // State_TimeInPhase 0x3673d20(state, 0)
  virtual void GraphVar(uint32_t hash, float v) = 0;     // 0x28cebc0(graph, hash, v)
  virtual void MessageBase() = 0;                       // HeroStateBase vf15 0x119dfd0(state, msg)
  // 0x3093b20(msg+0x10, hash), when found 0x35051c0(msg, index, dst, size); false when not found or not read.
  virtual bool MessageRead(uint32_t hash, void* dst, uint32_t size) = 0;
  virtual void GraphRequest(uint32_t anim, float blend) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, blend, 0)
  virtual RootMotion GraphRoot() = 0;           // graph +0x5b0
  virtual float SlowMotion() = 0;               // 0x2daf300(.data 0x9f97420, 0xc)
  virtual void GraphRate(float r) = 0;          // 0x28ce590(graph, r, 0)
  virtual bool GraphA0Bit() = 0;                // graph +0xa0 bit 0
  virtual bool GraphA8Bit() = 0;                // graph +0xa8 bit 0
  // Handle_Get(graph+0x70, 0), 0x28b6720: the layer 0 instance exists and its +4 has no bit of 0x300000.
  virtual bool Layer0Plain() = 0;
  virtual float GameTimeScale() = 0;            // f32 .data 0x9f97430
  virtual Vec3 MoverF104() = 0;                 // mover +0x104
  virtual void SetMoverF104(const Vec3& v) = 0;
  virtual void MoverUpTo(const Vec3& up) = 0;   // 0x3509be0(mover+0x5f4, &up)
  virtual void MoverPose(const Vec3& p, const Mat3& b) = 0;  // 0x3514a30(mover, &p, &b)
  virtual void HmmFacing(const Vec3& f) = 0;    // 0x10bb390(HMM, &f, 1)

  // ---- driver
  virtual uint32_t HandleCopy(uint32_t h) = 0;  // 0x34d2e50(&h, &out)
  virtual void Input744() = 0;                  // when [cache+0xd0]: +0x744 &= 0xffffafea
  virtual void SubscribeLine() = 0;             // 0x29b9ef0(driver, {0x13f2d80, WebLineConnectedEvent, 0})
  virtual void LookAt(const Vec3& p, const Vec3& d, uint32_t h) = 0;  // when [cache+0x2c8]: 0x1097cd0(it, &p, &d, h)
  virtual Mat4 CamMatrix() = 0;                 // cm vf+0x120(cm, &m, 0)
  virtual Vec3 DirToWorld(const Vec3& v, uint32_t h) = 0;    // 0x35365e0(&out, &v, &h)
  virtual void CamMode(uint32_t m80, uint32_t m84) = 0;      // cm +0x80, +0x84
  virtual void CamTarget(const Vec3& p, uint8_t mode) = 0;   // 0x1061090(cm, 0, &p, mode)
  virtual Vec3 CamOffset() = 0;                 // 0xf7c1c0(cm+0x3a8, &out)
  virtual void CamPerch(const Vec3& p, const Vec3& d, uint32_t h) = 0;  // 0x105ea80(cm, &p, &d, h, 0)
  virtual Vec3 DirToEntity(const Vec3& v, uint32_t h) = 0;   // 0x3535ac0(&out, &v, 0x28a8970(&h))
  virtual Vec3 PointToEntity(const Vec3& p, uint32_t h) = 0;  // 0x35361d0(&out, &p, 0x28a8970(&h))
  virtual Vec3 PointToWorld(const Vec3& p, uint32_t h) = 0;   // 0x3536a10(&out, &p, &h)
  virtual void CamLook(const Vec3& p) = 0;      // 0xf7e5f0(cm+0x3a8, &p)
  virtual void PlatformBasis(const Mat3& b) = 0;  // when [cache+0x2f8]: 0x33ddd60(it, &b)
  // When [cache+0x230]: 0xb633c0(it, 4); [cache+0x60] vf+0x50(0x26, 2, 0.0).
  virtual void InputModeOn() = 0;
  // When [cache+0x230]: 0xb63430(it, 4); when [cache+0x60]: vf+0x58(0x26, 2).
  virtual void InputModeOff() = 0;
  virtual void SubscribeCamera() = 0;           // 0x29b9ef0(driver, {0x13f2bd0, [0xba5b4d0], 0x10101})
  virtual bool HasCam() = 0;                    // cm != null
  virtual void CamRelease() = 0;                // 0x105eb10(cm)
  virtual void CamReset() = 0;                  // 0xf7e040(cm+0x3a8)
  virtual void CamBlendOut() = 0;               // 0xf7def0(cm+0x3a8, -0.8, -16.0, 2.0)
  virtual void LookReset() = 0;                 // when [cache+0x2c8]: 0x1097ca0(it)
  virtual void PlatformReset() = 0;             // when [cache+0x2f8]: 0x33dd5b0(it)
  virtual void SendMessage() = 0;               // StateDriver_SendMessageA 0x3678bf0 (descriptor [driver+0xf8])
  virtual float CamBlend() = 0;                 // cm +0x1230
  virtual void CamCommit() = 0;                 // 0x1061ad0(cm, 0)
  // CheckTransitions.
  virtual void TmStamp() = 0;                   // TM_StampFrame 0x113df90(TM)
  virtual Vec3 ActorPos() = 0;                  // 0x378800(actor)
  virtual bool Tm4d0(const Vec3& pos) = 0;      // TM vf+0x4d0(&pos, buf)
  virtual bool TmZip() = 0;                     // 0x1138800(TM)
  virtual bool Tm260() = 0;                     // TM vf+0x260(0, 2)
  virtual bool Tm450() = 0;                     // TM vf+0x450(1, 0, 0)
  virtual bool Tm1138810() = 0;                 // 0x1138810(TM)
  virtual bool TmWebZip() = 0;                  // TM vf+0x3e0(0x1008, 0, 0)
  virtual bool Tm5b0(const Vec3& pos) = 0;      // TM vf+0x5b0(&pos, buf, 0)
  virtual bool Tm4c8() = 0;                     // TM vf+0x4c8(0)
  virtual bool Tm728() = 0;                     // TM vf+0x728()
  virtual bool Tm290(const Vec3& pos) = 0;      // TM vf+0x290(&pos, buf)
  // 0x28a8970(&line): the entity when it and its transform exist and the transform's +0x5f is 4 (a curve): its
  // points at t = 0 and 1 (0x394bc0) and its resolved handle (0x34d2ae0 of ((+8 & 0x7ff) << 20 | (+0xc &
  // 0xfffff))). False otherwise.
  virtual bool LineCurve(uint32_t line, Vec3* a, Vec3* b, uint64_t* resolved) = 0;
  // LedgeRef_Build 0xfa5300(&ref, resolved, t, 0, 0), then TM vf+0x6c0(&ref, &fwd, 1, low).
  virtual bool Tm6c0(uint64_t resolved, float t, const Vec3& fwd, bool low) = 0;
  virtual bool TmLocked() = 0;                  // 0x1138980(TM)
  virtual bool Tm2d8(const Vec3& fwd, float blend) = 0;  // TM vf+0x2d8(&fwd, blend)
  virtual bool Tm2e0(const Vec3& fwd, float blend) = 0;  // TM vf+0x2e0(&fwd, blend)
  virtual int32_t StealthMode() = 0;            // [cache+0x120] +0x68; 0 without [cache+0x120]
  // StickWorldDirection 0x144e060(actor, 0, 0, 1, 0.02, 0.0, &up, kMoveX, kMoveY, 0, 1, 0).
  virtual Vec3 StickDir(const Vec3& up) = 0;
  // TM vf+0x500 (TransitionWallCrawlEnter 0x1122ad0)(&point, &normal, entity, &up, 0, -1.0, 0, 0).
  virtual bool Tm500(const Vec3& point, const Vec3& normal, uint32_t entity, const Vec3& up) = 0;
};

// HeroStateWallCrawlPerch (shared).
void PerchOnEnter(PerchShared& s, const PerchRequest& q, PerchWorld& w);   // vf11 0x13ef880
// 0x13f04c0(state, type): the start and target rotations (entity space), the clips, and for type 0 the intro clip's
// turn parameter, end events and the rotation its root motion leaves out.
void PerchSetup(PerchShared& s, int32_t type, PerchWorld& w);
// 0x13f00a0(&out, actor, &M): M row 2 minus up (M row 1) times how far the hero's bounding sphere sticks out past
// the actor position along up.
Vec3 PerchFeet(const PerchActor& a, const Vec3& pos, const Mat3& M);
void PerchFrame(PerchShared& s, PerchWorld& w);                            // batch A 0x13efd50 -> 0x13f10c0
void PerchFrameB(PerchShared& s, PerchWorld& w);                           // batch B 0x13efe30 -> 0x13dbab0
void PerchOnExit(PerchShared& s, const ExitArgs& x, PerchWorld& w);       // vf13 0x13efbc0
void PerchPreUpdate(PerchShared& s, PerchWorld& w);                        // HeroPreUpdateEvent 0x13f0f30
// 0x13f0030(state, n): the hold phase, or the anim time past the last of the first n+1 set end events.
bool PerchDone(const PerchShared& s, int32_t n, PerchWorld& w);
Mat3 PerchMatrix(const PerchShared& s);                                    // 0x13f0e90: targetRot * entity 3x3
// vf15 0x13da300 (HeroStateBase vf15 0x119dfd0, then vf23 0x13da520): with the driver's aim fields 0x3cb31d7d and
// 0x3ecc7218 in the message, graph variables 0xb9381d66 = yaw and 0x9de5bef1 = pitch.
void PerchSharedMessage(PerchWorld& w);
// 0x3676910(&v, value) with the clock it reads.
void SetPhase(PhaseValue& v, uint8_t value, float clock);

// HeroStateWallCrawlPerchLocal (driver).
void PerchLocalOnEnter(PerchLocal& d, const PerchRequest& q, PerchWorld& w);   // vf11 0x13f19f0
// vf12 0x13f2080; s is the shared state (the actor's component 0xb25b030).
bool PerchLocalCheckTransitions(PerchLocal& d, const PerchShared& s, PerchWorld& w);
void PerchLocalOnExit(PerchLocal& d, const ExitArgs& x, PerchWorld& w);        // vf13 0x13f2670
void PerchLocalFrame(PerchLocal& d, float dt, PerchWorld& w);                  // batch A 0x13f27d0 per driver
void PerchLocalFrameB(PerchLocal& d, PerchWorld& w);                           // batch B 0x13f28c0 per driver
void PerchAim(PerchLocal& d, float dt, PerchWorld& w);                         // 0x13f2de0
void PerchCamera(PerchLocal& d, PerchWorld& w);                                // camera callback 0x13f2bd0
void PerchInputOff(PerchLocal& d, PerchWorld& w);                              // 0x13f2b00
void PerchLocalLine(PerchLocal& d, uint32_t entity);  // WebLineConnectedEvent 0x13f2d80: line = message +0x138
constexpr uint32_t kFireLocal = 0xb25a6d0, kProximityPickupLocal = 0xb234b10;

// ---- transitions (HeroTransitionManager slots)
struct PerchTransInput {
  uint32_t f7c4;  // +0x7c4: bit 6 blocks +0x570, bit 22 blocks +0x4c8 (not ported)
  uint8_t f7ff;   // +0x7ff: bit 6 zip
  Vec3 normal;    // +0x6f0 crawl surface normal
  Vec3 normal2;   // +0x700
  Vec3 pos;       // +0x710
};
struct PerchTransCalls {
  virtual bool TrackerReady() = 0;               // [cache+0x250] non-null and 0xf310a0
  virtual bool HasStealth() = 0;                 // [cache+0x120] != null (+0x570 does not test it)
  virtual int32_t StealthMode() = 0;             // [cache+0x120] +0x68
  virtual bool Combat() = 0;                     // 0x115dd50([cache+0xd8])
  // 0x1137db0 with an entity: the transform's +0x5f is 4 (a curve): 0x29e7250(curve, &p, &pos, &t, 0, 8) closest
  // point, 0x310f410(curve+0x80, &d, t) tangent; false when not a curve.
  virtual bool CurvePoint(uint32_t entity, const Vec3& pos, Vec3* p, Vec3* d, Mat3* rot) = 0;
  virtual bool Portal(bool* flag4) = 0;          // 0x1148830([cache+0x258]): non-null; *flag4 = its +4 bit 2
  virtual void PortalClear() = 0;                // 0x114d4f0([cache+0x258])
  virtual bool Tm578() = 0;                      // TM vf+0x578(&+0x710, &+0x6f0, 0, 0, 0) (HeroStateCeilingHang)
  virtual bool Tm588(bool combat, const uint32_t* entity) = 0;  // TM vf+0x588(combat, entity) (HeroStateWallCrawlAim)
  virtual bool Tm590(bool now) = 0;              // TM vf+0x590(now, 0, 0, 0): TransitionPerch through the TM
  // TransitionPerch 0x1125d20.
  virtual bool PerchBlocked() = 0;               // 0x14544b0(actor)
  // WallCrawlPerchClearanceChecker (component 0xb25af40): present, *clear = its +0x4c.
  virtual bool Clearance(bool* clear) = 0;
  // 0x29e1050 on [[TM+0x48]+0x50] for action hash, then 0x29deee0 (pressed) or 0x29decf0 (held) with
  // {0, 0.1 or 0.3, 0, 0.2, 0.2}; false without the input source or the action.
  virtual bool PerchButton(uint32_t hash, bool held) = 0;
  virtual uint32_t ContactEntity() = 0;          // 0x3513610(mover, &h)
  virtual float CustomIk() = 0;                  // WallCrawlCustomIKTargets 0x10201a0(c); 0 without (left at 0)
  virtual bool HasCustomIk() = 0;
  virtual bool EntityMatrix(uint32_t h, Mat4* m) = 0;  // 0x28a8970, 0x35357e0, 0x3967b0: false without
  virtual uint32_t ResolveHandle(uint32_t h) = 0;      // 0x34d2ae0
  virtual bool RequestPerch(const PerchRequest& q) = 0;  // [TM+0x50] vf+0x50(0xb25b030, &q)
};
// 0x1137db0(TM+0x6e0, &entity, &wall, &floor): wall = the normal across up (0x144eba0), floor = opposed (0x144eaf0);
// with a curve entity, floor = the hero off the curve points below its local up by more than 0.7. entity may be
// null (the crawl states pass null).
void PerchSurface(const PerchTransInput& in, const uint32_t* entity, bool* wall, bool* floor, PerchTransCalls& c);
// TM +0x570 0x11257f0(tm, timeInState, &entity, aim): the perch after .data 0x99e8370 (8) seconds of a crawl idle,
// or the stealth mode's aim / ceiling hang.
bool TransitionPerchIdle(const PerchTransInput& in, float t, const uint32_t* entity, bool aim, PerchTransCalls& c);
// TM +0x590 0x1125d20(tm, now, alt, flags): the perch request on the crawl surface (alt: the +0x700 normal).
bool TransitionPerch(const PerchTransInput& in, bool now, bool alt, uint32_t flags, PerchTransCalls& c);

// WallCrawlPerchClearanceChecker (0xb25af40) UpdateFirst 0x13f1700.
struct ClearanceChecker {
  uint8_t base[0x48];
  uint16_t sweep;  // +0x48 query id (0xffff none)
  uint16_t gen;    // +0x4a
  uint8_t clear;   // +0x4c
  uint8_t pad4d[3];
};
static_assert(sizeof(ClearanceChecker) == 0x50 && offsetof(ClearanceChecker, clear) == 0x4c);
struct ClearanceWorld {
  // The actor's components HeroStateWallCrawlPerch 0xb25b030, HeroStateWallCrawlFire 0xb25a5d0,
  // HeroStateStealthKillWallPullToSurface 0xb23dde0, HeroStateVentTransition 0xb259680, HeroStateProximityPickup
  // 0xb234a10, in that order; true at the first present.
  virtual bool StateActive() = 0;
  virtual bool SweepHit(uint16_t id, uint16_t gen) = 0;  // Coll_GetResult 0x2beea10(&handle) != null
  virtual bool MoverUp(Vec3* up) = 0;                    // MoverStandard (component 0xc22b320) +0x60c; false without
  virtual Vec3 ActorPos() = 0;                           // 0x378800(actor)
  // Coll_IssueSweep 0x2c00900(.data 0x9f57530, &h, filter 3 | 0x200 excluding the actor, &a, &b, r, 2, name): the
  // query handle (id, gen).
  virtual uint32_t IssueSweep(const Vec3& a, const Vec3& b, float r) = 0;
};
void ClearanceUpdate(ClearanceChecker& c, ClearanceWorld& w);

}  // namespace msm2::wallcrawl

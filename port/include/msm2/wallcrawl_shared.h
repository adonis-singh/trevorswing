// MSM2 wall crawl shared states: HeroStateWallCrawlBase (0x188) and HeroStateWallCrawlMove (0x1e0), the halves
// that run on every peer next to the drivers (BaseLocal/MoveLocal in wallcrawl.h). They keep the wall entity's
// matrix, drive the anim graph from the driver's frame message (move clip, speed variable, playback rate,
// turn lean), set the IK targets and the crawl z bias, and on leaving the crawl hand the hero mover its exit
// velocity and up vector back. RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wallcrawl {

struct CrawlShared {
  uint8_t base[0x100];  // HeroStateBase
  uint32_t entity;      // +0x100 wall entity handle (request +0x24)
  Mat4 ent;             // +0x104 wall entity world matrix (identity without the entity)
  Mat4 inv;             // +0x144 Inverse(ent)
  uint8_t pad184[4];
};
static_assert(sizeof(CrawlShared) == 0x188 && offsetof(CrawlShared, ent) == 0x104 &&
              offsetof(CrawlShared, inv) == 0x144);

struct MoveShared {
  CrawlShared b;
  Vec3 fwd;            // +0x188 actor forward (transform row 2) at the last batch
  int32_t speedMode;   // +0x194 message 0x8011f4c8; -1 at activation
  uint32_t curClip;    // +0x198 move clip requested last
  uint32_t clipHash;   // +0x19c message 0xaed29f20: move clip wanted
  int32_t kind;        // +0x1a0 message 0xc6d5613e: playback rate rule (0/2 speed, 3 layer length)
  float maxRate;       // +0x1a4 rate cap of kind 3; 1e30 at activation
  float clipPhase;     // +0x1a8 message 0xa8ee1a0a: graph variable 0xa8ee1a0a unless 1e30
  float lean;          // +0x1ac turn lean (degrees), spring
  float leanVel;       // +0x1b0
  float rate;          // +0x1b4 speed blend (graph variable 0x16753237), spring
  float rateVel;       // +0x1b8
  uint32_t anim2;      // +0x1bc message 0xbcb74ebf: graph variable 0xbcb74ebf wanted
  uint32_t curAnim2;   // +0x1c0 graph variable 0xbcb74ebf set last
  float leanK[4];      // +0x1c4 lean spring constants (growing: [2], [3]; else [0], [1]), config +0x14
  float leanLo;        // +0x1d4 lean ramp start (degrees), config +0x24
  float leanHi;        // +0x1d8 lean ramp end, config +0x28
  uint8_t moverTuned;  // +0x1dc vf27 set the mover's crawl constants
  uint8_t pad1dd[3];
};
static_assert(sizeof(MoveShared) == 0x1e0 && offsetof(MoveShared, fwd) == 0x188 &&
              offsetof(MoveShared, clipPhase) == 0x1a8 && offsetof(MoveShared, leanK) == 0x1c4 &&
              offsetof(MoveShared, moverTuned) == 0x1dc);

// Wall crawl block of the traversal config: the actor's override (0x1452f60) or GetHeroTraversalConfig + 0x90.
struct CrawlConfig {
  float f08, f0c, f10;  // Mover_SetF5c8(mover, f08, f0c, f10 deg -> rad)
  float leanK[4];       // +0x14
  float leanLo, leanHi; // +0x24, +0x28
};

// What the next state is, for the exits (ClassInfo_IsA on the next state's class; data = transition data).
struct SharedExit {
  bool next;        // a next state exists
  uint32_t data24;  // data +0x24 (HeroStateObserve's mode)
  uint8_t data30;   // data +0x30 (HeroStateGeneratorChargeDrain)
};

// Engine calls. cache = [state+0xf0], graph = [cache+0x50], mover = [cache+0xf8], actor = [state+0x10],
// HMM = HeroMoverManager component (also [HeroPointerCache+0xf0]). "When present" calls do nothing when the
// object is null. Layer 0 = the instance 0x28b6720(0xba9da60, Handle_Get(graph+0x70, 0)).
struct SharedWorld {
  // ---- HeroStateWallCrawlBase
  virtual void InitProcessor() = 0;              // HeroState_InitProcessor 0x119deb0
  virtual bool CacheB8() = 0;                    // [cache+0xb8] != null
  virtual bool CacheB8Bit() = 0;                 // 0x1138800([cache+0xb8]): +0x7ff bit 6
  // VolumeHunter component present and 0x33ddb20(it, HeroCrawlDisableZBiasVolume) != null.
  virtual bool ZBiasDisabled() = 0;
  // [actor] +0x9c = v and 0x2cf6400([actor], -1) when it differs.
  virtual void ZBias(int16_t v) = 0;
  virtual void MacroFlag(uint32_t f) = 0;        // HeroMacroState vf+0x50(f)
  virtual void HmmMode(bool crawl) = 0;          // crawl ? 0x10bb120(HMM) : 0x10baf90(HMM)
  virtual void HmmMover624(int32_t v) = 0;       // when HMM and 0x350cf90(HMM): +0x624 = v
  virtual void LodLimit(bool v) = 0;             // when LODLimiter: 0x339fb50(it, v)
  virtual void StateOnEnter() = 0;               // State_OnEnter 0x3673ab0(state, data)
  virtual void StateOnExit() = 0;                // 0x3674a80(state, next, data)
  virtual uint32_t HandleCopy(uint32_t h) = 0;   // 0x34d2e50(&h, &out)
  virtual Mat4 EntityMatrix(uint32_t h) = 0;     // 0x3967b0(0x28a8970(h), &out), identity without the entity
  // 0x35357e0(0x28a8970(h)); when that and the mover: 0x3534390(0x35139d0(mover), h, 1, flag).
  virtual void Platform(uint32_t h, bool flag) = 0;
  // When HeroStateWallCrawlBaseLocal: 0x28a42c0(actor, WallCrawlTracker, 0) unless the actor has one.
  virtual void EnsureTracker() = 0;
  virtual bool NextIsA(uint64_t cls) = 0;        // ClassInfo_IsA(next, cls)
  virtual void PointerCacheClear4000() = 0;      // when [HeroPointerCache+0xa8]: vf+0x58(0x4000)
  virtual bool HasHmm() = 0;                     // [HeroPointerCache+0xf0] != null
  // 0x36743d0([[HeroPointerCache+0xb8]+0x50], 0) == HeroStateWallCrawlPerch.
  virtual bool PrevWasPerch() = 0;
  virtual Mat4 ActorTransform() = 0;             // [actor], identity .data 0xa019980 without
  // 0x350d190(HMM, &v, 1, 0.0, 1, 0), 0x350d2f0(HMM, &v, 1, 0.0, 1), 0x350d030(HMM, &v, 1, 0.0, 1).
  virtual void HmmVelocity(const Vec3& v) = 0;
  virtual void HmmF38(float v) = 0;              // HMM +0xf38
  virtual void ExitEvent() = 0;                  // 0x2a3eea0(0xbb51c20, 0x6aeec73f, *0x29ba730(HMM), ...)
  virtual void HmmMoverUp(const Vec3& up) = 0;   // 0x3509be0(0x350cf90(HMM) + 0x5f4, &up)
  virtual void CameraBlend() = 0;                // when [cache+0x60]: vf+0x50(0x16, 2, 0.4)
  virtual void MoverReset() = 0;                 // when the mover: 0x3533ce0(0x35139d0(mover), 1)
  // ---- IK (0x13db050, 0x13daa60)
  virtual bool IkGlobal() = 0;                   // byte .data 0x99e6ed4
  // When [cache+0x318]: on ? 0x325e780(it, hash, 0, 1, 0, 0.45, 0.45, 0) : 0x325e720(it, hash, 0).
  virtual void IkChain(uint32_t hash, bool on) = 0;
  virtual void IkManager(uint32_t hash) = 0;     // when IKManager: 0x3260310(it, hash, 0)
  virtual void Cache310(uint32_t hash) = 0;      // when [cache+0x310]: 0x3260310(it, hash, 1)
  virtual void AddCustomIk() = 0;                // 0x28a42c0(actor, WallCrawlCustomIKTargets, 0)
  virtual void CustomIkOff() = 0;                // when WallCrawlCustomIKTargets: 0x29ba570(it, 0)
  virtual void CustomIkSnap() = 0;               // when WallCrawlCustomIKTargets: 0x10201b0(it)
  // ---- HeroStateWallCrawlMove
  virtual CrawlConfig Config() = 0;
  virtual void MoverF5c8(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50(mover, a, b, c)
  // When present: [cache+0x2d8] +0x240 = 0x23, [cache+0x98] +0x6c = 0x23a6c864.
  virtual void CrawlTags() = 0;
  virtual bool Layer0(uint32_t* anim, bool* flag4) = 0;   // layer 0 instance: [inst], [inst+4] bit 2
  virtual uint32_t Layer0Var(uint32_t hash) = 0;          // 0x28d2a10(graph+0x70, &out, hash, 0)
  virtual bool AltIdle() = 0;                             // byte .data 0x99e8375
  virtual bool GraphHasAnim(uint32_t anim) = 0;           // 0x28cc1a0(graph, anim) != null
  virtual void SurfaceProbe(bool on) = 0;  // WallCrawlSurfaceProbe: on ? 0xf5c050(it) : (when present) 0xf5c040(it)
  virtual bool TuneMoverCheck() = 0;                      // 0x1453e20(actor)
  // mover +0x6f8 = 0, +0x6fc = 0.2, +0x700/+0x704/+0x708 = 0.1.
  virtual void TuneMover() = 0;
  virtual void UntuneMover() = 0;                         // when the mover: 0x3514cb0(mover), 0x3514c90(mover)
  virtual void MessageBase() = 0;                         // 0x3674ba0(state, msg, 1)
  virtual void MessageField(uint32_t hash, void* dst, uint32_t size) = 0;  // 0x3093b20, 0x35051c0 when found
  virtual uint32_t GraphVarU(uint32_t hash) = 0;          // 0x28cc260(graph, hash)
  virtual int32_t SpeedIndex(uint32_t v) = 0;             // 0x30bcfd0([0x9e9ba70], v)
  virtual uint32_t SpeedValue(int32_t i) = 0;             // [[0x9e9ba70]+0x20][i]
  virtual void Layer0Restart(uint32_t hash) = 0;          // when layer 0: 0x28daca0(inst, hash, 1)
  virtual void Layer0Reset(uint32_t hash) = 0;            // when layer 0: 0x28db0d0(inst, hash, 1)
  virtual void GraphVarInt(uint32_t hash, uint32_t v) = 0;   // 0x28ce990(graph, hash, v)
  virtual void GraphVarHash(uint32_t hash, uint32_t v) = 0;  // 0x28ceaf0(graph, hash, v)
  virtual void GraphVar(uint32_t hash, float v) = 0;         // 0x28cebc0(graph, hash, v)
  // AnimGraph_Request(graph, &h, anim, 0, -1.0, 0); when 0x28b6720(0xba9da60, h): 0x28daca0(it, hash, 1).
  virtual void RequestRestart(uint32_t anim, uint32_t hash) = 0;
  virtual Vec3 MoverVelocity() = 0;               // mover vf+0x80(&out, 1)
  virtual Vec3 MoverFwd() = 0;                    // mover +0x680
  virtual float Dt() = 0;                         // State_Dt 0x29ba820
  virtual void AnimRate(float r) = 0;             // 0x28ce590(graph, r, 0)
  virtual float LayerLength() = 0;                // 0x28cc530(graph)
};

// HeroStateWallCrawlBase (vf24, vf25, vf26 are 1 for Base, Move and Idle).
void SharedActivate(CrawlShared& s, SharedWorld& w);                         // vf10 0x13da0d0 (+0x13dae60)
void SharedOnEnter(CrawlShared& s, uint32_t entity, SharedWorld& w);         // vf11 0x13da200 (+0x13dc9e0)
void SharedRefresh(CrawlShared& s, SharedWorld& w);                          // vf20 0x13da480
void SharedOnExit(const SharedExit& x, SharedWorld& w);                      // vf13 0x13da330 (+0x13da720)
void IkOn(SharedWorld& w);                                                   // 0x13db050
void IkOff(SharedWorld& w);                                                  // 0x13daa60

// HeroStateWallCrawlMove. flags = data +0x54, f50 = data +0x50.
void MoveSharedActivate(MoveShared& s, SharedWorld& w);                                      // 0x13e8cd0
void MoveSharedOnEnter(MoveShared& s, uint32_t entity, uint8_t flags, float f50, SharedWorld& w);  // 0x13e8d60
void MoveSharedOnExit(MoveShared& s, const SharedExit& x, SharedWorld& w);                   // 0x13e9110
void MoveSharedMessage(MoveShared& s, SharedWorld& w);                                       // vf15 0x13e8ff0
void MoveSharedBatch(MoveShared& s, SharedWorld& w);                                         // 0x13e92b0
void MoveSharedClips(MoveShared& s, SharedWorld& w);                                         // 0x13e9d90
void MoveSharedRate(MoveShared& s, SharedWorld& w);                                          // 0x13e9760

}  // namespace msm2::wallcrawl

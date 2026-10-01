// MSM2 HeroTransitionManager TransitionLedgeGrab 0x1110150 (HTM slot +0x2b0): with the grab button (or the
// caller's flags), a LedgePathHunter query for a ledge ahead, the ledge ref walked by the mover radius each way,
// the standing-ledge and hang tests, clearance capsules toward the ledge, then by the ledge height one of
// HeroStateScaledAnimToLedge (or its Jump variant), the mount transition (TM +0x300) or TransitionWallRunLedge
// (TM +0x610). RE notes: docs/re/swing-state-machine.md, "TransitionLedgeGrab".
#pragma once
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/state_scaled_ledge.h"
#include "msm2/wallprobe_contour.h"

namespace msm2::state {

// HeroTraversalConfig (0x107e070([cache+0x80])) from +0x38.
struct LedgeGrabConfig {
  float range;          // +0x38 query maxAhead with the grab button
  float rangeAlt;       // +0x3c without it, with the TM +0x802 bit 6 path
  float rangeFlag3;     // +0x40 without it, with flags bit 3
  float maxBehind;      // +0x44
  float maxLateral;     // +0x48
  float maxDyPath5;     // +0x4c height limit with path flag 5 (and clear behind)
  float maxDy;          // +0x50
  float maxDyRetry;     // +0x54 second query (include bit 9)
  float alignDeg0;      // +0x58 query align0 = cos(deg)
  float alignDeg1;      // +0x5c
  float fwd0, fwd1;     // +0x60
};

// HeroTransitionManager fields, mover fields and globals TransitionLedgeGrab reads.
struct LedgeGrabInput {
  Mat4 basis;           // +0x6e0 (row 3 = +0x710 position)
  Vec3 dir;             // +0x760
  uint32_t f7c0;        // bits 15, 18 block
  uint32_t f7c4;        // bits 4, 8 block
  uint32_t f7d0;        // bit 1 blocks
  float f7d4;
  uint8_t f7ff;         // bit 2: path flag 4 wins over 5
  uint8_t f802;         // bit 6: the alternate entry
  float g181c;          // f32 .data 0x99c181c (0.04)
  float g7a90;          // f32 .data 0x99e7a90 (2): standing-ledge radius
  float moverHeight;    // MoverStandard [cache+0xf8] +0x70
  float moverRadius;    // +0x78
  float mover380;       // +0x380 ground height
  uint8_t mover45f;     // +0x45f: ledge must be 1.2 above the ground
};

// HeroStateScaledAnimToLedge request: data 0x121c460 (Jump 0x121ed20), 0x1218970(data, entity, t, flag),
// +0x60 = 0, +0x66 = 1, +0x54 anim, +0x65 path5, then Local: +0x58 second, +0x69 scale, with f1c0 +0x61 = 1 and
// +0x62 = 0, class 0xb238de0; Jump: +0x6c second, +0x69 = +0x6a = 1, class 0xb238ee0.
struct LedgeGrabRequest {
  bool jump;
  uint32_t anim, second;
  uint8_t path5, scale, f1c0;
  uint64_t entity;      // resolve(ledge handle)
  float t;
  uint8_t flag;
};

// Mount data for TM +0x300 0x1113130 (built in place, only these written): +0 entity id, +4 side, +0x10 point,
// +0x28 t, +0x3c flag, +0x44 u16 1, +0x46 0; called (tm, &data, 0, 0, 0).
struct LedgeMountData {
  uint32_t id;
  Vec3 side, point;
  float t;
  uint8_t flag;
};

struct LedgeGrabWorld {
  // [cache+0x2f8] && 0x33ddbe0(c, NoTraversalVolume 0xae930a0); cached in TM +0x7fe (1 inside, 2 not).
  virtual bool InNoTraversalVolume() = 0;
  virtual bool GrabPressed() = 0;           // HeroButtonCache_Pressed 0x1056720(cache, 0xd69724b0, 0.2, 0, 0)
  virtual bool HasHunter() = 0;             // [cache+0x270]
  // 0xf9ede0(hunter, 1, &q, &hit, 0, 0).
  virtual bool HunterQuery(const wallprobe::LedgeQuery& q, wallprobe::LedgeHit* hit) = 0;
  virtual void FromHit(ledge::Entry& e, const wallprobe::LedgeHit& h) = 0;  // 0xfa51b0
  // 0xfa9000 (dir 0) / 0xfa90f0 (dir 1)(e, &1, dist, 1, walked, 0, pi, 0, 0).
  virtual bool Walk(ledge::Entry& e, int dir, float dist, float* walked) = 0;
  virtual void WalkOn(ledge::Entry& e, float dist) = 0;  // 0xfa54e0(e, &1, dist, 1, 0, pi)
  virtual uint64_t Resolve(uint64_t handle) = 0;          // EntityHandle_Resolve 0x34d2d20
  virtual const uint8_t* LedgePath(uint64_t entity) = 0;  // 0x29becd0(entity + 0x58, LedgePath 0xb1f8b70)
  virtual bool PathFlag(const uint8_t* path, uint32_t bit) = 0;  // 0xf9b220
  // 0xfa9840(&e, &1, actor entity handle 0x34d2ae0(&actor handle), radius, 1, 0): a standing ledge.
  virtual bool StandingLedge(const ledge::Entry& e, float radius) = 0;
  virtual bool HangValid(const Vec3& point, const Vec3& side) = 0;  // 0x10ba5a0([cache+0xf0], &point, &side)
  // TransitionWallRunLedge TM +0x610(&e, radius, height, flags bit 4).
  virtual bool WallRunLedge(const ledge::Entry& e, float radius, float height, bool b4) = 0;
  // sweepNow 0x2c00950([0x9f57530], &query(3, the actor), &from, &to, radius, name): 0 without a hit, else an id
  // for HitPosition (CollResult_HitPosition 0x2bf1a40(result, 0)).
  virtual int Capsule(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual Vec3 HitPosition(int hit) = 0;
  virtual bool HasF1c0() = 0;               // [cache+0x1c0]
  virtual uint32_t EntityId(uint64_t handle) = 0;  // *0x34d2e50(&handle)
  virtual bool Mount(const LedgeMountData& d) = 0;
  virtual bool RequestScaledLedge(const LedgeGrabRequest& r) = 0;  // [tm+0x50] vf+0x50(class, &data)
  virtual bool KeepButton() = 0;            // [tm+0x50] +0xe38
  virtual void ConsumeGrab() = 0;           // HeroButtonCache_Consume 0x1056b90(cache, 0xd69724b0, 0.0, 0, 0)
};

// flags: bit 0 fails while TM +0x7d4 is below 0x99c181c and skips the ground-height and wall-run-ledge paths,
// bit 1 skips the button and the +0x7c0 / +0x7d0 blocks, bit 2 keeps the TM basis, bit 3 the +0x40 range, bit 4
// is passed to TransitionWallRunLedge. f7fe is the TM +0x7fe cache (0 unknown).
bool TransitionLedgeGrab(uint32_t flags, const LedgeGrabInput& in, uint8_t& f7fe, const LedgeGrabConfig& cfg,
                         LedgeGrabWorld& w);

// The request's transition data: ctor 0x121c460 (Jump 0x121ed20) on the LedgePath base 0x1218770 and
// TransitionData_InitBase 0x3674cd0 (+0x1d..+0x20 and +0x6b unwritten, zero here), 0x1218970(data, entity, t, flag), then r's fields.
// handle = EntityHandle_FromEntity(r.entity); typeId = u32 global 0xb238e5c (both classes). The Local data is the
// first 0x6c bytes.
ScaledLedgeJumpData LedgeGrabRequestData(const LedgeGrabRequest& r, uint32_t typeId, const uint8_t (&handle)[8]);

}  // namespace msm2::state

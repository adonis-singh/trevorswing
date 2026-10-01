// HeroFreeRunTargeting (hero component at [cache+0x240], 0x6328 bytes): finds the ledge a sprinting hero can
// mount, for TransitionFreeRun 0x1112f90 and the mount 0x1113130 (msm2/state_mount.h). RE notes:
// docs/re/abilities/free-run.md. One frame runs four batch phases over the components: inputs 0x109c800,
// search 0x109c4f0, sweeps 0x109c570, results 0x109c640.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#include "msm2/ledge_query.h"
#include "msm2/stick.h"

namespace msm2::freerun {

using ledge::Entry;
using ledge::SegCandidate;

constexpr uint32_t kListCap = 128;      // ledge paths copied from LedgePathHunter list 8
constexpr uint32_t kCandidateCap = 64;  // per candidate list

#pragma pack(push, 1)
struct FreeRunTargeting {
  uint8_t _component0[0x10];
  uint64_t actor;           // +0x10
  uint8_t _component18[0xd];
  uint8_t compFlags;        // +0x25 bit 0 enabled, bit 1 off: the batch phases run with 1 and not 2
  uint8_t _component26[0x22];
  uint64_t cache;           // +0x48 HeroPointerCache
  uint32_t perchHandle;     // +0x50 the perch entity's handle (results phase, with perch)
  Mat4 frame;               // +0x54 actor transform ([actor] matrix, identity .data 0xa019980 without)
  Mat4 camera;              // +0x94 camera basis ([cache+0x108] vf+0x78) rows, w 0, row 3 (0, 0, 0, 1)
  Vec3 flatFwd;             // +0xd4 camera forward flattened and normalized
  Vec3 flatRight;           // +0xe0 (flatFwd.z, 0, -flatFwd.x) normalized
  Vec3 stickDir;            // +0xec StickWorldDirection, or the frame forward under stick magnitude 0.01
  Vec3 vel;                 // +0xf8 mover velocity ([cache+0xf8] vf+0x80(1))
  Vec3 velDir;              // +0x104 vel flattened and normalized from 0.1 m/s on, else flatFwd
  float stickMag;           // +0x110
  uint8_t flag114;          // +0x114 [cache+0xb8] +0x7c4 bit 8
  uint8_t _115[3];
  Vec3 pointOverride;       // +0x118 replaces the frame position when nonzero
  Entry paths[kListCap];    // +0x124 LedgePathHunter list 8
  uint32_t pathCount;       // +0x2324
  SegCandidate cand[kCandidateCap];       // +0x2328
  uint8_t score[kCandidateCap][0x18];     // +0x3928
  uint32_t candCount;                     // +0x3f28
  SegCandidate cand2[kCandidateCap];      // +0x3f2c
  uint8_t score2[kCandidateCap][0x18];    // +0x552c
  uint32_t cand2Count;                    // +0x5b2c
  uint8_t _5b30[0x6328 - 0x5b30];
};
#pragma pack(pop)
static_assert(offsetof(FreeRunTargeting, frame) == 0x54 && offsetof(FreeRunTargeting, pointOverride) == 0x118);
static_assert(offsetof(FreeRunTargeting, cand) == 0x2328 && offsetof(FreeRunTargeting, cand2Count) == 0x5b2c);
static_assert(sizeof(FreeRunTargeting) == 0x6328);

// The engine reads of the inputs phase.
struct InputWorld {
  // [[c+0x10]]: the actor transform, null without one.
  virtual const Mat4* frame() = 0;
  // 0x144e060(out, actor, &stickMag, null, args).
  virtual Vec3 stick(const stick::Args& a, float* mag) = 0;
  // [cache+0x108] vf+0x78: camera basis rows.
  virtual Mat3 camera() = 0;
  // [cache+0xf8] vf+0x80(out, 1).
  virtual Vec3 velocity() = 0;
  // [cache+0xb8] +0x7c4, false when [cache+0xb8] is null.
  virtual bool flags7c4(uint32_t* out) = 0;
  // 0xfa1840([cache+0x270], 8, &count): LedgePathHunter list 8.
  virtual std::span<const Entry> paths() = 0;
};

// The StickWorldDirection arguments of 0x109d230.
constexpr stick::Args kStickArgs{true, 0.02f, 0.0f, nullptr, stick::kMoveX, stick::kMoveY, false, true, 0};

// The flat blend of the segment query (.data 0x99c9a88 / 0x99c9a8c).
constexpr float kFlatBlend0 = 0.85f, kFlatBlend1 = 0.98f;

// 0x109d230: frame, camera basis, stick direction, velocity.
void Inputs(FreeRunTargeting& h, InputWorld& w);
// 0x109c800 for one component: with compFlags bit 0 set and bit 1 clear, Inputs and the first kListCap
// entries of list 8.
void InputsPhase(FreeRunTargeting& h, InputWorld& w);

// 0x10a00d0: binds each path of the list to q and, when its owner's bounding sphere reaches the query box
// (0.1 m margin; no owner transform: the centre (0, -1048576, 0)), collects its segments; sorted by along
// (0x3080580, comparator 0x10a30f0). Paths without a LedgePath component or with component +0x78 bit 12 are
// skipped. Returns the count, at most max.
uint32_t Candidates(const FreeRunTargeting& h, SegCandidate* out, uint32_t max, ledge::SegQuery& q,
                    ledge::SegLookup& world);

}  // namespace msm2::freerun

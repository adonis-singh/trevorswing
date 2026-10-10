// HeroRangedTargetProcessor (ClassInfo 0xb222560, 0x10040 bytes, [HeroPointerCache+0x138]): the per-frame candidate
// gather, filters, scoring and per-type picks that the web strike, web yank, gadgets and zips read their target from
// (docs/re/ranged-target.md). The object stays a raw 0x10040-byte image here: the layout is the executable's, the oracles
// compare it byte for byte, and `rt::off` names every offset a ported function touches. Engine objects (actors, components,
// handles, rays) are behind `Engine`, one virtual per MSM2 call.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "msm2/math.h"

namespace msm2::rt {

constexpr size_t kProcessorSize = 0x10040;

template <class T> inline T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> inline void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
inline sf rdf(const uint8_t* p, size_t off) { return sf(rd<float>(p, off)); }
inline void wrf(uint8_t* p, size_t off, sf v) { wr<float>(p, off, v.v); }

// Offsets in the processor image.
namespace off {
constexpr size_t kCandidateCount = 0x7c;       // u8, at most 0x80
constexpr size_t kCandidates = 0x5b0;          // 0x80 records of 0x38 bytes (struct Candidate)
constexpr size_t kOcclusionAmounts = 0x9ab0;   // per candidate {movement, projectile} floats, 0x400 bytes
constexpr size_t kSelection = 0x9eb0;          // pointer to the HeroRangedTargetSelection config (user config +0xd0)
constexpr size_t kHeroPosition = 0x9ef0;       // Vec3
constexpr size_t kQueryCount = 0xa1f0;         // u8
constexpr size_t kQueries = 0xa1f4;            // records of 0x38 bytes (struct Query)
constexpr size_t kOccluders = 0xe5bc;          // 0x80 records of 0x34 bytes (struct Occluder)
constexpr size_t kOccluderCount = 0xffbc;      // u8
}  // namespace off

constexpr size_t kCandidateStride = 0x38;
constexpr size_t kQueryStride = 0x38;
constexpr size_t kOccluderStride = 0x34;

// Candidate record (0x5b0 + 0x38 i). The type mask +0x2a has one bit per pick type; 0x1106 / 0xc88 are the movement-like
// and projectile-like types the occlusion pass separates.
namespace cand {
constexpr size_t kHandle18 = 0x18, kHandle1c = 0x1c, kActorHandle = 0x24, kTypeMask = 0x2a, kFlags30 = 0x30;
}

// Every MSM2 call the ported functions make. Handles are the 4-byte values in the image (generation << 20 | index);
// actors and components are opaque nonzero ids, 0 for none.
struct Engine {
  virtual ~Engine() = default;
  virtual uint64_t ActorFromHandle(uint32_t handle) = 0;                  // 0x28a8970
  virtual uint64_t ComponentFromHandle(uint32_t handle) = 0;              // 0x29bd7b0
  virtual bool ComponentFlags(uint64_t component, uint32_t mask) = 0;     // 0xf6cb90: [component + 0x98] & mask
  virtual Vec3 ActorPosition(uint64_t actor) = 0;                         // 0x378800: [[actor] + 0x30]
  virtual float ComponentRadius(uint64_t component) = 0;                  // [component + 0x78]
};

// 0x10e5eb0: the occlusion pass (batch A through 0x10d83b0, after the update's 0x10e72b0 / 0x10e3bd0 / ... stages).
void Occlusion(uint8_t* processor, Engine& engine);

}  // namespace msm2::rt

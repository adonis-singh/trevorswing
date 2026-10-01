// DropoffHunter (hero component +0xe8, 0x4a0 bytes): a forward sweep and a row of downward probes along the
// hero's flat travel direction, collected into floor points and the first drop-off ahead. SwingPointHunter
// (0xf0bb50) and the swing physics (0xf0baa0 -> 0xf0b700) read the floor points. docs/re/dropoff-hunter.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::dropoff {

constexpr int kMaxProbes = 24;
constexpr uint32_t kNoProbe = 0xffff;

struct DropoffHunter {
  uint8_t _component[0x50];        // +0x00 component header (+0x10 transform, +0x25 flags)
  Vec3 start[kMaxProbes];          // +0x50 probe start points issued this frame
  Vec3 issuedStart[kMaxProbes];    // +0x170 start points of the probes being collected (batch 0xf0abd0)
  Vec3 point[kMaxProbes];          // +0x290 floor point per probe, 0 = none
  uint32_t handle[kMaxProbes];     // +0x3b0 probe handles
  uint32_t aheadHandle;            // +0x410 forward sweep handle
  Vec3 dir;                        // +0x414 flat travel direction
  Vec3 dropStart;                  // +0x420 issued start of the probe at the first drop-off
  Vec3 ref;                        // +0x42c hero position, then the issued start before the drop-off
  Vec3 dirRequest;                 // +0x438 direction used once when the velocity is small (x, z)
  uint32_t dirRequestOn;           // +0x444
  float dropDist;                  // +0x448 distance along dir to the first drop-off, -1 none
  float dropHeight;                // +0x44c its height (1e6 when that probe found no floor), -1 none
  float paramOverride[4];          // +0x450 forward length, start height, depth, radius; 1e30 = default
  int32_t countOverride;           // +0x460 probe count, 0 = default 10
  float param[4];                  // +0x464 parameters of the probes issued this frame
  int32_t count;                   // +0x474
  float issuedParam[4];            // +0x478 parameters of the collected probes
  int32_t issuedCount;             // +0x488
  float aheadDist;                 // +0x48c distance to the forward sweep hit along dir, 100 without one
  Vec3 dirOverride;                // +0x490
  uint8_t dirOverrideOn;           // +0x49c
  uint8_t _pad[3];
};
static_assert(offsetof(DropoffHunter, point) == 0x290 && offsetof(DropoffHunter, handle) == 0x3b0);
static_assert(offsetof(DropoffHunter, dirRequest) == 0x438 && offsetof(DropoffHunter, paramOverride) == 0x450);
static_assert(offsetof(DropoffHunter, issuedCount) == 0x488 && offsetof(DropoffHunter, dirOverrideOn) == 0x49c);
static_assert(sizeof(DropoffHunter) == 0x4a0);

// Engine state the issue reads.
struct DropoffHost {
  virtual void transform(float out[4][4]) = 0;  // hero world matrix [[D+0x10]]
  virtual bool suspended() = 0;  // HeroMacroState bits & 0x14004 (0x4: wall-run states): no probes this frame
  virtual bool swinging() = 0;   // HeroMacroState bits & 0x10001000 (0x1000: HeroStateSwing): 3 m up, 40 m deep
  virtual Vec3 velocity() = 0;                  // MoverStandard::GetVelocity 0x350f0e0(excludePlatform)
  virtual ~DropoffHost() = default;
};

// Async collision (MSM2: collision profile 10, the hero excluded, collision type 5 when HeroMoverManager
// +0xf10 is set, else 3; swinging adds flag 0x100). Handles as in attach.h's LineTestService.
struct ProbeService {
  virtual uint32_t sweep(const float from[3], const float to[3], float radius) = 0;
  virtual uint32_t ray(const float from[3], const float to[3]) = 0;
  // 0x2beead0: false for kNoProbe, generation 0 or an unfinished test.
  virtual bool ready(uint32_t handle) const = 0;
  // 0x2beea10 + hit position 0: false when the finished test hit nothing. The caller drops the handle.
  virtual bool hit(uint32_t handle, float pos[3]) const = 0;
  virtual ~ProbeService() = default;
};

// Constructor 0xf0ad20 on zero-filled component memory.
void init_dropoff(DropoffHunter& d);
// Activation, vtable slot 0 0xf0a980 (also links HeroPointerCache +0xe8 and +0x48, which the port does not model):
// dir = forward row of `m` (y kept), no probes in flight, no points, no drop-off, request and override off.
void activate_dropoff(DropoffHunter& d, const float m[4][4]);
// AsyncRequestCollision 0xf0af60 (batch 0xf0ab60).
void issue_probes(DropoffHunter& d, DropoffHost& host, ProbeService& probes);
// Batch 0xf0abd0: issuedStart = start.
void snapshot_starts(DropoffHunter& d);
// 0xf0c700 (batch 0xf0acb0): forward distance, floor points and the first drop-off. `m` = hero matrix.
void collect_probes(DropoffHunter& d, const float m[4][4], const ProbeService& probes);
// 0xf0bb50: highest floor point (y above 0) whose horizontal distance from `hero` is at most maxDist and whose
// squared distance is at least minDistSq; points are scanned in order and the scan stops at the first one
// beyond maxDist. Zero vector when none.
Vec3 highest_point(const DropoffHunter& d, const Vec3& hero, float maxDist, float minDistSq);
// 0xf0b700 (via 0xf0baa0): nearest floor point to `a` among the probes short of aheadDist - 2.
bool nearest_point(const DropoffHunter& d, const Vec3& a, Vec3* out);
// 0xf0bdd0 (0xf0bf60 on the actor's hunter): the drop-off ahead of `pos` (actor matrix row 3, x and z): false
// unless dropStart is short of aheadDist in xz, dropHeight exceeds minHeight and ref is within maxDist in xz; then
// *dist = that xz distance to ref, *height = dropHeight.
bool drop_edge(const DropoffHunter& d, const Vec3& pos, float maxDist, float minHeight, float* dist, float* height);

}  // namespace msm2::dropoff

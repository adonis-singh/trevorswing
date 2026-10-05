// MeleeSwingPointHunter: the hero component (ClassInfo 0xb1f40b0, 0x1a0 bytes, registration 0x108300) that finds
// the web point of the swing kick with rays around an aim point (docs/re/abilities/swing-kick.md). Its IronWhiplash
// half (aim bits 1/2: 0xf3d9e0 / 0xf3e1e0) is not ported: the batch bodies throw when those bits are set.
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::hunter {

// The component bytes the functions touch.
struct Hunter {
  uint8_t pad0[0x10];
  uint64_t owner;       // +0x10 the hero actor; its first qword is the world matrix pointer
  float timeScale;      // +0x18 the timers count dt * timeScale
  uint32_t handle;      // +0x1c component handle
  uint8_t pad20[5];
  uint8_t enable;       // +0x25 the batches run the instance with bit 0 set and bit 1 clear
  uint8_t pad26[0x48 - 0x26];
  uint64_t aim;         // +0x48 bit 0 swing kick aim, bits 1/2 IronWhiplash aims
  uint64_t found;       // +0x50 bit i: a result for aim bit i this frame
  float timer[3];       // +0x58 per aim bit; the aim bit clears when it runs out
  uint32_t f64;         // +0x64
  Vec3 result[3];       // +0x68 per aim bit
  uint32_t f8c;         // +0x8c
  uint32_t target;      // +0x90 object handle the aim point follows (0x28a8970), 0 none
  Vec3 point;           // +0x94 aim point
  uint32_t rays[24];    // +0xa0 swing kick ray handles issued last frame
  uint32_t rayCount;    // +0x100
  float cone;           // +0x104 half angle of the ray cone in degrees (30 when the aim passes a negative one)
  uint32_t iwTarget;    // +0x108 IronWhiplash
  Vec3 iwVel;           // +0x10c IronWhiplash heading
  uint32_t iwRays[15];  // +0x118 IronWhiplash
  uint32_t iwRays2[15]; // +0x154 IronWhiplash
  uint32_t iwCount2;    // +0x190 IronWhiplash count of iwRays2
  uint32_t iwCount;     // +0x194 IronWhiplash count of iwRays
  uint8_t pad198[8];
};
static_assert(offsetof(Hunter, owner) == 0x10 && offsetof(Hunter, timeScale) == 0x18 &&
              offsetof(Hunter, enable) == 0x25 && offsetof(Hunter, aim) == 0x48 && offsetof(Hunter, found) == 0x50 &&
              offsetof(Hunter, timer) == 0x58 && offsetof(Hunter, result) == 0x68 && offsetof(Hunter, target) == 0x90 &&
              offsetof(Hunter, point) == 0x94 && offsetof(Hunter, rays) == 0xa0 && offsetof(Hunter, rayCount) == 0x100 &&
              offsetof(Hunter, cone) == 0x104 && offsetof(Hunter, iwVel) == 0x10c && offsetof(Hunter, iwRays) == 0x118 &&
              offsetof(Hunter, iwRays2) == 0x154 && offsetof(Hunter, iwCount2) == 0x190 && sizeof(Hunter) == 0x1a0);

// Everything outside the component.
struct HunterEngine {
  // **(comp+0x10): the hero's world matrix, the identity .data 0xa019980 when the matrix pointer is null.
  virtual Mat4 HeroMatrix() = 0;
  // 0x28a8970(&handle): false without a slot; else *pos = the slot object's +0x30, or (-1048576, -1048576,
  // -1048576) (.data 0xac3cc60) when the slot has no object.
  virtual bool EntityPos(uint32_t handle, Vec3* pos) = 0;
  // Coll_IssueRay 0x2c006d0([0x9f57530], &out, q, from, to, 0, 2, "void __cdecl
  // MeleeSwingPointHunter::IssueSwingKickAsync(void)" .rdata 0x541b460: the query name) with the request q built as
  // 0x2bcdee0(q, 10) (preset 10: the targeting surface mask 0x10), 0x2bd6cd0(q, 0) (no exclusion set),
  // 0x2bd6bc0(q, comp+0x10) (leaves out the hero actor), q +0x14 bit 0 cleared (the set excludes); released with
  // 0x2bd6b90 after the rays. Returns the handle.
  virtual uint32_t IssueRay(const Vec3& from, const Vec3& to) = 0;
  // Coll_GetResult 0x2beea10(&handle) is non-null with a hit (result +0xa count != 0): *pos =
  // CollResult_HitPosition 0x2bf1a40(result, 0). The caller leaves the handle 0xffff as Coll_GetResult does.
  virtual bool RayHit(uint32_t handle, Vec3* pos) = 0;
  virtual void SetBatchFlags(uint16_t bits) = 0;    // 0x29ba9f0(comp, bits): the component batches run it
  virtual void ClearBatchFlags(uint16_t bits) = 0;  // 0x29ba130(comp, bits)
};

// 0xf3d860(comp, &p, cone, time): aim bit 0 at the point p for `time` seconds (timer +0x58), batch flags 1 and 0x10.
void AimPoint(Hunter& h, const Vec3& p, float cone, float time, HunterEngine& e);
// 0xf3d8f0(comp, handle, cone, time): the same aim at the object `handle` (the aim point follows it).
void AimTarget(Hunter& h, uint32_t handle, float cone, float time, HunterEngine& e);
// 0xf3d7a0: aim bit 0 cleared.
void Reset(Hunter& h);
// 0xf3d9b0(comp, i): aim bit i and result bit i (false for i < 0; i >= 64 throws).
bool HasResult(const Hunter& h, int32_t i);
// 0xf3d960(comp, out, i): result i (0..2; others throw).
Vec3 Result(const Hunter& h, int32_t i);

// 0xf3de10 IssueSwingKickAsync: rayCount = 0; with aim bit 0 the aim point follows its object, then 24 rays from the
// hero (+1.5 m) to the aim point (+1.5 m) plus 100 m along (0, 1, 0) turned about X by -cone..+cone deg in 4 steps
// and about Y by 0..5 * 0.628 rad.
void IssueSwingKickRays(Hunter& h, HunterEngine& e);
// 0xf3ed70: with aim bit 0, takes every ray's result; of the hits on the aim point's side of the hero (XZ) it keeps
// the one with the largest (dy / |d|)^2 * |d| (d = hit - aim point) as result 0 (result bit 0) when above 0.
void ReadSwingKickResults(Hunter& h, HunterEngine& e);

// The per-instance body of batch B 0xf3d2d0 (enabled instances): IssueSwingKickRays, then IronWhiplash's issue
// 0xf3d9e0 (iwCount/iwCount2 = 0; throws with aim bits 1/2).
void BatchIssue(Hunter& h, HunterEngine& e);
// The per-instance body of batch A 0xf3d350(comps, n, dt) (enabled instances): found = 0, ReadSwingKickResults,
// IronWhiplash's results 0xf3e1e0 (throws with aim bits 1/2), the three timers count down dt * timeScale (clearing
// their aim bit at 0), and with no aim bit left the batch flags 1 and 0x10 are cleared.
void BatchUpdate(Hunter& h, float dt, HunterEngine& e);

}  // namespace msm2::hunter

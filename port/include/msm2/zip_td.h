// HeroStateWebZip transition data, built by HeroTransitionManager TransitionWebZip 0x111b670 (HTM +0x3e0).
// RE notes: docs/re/webzip.md section 1.1. The other transitions 0x111b670 tries first (HTM vf +0x450 ...
// +0x3e8) and the input-mapping queries that gate it are the state machine's; this is the web-zip part.
#pragma once
#include <cstdint>

#include "msm2/abilities_swing_corner.h"
#include "msm2/math.h"
#include "msm2/zip_target.h"

namespace msm2::zip {

// Transition data (0xac bytes, ClassInfo 0xb2550a0). Unaligned fields, so kept as bytes.
//   +0x00 u32 type id (.data 0xb25511c), +0x04 u8 size 0xac, +0x05..+0x22 base TransitionData
//   +0x23 ZipTarget (0x64 bytes, below)
//   +0x87/+0x8b anim ids, +0x8f 0, +0x93 zip kind, +0x97 0, +0x9b re-zip count, +0x9f..+0xab 0
// Not written by the game (stack garbage in the request): +0x1d..+0x20, and the attach point of a side
// whose builder did not run (+0x3b..+0x46 left, +0x4f..+0x5a right).
struct ZipTD {
  uint8_t b[0xac];
};

// ZipTarget (0x64 bytes, td +0x23), 0x13932f0 init:
//   +0x00 u64 zip point handle, +0x08 0, +0x0c -1
//   +0x10 u64 left attach handle, +0x18 left point (entity-local when the handle is valid, else world)
//   +0x24 u64 right attach handle, +0x2c right point
//   +0x38 target, +0x44 normal, +0x4c 1.0 (overwritten by the normal), +0x50 vec (0 or cache +0xf0 +0xd24)
//   +0x5c zip point parameter, +0x60 flags
struct ZipTDInputs {
  uint32_t flags;      // edx of 0x111b670
  uint32_t tm_7d0;     // HTM +0x7d0 bits
  uint8_t tm_801;      // HTM +0x801
  float tm_7b4, tm_7bc;  // HTM +0x7b4 / +0x7bc horizontal velocity
  uint32_t tm_a7c;     // HTM +0xa7c zip kind
  float tm_a8c;        // HTM +0xa8c
  Vec3 cache_d24;      // [[HTM+0x658]+0xf0]+0xd24
  bool cache_1c0;      // [HTM+0x658]+0x1c0 != 0
  uint8_t tracker_76f; // [[HTM+0x658]+0x250]+0x76f
  const uint8_t* rezip;  // [[HTM+0x658]+0x260] +0x48..+0x63 (+0x48/+0x4c/+0x50 counts, +0x54, +0x60)
  const uint32_t* anim;  // r9: two anim ids, or null
  uint32_t td_type;    // .data 0xb25511c
};

struct ZipTDWorld {
  // 0x1148ac0(targeting, 0): the current target entry, or null.
  virtual const ZipEntry* Target() = 0;
  // 0xfa9d50 on the entry: the zip point handle resolves (0x34d2d20) to an object with flags bit 0.
  virtual bool ZipPointEntity(const uint32_t handle[2]) = 0;
  // 0x1393920: the zip point object (0x34d2d20) when its type (+0x5f) is 4: its matrix (+0x00) and the
  // local point 0x310f440(obj+0x80, t).
  virtual bool ZipPointFrame(const uint32_t handle[2], float t, Mat4& m, Vec3& local) = 0;
  // 0x28a8970(id) slot -> 0x34d2ea0 handle; 0 when 0x34d2c40 rejects it. The entity transform ([slot]) is
  // read only for a valid handle.
  virtual uint64_t AttachHandle(uint32_t id) = 0;
  virtual abilities::EntityTransform AttachEntity(uint32_t id) = 0;
  // 0x307ec20 on the global state .data 0xc149df8.
  virtual uint32_t Random() = 0;
};

// 0x13932f0 ZipTarget init (the attach points +0x18 and +0x2c are not written; 0 here).
void ZipTargetInit(uint8_t (&zt)[0x64]);
// 0x1393920(zt, actor (unused), handle, t, b18): zip point handle, +0x60 |= 2, bit 18 = b18, +0x5c = t, and the
// world point +0x38 when the handle's object is a zip point.
void SetZipPoint(uint8_t (&zt)[0x64], const uint32_t handle[2], float t, bool b18, ZipTDWorld& w);
// A zip point object's local point through its raw matrix (0x1393920, HeroStateSlingshotPlant 0x1310b20).
Vec3 ZipPointWorld(const Mat4& m, const Vec3& local);

// 0x111b85e: ZipTarget init and the flags from edx and HTM +0x7d0 / +0x801; the other transitions 0x111b670 tries
// (+0x430, +0x440, +0x3e8 TransitionSlingshot) receive it too.
void ZipTargetBuild(const ZipTDInputs& in, uint8_t (&zt)[0x64]);
// From 0x111b85e (ZipTarget init and flags) and 0x111bac8 (the web-zip branch) to the request: false when
// flags bit 1 or 3 is set, the re-zip tracker is not idle (+0x54 >= 1e-4) or there is no target entry.
bool BuildWebZipTD(const ZipTDInputs& in, ZipTDWorld& w, ZipTD& td);

// 0x111b670's input gate, before the other transitions it tries (HTM vf +0x450, +0x458, +0x3d8, then after the
// ZipTarget init +0x430, +0x440, +0x3f8, +0x400, +0x418, +0x428, +0x410, +0x3e8). The web-zip branch runs only
// when it passes. Actions: kWebZip (A), kAbilityMode (LB held; dev/zip-lb-1), kAimMode (LT).
constexpr uint32_t kActZip = 0x8eed688b, kActZipBlock = 0x20198eae, kActAim = 0x514d1888;
struct ZipInput {
  virtual bool Down(uint32_t action) = 0;                   // 0x1056910(input, action, 1)
  virtual bool Pressed(uint32_t action, float window) = 0;  // 0x1056720(input, action, window, 0, 0)
};
// Press window: 0.2 with flags bit 5, else 0xf3c840(type) (0.2 for the listed jump types, 0 for 0x3d, -1
// otherwise) with negatives replaced by 0.35.
float ZipPressWindow(uint32_t flags, uint32_t type);
// kActZip pressed within the window (or flags bit 0) while kActZipBlock is up, and kActAim up.
bool ZipInputGate(uint32_t flags, uint32_t type, ZipInput& in);

}  // namespace msm2::zip

// The participant's transform update of SyncedAnimManagerGame (0x369d6b0). Float compares are the disassembly's branches.
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

constexpr uint32_t kPlatformComponent = 0xc22cdf0;  // the entity's component the pending join asks (0x14c22cdf0)
constexpr uint32_t kRangeKey = 0x5dd4e5a5;          // the config range 0x3257000 is asked for
constexpr Vec3 kUnitScale = {1.0f, 1.0f, 1.0f};     // .rdata 0x837c650

template <class T> T Load(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void Store(uint8_t* p, const T& v) { __builtin_memcpy(p, &v, sizeof v); }

// The 0x78-byte block (a root pose) at record +0x228 and +0x2a0 as the update resets it: its byte 0 and the 0x74 bytes from +4
// are written (+1 .. +3 are not): zero with 1.0 at +0x10, +0x30, +0x4c and +0x68.
void ResetBlock(uint8_t* b) {
  b[0] = 0;
  __builtin_memset(b + 4, 0, 0x74);
  const float one = 1.0f;
  for (int off : {0x10, 0x30, 0x4c, 0x68}) Store(b + off, one);
}

// 0x28b67f0: copies byte 0 and bytes 4 .. 0x77 of a block.
void CopyBlock(uint8_t* dst, const uint8_t* src) {
  dst[0] = src[0];
  __builtin_memcpy(dst + 4, src + 4, 0x74);
}

}  // namespace

// 0x369d6b0
void UpdateParticipant(SyncedAnimManager& m, Participant& rec, SyncedEnv& env) {
  const uint8_t* const ent = env.Entity(&rec.id);
  if (ent == nullptr) return;
  void* const comp = env.Resolve(&rec.handle);
  sf limit = -1.0f;
  if (comp != nullptr && (rec.flags & 2) != 0) {
    const float t = env.LayerTime(comp, 0);
    rec.clipTime = t;
    limit = Retime(t, rec.startOffset, m.part[0].startOffset);
  } else {
    rec.clipTime = -1.0f;
  }
  ResetBlock(rec.raw + 0x228);
  ResetBlock(rec.raw + 0x2a0);
  __builtin_memset(rec.raw + 0x318, 0, 12);
  __builtin_memset(&rec.shift, 0, sizeof rec.shift);
  rec.clipLimit = float(limit);

  if ((rec.flags & 0x20) != 0) {
    // a pending join: the locator carried through the platform the entity stands on
    uint16_t selector;
    __builtin_memcpy(&selector, ent + 0x88, 2);
    void* const platform = selector > 0 ? env.ComponentFromTable(ent + 0x80, kPlatformComponent)
                                        : env.ComponentFromList(ent + 0x58, kPlatformComponent);
    if (platform != nullptr) {
      const uint32_t* const otherId = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(platform) + 0x88);
      if (env.Entity(otherId) != nullptr) {
        const Vec3 p = {rec.locator2.r[3].x, rec.locator2.r[3].y, rec.locator2.r[3].z};
        const Vec3 d = {rec.locator2.r[2].x, rec.locator2.r[2].y, rec.locator2.r[2].z};
        const Vec3 up = {rec.locator2.r[1].x, rec.locator2.r[1].y, rec.locator2.r[1].z};
        const Vec3 pos = env.PlatformPoint(platform, p);
        const Vec3 dir = env.PlatformDir(platform, p, d);
        rec.locator2 = BasisFromDirPos(pos, dir, up);
      }
    }
    rec.xform = rec.locator2;
    return;
  }

  rec.localPoint = {0.0f, 0.0f, 0.0f};
  Vec3 q;
  if (env.PlatformQuery(&q)) rec.localPoint = q;
  rec.locator2 = env.ActorMatrix(ent);
  rec.xform = rec.locator2;
  rec.xformCopy = rec.locator2;
  if (comp != nullptr) {
    CopyBlock(rec.raw + 0x228, static_cast<const uint8_t*>(comp) + 0x538);
    CopyBlock(rec.raw + 0x2a0, static_cast<const uint8_t*>(comp) + 0x5b0);
    if ((rec.flags & 0x40) != 0 && (Load<uint32_t>(static_cast<const uint8_t*>(comp) + 0x48) & 0x1004) != 0) return;
  }

  bool ready = false;  // reaches the root-motion section
  const uint8_t flags = rec.flags;
  if ((flags & 2) != 0 && (rec.kind == 0 || (flags & 0x80) != 0)) ready = true;
  else ready = env.ParticipantReady(m, ent);
  if (ready && comp != nullptr) {
    const sf t = env.LayerTime(comp, 0);
    if (t > sf(0.0f)) {
      if ((rec.flags & 0x40) == 0) {
        const uint8_t* const graph = env.LookupOwner(env.GraphHandle(comp, 0));
        const uint8_t* const ent2 = env.Entity(&rec.id);
        const sf from = env.ConfigRange(ent2, graph, kRangeKey);
        if (from >= sf(0.0f) && sf(rec.clipTime) > from) env.RootDelta(comp, rec.raw + 0x228, float(from), rec.clipTime);
      }
      // the entity's rotation and offset carried by the root motion block, on the locator
      const uint8_t* const object = Load<const uint8_t*>(ent);
      const Vec3 s = object != nullptr ? Load<Vec3>(object + 0x70) : kUnitScale;
      Mat4 a = QuatToMat4(rec.quatC);
      a.r[3] = {float(sf(rec.posC.x) * sf(s.x)), float(sf(s.y) * sf(rec.posC.y)), float(sf(s.z) * sf(rec.posC.z)), 1.0f};
      Mat4 r = Mul(a, rec.locator2);
      const Vec4 r0 = Normalize4(r.r[0]), r1 = Normalize4(r.r[1]), r2 = Normalize4(r.r[2]);
      rec.xform = {{r0, r1, r2, r.r[3]}};
    }
  }
  env.AdjustParticipant(m, ent, rec);
  const sf x = sf(rec.shift.x) + sf(rec.xform.r[3].x);
  const sf y = sf(rec.shift.y) + sf(rec.xform.r[3].y);
  const sf z = sf(rec.xform.r[3].z) + sf(rec.shift.z);
  rec.xform.r[3] = {float(x), float(y), float(z), 1.0f};
  rec.xformCopy = rec.xform;
}

}  // namespace msm2::syncanim

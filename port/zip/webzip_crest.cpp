// HeroTransitionManager vf129 0x111d9d0: ledge crest, point launch or AutoLaunchSling from the perch target.
#include <cstring>

#include "msm2/zip_crest.h"

namespace msm2::zip {
namespace {

template <class T>
void put(uint8_t* p, size_t off, T v) {
  std::memcpy(p + off, &v, sizeof v);
}
template <class T>
T get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

bool bit(uint32_t v, int i) { return (v >> i) & 1; }

}  // namespace

bool CrestTransition(const CrestInputs& in, CrestWorld& w, ZipTDWorld& zw) {
  if (in.tm_7ff & 4) return false;
  if (bit(in.tm_7c0, 28) || bit(in.tm_7c4, 3) || bit(in.tm_7c4, 2) || bit(in.tm_7d0, 8)) return false;
  if (!w.SwingHeld() && in.now > in.tm_a90) return false;
  const uint8_t* rec = w.PerchTarget();
  if (!rec) return false;
  const Vec3 t = get<Vec3>(rec, 0xc4);
  const float dz = t.z - in.hero_pos.z, dx = t.x - in.hero_pos.x, dy = t.y - in.hero_pos.y;
  const float dxz = float(LenXZ_MaxZX(dx, dz));
  const float high = Ramp(dxz, 1.0f, 10.0f) * 3.0f + 2.0f;
  const bool above = dy > high;
  const float speed = float(LenXZ_MaxXZ(in.vel_x, in.vel_z));
  const float f318 = Ramp(speed, 14.0f, 26.0f) * 10.0f + 12.0f;

  if (bit(in.tm_7d0, 12) && !in.arg) {
    if (dy > 2.0f) {
      // 0x12168c0 LedgeCrestTD_Init, then the fields from the record.
      uint8_t td[0x54] = {};
      put(td, 0x00, kTdTypeLedgeCrest);
      td[4] = 0x54;
      std::memcpy(td + 0x24, rec + 0x8c, 8);
      std::memcpy(td + 0x2c, rec + 0x94, 4);
      td[0x30] = rec[0x98];
      put(td, 0x34, 0x603156fdu);
      put(td, 0x38, Norm(Vec3{dx, 0.0f, dz}));
      put(td, 0x44, 6.0f);
      put(td, 0x48, FloatFromBits(0x3ee147ae));
      put(td, 0x4c, f318);
      put(td, 0x50, 2.0f);
      return w.RequestLedgeCrest(td);
    }
  } else if (dxz >= 6.0f || dy >= 1.5f) {
    uint8_t zt[0x64];
    ZipTargetInit(zt);
    SetZipPoint(zt, reinterpret_cast<const uint32_t*>(rec + 0x8c), get<float>(rec, 0x94), rec[0x98] != 0, zw);
    // 0x13934b0: the right attach point is a world point.
    std::memcpy(zt + 0x2c, rec + 0x5c, 12);
    put(zt, 0x24, uint64_t{0});
    put(zt, 0x60, get<uint32_t>(zt, 0x60) | 0x2000);
    uint8_t td[0xb4] = {};
    put(td, 0x00, kTdTypeAutoLaunchSling);
    td[4] = 0xb4;
    std::memcpy(td + 0x23, zt, sizeof zt);
    put(td, 0x93, in.tm_a7c);
    put(td, 0x97, 4u);
    put(td, 0x9b, 0u);
    put(td, 0xac, f318);
    td[0xb0] = above;
    return w.RequestSling(td);
  }
  if (dxz >= 4.0f) return false;
  return w.PointLaunch();
}

}  // namespace msm2::zip

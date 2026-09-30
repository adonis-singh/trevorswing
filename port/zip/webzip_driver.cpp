// HeroStateWebZipLocal (driver) OnEnter 0x1394260 (docs/re/webzip.md section 4).
#include <cstring>

#include "msm2/zip.h"

namespace msm2::zip {
namespace {

template <class T>
T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
uint8_t bit(uint32_t f, int n) { return (f >> n) & 1; }

}  // namespace

void DriverEnter(WebZipDrv& d, const uint8_t* td, const Vec3& hero_pos, const Vec3& mover_vel, uint8_t mover_744) {
  const uint8_t* t = td + 0x23;
  uint32_t f = rd<uint32_t>(t, 0x60);
  d.aimed = bit(f, 1);
  d.f300 = bit(f, 2);
  d.f2fc = bit(f, 0);
  d.f2fd = bit(f, 25);
  d.f2fe = bit(f, 21);
  d.f30b = bit(f, 18);
  d.ground_cfg = bit(f, 23);
  d.f301 = bit(f, 3);
  d.f304 = bit(f, 5);
  d.f305 = bit(f, 6);
  d.f306 = bit(f, 10);
  d.f307 = t[0x63] & 1;
  d.f308 = bit(f, 11);
  d.target = rd<Vec3>(t, 0x38);
  d.td_67 = rd<Vec3>(t, 0x44);
  d.td_hdl = rd<uint64_t>(t, 0);
  d.td_2b = rd<uint32_t>(t, 8);
  d.td_2f = rd<uint32_t>(t, 0xc);
  d.td_7f = rd<float>(t, 0x5c);
  d.f316 = bit(f, 13);
  d.f315 = bit(f, 12);
  d.td_93 = rd<uint32_t>(td, 0x93);
  d.td_8b = rd<uint32_t>(td, 0x8b);
  d.td_8f = rd<uint32_t>(td, 0x8f);
  d.td_a3 = rd<uint32_t>(td, 0xa3);
  d.u2e0 = -1e30f;
  d.full_dir = bit(rd<uint32_t>(td, 0xa8), 2);
  d.probe_170 = 1e30f;
  d.ceiling = 1e30f;
  d.h140 = 0xffff;
  d.probe_low = 1e30f;
  d.wall_dist = 1e30f;
  d.h144 = 0xffff;
  d.f303 = 0;
  d.f302 = (t[0x60] & 0x30) != 0;
  Vec3 dv{d.target.x - hero_pos.x, d.target.y - hero_pos.y, d.target.z - hero_pos.z};
  if (!d.full_dir) dv.y = 0.0f;
  d.dir = Norm(dv);
  d.dir0 = d.dir;
  d.ratio = 1.0f;
  d.exited = 0;
  d.f310 = 0;
  d.f311 = 0;
  d.f312 = 1;
  d.f313 = 0;
  d.f314 = 0;
  d.rezip_count = rd<uint32_t>(td, 0x9b);
  d.vin = mover_vel;
  d.f309 = bit(f, 15) && d.td_2b != 0;
  d.f30a = mover_744;
  d.u28c = 0;
  d.fan_checked = 0;
  d.fan_on = 0;
  std::memset(d.fan_h, 0, sizeof d.fan_h);
}

float ExitAirTime(float vy, float rise_gravity, float fall_gravity) {
  float x = vy / rise_gravity;
  float k = rise_gravity / fall_gravity;
  return k * x + x;
}

}  // namespace msm2::zip

// HostPredict (gta/plugin/src/msm2host/predict.cpp) over an analytic world: a floor at y = 0 and a ceiling at
// y = 30. Falls from random heights with random horizontal speeds: the first call issues the casts, the second reads
// them and must land on the floor with the ballistic time; the ceiling height comes from the up rays. Then the air
// processor frame (HostPredict::air) from one frame's displacement.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "msm2/math.h"
#include "msm2/state_fall_proc.h"
#include "predict.h"

using namespace msm2;
using namespace msm2host;

namespace {

struct Slab final : World {
  float floor = 0.0f, ceiling = 30.0f;
  void gather(Vec3, float, std::vector<Volume>&) override {}
  Mat4 entityTransform(int) override { return {}; }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    const float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
    for (float plane : {floor + r, ceiling - r}) {
      if ((a.y - plane) * (b.y - plane) > 0.0f || a.y == b.y) continue;
      const float t = (a.y - plane) / (a.y - b.y);
      const bool up = plane > floor + r;
      hit = {{a.x + (b.x - a.x) * t, up ? ceiling : floor, a.z + (b.z - a.z) * t}, {0.0f, up ? -1.0f : 1.0f, 0.0f},
             t * len, 0, false};
      return true;
    }
    return false;
  }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
};

}  // namespace

int main() {
  Slab world;
  alignas(16) uint8_t mover[0x780] = {};
  uint64_t fails = 0, n = 0;
  for (int i = 0; i < 200; i++) {
    const float h = 1.0f + 0.12f * float(i % 100), vx = float(i % 7) - 3.0f, vz = float(i % 5) * 0.5f;
    const float g = 15.0f + float(i % 3) * 5.0f;
    HostPredict p;
    p.reset(true);
    predict::PredictArgs a{{10.0f, h, -4.0f}, {vx, 0.0f, vz}, -g, 1e30f, 0.3f, nullptr, 0.0f, 1};
    p.predict(world, mover, a);
    const bool hit = p.predict(world, mover, a);
    const auto& r = p.result();
    const float want = std::sqrt(2.0f * h / g);
    const bool ok = hit && std::fabs(r.timeToLand - want) < 1e-3f && std::fabs(r.land.y - 0.0f) < 1e-4f &&
                    std::fabs(r.normal.y - 1.0f) < 1e-6f && std::fabs(r.ceilUp - 30.0f) < 1e-4f;
    if (!ok && fails++ < 8)
      std::printf("case %d: h %g hit %d timeToLand %g want %g land.y %g ceilUp %g\n", i, h, hit, r.timeToLand, want,
                  r.land.y, r.ceilUp);
    n++;
  }
  // HostPredict::air on a processor image: the displacement of one frame gives +0x40c / +0x3dc, and vf28 0x12dce10
  // reads the ballistic time from the feet + 0.05 up. On the ground the vertical part is removed (normal (0, 1, 0)).
  uint64_t airFails = 0, airN = 0;
  for (int i = 0; i < 200; i++) {
    const float h = 1.0f + 0.12f * float(i % 100), vx = float(i % 7) - 3.0f, vy = float(i % 9) - 2.0f,
                vz = float(i % 5) * 0.5f, g = 15.0f + float(i % 3) * 5.0f;
    const double dt = 1.0 / (30.0 + double(i % 4) * 15.0);
    const bool ground = i % 10 == 0;
    alignas(16) uint8_t proc[0x4e8] = {};
    auto& p = *reinterpret_cast<state::FallProc*>(proc);
    p.dtScale = 1.0f;
    p.f3b8 = g;
    std::memset(mover, 0, sizeof mover);
    mover[0x45d] = ground;
    const float up[3] = {0.0f, 1.0f, 0.0f};
    std::memcpy(mover + 0x3f4, up, sizeof up);
    const float fdt = float(dt);
    const Vec3 disp{vx * fdt, vy * fdt, vz * fdt}, feet{10.0f, h, -4.0f};
    HostPredict hp;
    hp.reset(true);
    hp.air(world, mover, p, feet, disp, dt);
    hp.air(world, mover, p, feet, disp, dt);
    const float k = 1.0f / fdt, wvy = ground ? 0.0f : k * disp.y, y0 = h + 0.05f;
    const float want = (wvy + std::sqrt(wvy * wvy + 2.0f * g * y0)) / g;
    const bool ok = p.vel.x == k * disp.x && p.vel.y == k * disp.y && p.vel.z == k * disp.z &&
                    p.vy == k * disp.y - fdt * g * 0.5f && std::fabs(p.timeToLand - want) < 2e-3f &&
                    state::JumpVf28(p) == p.timeToLand && p.landPoint.y == 0.0f;
    if (!ok && airFails++ < 8)
      std::printf("air case %d: h %g vy %g ground %d timeToLand %g want %g vf28 %g land.y %g\n", i, h, vy, ground,
                  p.timeToLand, want, state::JumpVf28(p), p.landPoint.y);
    airN++;
  }
  std::printf("host_predict: %llu falls, %llu mismatches; air frames %llu, %llu mismatches -> %s\n",
              (unsigned long long)n, (unsigned long long)fails, (unsigned long long)airN,
              (unsigned long long)airFails, fails || airFails ? "FAIL" : "PASS");
  return fails || airFails ? 1 : 0;
}

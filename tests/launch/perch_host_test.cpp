// GTA host perch targeting (gta/plugin/src/msm2host/perch.{h,cpp}) on Linux over the LS LedgePaths
// (data/gta/ledgepaths/gta_ledgepaths.tslp) with the tuning snapshot data/gta/tuning/perch.tpt
// (gta/plugin/tools/perch_tuning.py). No collision (every sweep and ray is clear). The target is read as the launch
// TM reads it (resolvedTarget on the next frame).
//
// For every 7th roof-edge path (perch type 3), on both sides of its middle point p: the hero 14 m out and 8 m below
// p facing it, the camera 3 m behind and 1.5 m above the hero looking at p; four frames from reset. View as the
// context snapshot 0x11414b0 lays it out (measured on dev/launch-12): hero matrix +0x00, camera matrix +0x40,
// transposed camera +0x80, camera rows again +0xa4, Origin +0xd4 = hero + 1.1 up, Forward +0xe4 = (-side.z, 0,
// side.x), FOV +0xf0 = 62, MinHeight +0x1ac = -1e30, flags clear (airborne).
// Checked: no host query throws; a selected target names a LedgePath and lies within 0.5 m of it; two runs give the
// same targeting bytes. Printed: how often a target is selected and how often it is the aimed path.
// Usage: perch_host <file.tslp> <perch.tpt>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "ledgeworld.h"
#include "perch.h"
#include "recording.h"

using msm2::Vec3;
using namespace msm2::launch;

namespace {

struct ClearWorld final : msm2host::World {
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override {}
  bool ray(Vec3, Vec3, msm2host::RayHit&) override { return false; }
  bool sweep(Vec3, Vec3, float, msm2host::RayHit&) override { return false; }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  msm2::Mat4 entityTransform(int) override { throw std::logic_error("no entities"); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 norm(Vec3 a) { return mul(a, 1.0f / std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z)); }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 pos(const tslp::Point& p) { return {p.pos[0], p.pos[1], p.pos[2]}; }

void put(TargetingView& v, size_t off, Vec3 a, float w) {
  const float f[4] = {a.x, a.y, a.z, w};
  std::memcpy(reinterpret_cast<uint8_t*>(&v) + off, f, sizeof f);
}

TargetingView makeView(Vec3 hero, Vec3 heroFwd, Vec3 cam, Vec3 look) {
  TargetingView v{};
  const Vec3 up{0.0f, 1.0f, 0.0f};
  put(v, 0x00, {heroFwd.z, 0.0f, -heroFwd.x}, 0.0f);
  put(v, 0x10, up, 0.0f);
  put(v, 0x20, heroFwd, 0.0f);
  put(v, 0x30, hero, 1.0f);
  const Vec3 f = norm(sub(look, cam));
  const Vec3 s = norm(cross(up, f));
  const Vec3 u = cross(f, s);
  put(v, 0x40, s, 0.0f);
  put(v, 0x50, u, 0.0f);
  put(v, 0x60, f, 0.0f);
  put(v, 0x70, cam, 1.0f);
  const float basis[9] = {s.x, u.x, f.x, s.y, u.y, f.y, s.z, u.z, f.z};
  std::memcpy(v.Basis, basis, sizeof basis);
  put(v, 0xa4, s, 0.0f);
  put(v, 0xb4, u, 0.0f);
  put(v, 0xc4, f, 0.0f);
  v.Origin = add(hero, {0.0f, 1.1f, 0.0f});
  v.Forward = norm({-s.z, 0.0f, s.x});
  v.OverrideAngle = 62.0f;
  v.MinHeight = -1e30f;
  return v;
}

struct Stats {
  uint64_t scenarios = 0, selected = 0, aimed = 0;
};

// Runs every scenario from a fresh HostPerch; appends the targeting bytes after each scenario to `out`. ground: view
// +0x1e7 set, which selects the alternate builder 0x10c2ca0 and its ledge snap 0x1457b40.
Stats run(const char* tuning, tslp::LedgeWorld& world, bool ground, std::vector<uint8_t>& out) {
  const tslp::View& v = world.view();
  msm2host::HostPerch perch(tuning, world);
  ClearWorld cw;
  Stats st;
  uint32_t frame = 1000;
  for (uint32_t i = 0; i < v.header->path_count; i += 7) {
    const tslp::Path& path = v.paths[i];
    if (path.perch_type != 3 || path.point_count < 2) continue;
    const uint32_t k = path.point_count / 2;
    const Vec3 p = pos(v.points[path.first_point + k]);
    const Vec3 q = pos(v.points[path.first_point + (k == path.point_count - 1 ? k - 1 : k + 1)]);
    const Vec3 t = sub(q, p);
    const Vec3 n = norm({t.z, 0.0f, -t.x});
    for (float side : {1.0f, -1.0f}) {
      const Vec3 hero = add(add(p, mul(n, 14.0f * side)), {0.0f, -8.0f, 0.0f});
      const Vec3 fwd = mul(n, -side);
      const Vec3 cam = add(sub(hero, mul(fwd, 3.0f)), {0.0f, 1.5f, 0.0f});
      TargetingView view = makeView(hero, fwd, cam, p);
      view.Ground1e7 = ground;
      perch.reset();
      for (int f = 0; f < 4; f++) {
        msm2host::PerchFrame pf{&view, hero, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0.5f, 1.0f / 30.0f, frame++};
        perch.update(pf, cw);
        perch.issue(pf, cw);
      }
      st.scenarios++;
      const PerchRecord* r = perch.resolvedTarget(frame);
      const auto* bytes = reinterpret_cast<const uint8_t*>(&perch.targeting());
      out.insert(out.end(), bytes, bytes + sizeof(PerchTargeting));
      if (!r) continue;
      st.selected++;
      if (r->Id == 0 || r->Id > v.header->path_count) {
        std::fprintf(stderr, "path %u: target id %u is not a LedgePath\n", i, r->Id);
        std::abort();
      }
      const float tp[3] = {r->Target.x, r->Target.y, r->Target.z};
      const tslp::Closest c = v.closest(r->Id - 1, tp);
      if (!(c.dist2 <= 0.25f)) {
        std::fprintf(stderr, "path %u: target %.3f %.3f %.3f is %.3f m off LedgePath %u\n", i, tp[0], tp[1], tp[2],
                     std::sqrt(c.dist2), r->Id - 1);
        std::abort();
      }
      st.aimed += r->Id == i + 1;
    }
  }
  return st;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  for (bool ground : {false, true}) {
    std::vector<uint8_t> a, b;
    const Stats st = run(argv[2], world, ground, a);
    run(argv[2], world, ground, b);
    if (a != b) {
      size_t at = 0;
      while (a[at] == b[at]) at++;
      std::fprintf(stderr, "two runs differ: scenario %zu, targeting +0x%zx\n", at / sizeof(PerchTargeting),
                   at % sizeof(PerchTargeting));
      std::abort();
    }
    std::printf("perch_host %s: %llu scenarios, %llu with a target (%llu the aimed path), targeting bytes equal over "
                "two runs\n",
                ground ? "grounded (alternate builder, ledge snap)" : "airborne", (unsigned long long)st.scenarios,
                (unsigned long long)st.selected, (unsigned long long)st.aimed);
  }
  return 0;
}

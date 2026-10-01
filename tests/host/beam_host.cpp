// GTA host perching (gta/plugin/src/msm2host/beam.{h,cpp}) on Linux over the LS LedgePaths
// (data/gta/ledgepaths/gta_ledgepaths.tslp) with the snapshot data/gta/tuning/beam.tsbm (gta/plugin/tools/beam_tuning.py)
// and the hero graph of GraphSwingAnim(data/anim/graph).
//
// Scenarios on every 5th path with a perch type, at the path point closest to its middle point:
//   air:  point perches (type 4; types 1 and 3 need the perch button, which this test has no input for): the hero
//         0.4 m above and 0.3 m beside the point, falling at 5 m/s, through perchEntry (PerchEnter), then frames.
//   idle: every perch type: idleEntry (TransitionBeamIdle flags 0) with the hero on the point.
// Frames at 30 Hz: graph Advance, then perchEntry / idleEntry or frame(); the hero takes pose(). From 2 s in BeamIdle
// on, the host takes the ground jump.
// Checked: no host query throws; every air entry hands over to BeamIdle within 3 s with the hero within 0.5 m of
// the perch point, and every scenario holds the hero within 0.01 m of it from 0.5 s in BeamIdle until the jump; the jump is
// type 3 (0x1c on point perches) with flags 0x104 (| 2 for type 3); the poses are finite and two runs give the
// same pose bytes. Printed: scenarios per kind, hand-offs, drops to fall, jumps, the largest hold distance.
// Usage: beam_host <file.tslp> <beam.tsbm> <data/anim/graph>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "beam.h"
#include "ledgeworld.h"
#include "msm2/ledge.h"
#include "msm2/zip_perch.h"
#include "recording.h"
#include "swing_anim_graph.h"

using msm2::Mat4;
using msm2::Vec3;
namespace st = msm2::state;
namespace lg = msm2::ledge;

namespace {

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
float dist(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

struct Host final : msm2host::BeamHost {
  bool takeJump = false;
  int jumps = 0, falls = 0;
  uint8_t jumpType = 0;
  uint32_t jumpFlags = 0;
  bool groundJump(uint8_t type, uint32_t flags, const Vec3*, const st::SwingJumpData&, float) override {
    if (!takeJump) return false;
    jumps++;
    jumpType = type;
    jumpFlags = flags;
    return true;
  }
  bool jump(float) override { return false; }
  bool fall(const Vec3&) override {
    falls++;
    return true;
  }
  bool webZip(uint32_t) override { return false; }
  void addLock(uint32_t, uint32_t, float) override { locks++; }
  int locks = 0;
};

struct Stats {
  uint64_t air = 0, idle = 0, handoffs = 0, falls = 0, jumps = 0;
  uint64_t kinds[8] = {};
  float worstHold = 0.0f;
};

[[noreturn]] void fail(uint32_t path, const char* what, const char* msg) {
  std::fprintf(stderr, "path %u %s: %s\n", path, what, msg);
  std::abort();
}

Stats run(const char* tuning, const char* graphDir, tslp::LedgeWorld& world, std::vector<uint8_t>& out) {
  const tslp::View& v = world.view();
  msm2host::GraphSwingAnim anim(graphDir);
  msm2host::HostBeam beam(tuning, world, anim);
  Stats s;
  const float dt = 1.0f / 30.0f;
  double now = 100.0;
  for (uint32_t i = 0; i < v.header->path_count; i += 5) {
    const tslp::Path& path = v.paths[i];
    if (path.perch_type == 0 || path.point_count < 2) continue;
    const lg::CurveXform& x = world.xform(i);
    const tslp::Point& mid = v.points[path.first_point + path.point_count / 2];
    float t, d;
    if (x.curve.ctype == 2)
      lg::ClosestPolylineWorld(x, {mid.pos[0], mid.pos[1], mid.pos[2]}, &t, &d);
    else
      lg::ClosestSplineWorld(x, {mid.pos[0], mid.pos[1], mid.pos[2]}, &t, &d, 1);
    lg::Entry e{};
    lg::SetRef(e, i + 1, t, 0, nullptr, world);
    const Vec3 point = e.point;
    for (const bool air : {true, false}) {
      if (air && path.perch_type != 4) continue;
      const char* what = air ? "air" : "idle";
      (air ? s.air : s.idle)++;
      s.kinds[path.perch_type & 7]++;
      beam.reset();
      Host h;
      st::TransitionManager tm{};
      Vec3 hero = air ? Vec3{point.x + 0.3f * e.side.x, point.y + 0.4f, point.z + 0.3f * e.side.z} : point;
      Mat4 H = msm2::BasisFromDirPos(hero, {e.tangent.x, 0.0f, e.tangent.z}, {0.0f, 1.0f, 0.0f});
      Vec3 vel = air ? Vec3{0.0f, -5.0f, 0.0f} : Vec3{0.0f, 0.0f, 0.0f};
      double idleSince = -1.0;
      bool left = false;
      for (int f = 0; f < 200; f++, now += dt) {
        anim.frameStart(dt);
        tm.pos = pos(H);
        msm2host::BeamFrame bf{};
        bf.now = now;
        bf.dt = dt;
        bf.hero = H;
        bf.moverVel = vel;
        bf.tm = &tm;
        h.takeJump = idleSince >= 0.0 && now - idleSince >= 2.0;
        if (f == 0) {
          bool entered;
          if (air) {
            msm2::launch::PerchRecord rec{};
            rec.Type = 3;
            rec.Kind = path.perch_type;
            msm2::zip::StoreEntry(rec, e);
            entered = beam.perchEntry(bf, &rec, false, h);
          } else {
            entered = beam.idleEntry(bf, i + 1, t, 0, 0, 0.0f, h);
          }
          if (!entered) fail(i, what, "entry declined");
        } else if (!beam.frame(bf, h)) {
          left = true;
          break;
        }
        H = beam.pose();
        vel = beam.velocity();
        const Vec3 p = pos(H);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) fail(i, what, "pose not finite");
        const auto* b = reinterpret_cast<const uint8_t*>(&H);
        out.insert(out.end(), b, b + sizeof H);
        if (beam.state() == msm2host::HostBeam::State::BeamIdle) {
          if (idleSince < 0.0) {
            idleSince = now;
            if (air) {
              s.handoffs++;
              if (dist(p, point) > 0.5f) fail(i, what, "hero more than 0.5 m from the perch point at the hand-off");
            }
          }
          if (now - idleSince >= 0.5) {
            const float hold = dist(p, point);
            if (hold > 0.01f) fail(i, what, "hero off the perch point in BeamIdle");
            s.worstHold = std::fmax(s.worstHold, hold);
          }
        } else if (f >= 90) {
          fail(i, what, "no hand-off to BeamIdle within 3 s");
        }
      }
      s.falls += h.falls;
      if (h.falls) continue;
      if (!left || h.jumps != 1) fail(i, what, "no ground jump");
      const bool point4 = path.perch_type == 4;
      if (h.jumpType != (point4 ? 0x1c : 3) || h.jumpFlags != (point4 ? 0x104u : 0x106u))
        fail(i, what, "jump type or flags");
      s.jumps++;
    }
  }
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  std::vector<uint8_t> a, b;
  const Stats s = run(argv[2], argv[3], world, a);
  run(argv[2], argv[3], world, b);
  if (a != b) {
    std::fprintf(stderr, "two runs differ\n");
    std::abort();
  }
  std::printf("beam_host: %llu air and %llu idle scenarios (kinds 1/3/4: %llu/%llu/%llu), %llu hand-offs to BeamIdle, "
              "%llu drops to fall, %llu jumps, hero at most %.4f m from the perch point in BeamIdle, pose bytes equal "
              "over two runs\n",
              (unsigned long long)s.air, (unsigned long long)s.idle, (unsigned long long)s.kinds[1],
              (unsigned long long)s.kinds[3], (unsigned long long)s.kinds[4], (unsigned long long)s.handoffs,
              (unsigned long long)s.falls, (unsigned long long)s.jumps, s.worstHold);
  return 0;
}

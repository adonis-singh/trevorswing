// GTA host perching (gta/plugin/src/msm2host/beam.{h,cpp}) on Linux over the LS LedgePaths
// (data/gta/ledgepaths/gta_ledgepaths.tslp) with the snapshot data/gta/tuning/beam.tsbm (gta/plugin/tools/beam_tuning.py),
// the pad through HostTmInput (data/gta/tuning/buttons.tbc) and the hero graph of GraphSwingAnim(data/anim/graph).
//
// Scenarios on every 5th path with a perch type, at the path point closest to its middle point:
//   air:    point perches (type 4; types 1 and 3 need the perch button): the hero 0.4 m above and 0.3 m beside the
//           point, falling at 5 m/s, through perchEntry (PerchEnter), then frames. From 2 s in BeamIdle on, the
//           host takes the ground jump.
//   jump:   point perches, a shallow entry (0.2 m above, 0.45 m back along the path, moving 2 m/s along it and
//           3 m/s down) with the stick along the path and A pressed on frames 20 and 21: PerchEnter's own jump
//           (ready at frame 34; a press on frames 2 and 3 is past the gate's 0.75 s window and gives the charge jump).
//   charge: as jump without the press: PerchEnter's charge jump.
//   idle:   every perch type: idleEntry (TransitionBeamIdle flags 0) with the hero on the point; the ground jump
//           from 2 s in BeamIdle on.
//   walk:   every perch type, idleEntry on the point with ground (a half plane at the point's height) on the path's
//           +side and the stick pushed fully that way: HeroBeamCollision finds the +side clear and BeamIdle walks off
//           into HeroStateRun (type 0x18, speed 0.4, toward the stick) after sideWalkoffInputTime, unless the path
//           has no side exit (flags bit 8), where the hero stays perched for the 200 frames.
// Frames at 30 Hz: pad, graph Advance, then perchEntry / idleEntry or frame(); the hero takes pose().
// The world has no geometry except the walk scenario's ground.
// Checked: no host query throws; every air entry hands over to BeamIdle within 3 s with the hero within 0.5 m of
// the perch point, and every air and idle scenario holds the hero within 0.01 m of it from 0.5 s in BeamIdle until
// the jump; the BeamIdle jump is type 3 (0x1c on point perches) with flags 0x104 (| 2 for type 3); jump leaves
// PerchEnter with type 0x1e flags 5, charge with type 0x1c flags 0x104; walk leaves through run() with the request
// above and skips the perched path for 1.25 s, not before sideWalkoffInputTime in BeamIdle; the poses are finite and two runs give the
// same pose bytes. Printed: scenarios per kind, hand-offs, drops to fall, jumps, the largest hold distance.
// Usage: beam_host <file.tslp> <beam.tsbm> <buttons.tbc> <data/anim/graph>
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
#include "tminput.h"

using msm2::Mat4;
using msm2::Vec3;
namespace st = msm2::state;
namespace lg = msm2::ledge;

namespace {

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
float dist(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// Ground on one side of a ledge: the half plane y = height where (p - point) . side > 0.
struct SideGround final : msm2host::World {
  bool on = false;
  Vec3 point{}, side{};
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override {}
  bool ray(Vec3, Vec3, msm2host::RayHit&) override { return false; }
  bool sweep(Vec3 a, Vec3 b, float radius, msm2host::RayHit& hit) override {
    if (!on || !(a.y - radius >= point.y) || !(b.y - radius <= point.y) || a.y == b.y) return false;
    const float t = (a.y - radius - point.y) / (a.y - b.y);
    const Vec3 c{a.x + t * (b.x - a.x), point.y, a.z + t * (b.z - a.z)};
    if (!((c.x - point.x) * side.x + (c.z - point.z) * side.z > 0.0f)) return false;
    hit = {};
    hit.pos = c;
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = t * dist(a, b);
    return true;
  }
  Mat4 entityTransform(int) override { return msm2::BasisFromDirPos({}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

struct Host final : msm2host::BeamHost {
  bool takeJump = false;
  int jumps = 0, falls = 0, runs = 0, skips = 0;
  st::BeamRunRequest runReq{};
  uint64_t skipHandle = 0;
  float skipTime = 0.0f;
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
  void addLock(uint32_t, uint32_t, float) override {}
  bool run(const st::BeamRunRequest& r) override {
    runs++;
    runReq = r;
    return true;
  }
  void skipPerched(uint64_t handle, float time) override {
    skips++;
    skipHandle = handle;
    skipTime = time;
  }
};

enum class Kind { Air, Jump, Charge, Idle, Walk };

struct Stats {
  uint64_t runs[5] = {}, handoffs = 0, falls = 0, jumps = 0, walkoffs = 0, noSideExit = 0;
  uint64_t kinds[8] = {};
  float worstHold = 0.0f;
};

[[noreturn]] void fail(uint32_t path, const char* what, const char* msg) {
  std::fprintf(stderr, "path %u %s: %s\n", path, what, msg);
  std::abort();
}

Stats run(const char* tuning, const char* buttons, const char* graphDir, tslp::LedgeWorld& world,
          std::vector<uint8_t>& out) {
  const tslp::View& v = world.view();
  msm2host::GraphSwingAnim anim(graphDir);
  msm2host::HostBeam beam(tuning, world, anim);
  const st::BeamWalkConfig tuningWalk = msm2host::loadBeamTuning(tuning)->walk;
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
    const float tl = std::hypot(e.tangent.x, e.tangent.z);
    const Vec3 along{e.tangent.x / tl, 0.0f, e.tangent.z / tl};
    for (const Kind kind : {Kind::Air, Kind::Jump, Kind::Charge, Kind::Idle, Kind::Walk}) {
      if (kind != Kind::Idle && kind != Kind::Walk && path.perch_type != 4) continue;
      static const char* const names[] = {"air", "jump", "charge", "idle", "walk"};
      const char* what = names[int(kind)];
      const bool shallow = kind == Kind::Jump || kind == Kind::Charge;
      s.runs[int(kind)]++;
      s.kinds[path.perch_type & 7]++;
      beam.reset();
      Host h;
      msm2host::HostTmInput input(buttons);
      double inputNow = input.startTime();
      st::TransitionManager tm{};
      SideGround ground;
      ground.on = kind == Kind::Walk;
      ground.point = point;
      ground.side = e.side;
      if (kind == Kind::Walk) {
        const float sl = std::hypot(e.side.x, e.side.z);
        tm.stick = {e.side.x / sl, 0.0f, e.side.z / sl};
        tm.f7d4 = 1.0f;
      }
      Vec3 hero = point, vel{0.0f, 0.0f, 0.0f};
      if (kind == Kind::Air) {
        hero = {point.x + 0.3f * e.side.x, point.y + 0.4f, point.z + 0.3f * e.side.z};
        vel = {0.0f, -5.0f, 0.0f};
      } else if (shallow) {
        hero = {point.x - 0.45f * along.x, point.y + 0.2f, point.z - 0.45f * along.z};
        vel = {2.0f * along.x, -3.0f, 2.0f * along.z};
        tm.stick = along;
      }
      Mat4 H = msm2::BasisFromDirPos(hero, {e.tangent.x, 0.0f, e.tangent.z}, {0.0f, 1.0f, 0.0f});
      double idleSince = -1.0;
      bool left = false;
      for (int f = 0; f < 200; f++, now += dt) {
        inputNow += dt;
        const uint16_t a = kind == Kind::Jump && (f == 20 || f == 21) ? 0x1000 : 0;
        input.frame(msm2host::RawPad{a, 0, 0, 0, 0, 0, 0}, inputNow, dt);
        anim.frameStart(dt);
        tm.pos = pos(H);
        msm2host::BeamFrame bf{};
        bf.now = now;
        bf.dt = dt;
        bf.inputDt = dt;
        bf.hero = H;
        bf.moverVel = vel;
        bf.tm = &tm;
        bf.input = &input;
        bf.world = &ground;
        h.takeJump = shallow || (idleSince >= 0.0 && now - idleSince >= 2.0);
        if (f == 0) {
          bool entered;
          if (kind != Kind::Idle && kind != Kind::Walk) {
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
          if (shallow) fail(i, what, "PerchEnter handed over to BeamIdle instead of jumping");
          if (idleSince < 0.0) {
            idleSince = now;
            if (kind == Kind::Air) {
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
          fail(i, what, "no hand-off to BeamIdle or jump within 3 s");
        }
      }
      if (kind == Kind::Walk) {
        const bool noSide = (path.flags >> 8) & 1;
        if (noSide) {
          if (left || h.runs) fail(i, what, "walked off a path without side exit");
          s.noSideExit++;
          continue;
        }
        if (!left || h.runs != 1) fail(i, what, "no walk-off");
        if (h.runReq.type != 0x18 || h.runReq.speed != 0.4f || dist(h.runReq.dir, tm.stick) != 0.0f)
          fail(i, what, "walk-off request");
        if (h.skips != 1 || h.skipHandle != i + 1 || h.skipTime != 1.25f) fail(i, what, "walk-off skip");
        if (now - idleSince < tuningWalk.sideWalkoffInputTime) fail(i, what, "walked off before sideWalkoffInputTime");
        s.walkoffs++;
        continue;
      }
      s.falls += h.falls;
      if (h.falls) continue;
      if (!left || h.jumps != 1) fail(i, what, "no ground jump");
      const bool point4 = path.perch_type == 4;
      uint8_t type = point4 ? 0x1c : 3;
      uint32_t flags = point4 ? 0x104u : 0x106u;
      if (kind == Kind::Jump) type = 0x1e, flags = 5;
      if (h.jumpType != type || h.jumpFlags != flags) fail(i, what, "jump type or flags");
      s.jumps++;
    }
  }
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  std::vector<uint8_t> a, b;
  const Stats s = run(argv[2], argv[3], argv[4], world, a);
  run(argv[2], argv[3], argv[4], world, b);
  if (a != b) {
    std::fprintf(stderr, "two runs differ\n");
    std::abort();
  }
  std::printf("beam_host: %llu air, %llu jump, %llu charge, %llu idle and %llu walk scenarios (kinds 1/3/4: "
              "%llu/%llu/%llu), %llu hand-offs to BeamIdle, %llu drops to fall, %llu jumps, %llu walk-offs (%llu paths "
              "without side exit stay), hero at most %.4f m from the perch point in BeamIdle, pose bytes equal over "
              "two runs\n",
              (unsigned long long)s.runs[0], (unsigned long long)s.runs[1], (unsigned long long)s.runs[2],
              (unsigned long long)s.runs[3], (unsigned long long)s.runs[4], (unsigned long long)s.kinds[1],
              (unsigned long long)s.kinds[3], (unsigned long long)s.kinds[4], (unsigned long long)s.handoffs,
              (unsigned long long)s.falls, (unsigned long long)s.jumps, (unsigned long long)s.walkoffs,
              (unsigned long long)s.noSideExit, s.worstHold);
  return 0;
}

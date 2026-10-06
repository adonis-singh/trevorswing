// GTA host ledge crest and AutoLaunchSling (HostZip::crest, HostZip sling zip, HostLedgeCrest over ZipCrestLedges,
// gta/plugin/src/msm2host/zip.{h,cpp}) on Linux over the LS LedgePaths with HostPerch's hunter, and the tuning
// snapshots data/gta/tuning/perch.tpt and zip.tzt.
//
// For every 7th roof-edge path (perch type 3), on both sides of its middle point p: a building fills the half space
// behind the edge and below it (the perch sweeps along the wall must hit); the hero swings at 15 m/s straight at
// the edge from 7.5 m out, `rise` (1 or 4.5) m below p, the web attached 3 m ahead and 15 m up, the camera 3 m behind
// and 1.5 m above the hero looking at p, the swing held. HTM +0x7d0 bit 12 and tracker +0x76f bit 5 set (both are
// set while MSM2 swings). Each frame in the host's order: swing CheckTransitions (crest, arg = early release), then
// HostPerch update, the zip targeting, HostPerch issue. A granted sling runs the zip (check, motion) to its end; a
// ledge crest, granted by vf129 or by the sling's end, runs to its Jump request. MoverStandard +0x74 1.3 and +0x78
// 0.4 as recorded in testset/swing_walls. With bit 12 and no early release vf129 grants only the ledge crest
// (target more than 2 m up) or the point launch (within 4 m, declined here), so rise 1 without it never crests.
// Checked: no host query throws; the crested record names a LedgePath and lies within 0.5 m of it; the ledge
// crest td names the record's handle; every sling ends in its exit jump or a ledge crest, every ledge crest in its
// Jump; two runs give the same bytes (targeting, hero path). Printed: the counts and how far the hero is from the
// crest end at the Jump.
// Usage: crest_host <file.tslp> <perch.tpt> <zip.tzt> <data/anim/graph>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "ledgeworld.h"
#include "msm2/zip_ledge_crest.h"
#include "perch.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "zip.h"

using msm2::Mat4;
using msm2::Vec3;
using msm2::Vec4;

namespace {

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 norm(Vec3 a) { return mul(a, 1.0f / len(a)); }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 pos(const tslp::Point& p) { return {p.pos[0], p.pos[1], p.pos[2]}; }
Vec4 row(Vec3 a, float w) { return {a.x, a.y, a.z, w}; }

// The building behind a roof edge: (x - p) . in >= 0 and x.y <= p.y. A sphere sweep tests the half spaces moved
// out by the radius.
struct BlockWorld final : msm2host::World {
  Vec3 p, in;

  bool cast(Vec3 a, Vec3 b, float r, msm2host::RayHit& hit) const {
    const float g[2][2] = {{dot(sub(a, p), in) + r, dot(sub(b, p), in) + r}, {p.y + r - a.y, p.y + r - b.y}};
    const Vec3 normals[2] = {mul(in, -1.0f), {0.0f, 1.0f, 0.0f}};
    float t0 = 0.0f, t1 = 1.0f;
    int entered = 0;
    for (int i = 0; i < 2; i++) {
      const float ga = g[i][0], gb = g[i][1];
      if (ga < 0.0f && gb < 0.0f) return false;
      if (ga < 0.0f) {
        const float t = ga / (ga - gb);
        if (t > t0) t0 = t, entered = i;
      } else if (gb < 0.0f) {
        t1 = std::fmin(t1, ga / (ga - gb));
      }
    }
    if (t0 > t1) return false;
    const Vec3 c = add(a, mul(sub(b, a), t0));
    hit.normal = normals[entered];
    hit.pos = sub(c, mul(hit.normal, r));
    hit.dist = t0 * len(sub(b, a));
    hit.entity = 0;
    hit.vehicle = false;
    return true;
  }
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, msm2host::RayHit& hit) override { return cast(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, msm2host::RayHit& hit) override { return cast(a, b, r, hit); }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  Mat4 entityTransform(int) override { throw std::logic_error("no entities"); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

struct NoZipPoints final : msm2host::ZipPoints {
  bool cone(const Vec3&, const Vec3&, float, float, Vec3&) override { return false; }
};

// The hero side of the crest: the swing held, the granted ledge crest td kept, no point launch, the Jump kept.
struct Hero final : msm2host::ZipCrestLedges {
  using ZipCrestLedges::ZipCrestLedges;
  bool crestTd = false, jump = false;
  uint8_t td[0x54] = {};
  msm2::zip::LedgeCrestJump j{};
  uint64_t* pointLaunches = nullptr;

  bool SwingHeld() override { return true; }
  bool LedgeCrest(const uint8_t (&t)[0x54]) override {
    std::memcpy(td, t, sizeof td);
    crestTd = true;
    return true;
  }
  bool PointLaunch() override {
    ++*pointLaunches;
    return false;
  }
  bool RequestJump(const msm2::zip::LedgeCrestJump& r) override {
    j = r;
    jump = true;
    return true;
  }
};

struct ZipInputs final : msm2host::ZipHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  bool swingJump = false;
  bool Down(uint32_t) override { return false; }
  bool Pressed(uint32_t, float) override { return false; }
  void Consume(uint32_t) override {}
  bool SwingJump(const Vec3&, const msm2::state::SwingJumpData&, uint32_t) override {
    swingJump = true;
    return true;
  }
  void StickLockPolar(float*, float*) override { __builtin_trap(); }  // no camera, so no re-aim sets +0x310
};

struct Body {
  Vec3 pos, fwd, vel;
};

Mat4 heroMatrix(const Body& b) {
  const Vec3 f = norm({b.fwd.x, 0.0f, b.fwd.z});
  return {{row({f.z, 0.0f, -f.x}, 0.0f), row({0.0f, 1.0f, 0.0f}, 0.0f), row(f, 0.0f), row(b.pos, 1.0f)}};
}

Mat4 cameraMatrix(Vec3 cam, Vec3 look) {
  const Vec3 up{0.0f, 1.0f, 0.0f};
  const Vec3 f = norm(sub(look, cam));
  const Vec3 s = norm(cross(up, f));
  return {{row(s, 0.0f), row(cross(f, s), 0.0f), row(f, 0.0f), row(cam, 1.0f)}};
}

constexpr float kDt = 1.0f / 60.0f;
constexpr uint32_t kMacroSwing = 0x1000, kMacroZip = 0x2000;

msm2host::ZipFrame frameOf(double now, const Body& b, Vec3 look, bool swing, Vec3 attach) {
  msm2host::ZipFrame f{};
  f.now = now;
  f.dt = kDt;
  f.hero = heroMatrix(b);
  f.moverVel = f.moverVelPlatform = b.vel;
  const Vec3 flat = norm({b.fwd.x, 0.0f, b.fwd.z});
  f.camera = f.cameraFinal = cameraMatrix(add(sub(b.pos, mul(flat, 3.0f)), {0.0f, 1.5f, 0.0f}), look);
  f.fovRad = 0.9f;
  f.stick = f.stickCtx = {flat, 1.0f, 0.0f};
  f.rtDown = true;
  f.tm7d0 = 0x1000;
  f.tmA8c = 10.0f;
  f.tracker76f = 0x30;
  f.macro = swing ? kMacroSwing : kMacroZip;
  f.moverMode = 2;
  f.swingState = swing;
  if (swing) {
    f.swingAttach = attach;
    f.swingFloor = b.pos.y - 20.0f;
    f.swingTan = norm(b.vel);
  }
  f.camD4 = f.camMode = 1;
  return f;
}

struct Stats {
  uint64_t scenarios = 0, crest = 0, sling = 0, slingCrest = 0, slingJump = 0, jumps = 0, frames = 0,
           pointLaunches = 0;
  uint64_t none[2][2] = {};  // [rise 4.5][arg]
  float endDy = 0.0f, endXZ = 0.0f;
};

struct Run {
  const tslp::View& v;
  msm2host::HostPerch perch;
  uint32_t rng[4] = {1, 2, 3, 4};
  msm2::tracker::Tracker trk{};
  struct : msm2::tracker::TrackerHost {
    void FallModeTag(uint32_t) override {}
    void ReleaseEvent() override {}
    float BonusSum(uint32_t) override { return 0.0f; }
  } trkHost;
  msm2::tracker::MomentumConfig momentum{};
  // The scenarios have no camera: 0x105e270 answers inactive, so vf19 skips the re-aim and vf21 its Z override.
  struct : msm2host::ZipCameraHost {
    void entry() override {}
    bool active() override { return false; }
    void zipMode() override { __builtin_trap(); }
    void stateChange() override {}
    msm2::zip::EffectsWorld::Reaim reaim(const msm2::Vec3&, bool, bool) override { __builtin_trap(); }
    uint32_t followMode() override { __builtin_trap(); }
    void exit(bool) override {}
    void shake(uint64_t) override { __builtin_trap(); }
  } camera;
  msm2host::GraphSwingAnim anim;
  msm2host::HostZip zip;
  msm2host::ZipLedgeWorld ledges;
  NoZipPoints points;
  BlockWorld world;
  uint32_t frame = 1000;
  double now = 100.0;
  std::vector<uint8_t> out;

  Run(tslp::LedgeWorld& lw, const char* perchTuning, const char* zipTuning, const char* graphDir)
      : v(lw.view()), perch(perchTuning, lw), anim(graphDir, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter"), zip(zipTuning, rng, trk, trkHost, momentum, camera, anim),
        ledges(lw, perch.components()) {}

  void log(const void* p, size_t n) {
    const auto* b = static_cast<const uint8_t*>(p);
    out.insert(out.end(), b, b + n);
  }

  // End of frame: HostPerch update, the zip targeting from the moved hero, HostPerch issue.
  void target(const msm2host::ZipFrame& f, const Body& b) {
    const auto* view = reinterpret_cast<const msm2::launch::TargetingView*>(
        reinterpret_cast<const uint8_t*>(&zip.targeting()) + 0x14);
    const msm2host::PerchFrame pf{view, b.pos, b.vel, {1, 1, 1}, 0.22f, kDt, frame};
    perch.update(pf, world);
    const msm2::ledge::Hunter& h = perch.hunter();
    zip.target(f, world, points, {h.lists[2], uint32_t(h.count[2]), &ledges, h.lists[5], uint32_t(h.count[5])});
    perch.issue(pf, world);
  }

  void step(Body& b, Vec3 disp) {
    b.vel = mul(disp, 1.0f / kDt);
    b.pos = add(b.pos, disp);
    now += kDt;
    frame++;
    stats.frames++;
    log(&b.pos, sizeof b.pos);
  }

  // HeroStateLedgeCrest to its Jump.
  void ledgeCrest(uint32_t path, Body& b, Hero& hero, const msm2::launch::PerchRecord& rec) {
    if (std::memcmp(hero.td + 0x24, &rec.Handle, 8) != 0) {
      std::fprintf(stderr, "path %u: ledge crest td handle is not the record's\n", path);
      std::abort();
    }
    msm2host::HostLedgeCrest lc;
    lc.enter(hero.td, heroMatrix(b), hero);
    for (int i = 0; i < 600; i++) {
      if (lc.check(b.pos, hero)) {
        const Vec3 d = sub(msm2::zip::LedgeCrestEnd(lc.processor(), hero), b.pos);
        stats.endDy = std::fmax(stats.endDy, std::fabs(d.y));
        stats.endXZ = std::fmax(stats.endXZ, std::sqrt(d.x * d.x + d.z * d.z));
        stats.jumps++;
        log(&hero.j, sizeof hero.j);
        return;
      }
      const Vec3 disp = lc.motion(kDt, heroMatrix(b), 1.3f, 0.4f, hero);
      b.fwd = lc.facing();
      step(b, disp);
    }
    std::fprintf(stderr, "path %u: ledge crest without its Jump after 600 frames\n", path);
    std::abort();
  }

  void scenario(uint32_t path, Vec3 p, Vec3 fwd, float rise, bool arg) {
    world.p = p;
    world.in = fwd;
    Body b{add(sub(p, mul(fwd, 7.5f)), {0.0f, -rise, 0.0f}), fwd, mul(fwd, 15.0f)};
    const Vec3 attach = add(add(b.pos, mul(fwd, 3.0f)), {0.0f, 15.0f, 0.0f});
    perch.reset();
    zip.reset();
    zip.stateChanged(msm2host::ZipState::Swing);
    Hero hero(zip, ledges);
    hero.pointLaunches = &stats.pointLaunches;
    stats.scenarios++;
    for (int i = 0; i < 8; i++) {
      zip.frameStart(kDt);
      const msm2host::ZipFrame f = frameOf(now, b, p, true, attach);
      if (i) {
        const msm2host::CrestFrame c{arg, 0, 0, 0.0, now, b.vel.x, b.vel.z};
        const msm2::launch::PerchRecord* rec = zip.perchTarget();
        const msm2host::HostZip::Crest taken = zip.crest(c, f, hero, world);
        if (taken != msm2host::HostZip::Crest::None) {
          const tslp::Closest cl = v.closest(rec->Id - 1, &rec->Target.x);
          if (rec->Id == 0 || rec->Id > v.header->path_count || !(cl.dist2 <= 0.25f)) {
            std::fprintf(stderr, "path %u: crest record %u is not on its LedgePath\n", path, rec->Id);
            std::abort();
          }
          const msm2::launch::PerchRecord r = *rec;
          log(&r, sizeof r);
          if (taken == msm2host::HostZip::Crest::LedgeCrest) {
            stats.crest++;
            ledgeCrest(path, b, hero, r);
          } else if (taken == msm2host::HostZip::Crest::Sling) {
            zip.enterRequested(f);
            stats.sling++;
            sling(path, b, hero, r);
          } else {
            throw std::logic_error("point launch granted");
          }
          return;
        }
      }
      step(b, mul(b.vel, kDt));
      target(frameOf(now, b, p, true, attach), b);
    }
    stats.none[rise > 2.0f][arg]++;
  }

  // The AutoLaunchSling zip from its entry frame to its end.
  void sling(uint32_t path, Body& b, Hero& hero, const msm2::launch::PerchRecord& rec) {
    zip.stateChanged(msm2host::ZipState::Sling);
    ZipInputs in;
    for (int i = 0; i < 600; i++) {
      const msm2host::ZipFrame f = frameOf(now, b, rec.Target, false, {});
      if (i) {
        zip.frameStart(kDt);
        if (zip.check(f, in)) {
          if (hero.crestTd) {
            stats.slingCrest++;
            ledgeCrest(path, b, hero, rec);
          } else if (in.swingJump) {
            stats.slingJump++;
          } else {
            throw std::logic_error("sling ended without a transition");
          }
          return;
        }
      }
      step(b, zip.motion(f, world));
      log(&zip.targeting(), sizeof zip.targeting());
      target(frameOf(now, b, rec.Target, false, {}), b);
    }
    std::fprintf(stderr, "path %u: sling still running after 600 frames\n", path);
    std::abort();
  }

  Stats stats;

  void all() {
    for (uint32_t i = 0; i < v.header->path_count; i += 7) {
      const tslp::Path& path = v.paths[i];
      if (path.perch_type != 3 || path.point_count < 2) continue;
      const uint32_t k = path.point_count / 2;
      const Vec3 p = pos(v.points[path.first_point + k]);
      const Vec3 q = pos(v.points[path.first_point + (k == path.point_count - 1 ? k - 1 : k + 1)]);
      const Vec3 t = sub(q, p);
      const Vec3 n = norm({t.z, 0.0f, -t.x});
      for (float side : {1.0f, -1.0f})
        for (float rise : {1.0f, 4.5f})
          for (bool arg : {false, true}) scenario(i, p, mul(n, -side), rise, arg);
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  Run a(world, argv[2], argv[3], argv[4]), b(world, argv[2], argv[3], argv[4]);
  a.all();
  b.all();
  if (a.out != b.out) {
    size_t at = 0;
    while (a.out[at] == b.out[at]) at++;
    std::fprintf(stderr, "two runs differ at byte %zu\n", at);
    std::abort();
  }
  const Stats& s = a.stats;
  auto u = [](uint64_t x) { return (unsigned long long)x; };
  std::printf("crest_host: %llu scenarios over %llu frames: no crest %llu/%llu/%llu/%llu (rise 1, rise 1 early "
              "release, rise 4.5, rise 4.5 early release), %llu ledge crest, %llu sling (%llu ending in a ledge crest, "
              "%llu in the exit jump); %llu ledge crest Jumps, the hero at most %.3f m below or above and %.3f m "
              "short of the crest end at the Jump; %llu point launch requests declined; bytes equal over two runs\n",
              u(s.scenarios), u(s.frames), u(s.none[0][0]), u(s.none[0][1]), u(s.none[1][0]), u(s.none[1][1]),
              u(s.crest), u(s.sling), u(s.slingCrest), u(s.slingJump), u(s.jumps), s.endDy, s.endXZ,
              u(s.pointLaunches));
  return 0;
}

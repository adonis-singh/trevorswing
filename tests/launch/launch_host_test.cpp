// GTA host point launch (gta/plugin/src/msm2host/launch.{h,cpp}) on Linux: HostPerch picks the target over the LS
// LedgePaths (data/gta/ledgepaths/gta_ledgepaths.tslp, perch.tpt), HostLaunch runs the transition, both OnEnters
// and the launch frames with the snapshot data/gta/tuning/launch.tpl (gta/plugin/tools/launch_tuning.py), the
// hero graph and root tracks of GraphSwingAnim(data/anim/graph). No collision (every sweep is clear).
//
// Scenarios as perch_host: every 7th roof-edge path (perch type 3), both sides of its middle point, the hero
// 14 m out and 8 m below facing it. Frames at 30 Hz in MSM2 order: graph Advance, check() (or start() on the
// first frame after the target resolves), motion() (the hero moves by its displacement and turns to its
// facing; the mover velocity is the last displacement over dt), HostPerch::update() + issue(), batchB(). The jump is
// pressed from the launch start: the first press sets processor +0x509, which keeps the window from ending
// before CanLaunch; without a press the window ends on the ledge perch exit, which this host does not take.
// HostShakes (camerashake.tcs, gta/plugin/tools/camera_shakes.py) runs after each frame on a camera behind the hero.
// The web lines (vf36) go to a WebRopes (high_swings.tst's HeroSwingConfig, webline.tswl2) updated after each frame
// with both hands at the hero.
// Checked: no host query throws; every started launch reaches the launch jump within 6 s, with a finite
// velocity, the hero within 1.5 m of the target point; the mover image holds +0x77c 0xa0 and not +0x154 bit 18 on
// every launch frame, and after the exit has its OnEnter flags back, reference up (0, 1, 0) and one rider release;
// every launch holds a web line on some frame and none after the exit, and every drawn rope point is finite;
// the driver camera (vf20, then the callback after batch B on the moved hero, over the camera stub Cam) keeps a
// finite camera point; two runs give the same driver, processor and shaken camera bytes. Printed: scenarios,
// launches started, jumps, the largest hero-to-target distance at the jump, the frames the flight shake rotated
// the camera, the camera re-aims (vf23 settles).
// Usage: launch_host <file.tslp> <perch.tpt> <launch.tpl> <data/anim/graph> <camerashake.tcs> <high_swings.tst>
//        <webline.tswl2>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "camera_shake.h"
#include "launch.h"
#include "ledgeworld.h"
#include "msm2/animgraph.h"
#include "swing_anim_graph.h"
#include "webropes.h"
#include "perch.h"
#include "perks.h"
#include "recording.h"

using msm2::Mat4;
using msm2::Vec3;
using namespace msm2::launch;

namespace {

constexpr uint32_t kJump = 0xd69724b0;

struct ClearWorld final : msm2host::World {
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override {}
  bool ray(Vec3, Vec3, msm2host::RayHit&) override { return false; }
  bool sweep(Vec3, Vec3, float, msm2host::RayHit&) override { return false; }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  Mat4 entityTransform(int) override { throw std::logic_error("no entities"); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float len(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vec3 norm(Vec3 a) { return mul(a, 1.0f / len(a)); }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 pos(const tslp::Point& p) { return {p.pos[0], p.pos[1], p.pos[2]}; }

void put(TargetingView& v, size_t off, Vec3 a, float w) {
  const float f[4] = {a.x, a.y, a.z, w};
  std::memcpy(reinterpret_cast<uint8_t*>(&v) + off, f, sizeof f);
}

// The context snapshot 0x11414b0 as perch_host lays it out.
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

// The hero's MoverStandard +0x154 and +0x77c at the processor OnEnter (pe_enter, testset.1002-1015/swing_launch;
// +0x77c as the swing's OnExit leaves it).
constexpr uint32_t kMover154 = 0x2060000, kMover77c = 0x8000;

Mat4 heroMatrix(Vec3 p, Vec3 fwd) {
  const Vec3 f = norm({fwd.x, 0.0f, fwd.z});
  Mat4 m{};
  m.r[0] = {f.z, 0.0f, -f.x, 0.0f};
  m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
  m.r[2] = {f.x, 0.0f, f.z, 0.0f};
  m.r[3] = {p.x, p.y, p.z, 1.0f};
  return m;
}

// HeroCameraManager for the driver camera: the camera target matrix turns with the hero and sits where the camera
// target point was last put; the camera is the one HostShakes shakes; slot 0 takes every settle.
struct Cam final : LaunchCameraManager {
  Mat4 target{}, camera{};
  uint32_t slot0 = 0, settles = 0;
  Mat4 CameraTarget() override { return target; }
  Mat4 CameraMatrix() override { return camera; }
  msm2::Mat3 CameraRotation() override {
    return {{{camera.r[0].x, camera.r[0].y, camera.r[0].z},
             {camera.r[1].x, camera.r[1].y, camera.r[1].z},
             {camera.r[2].x, camera.r[2].y, camera.r[2].z}}};
  }
  void TargetMode(int32_t, int32_t) override {}
  void TargetAt(const Vec3& p, uint32_t) override { target.r[3] = {p.x, p.y, p.z, 1.0f}; }
  void TargetFlagsA0() override {}
  void ForceMode(int32_t) override {}
  void ModeReselect() override {}
  void Mode6Freeze(bool) override {}
  void Mode6Dir(const Vec3&) override {}
  void Mode2BLocal(const Vec3&) override {}
  void SwingCamVelocity(const Vec3&) override {}
  Vec3 PivotOffset() override { return {0.0f, 1.0f, 0.0f}; }
  void PivotPoint(const Vec3&) override {}
  void PivotRelease() override {}
  void BlenderSnap() override {}
  uint32_t Settle(const msm2::camera::CameraSettleDesc&) override { return slot0 = ++settles; }
};

// The hero's side: the jump press, an open gate and the jump transition. TM_TransitionJump (the air exit offered
// every flight frame) and TM +0x170 decline as the TM does without their input; the other exits fail the test.
struct Host final : msm2host::LaunchHost {
  bool press = false;
  bool jumped = false;
  LaunchOut jump{};
  bool Pressed(uint32_t action, float) override { return action == kJump && press; }
  void Consume(uint32_t action) override {
    if (action == kJump) press = false;
  }
  bool Gate() override { return true; }
  bool TransitionPerch(bool) override { throw std::logic_error("perch record transition"); }
  const PerchRecord* TargetAlt() override { throw std::logic_error("TargetAlt with flags 0"); }
  bool Jump(const LaunchOut& j) override {
    jump = j;
    jumped = true;
    return true;
  }
  bool Fall(const Vec3&) override { throw std::logic_error("fall exit"); }
  bool TmJump(uint32_t) override { return false; }
  bool Tm170(float) override { return false; }
  bool Tm86e0() override { return false; }
  bool ToTarget(uint8_t) override { throw std::logic_error("TM +0x478 exit"); }
  bool LedgePerch(uint32_t, float) override { throw std::logic_error("ledge perch exit"); }
  void TrackerHint() override {}
  void TrackerFallMode0() override {}
  void TrackerLaunch(float, float) override {}
  void TrackerReset() override {}
  void TrackerExit() override {}
  int riderReleases = 0;
  void RiderRelease() override { riderReleases++; }
  void TrackerLedge(const msm2::ledge::Entry&) override {}
  void TrackerF32780() override {}
  void TrackerPerch() override {}
  int locks = 0;
  bool locked = false;
  void AbilityLock(bool on) override {
    locks += on ? 1 : -1;
    locked |= on;
  }
  void CameraExitReset() override {}
  int32_t CameraForcedMode1() override { return -1; }
  void CameraClearMode1() override {}
  void CameraTargetMode() override {}
  Cam cam;
  uint32_t CameraSlot0() override { return cam.slot0; }
  void CameraSlot0Release() override { cam.slot0 = 0; }
  LaunchCameraManager& Camera() override { return cam; }
};

struct Stats {
  uint64_t scenarios = 0, started = 0, jumps = 0, locked = 0, shaken = 0, lineFrames = 0, drawnFrames = 0, settles = 0;
  float worst = 0.0f;
};

Stats run(const char* perchTpt, const char* launchTpl, const char* graphDir, const char* shakeTcs, const uint8_t* swing,
          const char* tswl, tslp::LedgeWorld& world, std::vector<uint8_t>& out) {
  const tslp::View& v = world.view();
  msm2host::HostPerch perch(perchTpt, world);
  msm2host::GraphSwingAnim anim(graphDir, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  const msm2host::PerkSet perks = msm2host::PerkSet::parse("none");
  uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
  msm2host::HostShakes shakes(shakeTcs, rng);
  msm2host::HostLaunch launch(launchTpl, world, perch, shakes, anim, perks);
  msm2host::WebRopes webs(swing, tswl, world, rng);
  ClearWorld cw;
  Stats st;
  uint32_t frame = 1000;
  double now = 100.0;
  const float dt = 1.0f / 30.0f;
  for (uint32_t i = 0; i < v.header->path_count; i += 7) {
    const tslp::Path& path = v.paths[i];
    if (path.perch_type != 3 || path.point_count < 2) continue;
    const uint32_t k = path.point_count / 2;
    const Vec3 p = pos(v.points[path.first_point + k]);
    const Vec3 q = pos(v.points[path.first_point + (k == path.point_count - 1 ? k - 1 : k + 1)]);
    const Vec3 t = sub(q, p);
    const Vec3 n = norm({t.z, 0.0f, -t.x});
    for (float side : {1.0f, -1.0f}) {
      Vec3 hero = add(add(p, mul(n, 14.0f * side)), {0.0f, -8.0f, 0.0f});
      Vec3 fwd = mul(n, -side);
      perch.reset();
      shakes.reset();
      launch.reset();
      st.scenarios++;
      Host h;
      TmFields tm{};
      uint8_t input[0x320] = {};
      input[6] = 1;  // input +0xba86: the transition's prompt test passes without a slot
      Vec3 target{};
      Vec3 vel{};  // hero velocity over the last frame (the mover's)
      uint8_t mover[0x780] = {};
      bool heldLine = false;
      std::memcpy(mover + 0x154, &kMover154, 4);
      std::memcpy(mover + 0x77c, &kMover77c, 4);
      for (int f = 0; f < 200; f++, frame++, now += dt) {
        anim.frameStart(dt);
        const Mat4 H = heroMatrix(hero, fwd);
        std::memcpy(tm.Hero, &H, sizeof H);
        if (f == 0) h.cam.target.r[3] = {hero.x, hero.y, hero.z, 1.0f};
        h.cam.camera = heroMatrix(add(sub(hero, mul(norm({fwd.x, 0.0f, fwd.z}), 3.0f)), {0.0f, 1.5f, 0.0f}), fwd);
        msm2host::LaunchFrame lf{};
        lf.now = now;
        lf.dt = dt;
        lf.frame = frame;
        lf.hero = H;
        lf.moverVel = vel;
        lf.moverVelPlatform = vel;
        lf.moverSpeed = len(vel);
        lf.mover = mover;
        lf.tm = &tm;
        lf.input = input;
        lf.webs = &webs;
        Vec3 disp{};
        if (launch.active()) {
          h.press = true;
          if (launch.check(lf, h)) break;
        } else if (f >= 4) {
          const auto r = launch.start(0, 0, lf, h);
          if (r == msm2host::HostLaunch::Start::Other) throw std::logic_error("start took another transition");
          if (r == msm2host::HostLaunch::Start::None) break;
          launch.enter(lf, h);
          st.started++;
          const Mat4& T = *reinterpret_cast<const Mat4*>(launch.processor().Target);
          target = {T.r[3].x, T.r[3].y, T.r[3].z};
        }
        if (launch.active()) {
          const msm2host::HostLaunch::Motion mo = launch.motion(lf, h, cw);
          hero = add(hero, mo.disp);
          disp = mo.disp;
          vel = mul(mo.disp, 1.0f / dt);
          if (std::fabs(mo.facing.x) + std::fabs(mo.facing.z) > 1e-4f) fwd = mo.facing;
          if ((mover[0x77c] & 0xa0) != 0xa0 || (mover[0x156] & 4)) {
            std::fprintf(stderr, "path %u side %+.0f: launch frame without mover +0x77c 0xa0 or with +0x154 bit 18\n",
                         i, side);
            std::abort();
          }
        }
        const Vec3 cam = add(sub(hero, mul(norm({fwd.x, 0.0f, fwd.z}), 3.0f)), {0.0f, 1.5f, 0.0f});
        const TargetingView view = makeView(hero, norm({fwd.x, 0.0f, fwd.z}), cam, p);
        msm2host::PerchFrame pf{&view, hero, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0.5f, dt, frame};
        perch.update(pf, cw);
        perch.issue(pf, cw);
        if (launch.active()) launch.batchB(lf, cw);
        if (launch.active()) {
          msm2host::LaunchFrame moved = lf;
          moved.hero = heroMatrix(hero, fwd);
          for (int r = 0; r < 3; r++) h.cam.target.r[r] = moved.hero.r[r];
          launch.camera(moved, h, cw);
          const Vec3 cp = launch.driver().CamPoint;
          if (!std::isfinite(cp.x) || !std::isfinite(cp.y) || !std::isfinite(cp.z)) {
            std::fprintf(stderr, "path %u side %+.0f: camera point not finite\n", i, side);
            std::abort();
          }
        }
        if (launch.active() && (launch.processor().Lines[0] || launch.processor().Lines[1])) {
          heldLine = true;
          st.lineFrames++;
        }
        webs.hero(hero, disp, 0);
        const msm2host::WebRopes::Hand hand{add(hero, {0.0f, 1.4f, 0.0f}), add(hero, {0.0f, 1.4f, 0.1f}),
                                           add(hero, {0.0f, 1.39f, 0.0f})};
        const msm2host::WebRopes::Hand hands[2] = {hand, hand};
        webs.update(hands, dt);
        int drawn = 0;
        webs.forEach([&](const Vec3* pts, uint32_t n) {
          drawn++;
          for (uint32_t k = 0; k < n; k++)
            if (!std::isfinite(pts[k].x) || !std::isfinite(pts[k].y) || !std::isfinite(pts[k].z)) {
              std::fprintf(stderr, "path %u side %+.0f: rope point not finite\n", i, side);
              std::abort();
            }
        });
        st.drawnFrames += drawn != 0;
        const Mat4 camera = heroMatrix(cam, fwd);
        Mat4 shaken = camera;
        shakes.update(dt, frame, shaken, 1.0f);
        st.shaken += std::memcmp(&shaken, &camera, sizeof camera) != 0;
        const auto* cb = reinterpret_cast<const uint8_t*>(&shaken);
        out.insert(out.end(), cb, cb + sizeof shaken);
      }
      const auto* db = reinterpret_cast<const uint8_t*>(&launch.driver());
      const auto* pb = reinterpret_cast<const uint8_t*>(&launch.processor());
      out.insert(out.end(), db, db + sizeof(ZipToPointLaunchLocal));
      out.insert(out.end(), pb, pb + sizeof(ZipToPointLaunch));
      if (st.started == st.jumps) continue;
      if (!heldLine || launch.processor().Lines[0] || launch.processor().Lines[1]) {
        std::fprintf(stderr, "path %u side %+.0f: web lines %s (handles %u %u after the exit)\n", i, side,
                     heldLine ? "held after the exit" : "never acquired", launch.processor().Lines[0],
                     launch.processor().Lines[1]);
        std::abort();
      }
      if (!h.jumped) {
        std::fprintf(stderr, "path %u side %+.0f: launch started but no jump (phase %#x)\n", i, side,
                     launch.processor().Phase);
        std::abort();
      }
      const LaunchOut& j = h.jump;
      if (!std::isfinite(j.Vel.x) || !std::isfinite(j.Vel.y) || !std::isfinite(j.Vel.z)) {
        std::fprintf(stderr, "path %u: jump velocity not finite\n", i);
        std::abort();
      }
      const float d = len(sub(hero, target));
      if (!(d <= 1.5f)) {
        std::fprintf(stderr, "path %u side %+.0f: hero %.2f m from the target at the jump\n", i, side, d);
        std::abort();
      }
      if (h.locks != 0) {
        std::fprintf(stderr, "path %u side %+.0f: ability lock 0x25 held %d at the jump\n", i, side, h.locks);
        std::abort();
      }
      uint32_t f154, f77c;
      Vec3 refUp;
      std::memcpy(&f154, mover + 0x154, 4);
      std::memcpy(&f77c, mover + 0x77c, 4);
      std::memcpy(&refUp, mover + 0x60c, 12);
      if (f154 != kMover154 || f77c != kMover77c || refUp.x != 0.0f || refUp.y != 1.0f || refUp.z != 0.0f ||
          h.riderReleases != 1) {
        std::fprintf(stderr, "path %u side %+.0f: mover after the exit +0x154 %#x +0x77c %#x up (%g %g %g), %d rider "
                     "releases\n", i, side, f154, f77c, refUp.x, refUp.y, refUp.z, h.riderReleases);
        std::abort();
      }
      st.locked += h.locked;
      st.settles += h.cam.settles;
      st.worst = std::fmax(st.worst, d);
      st.jumps++;
    }
  }
  return st;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 8) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  std::ifstream t(argv[6], std::ios::binary);
  const std::vector<uint8_t> tst((std::istreambuf_iterator<char>(t)), std::istreambuf_iterator<char>());
  if (tst.size() < 8 + 0x780 + 0x10a0 || std::memcmp(tst.data(), "TSTUNE02", 8) != 0) return 2;
  const uint8_t* swing = tst.data() + 8 + 0x780;  // HeroSwingConfig, after the magic and the tracker
  std::vector<uint8_t> a, b;
  const Stats st = run(argv[2], argv[3], argv[4], argv[5], swing, argv[7], world, a);
  run(argv[2], argv[3], argv[4], argv[5], swing, argv[7], world, b);
  if (a != b) {
    std::fprintf(stderr, "two runs differ\n");
    std::abort();
  }
  std::printf("launch_host: %llu scenarios, %llu launches started, %llu jumps (%llu took ability lock 0x25 and "
              "released it), hero at most %.3f m from the target at the jump, %llu frames shaken, %llu launch frames "
              "holding web lines, %llu frames drawing ropes, %llu camera re-aims, state bytes equal over two runs\n",
              (unsigned long long)st.scenarios, (unsigned long long)st.started, (unsigned long long)st.jumps,
              (unsigned long long)st.locked, st.worst, (unsigned long long)st.shaken,
              (unsigned long long)st.lineFrames, (unsigned long long)st.drawnFrames, (unsigned long long)st.settles);
  return 0;
}

// GTA host running (gta/plugin/src/msm2host/run.{h,cpp}) on Linux on a flat floor (y = 0) with the snapshot
// data/gta/tuning/run.tsrn (gta/plugin/tools/run_tuning.py), the pad through HostTmInput (data/gta/tuning/buttons.tbc),
// the hero graph of GraphSwingAnim(data/anim/graph) and the hero mover (data/gta/tuning/hero_mover.tmv). The camera
// looks along +z.
//
// Scenarios, each entered as a TM +0x78 request enters Run, with the enter data recorded most often (run_denter in
// testset.new abilities_ground, peter_ground, air_dodge: 12 of 33 entries; all 33 have the start clip 0xccf0abb4, the
// turn clip 0x6c5e4010, no forced gait, time or sprint):
//   forward: the stick pushed forward for 150 frames.
//   sprint:  forward with RT (kSprint, TM +0x802 bit 6) held.
//   turn:    forward for 60 frames, then the stick right for 90.
//   stop:    forward for 60 frames, then released.
//   reverse: forward for 60 frames, then the stick back (Run's turn-around 0x13084c0).
// The host takes Fall (unforced only after 0.07 s off the ground, as TransitionFall), Idle and the blocked stop (only
// with the stick released, as TM vf17); the other TM requests decline, as the TM's own checks do on a flat floor
// without buttons.
// Frames at 30 Hz: the pad (HostTmInput::frame), the TM fields HTM vf12 writes (actor, camera forward, velocity), the
// HTM input update, HostRun (enter on frame 0, then frame()), the hero mover's step; the hero is the mover's actor.
// Checked: no host query throws; the hero stays on the floor (|y| < 0.01) and upright; forward, sprint, turn and
// reverse take no exit; forward ends at least 3 m along +z facing within 10 deg of +z; sprint is past forward's
// distance by the end; turn and reverse end facing within 15 deg of the TM's world stick (+0x760; turn's across +z);
// stop requests Idle (TransitionIdle) within 1 s of the release and no other exit; two runs give the same hero
// matrices. Printed: distance and end speed per scenario, the end facings, the frame of the stop's Idle request.
// Usage: run_host <run.tsrn> <buttons.tbc> <data/anim/graph> <hero_mover.tmv> [peter|miles]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "aim.h"
#include "aimmanager.h"
#include "attitude.h"
#include "mover.h"
#include "recording.h"
#include "run.h"
#include "surface.h"
#include "swing_anim_graph.h"
#include "tminput.h"

using namespace msm2host;
namespace st = msm2::state;

namespace {

// The half space y < 0.
class Floor final : public World {
public:
  void gather(Vec3, float, std::vector<Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    if (!(a.y >= r) || !(b.y <= r) || a.y == b.y) return false;
    const float t = (a.y - r) / (a.y - b.y);
    hit = {};
    hit.pos = {a.x + t * (b.x - a.x), 0.0f, a.z + t * (b.z - a.z)};
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = t * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
    return true;
  }
  // CollisionWorld::capsule's rule: the capsule's lowest point reaching the floor while moving down onto it; a capsule
  // already touching and moving away does not hit, nor one that starts below it.
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    const Vec3 low = a.y < b.y ? a : b;
    const float gap = low.y - r;
    if (gap < -1e-5f || (gap > 0.0f ? !(move.y < -gap) : !(move.y < 0.0f))) return false;
    const float s = gap > 0.0f ? gap / -move.y : 0.0f;
    hit = {};
    hit.pos = {low.x + s * move.x, 0.0f, low.z + s * move.z};
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = s * std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
    return true;
  }
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    if (!(c.y < r)) return;
    RayHit h{};
    h.pos = {c.x, 0.0f, c.z};
    h.normal = {0.0f, 1.0f, 0.0f};
    h.dist = std::fmax(c.y, 0.0f);
    out.push_back(h);
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 2, -4, 1}}};

struct InputHost final : TmInputHost {
  msm2::Mat3 camera() override { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; }
  Vec3 up() override { return {0, 1, 0}; }
  uint32_t macroFlags() override { return 0; }
  bool macroF82() override { return false; }
  void lockMask(uint32_t out[4]) override { std::memset(out, 0, 16); }
  void addLock(uint32_t, uint32_t, float) override {}
  bool localF134Clear() override { return true; }
  bool cacheF1c0() override { return false; }
  bool gate() override { return true; }
  bool wingsuitInputTest() override { return false; }
  bool abilityBusy(uint32_t) override { return false; }
  int32_t moverMode() override { return 1; }  // 0x10bac40: 1 in every recording (msm2host/ported.cpp)
  bool inAirTrick() override { return false; }
};

enum class Exit { None, Fall, Idle, BlockedStop };
const char* name(Exit e) {
  static const char* const n[] = {"none", "fall", "idle", "blockedStop"};
  return n[int(e)];
}

struct Host final : RunHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  SwingAnim* anim = nullptr;
  const msm2::mover::MoverStandard* mover = nullptr;
  const st::TransitionManager* tm = nullptr;
  float dt = 0.0f;
  Exit exit = Exit::None;
  bool take(Exit e) {
    exit = e;
    return true;
  }
  // TransitionFall 0x1103dc0 unforced only after 0.07 s off the ground.
  bool fall(const Vec3&, bool force, bool) override { return (force || -0.07f > mover->contactTime) && take(Exit::Fall); }
  // The TM's own checks of these decline on a flat floor without buttons: no ledge, perch, wall or zip point.
  bool jump() override { return false; }
  bool idle(uint8_t, uint32_t, const Vec3*, float) override { return take(Exit::Idle); }
  bool landingIdle(bool, bool, uint32_t) override { return take(Exit::Idle); }
  bool meleeLandIdle(const st::MeleeLandIdleData&) override { std::abort(); }  // Run enters no MeleeLand here
  bool run(int32_t) override { return false; }
  bool landingJump(uint8_t, uint32_t, const st::SwingJumpData&, float) override { return false; }
  int32_t cameraMode() override { return 0; }
  void cameraLandBlend() override { std::abort(); }
  // TM vf17 0x1103a90(1, 0) stops only with the stick released (0.02 > +0x7d4) and +0x7c0 bit 4 clear.
  bool blockedStop() override { return !(tm->f7c0 >> 4 & 1) && 0.02f > tm->f7d4 && take(Exit::BlockedStop); }
  bool wallEngage() override { return false; }
  bool wallRun() override { return false; }
  bool webZip(uint32_t) override { return false; }
  bool perch() override { return false; }
  bool beamMove() override { return false; }
  bool freeRun() override { return false; }
  bool roll(float) override { return false; }
  void animAdvance() override { anim->frameStart(dt); }
  bool melee() override { return false; }  // no WAM components in the closed-loop host test
  bool webLineFire() override { return false; }
  bool weaponFire() override { return false; }
};

enum class Kind { Forward, Sprint, Turn, Stop, Reverse };
const char* name(Kind k) {
  static const char* const n[] = {"forward", "sprint", "turn", "stop", "reverse"};
  return n[int(k)];
}

struct Result {
  Exit exit = Exit::None;
  int exitFrame = -1;
  Mat4 hero{};
  float speed = 0.0f;
  Vec3 stick{};  // the TM's world stick +0x760 on the last frame
  std::vector<Mat4> poses;
};

[[noreturn]] void fail(Kind k, int frame, const char* msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", name(k), frame, msg);
  std::abort();
}

Result scenario(Kind kind, HostRun& run, HostMover& mover, const msm2::mover::MoverStandard& heroMover,
                HostSurfaces& surfaces, Floor& floor, HostTmInput& input, double& inputNow, SwingAnim& anim,
                HostAttitude& attitude, const st::RunEnterData& data) {
  InputHost ih;
  st::TransitionManager tm{};
  HostAimManager aimManager;  // inactive: aim type 0
  HostAim aim(anim, aimManager, [] { return 0u; });
  msm2::tracker::Tracker trk{};
  msm2::abilitylock::Lock lock{};
  run.reset();
  const Vec3 start{0.0f, 0.0f, 0.0f};
  *mover.mover = heroMover;
  mover.actor = msm2::BasisFromDirPos(start, {0, 0, 1}, {0, 1, 0});
  mover.place(start);
  Host h;
  h.anim = &anim;
  h.mover = mover.mover;
  h.tm = &tm;
  const float dt = 1.0f / 30.0f;
  h.dt = dt;
  double now = 100.0;
  Vec3 vel{};
  Result r;
  for (int i = 0; i < 150; i++) {
    now += dt, inputNow += dt;
    const bool turned = kind == Kind::Turn && i >= 60;
    const bool released = kind == Kind::Stop && i >= 60;
    const bool back = kind == Kind::Reverse && i >= 60;
    const RawPad pad{0, 0, uint8_t(kind == Kind::Sprint ? 255 : 0), int16_t(turned ? 32767 : 0),
                     int16_t(turned || released ? 0 : back ? -32767 : 32767), 0, 0};
    input.frame(pad, inputNow, dt);
    st::TmSet<Mat4>(tm, 0x6e0, mover.actor);
    st::TmSet<Vec3>(tm, 0x740, Vec3{0, 0, 1});
    tm.heroVel = vel;
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    input.update(tm, clk, ih);
    msm2::hero::AttitudeInputs attitudeInput{};
    attitudeInput.controlActive = ih.localF134Clear();
    attitudeInput.tmPresent = true;
    attitudeInput.tmFlags7d0 = tm.f7d0;
    attitudeInput.frameTime = dt;
    attitude.phaseA(dt, attitudeInput);
    if (kind == Kind::Sprint && !((tm.f802 >> 6) & 1)) fail(kind, i, "RT does not set kSprint (TM +0x802 bit 6)");
    mover.frameDt(dt);
    const RunFrame f{now, dt, dt, kCamera, &tm, &input, &ih, &aim, &trk, &lock, 0};
    if (i == 0) {
      run.enter(f, data, h);
    } else if (!run.frame(f, h)) {
      r.exit = h.exit;
      r.exitFrame = i;
      break;
    }
    surfaces.frame(floor, mover.mover->position, dt);
    attitude.phaseB(dt, attitudeInput);
    mover.step(dt);
    const Mat4& a = mover.actor;
    vel = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(mover.mover), true);
    if (!(std::fabs(a.r[3].y) < 0.01f)) fail(kind, i, "off the floor");
    if (!(a.r[1].y > 0.999f)) fail(kind, i, "not upright");
    r.poses.push_back(a);
    r.stick = st::TmGet<Vec3>(tm, 0x760);
  }
  r.hero = mover.actor;
  r.speed = std::hypot(vel.x, vel.z);
  return r;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5 && argc != 6) {
    std::fprintf(stderr, "usage: run_host run.tsrn buttons.tbc data/anim/graph hero_mover.tmv [peter|miles]\n");
    return 2;
  }
  ts::set_game_mxcsr();
  Floor floor;
  msm2::mover::MoverStandard heroMover, moverState;
  loadHeroMover(argv[4], heroMover);
  HostSurfaces surfaces;
  HostMover mover;
  mover.world = &floor;
  mover.mover = &moverState;
  mover.surfaces = &surfaces;
  st::RunEnterData data{};
  data.startClip = data.clip2a8 = 0xccf0abb4;
  data.turnClip = 0x6c5e4010;
  data.forcedGait = -1;
  std::vector<Result> runs[2];
  for (std::vector<Result>& out : runs) {
    GraphSwingAnim anim(argv[3], std::string(std::getenv("HOME")) + "/Games/MSM2", argc > 5 ? argv[5] : "peter");
    HostAttitude attitude(anim);
    uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
    HostRun run(argv[1], anim, mover, rng);
    HostTmInput input(argv[2]);
    double inputNow = input.startTime();
    for (const Kind k : {Kind::Forward, Kind::Sprint, Kind::Turn, Kind::Stop, Kind::Reverse})
      out.push_back(scenario(k, run, mover, heroMover, surfaces, floor, input, inputNow, anim, attitude, data));
  }
  for (size_t i = 0; i < runs[0].size(); i++)
    if (runs[0][i].poses.size() != runs[1][i].poses.size() ||
        std::memcmp(runs[0][i].poses.data(), runs[1][i].poses.data(), runs[0][i].poses.size() * sizeof(Mat4)) != 0)
      fail(Kind(i), -1, "two runs differ");
  const Result& fw = runs[0][0];
  const Result& sp = runs[0][1];
  const Result& tu = runs[0][2];
  const Result& so = runs[0][3];
  const Result& re = runs[0][4];
  std::printf("run_host: forward %.2f m (%.2f m/s), sprint %.2f m (%.2f m/s), turn ends facing (%.3f %.3f) for the stick (%.3f %.3f), stop "
              "requests Idle on frame %d (release at 60), reverse ends facing (%.3f %.3f); hero matrices equal over two runs\n",
              fw.hero.r[3].z, fw.speed, sp.hero.r[3].z, sp.speed, tu.hero.r[2].x, tu.hero.r[2].z, tu.stick.x,
              tu.stick.z, so.exitFrame, re.hero.r[2].x, re.hero.r[2].z);
  std::fflush(stdout);
  for (const Result* r : {&fw, &sp, &tu, &re})
    if (r->exit != Exit::None) fail(Kind(r - &runs[0][0]), r->exitFrame, name(r->exit));
  if (!(fw.hero.r[3].z >= 3.0f)) fail(Kind::Forward, 149, "under 3 m along +z");
  if (!(fw.hero.r[2].z > std::cos(10.0f * 3.14159265f / 180.0f))) fail(Kind::Forward, 149, "not facing +z");
  if (!(sp.hero.r[3].z > fw.hero.r[3].z)) fail(Kind::Sprint, 149, "not past forward's distance");
  if (!(std::fabs(tu.stick.z) < 0.01f)) fail(Kind::Turn, 149, "the TM's world stick is not across +z");
  if (!(tu.hero.r[2].x * tu.stick.x + tu.hero.r[2].z * tu.stick.z > std::cos(15.0f * 3.14159265f / 180.0f)))
    fail(Kind::Turn, 149, "not facing the stick");
  if (!(re.hero.r[2].x * re.stick.x + re.hero.r[2].z * re.stick.z > std::cos(15.0f * 3.14159265f / 180.0f)))
    fail(Kind::Reverse, 149, "not facing the stick");
  if (so.exit != Exit::Idle) fail(Kind::Stop, so.exitFrame, so.exit == Exit::None ? "no Idle request" : name(so.exit));
  if (so.exitFrame > 60 + 30) fail(Kind::Stop, so.exitFrame, "Idle later than 1 s after the release");
  return 0;
}

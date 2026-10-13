// GTA host HeroStateMeleeLand and HeroStateMeleeLandIdle (state_melee_land.h; HostRun / HostGround) on ground_host's
// flat floor with run_host's tuning, buttons, graph and mover. 0x1249e80 requests them at a melee move's ground
// contact; the host runs no melee move, so each scenario requests one the way 0x1249e80 builds it (the empty move
// handle, stance 1, fall speed -3, fall distance 1) after Idle has run: a forced Idle for 30 frames, A on frame 30
// (Idle's ground jump, which the test host takes to leave Idle), then the request on that frame.
//   melee_land_idle: MeleeLandIdleData (0x1249e80's branch for a released stick and a mover below 1 m/s).
//   melee_land_stop: MeleeLandData with the stick released: its vf52 0x1250120 requests MeleeLandIdle (idle 1).
//   melee_land_run:  MeleeLandData with the stick forward for 40 frames: JumpLand's Run, then Idle on the release.
// Checked: no host query throws; the states in the expected order and back in Idle (the ground exit the host hands
// back from); a graph class in every frame; the hero on the floor and upright. Frames at 30 Hz.
// Usage: melee_land_host <run.tsrn> <buttons.tbc> <data/anim/graph> <hero_mover.tmv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "aim.h"
#include "aimmanager.h"
#include "ground.h"
#include "mover.h"
#include "recording.h"
#include "run.h"
#include "surface.h"
#include "swing_anim_graph.h"
#include "tminput.h"

using namespace msm2host;
namespace st = msm2::state;

namespace {

// The half space y < 0 (run_host's floor).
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
  int32_t moverMode() override { return 1; }
  bool inAirTrick() override { return false; }
};

// Declines every exit but Idle's ground jump on the frame the test leaves Idle (no ledge, perch, wall or zip point).
struct Host final : GroundHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  SwingAnim* anim = nullptr;
  float dt = 0.0f;
  bool takeJump = false, jumped = false;
  bool fall(const Vec3&, bool, bool) override { return false; }
  bool jump() override { return false; }
  void aimTargetTick() override {}  // no attack picker in this test
  bool groundJump(uint8_t, uint32_t, float) override { return takeJump && (jumped = true); }
  bool landingJump(uint8_t, uint32_t, const st::SwingJumpData&, float) override { return false; }
  int32_t cameraMode() override { return 0; }
  void cameraLandBlend() override { std::abort(); }
  void cameraTargetMode(int, int) override { std::abort(); }
  bool landingFall(const Vec3&, const st::FallRequest&) override { return false; }
  bool wallEngage() override { return false; }
  bool wallRun() override { return false; }
  bool webZip(uint32_t, uint32_t) override { return false; }
  bool perch() override { return false; }
  bool beamMove(uint8_t) override { return false; }
  // No JumpDodgeLand in these recordings.
  bool perchForce() override { std::abort(); }
  void dodgeContinue() override { std::abort(); }
  void dropoffDirection(const Vec3&) override { std::abort(); }
  bool roll(float, uint32_t) override { return false; }
  // No HeroStateRoll in these recordings (roll() declines).
  bool dodgeJump(float, const Vec3*, uint32_t, const st::SwingJumpData*) override { std::abort(); }
  void dodgeStart(int32_t, const Vec3&) override { std::abort(); }
  bool dodgeCounterRecord(uint32_t) override { std::abort(); }
  void dodgeHint(const Vec3&) override { std::abort(); }
  void dodgeHintClear() override { std::abort(); }
  void dropoffOverride(const Vec3&) override { std::abort(); }
  bool predict(msm2::predict::TrajectoryResult&, const msm2::predict::PredictArgs&) override { std::abort(); }
  bool freeRun() override { return false; }
  // No hit reactions in these recordings (no hits).
  void immunity(uint32_t, bool) override { std::abort(); }
  void dodgeReset() override { std::abort(); }
  bool dodgeQueued() override { std::abort(); }
  const st::HeroReactConfig& reactConfig() override { std::abort(); }
  void animAdvance() override { anim->frameStart(dt); }
  bool melee() override { return false; }  // no WAM components in the closed-loop host test
  bool webLineFire() override { return false; }
  bool weaponFire() override { return false; }
  void stateChange() override {}
};

const char* stateName(HostGround::State s) {
  switch (s) {
    case HostGround::State::Idle: return "idle";
    case HostGround::State::Run: return "run";
    case HostGround::State::JumpLandIdle: return "jump_land_idle";
    case HostGround::State::JumpLand: return "jump_land";
    case HostGround::State::MeleeLand: return "melee_land";
    case HostGround::State::MeleeLandIdle: return "melee_land_idle";
    case HostGround::State::None: return "none";
    default: return "other";
  }
}

[[noreturn]] void fail(const char* scenario, int frame, const std::string& msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg.c_str());
  std::abort();
}

enum class Kind { Idle, Stop, Run };

void scenario(Kind kind, const char* tuning, const char* buttons, const char* graph, const char* moverTuning,
              const char* expect) {
  const char* name = kind == Kind::Idle ? "melee_land_idle" : kind == Kind::Stop ? "melee_land_stop" : "melee_land_run";
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  msm2::mover::MoverStandard state;
  loadHeroMover(moverTuning, state);
  HostSurfaces surfaces;
  HostMover mover;
  mover.world = &floor;
  mover.mover = &state;
  mover.surfaces = &surfaces;
  mover.actor = msm2::BasisFromDirPos({0, 0, 0}, {0, 0, 1}, {0, 1, 0});
  mover.place({0, 0, 0});
  uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
  HostRun run(tuning, anim, mover, rng);
  if (!run.tuning().landLimits) fail(name, -1, "the tuning has no landing limits (TSRN0002)");
  HostGround ground(anim, mover, run, rng);
  HostTmInput input(buttons);
  InputHost ih;
  HostAimManager aimManager;  // inactive: aim type 0
  HostAim aim(anim, aimManager, [] { return 0u; });
  msm2::tracker::Tracker tracker{};
  msm2::abilitylock::Lock lock{};
  msm2::dropoff::DropoffHunter dropoff{};
  msm2::dropoff::init_dropoff(dropoff);
  msm2::dropoff::activate_dropoff(dropoff, reinterpret_cast<const float(*)[4]>(&mover.actor));
  st::TransitionManager tm{};
  Host host;
  host.anim = &anim;
  host.dt = 1.0f / 30.0f;
  constexpr int kLeave = 30;
  std::string sequence, last;
  int back = -1;
  for (int f = 0; f < 240 && back < 0; ++f) {
    const double now = 100.0 + double(f + 1) * host.dt;
    RawPad pad{};
    if (f == kLeave) pad.buttons = 0x1000;  // A
    if (kind == Kind::Run && f >= kLeave && f < kLeave + 40) pad.ly = 32767;
    input.frame(pad, input.startTime() + double(f + 1) * host.dt, host.dt);
    st::TmSet<Mat4>(tm, 0x6e0, mover.actor);
    st::TmSet<Vec3>(tm, 0x740, Vec3{0, 0, 1});
    tm.heroVel = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(&state), true);
    st::FrameClock clock{};
    clock.now = now;
    clock.frameDt = clock.inputDt = host.dt;
    clock.frameValue = float(f);
    input.update(tm, clock, ih);
    mover.frameDt(host.dt);
    const GroundFrame frame{now, host.dt, host.dt, kCamera, 0, 0, &tm, &input, &ih, &aim, &tracker, &lock, &dropoff, 0};
    host.takeJump = f == kLeave;
    if (f == 0) {
      if (!ground.requestIdle(frame, {true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false,
                                      0.0f, false}, host))
        fail(name, f, "TransitionIdle declined the forced entry");
      ground.enterRequested(frame, host);
    } else if (!ground.frame(frame, host)) {
      if (f != kLeave || !host.jumped) fail(name, f, "left the ground states: " + sequence);
      if (kind == Kind::Idle) {
        auto q = st::MakeMeleeLandIdleData(0xa0a6ac58);  // crc32_name("HeroStateMeleeLandIdle"), u32 0xb23b83c
        q.land.idle.stance = 1;
        q.land.vy = -3.0f;
        q.land.fallDist = 1.0f;
        ground.request(q);
      } else {
        auto q = st::MakeMeleeLandData(0xce4e34fc);  // crc32_name("HeroStateMeleeLand"), u32 0xb23b73c
        st::JumpLandF45(q.land) = 1;
        q.land.vy = -3.0f;
        q.land.fallDist = 1.0f;
        ground.request(q);
      }
      ground.enterRequested(frame, host);
    }
    if (f == kLeave && !host.jumped) fail(name, f, "Idle did not take A: " + sequence);
    const std::string s = stateName(ground.state());
    if (s != last) {
      last = s;
      sequence += (sequence.empty() ? "" : " ") + s + "@" + std::to_string(f);
    }
    if (!anim.heroGraph().Current(0)) fail(name, f, "no graph class: " + sequence);
    surfaces.frame(floor, state.position, host.dt);
    mover.step(host.dt);
    if (!(std::fabs(mover.actor.r[3].y) < 0.01f && mover.actor.r[1].y > 0.999f))
      fail(name, f, "off the floor or tilted: " + sequence);
    if (f > kLeave && s == "idle") back = f;
  }
  if (back < 0) fail(name, -1, "not back in Idle: " + sequence);
  const std::string want = std::string(expect);
  std::string got;
  for (size_t i = 0; i < sequence.size();) {
    const size_t at = sequence.find('@', i), sp = sequence.find(' ', at);
    got += (got.empty() ? "" : " ") + sequence.substr(i, at - i);
    i = sp == std::string::npos ? sequence.size() : sp + 1;
  }
  if (got != want) fail(name, back, "states " + got + ", expected " + want);
  std::printf("%s: %s; hero at %.3f m\n", name, sequence.c_str(), mover.actor.r[3].z);
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) {
    std::fprintf(stderr, "usage: melee_land_host run.tsrn buttons.tbc data/anim/graph hero_mover.tmv\n");
    return 2;
  }
  ts::set_game_mxcsr();
  scenario(Kind::Idle, argv[1], argv[2], argv[3], argv[4], "idle melee_land_idle idle");
  scenario(Kind::Stop, argv[1], argv[2], argv[3], argv[4], "idle melee_land melee_land_idle idle");
  scenario(Kind::Run, argv[1], argv[2], argv[3], argv[4], "idle melee_land run idle");
  return 0;
}

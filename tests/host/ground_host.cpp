// GTA host ground states (gta/plugin/src/msm2host/ground.{h,cpp}: HeroStateIdle and HostRun) on Linux on a flat floor
// (y = 0), with run_host's tuning, pad, graph and mover. The camera looks along +z.
//
// Scenarios, each entered as a forced TM +0x68 TransitionIdle (force 1, no clip, speed scale 1):
//   stand: the stick released for 120 frames.
//   go:    released for 30 frames, the stick forward for 60, released again for 60.
// The host declines every exit but Fall (unforced only after 0.07 s off the ground, as TransitionFall): no ledge,
// perch, wall, zip point or roll on a flat floor without buttons.
// Frames at 30 Hz as run_host: the pad, the TM fields HTM vf12 writes, the HTM input update, HostGround (requestIdle and
// enterRequested on frame 0, then frame()), the hero mover's step.
// Checked: no host query throws; the hero stays on the floor (|y| < 0.01) and upright; stand stays in Idle and moves
// under 5 cm; go is in Run within 10 frames of the push, gets at least 1 m along +z, and is back in Idle within 1.5 s
// of the release; two runs give the same hero matrices. Printed: the frames of the state changes and the distances.
// Usage: ground_host <run.tsrn> <buttons.tbc> <data/anim/graph> <hero_mover.tmv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "aim.h"
#include "aimmanager.h"
#include "attitude.h"
#include "coords.h"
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

struct Host final : GroundHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  SwingAnim* anim = nullptr;
  const msm2::mover::MoverStandard* mover = nullptr;
  float dt = 0.0f;
  bool fell = false;
  int rollCameraCalls = 0;
  bool fall(const Vec3&, bool force, bool) override { return (force || -0.07f > mover->contactTime) && (fell = true); }
  bool jump() override { return false; }
  void aimTargetTick() override {}  // no attack picker in this test
  bool groundJump(uint8_t, uint32_t, float) override { return false; }
  bool landingJump(uint8_t, uint32_t, const st::SwingJumpData&, float) override { return false; }
  int32_t cameraMode() override { return 0; }
  void cameraLandBlend() override { std::abort(); }
  void cameraTargetMode(int mode, int blend) override { if (mode != 1 || blend != 2) std::abort(); ++rollCameraCalls; }
  bool landingFall(const Vec3& v, const st::FallRequest&) override { return fall(v, false, false); }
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

enum class Kind { Stand, Go, Fight };
const char* name(Kind k) { return k == Kind::Stand ? "stand" : k == Kind::Go ? "go" : "fight"; }
// Fight: the hero stands; a melee move runs on frames 60 .. 75 (the ground states are left, the hero's state is a HeroStateMeleeBase and the CombatTracker
// goes to 2), TransitionIdle brings him back on 76; the tracker leaves combat after frame 150. Hero::Attitude (HostAttitude) runs on those inputs.
constexpr int kFightStart = 60, kFightBack = 76, kCombatEnd = 150, kFightFrames = 420;
constexpr uint32_t kAwareness = 0x5398d53b, kAwarenessAlert = 0xb5f3b93b, kAwarenessPassive = 0xf467ab84;

struct Result {
  int runFrame = -1, idleFrame = -1;  // go: the first frame in Run, the first frame back in Idle
  float runDist = 0.0f;               // go: +z distance when Run ended
  // fight: per frame, the attitude's mode, whether the Idle is the alerted class, the graph's awareness tag
  std::vector<int32_t> mode;
  std::vector<uint8_t> alerted;
  std::vector<uint32_t> tag;
  Mat4 hero{};
  std::vector<Mat4> poses;
};

[[noreturn]] void fail(Kind k, int frame, const char* msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", name(k), frame, msg);
  std::abort();
}

Result scenario(Kind kind, HostGround& ground, HostMover& mover, const msm2::mover::MoverStandard& heroMover,
                HostSurfaces& surfaces, Floor& floor, HostTmInput& input, double& inputNow, SwingAnim& anim) {
  InputHost ih;
  st::TransitionManager tm{};
  HostAimManager aimManager;  // inactive: aim type 0
  HostAim aim(anim, aimManager, [] { return 0u; });
  msm2::tracker::Tracker trk{};
  msm2::abilitylock::Lock lock{};
  // Idle1360320 releases index1/set3; locks held by other sets/indices survive entry.
  msm2::abilitylock::Add(lock, 1, 3, 0.0f, 100.0);
  msm2::abilitylock::Add(lock, 1, 2, 0.0f, 100.0);
  msm2::abilitylock::Add(lock, 2, 3, 0.0f, 100.0);
  ground.reset();
  const Vec3 start{0.0f, 0.0f, 0.0f};
  *mover.mover = heroMover;
  mover.actor = msm2::BasisFromDirPos(start, {0, 0, 1}, {0, 1, 0});
  mover.place(start);
  msm2::dropoff::DropoffHunter dropoff{};
  msm2::dropoff::init_dropoff(dropoff);
  msm2::dropoff::activate_dropoff(dropoff, reinterpret_cast<const float(*)[4]>(&mover.actor));
  Host h;
  h.anim = &anim;
  h.mover = mover.mover;
  const float dt = 1.0f / 30.0f;
  h.dt = dt;
  double now = 100.0;
  Vec3 vel{};
  Result r;
  const int frames = kind == Kind::Stand ? 120 : kind == Kind::Go ? 150 : kFightFrames;
  std::optional<HostAttitude> attitude;
  if (kind == Kind::Fight) attitude.emplace(anim);
  msm2::hero::AttitudeInputs ai{};
  ai.tmPresent = true;
  ai.frameTime = dt;
  for (int i = 0; i < frames; i++) {
    now += dt, inputNow += dt;
    const bool pushed = kind == Kind::Go && i >= 30 && i < 90;
    input.frame(RawPad{0, 0, 0, 0, int16_t(pushed ? 32767 : 0), 0, 0}, inputNow, dt);
    st::TmSet<Mat4>(tm, 0x6e0, mover.actor);
    st::TmSet<Vec3>(tm, 0x740, Vec3{0, 0, 1});
    tm.heroVel = vel;
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    input.update(tm, clk, ih);
    mover.frameDt(dt);
    GroundFrame f{now, dt, dt, kCamera, 0.0f, 0.0f, &tm, &input, &ih, &aim, &trk, &lock, &dropoff, 0};
    const bool inMove = kind == Kind::Fight && i >= kFightStart && i < kFightBack;
    if (attitude) {
      ai.tmFlags7d0 = tm.f7d0;
      ai.mode148 = int8_t(i >= kFightStart && i <= kCombatEnd ? 2 : 1);
      ai.tmStateResets68 = inMove;
      attitude->phaseA(dt, ai);
      f.attitude = attitude->mode();
      r.mode.push_back(f.attitude);
    }
    if (kind == Kind::Fight && i == kFightStart) ground.leave(f, h);
    if (inMove) {
      h.animAdvance();
    } else if (kind == Kind::Fight && i == kFightBack) {
      // the melee state's end: TM vf+0x68 TransitionIdle(1, 0, 0, 0, -1, null, 1.0, ...)
      if (!ground.requestIdle(f, {true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false}, h))
        fail(kind, i, "TransitionIdle declined after the move");
      ground.enterRequested(f, h);
    } else if (i == 0) {
      if (!ground.requestIdle(f, {true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f,
                                  false}, h))
        fail(kind, i, "TransitionIdle declined the forced entry");
      ground.enterRequested(f, h);
      if (msm2::abilitylock::Count(lock, 1, 3) || msm2::abilitylock::Count(lock, 1, 2) != 1 ||
          msm2::abilitylock::Count(lock, 2, 3) != 1)
        fail(kind, i, "Idle entry did not release only ability lock index1/set3");
    } else if (!ground.frame(f, h)) {
      fail(kind, i, h.fell ? "fell" : "left the ground states");
    }
    if (attitude) {
      attitude->phaseB(dt, ai);
      r.alerted.push_back(ground.alertedIdle());
      r.tag.push_back(anim.heroGraph().Tag(kAwareness));
    }
    const HostGround::State s = ground.state();
    if (kind == Kind::Stand && s != HostGround::State::Idle) fail(kind, i, "left Idle");
    if (kind == Kind::Fight && !inMove && s != HostGround::State::Idle) fail(kind, i, "left Idle");
    if (kind == Kind::Go && s == HostGround::State::Run && r.runFrame < 0) r.runFrame = i;
    if (kind == Kind::Go && s == HostGround::State::Idle && r.runFrame >= 0 && r.idleFrame < 0) {
      r.idleFrame = i;
      r.runDist = mover.actor.r[3].z;
    }
    surfaces.frame(floor, mover.mover->position, dt);
    mover.step(dt);
    const Mat4& a = mover.actor;
    vel = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(mover.mover), true);
    if (!(std::fabs(a.r[3].y) < 0.01f)) fail(kind, i, "off the floor");
    if (!(a.r[1].y > 0.999f)) fail(kind, i, "not upright");
    r.poses.push_back(a);
  }
  r.hero = mover.actor;
  return r;
}

#ifdef TS_GROUND_TRAVERSAL
// Full host path: TM input, tracker, hunters, state dispatch, mover job and camera, without GTA locomotion.
void traversalScenario(const char* tuning, const char* graph, bool jump) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  seed.ground = true;
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  int ran = -1, stopped = -1, jumped = -1, landed = -1, settled = -1;
  Output out{};
  for (int f = 0; f < (jump ? 360 : 180); ++f) {
    Pad pad;
    pad.ly = f >= 30 && f < 90 ? 1.0f : 0.0f;
    if (jump && f == 70) pad.buttons = Pad::A;
    out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    if (std::strcmp(out.state, "run") == 0 && ran < 0) ran = f;
    if (ran >= 0 && std::strcmp(out.state, "idle") == 0 && stopped < 0) stopped = f;
    if (std::strcmp(out.state, "jump") == 0 && jumped < 0) {
      jumped = f;
      if (!(out.vel.y > 0.0f)) fail(Kind::Go, f, "ground jump has no upward velocity");
    }
    if (std::strcmp(out.state, "jump_land_idle") == 0 && landed < 0) landed = f;
    if (landed >= 0 && out.freeFall) fail(Kind::Go, f, "Traversal returns to air after landing without another jump");
    if (landed >= 0 && std::strcmp(out.state, "idle") == 0 && settled < 0) settled = f;
    const bool onFloor = std::strcmp(out.state, "idle") == 0 || std::strcmp(out.state, "run") == 0;
    if (!(out.up.y > 0.999f && (!onFloor || std::fabs(out.pos.y - kPedOrigin) < 0.01f)))
      fail(Kind::Go, f, "Traversal leaves the ground or tilts during Idle/Run");
    if (!anim.heroGraph().Current(0)) fail(Kind::Go, f, "Traversal ground state has no graph class");
  }
  if (ran < 30 || ran > 40) fail(Kind::Go, ran, "Traversal did not enter Run after stick push");
  if (jump) {
    // buttons.tbc's Jump slot +0x64 is 0.05 s: ButtonCacheUpdate publishes the press two 30 Hz frames later.
    if (jumped != 72) fail(Kind::Go, jumped, "Traversal did not respect the recorded Jump binding delay");
    if (landed <= jumped || settled <= landed)
      fail(Kind::Go, settled, "Traversal did not land through JumpLandIdle and return to Idle");
  } else {
    if (stopped < 90 || stopped > 135) fail(Kind::Go, stopped, "Traversal did not return to Idle after release");
    if (!(out.pos.z > 1.0f)) fail(Kind::Go, 179, "Traversal Run did not move a metre");
  }
  std::printf("ground_traversal: run %d, idle %d, jump %d, land %d, settled %d, forward %.2f m\n",
              ran, stopped, jumped, landed, settled, out.pos.z);
}

// Standing charge through the real tracker and input binding, then release into the charged air arc and landing.
void chargeScenario(const char* tuning, const char* graph) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  seed.ground = true;
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  int charged = -1, jumped = -1, landed = -1, settled = -1, crouchFrames = 0;
  float maxHeight = 0;
  Output out{};
  for (int f = 0; f < 420; ++f) {
    Pad pad;
    // Peter's native intro lasts100frames at30Hz; hold140 to exercise its actual transition into the loop.
    pad.rt = f >= 30 && f < 184 ? 1.0f : 0.0f;
    if (f >= 40 && f < 180) pad.buttons = Pad::A;
    out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    maxHeight = std::fmax(maxHeight, out.pos.y - kPedOrigin);
    if (!(out.up.y > 0.999f)) fail(Kind::Stand, f, "charged jump tilts the actor capsule");
    const auto* clip = anim.heroGraph().Current(0);
    if (!clip) fail(Kind::Stand, f, "charged jump has no native graph class");
    if (std::strcmp(out.state, "idle_charge_jump") == 0) {
      if (charged < 0) charged = f;
      if (clip->cls->hash() == 0x966648f2) ++crouchFrames;
      if (std::fabs(out.pos.y - kPedOrigin) >= 0.01f) fail(Kind::Stand, f, "charging left the floor");
    }
    if (std::strcmp(out.state, "jump") == 0 && jumped < 0) jumped = f;
    if (std::strcmp(out.state, "jump_land_idle") == 0 && landed < 0) landed = f;
    if (landed >= 0 && out.freeFall) fail(Kind::Stand, f, "charged jump returns to air after landing");
    if (landed >= 0 && std::strcmp(out.state, "idle") == 0 && settled < 0) settled = f;
  }
  if (charged < 40 || charged >= 60 || !crouchFrames)
    fail(Kind::Stand, charged, "tracker charge never entered the charged Idle intro/loop");
  if (jumped < 180 || jumped > 184) fail(Kind::Stand, jumped, "charged jump failed the release binding");
  if (!(maxHeight > 20.0f)) fail(Kind::Stand, jumped, "charged launch did not reach its recorded high arc");
  if (landed <= jumped || settled <= landed || std::strcmp(out.state, "idle"))
    fail(Kind::Stand, settled, "charged jump did not land and settle in native Idle");
  std::printf("ground_charge: charged Idle %d (%d crouch-loop frames), jump %d, height %.2f m, landing %d, Idle %d\n",
              charged, crouchFrames, jumped, maxHeight, landed, settled);
}

// MSM2 mode's entry from GTA's ground (Host::tick: Trevor on foot with fists enters Idle), with and without GTA's
// rendered camera as the previous camera node, then the standing charge, its release and the landing back in Idle.
void gtaEntryChargeScenario(const char* tuning, const char* graph, bool externalCamera) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  seed.ground = true;
  if (externalCamera) {
    seed.externalFov = 50.0f;  // GTA's gameplay camera FOV (vertical) in that session
    // charge_cancel-20261003-204310 initial GTA view, translated so the actor's feet are at this floor origin.
    seed.camera = cameraFromGta({1.9078f, 4.1044f, 1.7970f}, {-1.151f, -1.013f, 148.491f});
    seed.forward = toMsm2(forwardOfHeading(150.0f));
  }
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  int charged = -1, jumped = -1, settled = -1, crouch = 0;
  float maxHeight = 0, entryViewStep = 0, entryFollowStep = 0, entryFovStep = 0;
  Output out{};
  for (int f = 0; f < 420; ++f) {
    Pad pad;
    pad.rt = f >= 30 && f < 184 ? 1.0f : 0.0f;
    if (f >= 40 && f < 180) pad.buttons = Pad::A;
    out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    if (externalCamera && f == 0) {
      auto step = [&](const Mat4& m) {
        const Vec3 d{m.r[3].x - seed.camera.r[3].x, m.r[3].y - seed.camera.r[3].y,
                     m.r[3].z - seed.camera.r[3].z};
        return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
      };
      entryViewStep = step(out.camera);
      entryFollowStep = step(out.cameraFollow);
      // Same native Idle cut-p99 as the actual Phase1 diagnostic; the raw Follow camera remains separately labeled.
      if (!(entryViewStep < 0.016f && entryViewStep < entryFollowStep))
        fail(Kind::Stand, f, "external previous view did not blend the first visible camera step");
      // MSM2's activation blend eases the FOV from GTA's too: no zoom step at the hand-over.
      entryFovStep = std::fabs(out.cameraFov - seed.externalFov);
      if (!(entryFovStep < 1.0f)) fail(Kind::Stand, f, "external previous view did not blend the first FOV step");
    }
    observed = {out.pos, out.vel};
    maxHeight = std::fmax(maxHeight, out.pos.y - kPedOrigin);
    if (!(out.up.y > 0.999f)) fail(Kind::Stand, f, "GTA charged jump tilts the actor");
    const ClipPlay clip = anim.current(); // Every shown native class must also exist in the GTA bake.
    if (clip.clips[0].empty()) fail(Kind::Stand, f, "GTA charge lacks a playable clip");
    if (std::strcmp(out.state, "idle_charge_jump") == 0) {
      if (charged < 0) charged = f;
      if (anim.heroGraph().Current(0)->cls->hash() == 0x966648f2) ++crouch;
      if (std::fabs(out.pos.y - kPedOrigin) >= 0.01f) fail(Kind::Stand, f, "GTA charge left floor");
    }
    if (std::strcmp(out.state, "jump") == 0 && jumped < 0) jumped = f;
    if (jumped >= 0 && settled < 0 && out.settled) settled = f;
  }
  if (charged < 40 || charged >= 60 || !crouch) fail(Kind::Stand, charged, "GTA charge entry timing");
  if (jumped < 180 || jumped > 184 || settled <= jumped || maxHeight < 20 || std::strcmp(out.state, "idle"))
    fail(Kind::Stand, settled, "GTA charge release/landing sequence");
  std::printf("gta_entry_charge: external%d charge%d loop%d jump%d settled%d height%.2f entry_view%.9f/follow%.9f fov%.6f\n",
              externalCamera, charged, crouch, jumped, settled, maxHeight, entryViewStep, entryFollowStep, entryFovStep);
}

// MSM2 mode entered from a running GTA ped (Seed::ground with GTA's run speed, the stick forward): Run from the first
// frame, keeping most of the speed (no stop and Run start from standstill).
void gtaMovingEntryScenario(const char* tuning, const char* graph) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin, 0}, {0, 0, 4.65f}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  seed.ground = true;
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  float slowest = 1e9f;
  for (int f = 0; f < 15; ++f) {
    Pad pad;
    pad.ly = 1.0f;
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    if (std::strcmp(out.state, "run")) fail(Kind::Go, f, (std::string("moving entry is not Run: ") + out.state).c_str());
    slowest = std::fmin(slowest, std::hypot(out.vel.x, out.vel.z));
  }
  if (!(slowest > 3.0f)) fail(Kind::Go, 0, ("moving entry lost its speed: " + std::to_string(slowest)).c_str());
  std::printf("gta_moving_entry: Run from frame 0, slowest %.2f m/s of 4.65 over 15 frames\n", slowest);
}

// Traversal-only mode follows Host::gtaFrameTraversal: observe GTA ground, then enter/step only when ground() requests
// ownership; landing settles and hands back, Back cancels.
void gtaChargeScenario(const char* tuning, const char* graph, int mode, bool externalCamera = false) {
  const bool cancel = mode == 1, unwind = mode == 2;
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  seed.handBack = true;
  if (externalCamera) {
    seed.externalFov = 50.0f;  // GTA's gameplay camera FOV (vertical) in that session
    // charge_cancel-20261003-204310 initial GTA view, translated so the actor's feet are at this floor origin.
    seed.camera = cameraFromGta({1.9078f, 4.1044f, 1.7970f}, {-1.151f, -1.013f, 148.491f});
    seed.forward = toMsm2(forwardOfHeading(150.0f));
  }
  Observed observed{seed.pos, seed.vel};
  bool active = false, first = true;
  int charged = -1, jumped = -1, returned = -1, crouch = 0, entries = 0;
  float maxHeight = 0, entryViewStep = 0, entryFollowStep = 0, entryFovStep = 0;
  for (int f = 0; f < (unwind ? 160 : 420); ++f) {
    Pad pad;
    pad.rt = f >= 30 && f < (unwind ? 80 : cancel ? 81 : 184) ? 1.0f : 0.0f;
    if (f >= 40 && f < (cancel ? 81 : 180)) pad.buttons = Pad::A;
    if (cancel && f == 80) pad.buttons |= Pad::Back; // Cancel while held, without a simultaneous jump release.
    if (!active) {
      seed.pos = observed.pos;
      seed.vel = observed.vel;
      if (traversal->ground(first, 1.0f / 30.0f, 1.0 / 30.0, pad, seed, floor)) {
        if (f < 40 || returned >= 0) fail(Kind::Stand, f, "GTA ground unexpectedly taken over");
        anim.reset(); // Host::enter resets graph instances, while retaining the ground request/tracker.
        traversal->enter(seed, floor);
        active = true;
        ++entries;
      }
      first = false;
    }
    if (!active) continue;
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    if (externalCamera && entries == 1 && charged < 0) {
      auto step = [&](const Mat4& m) {
        const Vec3 d{m.r[3].x - seed.camera.r[3].x, m.r[3].y - seed.camera.r[3].y,
                     m.r[3].z - seed.camera.r[3].z};
        return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
      };
      entryViewStep = step(out.camera);
      entryFollowStep = step(out.cameraFollow);
      // Same native Idle cut-p99 as the actual Phase1 diagnostic; the raw Follow camera remains separately labeled.
      if (!(entryViewStep < 0.016f && entryViewStep < entryFollowStep))
        fail(Kind::Stand, f, "external previous view did not blend the first visible camera step");
      // MSM2's activation blend eases the FOV from GTA's too: no zoom step at the hand-over.
      entryFovStep = std::fabs(out.cameraFov - seed.externalFov);
      if (!(entryFovStep < 1.0f)) fail(Kind::Stand, f, "external previous view did not blend the first FOV step");
    }
    observed = {out.pos, out.vel};
    maxHeight = std::fmax(maxHeight, out.pos.y - kPedOrigin);
    if (!(out.up.y > 0.999f)) fail(Kind::Stand, f, "GTA charged jump tilts the actor");
    const ClipPlay clip = anim.current(); // Every shown native class must also exist in the GTA bake.
    if (clip.clips[0].empty()) fail(Kind::Stand, f, "GTA charge lacks a playable clip");
    if (std::strcmp(out.state, "idle_charge_jump") == 0) {
      if (charged < 0) charged = f;
      if (anim.heroGraph().Current(0)->cls->hash() == 0x966648f2) ++crouch;
      if (std::fabs(out.pos.y - kPedOrigin) >= 0.01f) fail(Kind::Stand, f, "GTA charge left floor");
    }
    if (std::strcmp(out.state, "jump") == 0 && jumped < 0) jumped = f;
    if (out.grounded || out.cancelled) {
      if (out.cancelled != cancel) fail(Kind::Stand, f, "wrong GTA handback reason");
      returned = f;
      active = false;
      first = out.anim.move != Move::Ground; // Host::exit retains borrowed ground input history.
      observed.vel = {}; // Subsequent stationary GTA observations, not traversal motion.
    }
  }
  if (charged != 42 || entries != 1 || active) fail(Kind::Stand, charged, "GTA charge entry timing/ownership");
  if (unwind ? (returned <= 80 || returned >= 160 || jumped >= 0 || maxHeight >= 0.01f) :
      cancel ? (returned != 80 || jumped >= 0) : (jumped != 180 || returned <= jumped || !crouch || maxHeight < 20))
    fail(Kind::Stand, returned, "GTA charge release/cancel/landing sequence");
  std::printf("gta_charge: mode%d external%d entry%d loop%d jump%d handback%d height%.2f entry_view%.9f/follow%.9f fov%.6f\n",
              mode, externalCamera, charged, crouch, jumped, returned, maxHeight, entryViewStep, entryFollowStep,
              entryFovStep);
}

// Phase 1 traversal fall onto GTA ground (MSM2 mode entered in the air): the ported Fall's landing choice enters its
// hosted landing state, which plays its graph class (baked for the GTA ped) and settles (Output::settled) when it exits
// into Idle or Run, with the state's velocity. Stick forward: JumpLand; released: JumpLandIdle.
// The landing's state change releases the Fall's camera target (HTM 0x11396f0 -> HeroCameraManager vf34), so the
// follow camera keeps its distance to the hero (before: it stayed on the Fall's last target point while the hero ran
// on); the GTA ped plays the baked variant of the clip the instance's groups resolved (its kSpeed entry, not the
// group's first one).
void gtaFallLandingScenario(const char* tuning, const char* graph, bool stick) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + 40.0f, 0}, {0, 0, 8}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  const char* landing = stick ? "jump_land" : "jump_land_idle";
  int landed = -1, back = -1;
  uint32_t landClass = 0, landVariant = 0;
  std::string landClip, backState;
  float landMove = 0, camMove = 0;
  Vec3 landPos{}, landCam{}, prevPos{};
  auto camPos = [](const Output& o) { return Vec3{o.camera.r[3].x, o.camera.r[3].y, o.camera.r[3].z}; };
  Output out{};
  for (int f = 0; f < 300 && back < 0; ++f) {
    Pad pad;
    pad.ly = stick ? 1.0f : 0.0f;
    out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    const ClipPlay clip = anim.current();  // throws on a class without a baked clip
    if (clip.clips[0].empty()) fail(Kind::Go, f, "GTA landing shows no playable clip");
    if (landed < 0 && out.anim.move == Move::Ground) {
      landed = f;
      if (std::strcmp(out.state, landing)) fail(Kind::Go, f, "fall landed in another state than the port's request");
      landClass = anim.heroGraph().Current(0)->cls->hash();
      landClip = clip.clips[0];
      landVariant = clip.variant;
      landCam = camPos(out);
      landPos = out.pos;
    }
    if (landed < 0 && out.settled) fail(Kind::Go, f, "settled before a landing state");
    if (landed >= 0) {
      if (out.anim.move != Move::Ground) fail(Kind::Go, f, "landing left the ground states before settling");
      if (!(out.up.y > 0.999f && std::fabs(out.pos.y - kPedOrigin) < 0.01f)) fail(Kind::Go, f, "landing off the floor");
      landMove = std::hypot(out.pos.x - landPos.x, out.pos.z - landPos.z);
      camMove = std::hypot(camPos(out).x - landCam.x, camPos(out).z - landCam.z);
      // The ped goes where the state's motion took the mover (JumpLand moves by Run's motion, not by the clip).
      const float slip = std::hypot(out.pos.x - prevPos.x - out.vel.x / 30.0f, out.pos.z - prevPos.z - out.vel.z / 30.0f);
      if (f > landed && slip > 1e-3f) fail(Kind::Go, f, "landing displacement is not the state's motion");
    }
    prevPos = out.pos;
    if (out.settled) back = f, backState = out.state;
  }
  if (landed < 0 || back < 0) fail(Kind::Go, back, "fall did not land and settle within 10 s");
  const float speed = std::hypot(out.vel.x, out.vel.z);
  if (stick ? backState != "run" || !(speed > 1.0f) : backState != "idle" || speed > 0.5f)
    fail(Kind::Go, back, "settled state or carried velocity");
  if (!landVariant) fail(Kind::Go, landed, "landing class played without its resolved clip variant");
  if (camMove < 0.5f * landMove) fail(Kind::Go, back, "follow camera left behind during the landing state");
  std::printf("gta_fall_landing: stick%d %s at %d class %08x clip %s, settled %d in %s at %.2f m/s, moved %.2f m, "
              "camera moved %.2f m\n", stick, landing, landed, landClass, landClip.c_str(), back,
              backState.c_str(), speed, landMove, camMove);
}
#endif

void landingScenario(const char* tuning, const char* buttons, const char* graph, const char* moverTuning,
                     bool hard, bool running, bool rolling = false, const char* hero = "peter", int8_t stance = 1) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", hero);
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
  if (!run.tuning().landLimits) {
    std::printf("ground_landing: legacy tuning has no landing limits; scenario not run\n");
    return;
  }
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
  host.mover = &state;
  host.dt = 1.0f / 30.0f;
  auto data = st::MakeJumpLandIdleData(0);
  data.fallDist = hard ? 8.0f : 1.0f;
  data.vy = hard ? -15.0f : -3.0f;
  data.f4e = data.f4f = 1;
  data.f51 = uint8_t(hard);
  data.idle.stance = stance;
  auto runData = st::MakeJumpLandData(0);
  runData.fallDist = data.fallDist;
  runData.vy = data.vy;
  runData.speed = hard ? 20.0f : 3.0f;
  st::JumpLandF45(runData) = 1;
  // FallCheckLanding's explicit animation branch, with each hero's native grounded roll class.
  auto rollData = st::MakeAnimMotionData(0);
  rollData.f68 = {};
  rollData.anim = 0x41553f1f; // Fastfall_Land_Roll in both installed base animsets
  rollData.flags |= 0x20;
  if (rolling) {
    // The prior fall supplies these tags; both native clip groups have no untagged default.
    anim.heroGraph().SetTag(0xcf48f8a7, 0x46a67755); // kFallModeFastFall
    anim.heroGraph().SetTag(0xe2e03384, running ? 0xfee3bf73 : 0x093ecf2a); // kSpeedJog / kSpeedIdle
  }
  int idle = -1, ran = -1;
  int rollFrames = 0;
  float rollDistance = 0;
  for (int f = 0; f < 180; ++f) {
    const double now = 100.0 + double(f + 1) * host.dt;
    RawPad pad{};
    pad.ly = running && f < 60 ? 32767 : 0;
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
    GroundFrame frame{now, host.dt, host.dt, kCamera, 0, 0, &tm, &input, &ih, &aim, &tracker, &lock, &dropoff, 0};
    if (f == 0) {
      if (rolling) ground.request(rollData);
      else if (running) ground.request(runData);
      else ground.request(data);
      ground.enterRequested(frame, host);
    }
    else if (!ground.frame(frame, host)) fail(Kind::Stand, f, "landing handed back to external locomotion");
    if (f == 0 && ground.state() != (rolling ? HostGround::State::RollLand : running ? HostGround::State::JumpLand : HostGround::State::JumpLandIdle))
      fail(Kind::Stand, f, "landing did not enter its native state");
    if (f == 0 && ground.macro() != (rolling ? 0x400u : 0x40u)) fail(Kind::Stand, f, "landing macro flag missing");
    if (f == 0 && !rolling && anim.heroGraph().Tag(0x7e41973b) != (hard ? 0x3b482ae0 : 0xbe49abbe))
      fail(Kind::Stand, f, "landing ignores captured soft/hard limits");
    if (f == 0 && rolling && anim.heroGraph().Current(0)->cls->hash() != rollData.anim)
      fail(Kind::Stand, f, "roll landing selected a different graph class");
    if (ground.state() == HostGround::State::Run && ran < 0) ran = f;
    if (ground.state() == HostGround::State::Idle && idle < 0) idle = f;
    surfaces.frame(floor, state.position, host.dt);
    mover.step(host.dt);
    if (ground.state() == HostGround::State::RollLand) { ++rollFrames; rollDistance = mover.actor.r[3].z; }
    if (!(std::fabs(mover.actor.r[3].y) < 0.01f && mover.actor.r[1].y > 0.999f)) {
      std::fprintf(stderr, "landing %s/%s frame %d: pos %.8g %.8g %.8g, up %.8g\n", hero, rolling ? "roll" : "jump", f,
                   mover.actor.r[3].x, mover.actor.r[3].y, mover.actor.r[3].z, mover.actor.r[1].y);
      fail(Kind::Stand, f, "landing leaves the floor or tilts");
    }
    if (!anim.heroGraph().Current(0)) fail(Kind::Stand, f, "landing has no native graph class");
  }
  if (idle < 1) fail(Kind::Stand, idle, "landing never returned to Idle");
  if (running && (ran < 1 || idle <= ran)) fail(Kind::Go, idle, "running landing did not enter Run before Idle");
  if (ground.macro() != 0) fail(Kind::Stand, 179, "landing retains its macro flag in Idle");
  if (msm2::abilitylock::Locked(lock, 0, 107.0)) fail(Kind::Stand, 179, "landing retains its hard-land lock");
  if (rolling && (rollFrames < 2 || !(rollDistance > 0.25f) || host.rollCameraCalls != 1))
    fail(Kind::Stand, idle, "roll did not carry native root motion through its mover/camera entry");
  std::printf("ground_landing: %s %s %s, Run %d, Idle %d, roll %d frames/%.2f m, upright for 180 frames\n",
              hero, hard ? "hard" : "soft", rolling ? "RollLand" : running ? "JumpLand" : "JumpLandIdle", ran, idle, rollFrames, rollDistance);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5 && argc != 6) {
    std::fprintf(stderr, "usage: ground_host run.tsrn buttons.tbc data/anim/graph hero_mover.tmv\n");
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
  std::vector<Result> runs[2];
  for (std::vector<Result>& out : runs) {
    GraphSwingAnim anim(argv[3], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
    HostRun run(argv[1], anim, mover, rng);
    HostGround ground(anim, mover, run, rng);
    HostTmInput input(argv[2]);
    double inputNow = input.startTime();
    for (const Kind k : {Kind::Stand, Kind::Go, Kind::Fight})
      out.push_back(scenario(k, ground, mover, heroMover, surfaces, floor, input, inputNow, anim));
  }
  for (size_t i = 0; i < runs[0].size(); i++)
    if (runs[0][i].poses.size() != runs[1][i].poses.size() ||
        std::memcmp(runs[0][i].poses.data(), runs[1][i].poses.data(), runs[0][i].poses.size() * sizeof(Mat4)) != 0)
      fail(Kind(i), -1, "two runs differ");
  const Result& sd = runs[0][0];
  const Result& go = runs[0][1];
  const float drift = std::hypot(sd.hero.r[3].x, sd.hero.r[3].z);
  std::printf("ground_host: stand drifts %.4f m in Idle; go enters Run on frame %d (push at 30), returns to Idle on "
              "frame %d (release at 90) at %.2f m, ends at %.2f m; hero matrices equal over two runs\n",
              drift, go.runFrame, go.idleFrame, go.runDist, go.hero.r[3].z);
  std::fflush(stdout);
  if (!(drift < 0.05f)) fail(Kind::Stand, 119, "moved 5 cm or more in Idle");
  if (go.runFrame < 0 || go.runFrame > 40) fail(Kind::Go, go.runFrame, "not in Run within 10 frames of the push");
  if (!(go.runDist >= 1.0f)) fail(Kind::Go, go.idleFrame, "under 1 m along +z");
  if (go.idleFrame < 0 || go.idleFrame > 90 + 45) fail(Kind::Go, go.idleFrame, "not back in Idle within 1.5 s");
  {
    // PENDING 12: before a fight the Idle is the plain one; after a melee move in combat it is HeroStateAlertedIdle with the graph's awareness on alert, for as
    // long as Hero::Attitude keeps mode 1 (in combat, then its 5 s), then the plain Idle again.
    const Result& fight = runs[0][2];
    int firstAlert = -1, lastAlert = -1, modeOn = -1, modeOff = -1, tagOn = -1, tagOff = -1;
    for (int i = 0; i < kFightFrames; i++) {
      if (fight.alerted[size_t(i)]) (firstAlert < 0 ? firstAlert : lastAlert) = i, lastAlert = i;
      if (fight.mode[size_t(i)] != 0) (modeOn < 0 ? modeOn : modeOff) = i, modeOff = i;
      if (fight.tag[size_t(i)] == kAwarenessAlert) (tagOn < 0 ? tagOn : tagOff) = i, tagOff = i;
    }
    std::printf("ground_host: fight (move on frames %d .. %d, combat to %d, 30 fps): attitude 1 on frames %d .. %d, the awareness tag on alert %d .. %d, "
                "the Idle is AlertedIdle on frames %d .. %d (%.2f s after combat ended)\n",
                kFightStart, kFightBack - 1, kCombatEnd, modeOn, modeOff, tagOn, tagOff, firstAlert, lastAlert, float(lastAlert - kCombatEnd) / 30.0f);
    std::fflush(stdout);
    for (int i = 0; i < kFightStart; i++)
      if (fight.alerted[size_t(i)] || fight.mode[size_t(i)] != 0 || fight.tag[size_t(i)] == kAwarenessAlert) fail(Kind::Fight, i, "alerted before any fight");
    if (modeOn != kFightStart) fail(Kind::Fight, modeOn, "the attitude is not 1 from the move's first frame");
    if (firstAlert != kFightBack) fail(Kind::Fight, firstAlert, "the Idle after the move is not AlertedIdle");
    for (int i = kFightBack; i <= kCombatEnd + 140; i++)
      if (!fight.alerted[size_t(i)] || fight.tag[size_t(i)] != kAwarenessAlert) fail(Kind::Fight, i, "not alerted in combat or within 4.6 s after it");
    if (modeOff < kCombatEnd + 148 || modeOff > kCombatEnd + 153) fail(Kind::Fight, modeOff, "the attitude does not return 5 s after combat ended");
    if (lastAlert < modeOff || lastAlert > modeOff + 3) fail(Kind::Fight, lastAlert, "the Idle does not return to the plain class when the attitude does");
    if (fight.tag.back() != kAwarenessPassive || fight.alerted.back()) fail(Kind::Fight, kFightFrames - 1, "not the plain Idle at the end");
  }
  landingScenario(argv[1], argv[2], argv[3], argv[4], false, false);
  landingScenario(argv[1], argv[2], argv[3], argv[4], true, false);
  landingScenario(argv[1], argv[2], argv[3], argv[4], false, true);
  landingScenario(argv[1], argv[2], argv[3], argv[4], true, true);
  for (const char* hero : {"peter", "miles"}) {
    // Derived Idle requests such as DodgeLand retain the native constructor's signed stance-1.
    landingScenario(argv[1], argv[2], argv[3], argv[4], false, false, false, hero, -1);
    landingScenario(argv[1], argv[2], argv[3], argv[4], false, false, true, hero);
    landingScenario(argv[1], argv[2], argv[3], argv[4], false, true, true, hero);
  }
#ifdef TS_GROUND_TRAVERSAL
  if (argc == 6) {
    traversalScenario(argv[5], argv[3], false);
    traversalScenario(argv[5], argv[3], true);
    chargeScenario(argv[5], argv[3]);
    gtaEntryChargeScenario(argv[5], argv[3], false);
    gtaEntryChargeScenario(argv[5], argv[3], true);
    gtaChargeScenario(argv[5], argv[3], 0);
    gtaChargeScenario(argv[5], argv[3], 1);
    gtaChargeScenario(argv[5], argv[3], 2);
    gtaChargeScenario(argv[5], argv[3], 0, true);
    gtaChargeScenario(argv[5], argv[3], 1, true);
    gtaChargeScenario(argv[5], argv[3], 2, true);
    gtaMovingEntryScenario(argv[5], argv[3]);
    gtaFallLandingScenario(argv[5], argv[3], true);
    gtaFallLandingScenario(argv[5], argv[3], false);
  }
#endif
  return 0;
}

// GTA host perching (gta/plugin/src/msm2host/beam.{h,cpp}) on Linux over the LS LedgePaths
// (data/gta/ledgepaths/gta_ledgepaths.tslp) with the snapshot data/gta/tuning/beam.tsbm3 (gta/plugin/tools/beam_tuning.py),
// the pad through HostTmInput (data/gta/tuning/buttons.tbc) and the hero graph of GraphSwingAnim(data/anim/graph).
//
// Scenarios on every 5th path with a perch type, at the path point closest to its middle point:
//   air:    point perches (type 4; types 1 and 3 need the perch button): the hero 0.4 m above and 0.3 m beside the
//           point, falling at 5 m/s, through perchEntry (PerchEnter), then frames. From 2 s in BeamIdle on, the
//           host takes the ground jump.
//   jump:   point perches, a shallow entry (0.2 m above, 0.45 m back along the path, moving 2 m/s along it and
//           3 m/s down) with the stick along the path and A pressed on frames 2 and 3: PerchEnter's own jump
//           (ready at frame 8, the entry clip's minPhaseTime 0.234 s from event 0x3bff28c9; without a press in the
//           gate's window by then it takes the charge jump).
//   charge: as jump without the press: PerchEnter's charge jump.
//   idle:   every perch type: idleEntry (TransitionBeamIdle flags 0) with the hero on the point; the ground jump
//           from 2 s in BeamIdle on.
//   walk:   every perch type, idleEntry on the point with ground (a half plane at the point's height) on the path's
//           +side and the stick pushed fully that way: HeroBeamCollision finds the +side clear and BeamIdle walks off
//           into HeroStateRun (type 0x18, speed 0.4, toward the stick) after sideWalkoffInputTime, unless the path
//           has no side exit (flags bit 8), where the hero stays perched for the 200 frames, or is a point perch
//           (type 4: TransitionBeamIdle's charge, so BeamIdle's mode 4, an along mode; without NextBeam the along end
//           has no walk-off), where the hero stays perched until the host's ground jump from 2 s in BeamIdle.
//   crouch: every perch type, idleEntry on the point for 260 frames, the traversal tracker's charge
//           (BeamFrame::charge) rising from frame 40 to 74 and from frame 100 on, 0 in between: BeamIdle's vfa0
//           requests HeroStateBeamIdleChargeJump, the spent charge goes back to BeamIdle (TransitionBeamIdle anim
//           0x597a6fc5 flags 0x210), BeamIdle's vf23 ends the release clip, the second charge enters ChargeJump
//           again, its vf23 starts the crouch loop 0xbe7e406b when the 3.33 s intro ends, and from frame 230 the host
//           takes the ground jump, out of ChargeJump.
//   move:   line perches (types other than 4), idleEntry at curve parameter 0.5 with the stick (TM and pad, the camera
//           looking along the path) along the path for 100 frames, then released: BeamIdle requests BeamMove, the hero
//           walks along the path and, once the stick is released, stops and goes back to BeamIdle, or walks off the
//           end of the path into HeroStateRun (the finder's side that way under 0.3 m, the stick held). At a corner
//           or a connected path the finder's entry ahead turns the walk (the hero on the blend from the ref point to
//           it). Paths with at most
//           0.255 m of ledge on both sides (the BeamPathFinder's sides after the entry) stay in BeamIdle, as BeamMove
//           0x1204860 requires, unless the finder has an aligned entry within 1.25 m ahead (0xf93d70: BeamIdle then
//           asks the move with mode bit 1, which skips the side length; LS path 2720's 0.24 m corner segment).
//   side:   point perches, idleEntry on the point, from frame 30 the stick along the hero's forward with the free-run
//           button held (TM +0x802 bit 6, TM +0xaa0 counting from 0): BeamIdle's side exit 0x1204be0 asks the host's
//           free-run launch (TM vf102) on frame 30, unless the path has no side exit (flags bit 8) or more than 1.5 m
//           of ledge the way the hero faces.
//   drop:   as side with the stick along the perch's side: TM vf104 (the free-run launch, declined here) and vf99
//           (TransitionJumpDownFromLedge along the stick, 0.66 m) once the button has been held 0.25 s (TM +0xaa0),
//           on frame 37; none without a side exit.
// Frames at 30 Hz: pad, graph Advance, the hero's LedgePathHunter, then perchEntry / idleEntry or frame(); the hero
// runs HostMover::step and feeds its placed actor back on the next frame. BeamMove's camera alignment writes a
// FollowController nothing reads. The world has no geometry except the walk scenario's ground; the hero capsule's radius is 0.4
// (data/gta/tuning/hero_mover.tmv +0x78).
// Checked: no host query throws; every air entry hands over to BeamIdle within 3 s with the hero within 0.5 m of the
// perch point, and every air and idle scenario holds the hero within 0.01 m of it from 0.5 s in BeamIdle until the jump
// (crouch: in ChargeJump too); every BeamIdle, ChargeJump and BeamMove frame sets the tracker's standing ledge
// (0x1218f10); the BeamIdle jump is type 3 (0x1c on point perches and out of ChargeJump, whose request charges) with
// flags 0x104 (| 2 for type 3); jump leaves PerchEnter with type 0x1e flags 5, charge with type 0x1c flags 0x104; walk
// leaves through run() with the request above and skips the perched path for 1.25 s, not before sideWalkoffInputTime in
// BeamIdle; the poses are finite and two runs give the same pose bytes; crouch enters ChargeJump twice, plays the loop,
// returns to BeamIdle once and jumps from ChargeJump; move enters BeamMove (except on short paths) and is back in
// BeamIdle by the last frame, the hero within 0.01 m of the path's point (ref) from frame 15 on and the ref never past
// the path's ends; HostShakes (camerashake.tcs) moves a camera only in scenarios that enter through PerchEnter, whose
// impact starts the perch entry shake. Printed: scenarios per kind, hand-offs, drops to fall, jumps, the largest hold
// distance, BeamMove entries, the longest walk, the PerchEnter scenarios with the impact shake.
// Usage: beam_host <file.tslp> <beam.tsbm3> <buttons.tbc> <data/anim/graph> <camerashake.tcs> <hero_mover.tmv>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <vector>

#include "aim.h"
#include "aimmanager.h"
#include "beam.h"
#include "camera_shake.h"
#include "ledgeworld.h"
#include "msm2/ledge.h"
#include "msm2/zip_perch.h"
#include "mover.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "surface.h"
#include "tminput.h"

using msm2::Mat4;
using msm2::Vec3;
namespace st = msm2::state;
namespace lg = msm2::ledge;
namespace ag = msm2::animgraph;

namespace {

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
float dist(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
// BeamBaseLocalBatchA's short-ledge timer: both walkable sides at most 0.5 m (steep paths measure short, the
// finder's lengths are horizontal).
bool shortDrop(const st::BeamPathFinder& F) { return 0.5f >= F.sideAhead && 0.5f >= F.sideBehind; }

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
  // The capsule's lowest point (below its lower end) reaching the plane while moving down onto it; a capsule
  // already touching and moving away does not hit, nor one that starts below the plane (CollisionWorld::capsule).
  bool capsuleCast(Vec3 a, Vec3 b, float radius, Vec3 move, msm2host::RayHit& hit) override {
    if (!on) return false;
    const Vec3 low = a.y < b.y ? a : b;
    const float gap = low.y - radius - point.y;
    if (gap < -1e-5f || (gap > 0.0f ? !(move.y < -gap) : !(move.y < 0.0f))) return false;
    const float s = gap > 0.0f ? gap / -move.y : 0.0f;
    const Vec3 c{low.x + s * move.x, point.y, low.z + s * move.z};
    if (!((c.x - point.x) * side.x + (c.z - point.z) * side.z > 0.0f)) return false;
    hit = {};
    hit.pos = c;
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = s * std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
    return true;
  }
  void overlap(Vec3 c, float radius, std::vector<msm2host::RayHit>& out) override {
    out.clear();
    if (!on || !(c.y - point.y < radius) || !((c.x - point.x) * side.x + (c.z - point.z) * side.z > 0.0f)) return;
    msm2host::RayHit hit{};
    hit.pos = {c.x, point.y, c.z};
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = std::fmax(c.y - point.y, 0.0f);
    out.push_back(hit);
  }
  Mat4 entityTransform(int) override { return msm2::BasisFromDirPos({}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

struct Host final : msm2host::BeamHost {
  msm2host::GraphSwingAnim* anim = nullptr;
  float dt = 0.0f;
  bool takeJump = false;
  int jumps = 0, falls = 0, runs = 0, skips = 0;
  st::BeamRunRequest runReq{};
  uint64_t skipHandle = 0;
  float skipTime = 0.0f;
  uint8_t jumpType = 0;
  uint32_t jumpFlags = 0;
  int freeRuns = 0, launches = 0, downs = 0, exitFrame = -1, frame = 0;
  st::JumpDownParams down{};
  bool groundJump(uint8_t type, uint32_t flags, const Vec3*, const st::SwingJumpData*, float) override {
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
  Zip webZip(uint32_t) override { return Zip::None; }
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
  msm2::Mat3 turn(const Mat4&, const Vec3&, bool) override { throw std::logic_error("BeamHost::turn no longer used"); }
  void animAdvance() override { anim->frameStart(dt); }
  bool groundFreeRun() override {
    freeRuns++;
    exitFrame = frame;
    return true;
  }
  bool jumpDown(const st::JumpDownParams& p) override {
    downs++;
    down = p;
    exitFrame = frame;
    return true;
  }
  bool freeRunLaunch() override {
    launches++;
    return false;
  }
};

// The camera looks along cam; nothing else of the hero is asked for.
struct Pad final : msm2host::TmInputHost {
  msm2::Mat3 cam = msm2::BasisFromDir({0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f});
  msm2::Mat3 camera() override { return cam; }
  Vec3 up() override { return {0.0f, 1.0f, 0.0f}; }
  uint32_t macroFlags() override { return 0; }
  bool macroF82() override { return false; }
  void lockMask(uint32_t out[4]) override { std::memset(out, 0, 16); }
  void addLock(uint32_t, uint32_t, float) override {}
  bool localF134Clear() override { return true; }
  bool cacheF1c0() override { return false; }
  bool gate() override { return true; }
  bool wingsuitInputTest() override { return false; }
  bool abilityBusy(uint32_t) override { return false; }
  int32_t moverMode() override { return 0; }
  bool inAirTrick() override { return false; }
};

enum class Kind { Air, Jump, Charge, Idle, Walk, Move, Crouch, Side, Drop };

struct Stats {
  uint64_t runs[9] = {}, sideExits = 0, sideLong = 0, drops = 0, sideNoExit = 0, handoffs = 0, falls = 0, jumps = 0, walkoffs = 0, noSideExit = 0, alongEnd = 0, moves = 0, moveEntries = 0;
  uint64_t shortPaths = 0, endWalkoffs = 0, turns = 0, crouches = 0, impacts[3] = {};
  int firstCrouch = 1000, lastCrouch = -1;
  uint64_t kinds[8] = {};
  float worstHold = 0.0f, longestWalk = 0.0f, shortestWalk = 1e30f;
};

[[noreturn]] void fail(uint32_t path, const char* what, const char* msg) {
  std::fprintf(stderr, "path %u %s: %s\n", path, what, msg);
  std::abort();
}

Stats run(const char* tuning, const char* buttons, const char* graphDir, const char* shakeFile,
          const char* moverFile, tslp::LedgeWorld& world, std::vector<uint8_t>& out) {
  const tslp::View& v = world.view();
  msm2host::GraphSwingAnim anim(graphDir, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  uint32_t rng[4] = {123456789, 362436069, 521288629, 88675123};
  msm2host::HostBeam beam(tuning, world, anim, rng);
  uint32_t shakeRng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
  msm2host::HostShakes shakes(shakeFile, shakeRng);
  msm2::tracker::Tracker trk{};
  alignas(16) uint8_t mover[0x780], moverTemplate[0x780];
  msm2host::loadHeroMover(moverFile, *reinterpret_cast<msm2::mover::MoverStandard*>(moverTemplate));
  msm2host::HostSurfaces surfaces;
  msm2host::HostMover moverEnv;
  moverEnv.mover = reinterpret_cast<msm2::mover::MoverStandard*>(mover);
  moverEnv.surfaces = &surfaces;
  auto hunter = std::make_unique<lg::Hunter>();
  auto camera = std::make_unique<msm2::camera::FollowController>();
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
    for (const Kind kind : {Kind::Air, Kind::Jump, Kind::Charge, Kind::Idle, Kind::Walk, Kind::Move, Kind::Crouch,
                            Kind::Side, Kind::Drop}) {
      const bool sideways = kind == Kind::Side || kind == Kind::Drop;
      const bool onPoint = kind == Kind::Idle || kind == Kind::Walk || kind == Kind::Crouch || sideways;
      if (kind == Kind::Move ? path.perch_type == 4 : (!onPoint || sideways) && path.perch_type != 4) continue;
      if (kind == Kind::Move) t = 0.5f;
      lg::Entry e{};
      lg::SetRef(e, i + 1, t, 0, nullptr, world);
      const Vec3 point = e.point;
      const float tl = std::hypot(e.tangent.x, e.tangent.z);
      const Vec3 along{e.tangent.x / tl, 0.0f, e.tangent.z / tl};
      static const char* const names[] = {"air", "jump", "charge", "idle", "walk", "move", "crouch", "side", "drop"};
      const char* what = names[int(kind)];
      const bool shallow = kind == Kind::Jump || kind == Kind::Charge;
      s.runs[int(kind)]++;
      s.kinds[path.perch_type & 7]++;
      beam.reset();
      shakes.reset();
      bool shook = false;
      lg::InitHunter(*hunter, {}, {});  // lists 0 and 1 are not read
      Host h;
      h.anim = &anim;
      h.dt = dt;
      Pad pad;
      pad.cam = msm2::BasisFromDir(along, {0.0f, 1.0f, 0.0f});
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
      std::memcpy(mover, moverTemplate, sizeof mover);
      surfaces.reset();
      moverEnv.world = &ground;
      moverEnv.actor = H;
      moverEnv.proc = {};
      moverEnv.place(hero);
      double idleSince = -1.0;
      float sides[2] = {};
      bool entryAhead = false;  // BeamIdle's 0xf93d70: an aligned finder entry within 1.25 m ahead
      bool left = false, moved = false;
      int leftAt = -1;
      bool turned = false;
      int moveEntries = 0, chargeEntries = 0, chargeExits = 0, firstCrouch = -1;
      bool crouchLoop = false;
      float walk = 0.0f;
      Vec3 sideStick{};
      msm2host::HostBeam::State last = msm2host::HostBeam::State::None;
      msm2host::HostAimManager aimManager;  // inactive: aim type 0
      msm2host::HostAim aim(anim, aimManager, [] { return 0u; });
      const int frames = kind == Kind::Crouch ? 260 : kind == Kind::Move ? 230 : 200;
      for (int f = 0; f < frames; f++, now += dt) {
        inputNow += dt;
        const uint16_t a = kind == Kind::Jump && (f == 2 || f == 3) ? 0x1000 : 0;
        const bool push = kind == Kind::Move && f < 100;
        tm.stick = push ? along : kind == Kind::Move ? Vec3{0.0f, 0.0f, 0.0f} : tm.stick;
        tm.f7d4 = push ? 1.0f : kind == Kind::Move ? 0.0f : tm.f7d4;
        if (sideways && f == 30) {
          const Vec3 d = kind == Kind::Side ? Vec3{H.r[2].x, H.r[2].y, H.r[2].z} : e.side;
          const float l = std::hypot(d.x, d.z);
          sideStick = {d.x / l, 0.0f, d.z / l};
        }
        if (sideways && f >= 30) {
          tm.stick = sideStick;
          tm.f7d4 = 1.0f;
          tm.f802 |= 0x40;
          const float held = float(f - 29) * dt;
          std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0xaa0, &held, 4);
        }
        h.frame = f;
        input.frame(msm2host::RawPad{a, 0, 0, 0, int16_t(push ? 32767 : 0), 0, 0}, inputNow, dt);
        tm.pos = pos(H);
        lg::HunterFrame(*hunter, pos(H), {H.r[2].x, H.r[2].y, H.r[2].z}, world, world);
        msm2host::BeamFrame bf{};
        bf.now = now;
        bf.dt = dt;
        bf.inputDt = dt;
        bf.hero = H;
        bf.moverVel = vel;
        bf.tm = &tm;
        bf.input = &input;
        bf.inputHost = &pad;
        bf.world = &ground;
        bf.hunter = hunter.get();
        bf.moverRadius = 0.4f;
        bf.tracker = &trk;
        bf.moverImage = mover;
        bf.camera = camera.get();
        bf.shakes = &shakes;
        bf.moverEnv = &moverEnv;
        moverEnv.frameDt(dt);
        bf.cameraMatrix = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        bf.aim = &aim;
        bf.stickMin = 0.04f;  // global 0x99c181c
        trk.charge = kind != Kind::Crouch     ? 0.0f
                     : f >= 100              ? std::fmin(float(f - 99) / 30.0f, 1.0f)
                     : f >= 40 && f < 75     ? std::fmin(float(f - 39) / 30.0f, 1.0f)
                                             : 0.0f;
        h.takeJump = kind == Kind::Crouch ? f >= 230
                     : sideways          ? false
                                         : shallow || (idleSince >= 0.0 && now - idleSince >= 2.0);
        if (f == 0) {
          bool entered;
          if (!onPoint && kind != Kind::Move) {
            msm2::launch::PerchRecord rec{};
            rec.Type = 3;
            rec.Kind = path.perch_type;
            msm2::zip::StoreEntry(rec, e);
            entered = beam.perchRequest(bf, &rec, false, h);
            if (beam.active()) fail(i, what, "perch entered during request");
            if (entered) beam.requestedEntry(bf, h);
          } else {
            entered = beam.idleEntry(bf, i + 1, t, 0, 0, 0.0f, h);
          }
          if (!entered) fail(i, what, "entry declined");
          sides[0] = beam.finder().sideAhead;
          sides[1] = beam.finder().sideBehind;
          entryAhead = st::BeamFinderAhead(beam.finder(), 1.25f, true) != nullptr;
        } else if (!beam.frame(bf, h)) {
          left = true;
          leftAt = f;
          uint32_t mover154;
          std::memcpy(&mover154, mover + 0x154, 4);
          if (mover154 & 4) fail(i, what, "mover +0x154 bit 2 (fixed ground) still set after leaving");
          break;
        }
        surfaces.frame(ground, moverEnv.mover->position, dt);
        moverEnv.step(dt);
        H = moverEnv.actor;
        vel = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(moverEnv.mover), true);
        Mat4 shaken = H;
        shakes.update(dt, uint32_t(f), shaken, 1.0f);
        shook |= std::memcmp(&shaken, &H, sizeof H) != 0;
        const Vec3 p = pos(H);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) fail(i, what, "pose not finite");
        const auto* b = reinterpret_cast<const uint8_t*>(&H);
        out.insert(out.end(), b, b + sizeof H);
        const msm2host::HostBeam::State state = beam.state();
        if ((state == msm2host::HostBeam::State::BeamIdle || state == msm2host::HostBeam::State::ChargeJump ||
             state == msm2host::HostBeam::State::BeamMove) && (trk.standTime != now || !trk.standLedge.handle))
          fail(i, what, "tracker standing ledge not set this frame");
        uint32_t mover154;
        std::memcpy(&mover154, mover + 0x154, 4);
        if ((state == msm2host::HostBeam::State::BeamIdle || state == msm2host::HostBeam::State::ChargeJump ||
             state == msm2host::HostBeam::State::BeamMove) && !(mover154 & 4))
          fail(i, what, "mover +0x154 bit 2 (fixed ground) clear in a perch state");
        if (state == msm2host::HostBeam::State::BeamMove && last != state) moveEntries++;
        if (state == msm2host::HostBeam::State::ChargeJump) {
          if (last != state) chargeEntries++;
          if (firstCrouch < 0) firstCrouch = f;
          const ag::Instance* clip = anim.heroGraph().Current(0);
          crouchLoop |= clip && clip->cls->hash() == 0xbe7e406b;
        }
        if (last == msm2host::HostBeam::State::ChargeJump && state == msm2host::HostBeam::State::BeamIdle) chargeExits++;
        last = state;
        if (kind == Kind::Move) {
          if (state != msm2host::HostBeam::State::BeamIdle && state != msm2host::HostBeam::State::BeamMove)
            fail(i, what, "left BeamIdle / BeamMove");
          const lg::Entry& r = beam.ref();
          const st::BeamMoveLocal& ml = beam.moveLocal();
          const bool blending = state == msm2host::HostBeam::State::BeamMove && (ml.f2ac & 0x10);
          if (blending) {
            const float b = ml.nextBlend;
            const Vec3 q = ml.next.point;
            const Vec3 x{r.point.x + (q.x - r.point.x) * b, r.point.y + (q.y - r.point.y) * b,
                         r.point.z + (q.z - r.point.z) * b};
            if (dist(p, x) > 0.01f) fail(i, what, "hero off the blend toward the next entry");
            turned = true;
          } else if (dist(p, r.point) > 0.01f && f >= 15) {
            fail(i, what, "hero off the path point");
          }
          if (!(r.t >= 0.0f && r.t <= 1.0f)) fail(i, what, "ref past the path's ends");
          walk = std::fmax(walk, dist(p, point));
          moved |= state == msm2host::HostBeam::State::BeamMove;
          continue;
        }
        if (state == msm2host::HostBeam::State::BeamIdle || state == msm2host::HostBeam::State::ChargeJump) {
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
      if (onPoint || kind == Kind::Move) {
        if (shook) fail(i, what, "camera shake without PerchEnter");
      } else {
        s.impacts[int(kind)] += shook;
      }
      if (kind == Kind::Move) {
        if (left) {
          if (h.runs == 1 && !h.falls && !h.jumps) {
            const st::BeamPathFinder& F = beam.finder();
            if (leftAt >= 100) fail(i, what, "walked off the end without the stick");
            if (!((F.forward ? F.sideAhead : F.sideBehind) < 0.3f)) fail(i, what, "walked off with ledge ahead");
            s.endWalkoffs++;
            continue;
          }
          if (h.falls != 1 || h.runs || h.jumps) fail(i, what, "left the perch other than by a drop or the end");
          if (!shortDrop(beam.finder())) fail(i, what, "dropped with ledge on a side");
          s.falls++;
          continue;
        }
        if (!(sides[0] > 0.255f) && !(sides[1] > 0.255f) && !entryAhead) {
          if (moved) fail(i, what, "BeamMove on a short path");
          s.shortPaths++;
          continue;
        }
        if (!moved) fail(i, what, "no BeamMove");
        if (last != msm2host::HostBeam::State::BeamIdle) fail(i, what, "not back in BeamIdle");
        s.moves++;
        s.turns += turned;
        s.moveEntries += moveEntries;
        s.longestWalk = std::fmax(s.longestWalk, walk);
        s.shortestWalk = std::fmin(s.shortestWalk, walk);
        continue;
      }
      if (sideways) {
        const bool noSide = (path.flags >> 8) & 1;
        const st::BeamBaseLocal& L = beam.idleLocal().b;
        if (noSide) {
          if (left || h.freeRuns || h.launches || h.downs) fail(i, what, "side exit on a path without side exit");
          s.sideNoExit++;
          continue;
        }
        if (h.jumps || h.falls || h.runs) fail(i, what, "left by a jump, drop or walk-off");
        if (kind == Kind::Side) {
          if ((L.along ? L.ahead : L.behind) > 1.5f) {
            if (left || h.freeRuns) fail(i, what, "side exit with more than 1.5 m of ledge ahead");
            s.sideLong++;
            continue;
          }
          if (!left || leftAt != 30 || h.freeRuns != 1 || h.exitFrame != 30 || h.launches || h.downs)
            fail(i, what, "no free-run launch through the side exit on frame 30");
          s.sideExits++;
          continue;
        }
        if (!left || leftAt != 37 || h.launches != 1 || h.downs != 1 || h.exitFrame != 37 || h.freeRuns)
          fail(i, what, "no TM vf104 then vf99 drop on frame 37");
        if (std::memcmp(&h.down.dir, &sideStick, 12) || __builtin_bit_cast(uint32_t, h.down.dist) != 0x3f28f5c3 ||
            h.down.anim || h.down.mount || h.down.force || h.down.run)
          fail(i, what, "vf99's TransitionJumpDownFromLedge parameters");
        s.drops++;
        continue;
      }
      if (kind == Kind::Walk) {
        const bool noSide = (path.flags >> 8) & 1;
        if (noSide) {
          if (left || h.runs) fail(i, what, "walked off a path without side exit");
          s.noSideExit++;
          continue;
        }
        if (path.perch_type == 4) {
          if (h.runs || h.falls) fail(i, what, "walked off a point perch");
          s.alongEnd++;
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
      if (h.falls && !shortDrop(beam.finder())) fail(i, what, "dropped with ledge on a side");
      s.falls += h.falls;
      if (h.falls) continue;
      if (!left || h.jumps != 1) fail(i, what, "no ground jump");
      if (kind == Kind::Crouch) {
        if (chargeEntries != 2 || chargeExits != 1 || !crouchLoop || last != msm2host::HostBeam::State::ChargeJump)
          fail(i, what, "crouch: ChargeJump entries, loop, return to BeamIdle or the jump out of it");
        s.crouches++;
        s.firstCrouch = std::min(s.firstCrouch, firstCrouch);
        s.lastCrouch = std::max(s.lastCrouch, firstCrouch);
      }
      const bool point4 = path.perch_type == 4;
      uint8_t type = point4 ? 0x1c : 3;
      uint32_t flags = point4 ? 0x104u : 0x106u;
      if (kind == Kind::Jump) type = 0x1e, flags = 5;
      if (kind == Kind::Crouch) type = 0x1c, flags = 0x104;
      if (h.jumpType != type || h.jumpFlags != flags) fail(i, what, "jump type or flags");
      s.jumps++;
    }
  }
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 7) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  std::vector<uint8_t> a, b;
  const Stats s = run(argv[2], argv[3], argv[4], argv[5], argv[6], world, a);
  run(argv[2], argv[3], argv[4], argv[5], argv[6], world, b);
  if (a != b) {
    std::fprintf(stderr, "two runs differ\n");
    std::abort();
  }
  std::printf("beam_host: side exits: %llu side scenarios ask the free-run launch on frame 30 (%llu with over 1.5 m "
              "ahead stay), %llu drop scenarios ask TM vf104 then vf99 on frame 37, %llu side / drop scenarios on paths without "
              "side exit stay\n",
              (unsigned long long)s.sideExits, (unsigned long long)s.sideLong, (unsigned long long)s.drops,
              (unsigned long long)s.sideNoExit);
  std::printf("beam_host: %llu air, %llu jump, %llu charge, %llu idle, %llu walk, %llu move and %llu crouch scenarios (kinds "
              "1/3/4: %llu/%llu/%llu), %llu hand-offs to BeamIdle, %llu drops to fall, %llu jumps, %llu walk-offs (%llu "
              "paths without side exit stay, %llu point perches jump), hero at most %.4f m from the perch point in BeamIdle, %llu moves back "
              "in BeamIdle with %llu BeamMove entries (walks %.2f..%.2f m, %llu turning onto the finder's next entry), %llu walk off the end, %llu short paths "
              "stay, %llu crouches (ChargeJump from frame %d..%d, the loop, back to BeamIdle, the jump out of it), pose bytes equal "
              "over two runs; perch impact shake in %llu/%llu air, %llu/%llu jump, %llu/%llu charge scenarios\n",
              (unsigned long long)s.runs[0], (unsigned long long)s.runs[1], (unsigned long long)s.runs[2],
              (unsigned long long)s.runs[3], (unsigned long long)s.runs[4], (unsigned long long)s.runs[5],
              (unsigned long long)s.runs[6],
              (unsigned long long)s.kinds[1], (unsigned long long)s.kinds[3], (unsigned long long)s.kinds[4],
              (unsigned long long)s.handoffs, (unsigned long long)s.falls, (unsigned long long)s.jumps,
              (unsigned long long)s.walkoffs, (unsigned long long)s.noSideExit, (unsigned long long)s.alongEnd, s.worstHold,
              (unsigned long long)s.moves, (unsigned long long)s.moveEntries, s.shortestWalk, s.longestWalk,
              (unsigned long long)s.turns, (unsigned long long)s.endWalkoffs, (unsigned long long)s.shortPaths,
              (unsigned long long)s.crouches, s.firstCrouch, s.lastCrouch, (unsigned long long)s.impacts[0],
              (unsigned long long)s.runs[0], (unsigned long long)s.impacts[1], (unsigned long long)s.runs[1],
              (unsigned long long)s.impacts[2], (unsigned long long)s.runs[2]);
  return 0;
}

// GTA host wall run (gta/plugin/src/msm2host/wallrun.cpp) on Linux over a box world: a building face at z = 0
// (normal -z, 30 m high) and the ground. The hero flies at the face at 8 m/s holding RT (kWallRun) and the stick
// forward, as from a swing (flags 0x100). Checks that TransitionWallRun takes the face, that the hero then runs up
// it within reach of the face, and that the run ends; a second run pulls the stick back and presses A on the wall
// (MSM2 takes no wall jump running up with the stick into the wall or idle) and checks the wall jump (HeroStateJump
// request of jump type 0x14, away from the face). The face's top edge is a roof edge LedgePath
// (tests/wallrun/gen_box_ledge.py) and a LedgePathHunter (as HostPerch's) runs every frame: the first run checks
// that the wall probe's ledge contour (contour 1, what the wall run jump reads) finds it near the top. A third run
// keeps the stick into the face and taps A low on it, with the roof edge far above: HeroStateWallRunJump hops up
// the face and lands back in the wall run. A fourth run goes up the same face under a slab standing 1.5 m out at
// the top, whose front edge is the ledge: the wall run's ToLedge exit (probe contour 2) climbs it in
// HeroStateWallRunToLedge, on the hero graph's ToLedge clip, until the exit to JumpOverLedge. A fifth run crawls up
// the face: the crawl's TransitionWallRun (flags 0x200) asks for HeroStateWallCrawlToWallRun, the probe runs on
// that state's basis, and its vf22 re-enters the wall run. A sixth run goes up the face under an upper storey that
// stands 1.5 m out from 12 m up: the probe's jump hunt finds the storey's face and HeroStateWallRunAnimToWallRun
// (TransitionAnimToWallRun) takes the hero out onto it, back into the wall run. A seventh run goes up a 70 m face
// and presses A with the stick into it and no ledge above: the probe's fan A finds the face 20 m up and
// HeroStateWallRunLeap (TransitionWallRunLeap) carries the hero there, back into the wall run. An eighth run hits a
// face that ends 1.5 m to the side head on, after a swing release, with the stick to the side: the wall run goes
// along the face, loses it at the edge and HeroStateWallRunCornerHook turns the hero around the corner to the
// camera's way, then jumps. A ninth run goes up a 7 m face with a flat roof: within 6 m of the top TryTopMount
// takes the roof edge (probe contour 0) as HeroStateWallRunTopMount, which ends standing on the roof and runs. A
// tenth run takes the ToLedge overhang with a face 2 m back above it: HeroStateWallRunAnimEntry climbs onto that face
// and back into the wall run. An eleventh runs along a face to its side edge 8 m away and pushes the stick into the
// face as the wall ends: HeroStateWallRunCornerSling swings the hero around the corner and jumps.
// Usage: wallrun_host <tuning .tswr8> <buttons .tbc> <box ledge .tslp> <overhang ledge .tslp> <low ledge .tslp>
//        <hero graph dir> <camera .tct5> <high_swings.tst> <webline.tswl2>
//        (the ledge files from tests/wallrun/gen_box_ledge.py, the graph from data/anim/graph)
#include <stdexcept>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include "../common/box_queries.h"
#include "camera.h"
#include "camera_world.h"
#include "hero_camera.h"
#include "ledgeworld.h"
#include "msm2/ledge.h"
#include "perch.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "wallrun.h"
#include "webropes.h"

using namespace msm2host;
namespace st = msm2::state;

namespace {

using Box = boxq::Box;

// Segment a->b against boxes grown by `r` (sphere sweep as a ray against the Minkowski box); nearest entry.
// Boxes (tests/common/box_queries.h): rays and sweeps against the boxes grown by the radius, the capsule as 5 spheres
// (CollisionWorld::capsule's rule: a box the capsule starts overlapping does not hit), one hit per box with a limit.
class BoxWorld final : public World {
public:
  std::vector<Box> boxes;
  void gather(Vec3, float, std::vector<Volume>&) override { std::abort(); }
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return boxq::cast(boxes.data(), boxes.data() + boxes.size(), a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    return boxq::cast(boxes.data(), boxes.data() + boxes.size(), a, b, r, hit);
  }
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    std::vector<RayHit> h;
    capsuleCasts(a, b, r, move, 1, 0, h);
    if (h.empty()) return false;
    hit = h[0];
    return true;
  }
  void rays(Vec3 a, Vec3 b, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, 0.0f, h); });
  }
  void sweeps(Vec3 a, Vec3 b, float r, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, r, h); });
  }
  void capsuleCasts(Vec3 a, Vec3 b, float r, Vec3 move, uint16_t n, uint16_t mask,
                    std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::capsule(x, a, b, r, move, h); });
  }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }
};

const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 3, -6, 1}}};

HeroCamera* heroCamera = nullptr;
// The hero's HeroMoverManager lift block, as HostMover::liftReset leaves it at each run's start (the standing radius
// 0x3ecccccc). The test runs no mover job, so its update 0x350daf0 does not run: the wall states' feet snap (rate 0).
msm2::mover::MoverLifts heroLifts{};
void resetLifts() {
  heroLifts = msm2::mover::InitialLifts();
  msm2::mover::SetRadius(heroLifts, msm2::FloatFromBits(0x3ecccccc), 0.0f);
}

// The hero's web lines, new for each flight: HeroSwingConfig from the .tst and the sway tuning.
const uint8_t* swingConfig = nullptr;
const char* weblinePath = nullptr;
std::unique_ptr<WebRopes> webs;
uint32_t websRng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};  // the traversal's global generator at start
void newWebs(msm2::ledge::RefLookup& ledges) { webs = std::make_unique<WebRopes>(swingConfig, weblinePath, ledges, websRng); }

// The frame's rope update from hands 0.3 m either side of the hero's chest, then each shot (not released or
// retracting) rope's frame and far end by its hand slot.
void webFrame(const Vec3& pos, const Vec3& move, float dt, int (&frames)[2], Vec3 (&end)[2]) {
  webs->hero(pos, move, 0);
  WebRopes::Hand hands[2];
  for (int i = 0; i < 2; i++) {
    const Vec3 p = pos + Vec3{i ? 0.3f : -0.3f, 1.4f, 0.0f};
    hands[i] = {p, p, p};
  }
  webs->update(hands, dt);
  webs->forEachLive([&](const msm2::webline::Rope& r) {
    if (r.flags & 0x22) return;
    frames[r.slot]++;
    end[r.slot] = r.far_local;
  });
}

// kCamera turned by `deg` about y, positive towards +x.
Mat4 cameraYawed(float deg) {
  const float a = deg * 0.017453292f, s = std::sin(a), c = std::cos(a);
  Mat4 m = kCamera;
  m.r[0] = {c, 0, -s, 0};
  m.r[2] = {s, 0, c, 0};
  return m;
}

struct InputHost final : TmInputHost {
  Mat4 cam = kCamera;
  msm2::Mat3 camera() override {
    return {{{cam.r[0].x, cam.r[0].y, cam.r[0].z}, {cam.r[1].x, cam.r[1].y, cam.r[1].z},
             {cam.r[2].x, cam.r[2].y, cam.r[2].z}}};
  }
  msm2::Vec3 up() override { return {0, 1, 0}; }
  uint32_t macroFlags() override { return 0; }
  bool macroF82() override { return false; }
  void lockMask(uint32_t out[4]) override { std::memset(out, 0, 16); }
  void addLock(uint32_t, uint32_t, float) override {}
  bool localF134Clear() override { return true; }
  bool cacheF1c0() override { return false; }
  bool gate() override { return false; }
  bool wingsuitInputTest() override { return false; }
  bool abilityBusy(uint32_t) override { return false; }
  int32_t moverMode() override { return 2; }
  bool inAirTrick() override { return false; }
};

struct Host final : WallRunHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  Vec3 info104{}, info110{}, info11c{};
  int locks = 0, jumpBlends = 0, jumpExits = 0, jumps = 0, falls = 0, overLedges = 0, topCrests = 0, timedLocks = 0;
  Vec3 fallVel{};
  float lockTime = 0.0f;
  float wallTime = 0.0f;  // tracker +0x128: time in the wall run (the wall run jump's press window)
  st::FallData jumpData{};
  bool trackerF3e4() override { return false; }
  void trackerWallInfo(const Vec3& n, const Vec3& v, const Vec3* d) override {
    info104 = n, info110 = v;
    if (d) info11c = *d;
  }
  Vec3 trackerWallNormal() override { return info104; }
  int trackerLedges = 0;
  Vec3 trackerLedgePoint{};
  void trackerLedge(const msm2::ledge::Entry& ref) override { trackerLedges++, trackerLedgePoint = ref.point; }
  float releaseBlend = 0.0f;  // tracker +0x3bc: counts up after a swing release
  float trackerEnterWallInfo(const Vec3& n, const Vec3& v) override {
    info104 = n, info110 = v;
    return releaseBlend;
  }
  float trackerF128() override { return wallTime; }
  void trackerJumpBlend(float) override { jumpBlends++; }
  void trackerJumpExit() override { jumpExits++; }
  void lock(bool on) override { locks += on ? 1 : -1; }
  float heroGravity() override { return -20.0f; }
  bool jump(const st::FallData& d) override {
    jumps++;
    jumpData = d;
    return true;
  }
  bool fall(const Vec3& v) override {
    falls++;
    fallVel = v;
    return true;
  }
  bool pointLaunch(uint32_t) override { return false; }  // the box world has no launch targets
  void timedLock(float t) override { timedLocks++, lockTime = t; }
  bool jumpOverLedge(float, uint32_t, float, bool, uint32_t) override {
    overLedges++;
    return true;
  }
  bool topCrest(uint32_t, float, bool, float) override {
    topCrests++;
    return true;
  }
  int crawls = 0;
  bool crawlOk = true;  // false: HTM +0x520 declines the crawl
  Vec3 crawlPoint{}, crawlNormal{}, crawlDir{};
  bool wallCrawl(const Vec3& point, const Vec3& normal, uint32_t, const Vec3& velDir) override {
    crawls++;
    crawlPoint = point, crawlNormal = normal, crawlDir = velDir;
    return crawlOk;
  }
  int mounts = 0, groundJumps = 0, runs = 0, idles = 0;
  bool mount(const st::MountTarget&) override {
    mounts++;
    return true;
  }
  bool groundJump() override {
    groundJumps++;
    return false;
  }
  bool run(const st::TransitionRunArgs&) override {
    runs++;
    return true;
  }
  bool idle(const st::TransitionIdleArgs&) override {
    idles++;
    return true;
  }
};

Mat4 heroMatrix(const Vec3& p, const Vec3& fwd) {
  const Vec3 f = Norm(Vec3{fwd.x, 0.0f, fwd.z});
  return {{{f.z, 0, -f.x, 0}, {0, 1, 0, 0}, {f.x, 0, f.z, 0}, {p.x, p.y, p.z, 1}}};
}

struct Run {
  int startFrame = -1, exitFrame = -1, wallFrames = 0, farFrames = 0;
  // HeroMoverManager's capsule lift +0xd24 over the wall frames (the feet, world space) and the mover's copy of it.
  float liftMin = 1e30f, liftMax = 0.0f;
  bool liftInMover = true;
  float startY = 0, topY = 0, maxZ = -1e30f, minZ = 1e30f, minX = 1e30f, maxX = -1e30f;
  int ledgeFrame = -1, ledgeFrames = 0;  // wall run frames with contour 1's result ok
  float ledgeHeroY = 0;
  Vec3 ledgePos{};
  // HeroStateWallRunJump: first and last frame, hero height at its start and end, frames more than 1.5 m off.
  int jumpFrame = -1, jumpEnd = -1, jumpFar = 0;
  float jumpY0 = 0, jumpY1 = 0;
  bool reentered = false;  // the jump ended back in the wall run
  int toLedgeFrame = -1, toLedgeFrames = 0;
  // The steering assistant as the wall run's Motion reads it (after phase 0): frames in the wall run at phase 0, those
  // whose collect had sweeps, with the up sweep hitting, with a pull; the least up-sweep hit height above the hero.
  int assistFrames = 0, assistCollected = 0, assistUpHits = 0, assistPulls = 0;
  // HeroStateWallRunMove entered again on a wall turned more than 45 degrees (the inner corner), the first frame,
  // and the wall normal and hero position after the last one.
  int innerCorners = 0, innerFrame = -1;
  Vec3 innerNormal{}, innerPos{}, lastNormal{};
  float assistUpMin = 1e30f;
  // HeroStateWallRunAnimEntry: first frame, frames in it, its layer 0 class, whether it re-entered the wall run, the
  // hero's position when it left.
  int animEntryFrame = -1, animEntryFrames = 0;
  uint32_t animEntryClip = 0;
  bool animEntryReentered = false;
  Vec3 animEntryExit{};
  // HeroStateWallRunIdle: first frame and the frame it ended, hero height and depth range in it.
  int idleFrame = -1, idleEnd = -1;
  float idleY0 = 0, idleY1 = 0, idleMinZ = 1e30f, idleMaxZ = -1e30f;
  bool idleReentered = false;  // Idle ended back in the wall run
  Vec3 exitPos{};  // hero position on the exit frame
  std::vector<uint32_t> clips;  // the hero graph's layer 0 classes in the wall run, in order
  // Loop clip 0x3397cc6a frames, and those whose layer 0 rate is not clamp(mover speed / the clip's root speed,
  // 0.15, 1.15) (0x1420730).
  int loopFrames = 0, loopRateOff = 0;
  float angleMin = 1.0f, angleMax = 0.0f;  // WallRun_Angle bound to Wall_Run and Wall_Run_Intro_L/R
  // HeroStateWallRunAnimToWallRun: first frame, frames in it, the clip it requested, whether it re-entered the
  // wall run; the hero's position when it left.
  int animToFrame = -1, animToFrames = 0;
  uint32_t animToClip = 0;
  bool animToReentered = false;
  // The hero camera's target point (HeroCameraTarget_At src.a) in it: frames it moved, its distance to the hero on
  // the last frame.
  int animToCamMoved = 0;
  float animToCamGap = 0;
  Vec3 animToCam{};
  Vec3 animToExit{};
  // HeroStateWallRunLeap: first frame, frames in it, the hero's height at its start and end and the most it went
  // off the face, whether it re-entered the wall run, the probe's fan A point it took, its layer 0 classes in order.
  int leapFrame = -1, leapFrames = 0;
  float leapY0 = 0, leapY1 = 0, leapMinZ = 1e30f;
  bool leapReentered = false;
  Vec3 leapTarget{};
  std::vector<uint32_t> leapClips;
  // HeroStateWallRunCornerHook: first frame, frames in it, whether it re-entered the wall run, the hero's facing
  // when it left, its layer 0 class.
  int cornerFrame = -1, cornerFrames = 0;
  bool cornerReentered = false;
  Vec3 cornerFacing{};
  uint32_t cornerClip = 0;
  // HeroStateWallRunCornerSling: first frame, frames in it, its layer 0 class, whether it re-entered the wall run,
  // the hero's position and facing when it left.
  int slingFrame = -1, slingFrames = 0;
  uint32_t slingClip = 0;
  bool slingReentered = false;
  Vec3 slingEntry{}, slingExit{}, slingFacing{};
  float slingSpeed = 0;  // the horizontal mover speed at its entry
  // The hero's shot web lines (WebRopes) per hand slot: frames drawn, world end on the last of them.
  int lineFrames[2] = {};
  Vec3 lineEnd[2]{};
  int huntOk = 0;  // frames with the probe's jump hunt ok
  int seedRejects = 0;
  // The probe's ledge contour 0 (TryTopMount's): frames ok in the wall run, the first one's hero height and height.
  int topContourFrame = -1, topContourFrames = 0;
  float topContourHeroY = 0, topContourHeight = 0;
  // HeroStateWallRunTopMount: first frame, frames in it, its layer 0 class, the hero's position when it left.
  int topMountFrame = -1, topMountFrames = 0;
  uint32_t topMountClip = 0;
  Vec3 topMountExit{};
  float clearMax = 0;  // the probe's clearance from the wall (clearRaw), largest over the run
};

// The pad over one flight, in frames from the wall run's start: A pressed at pressA (> 0), the stick pulled back
// from backFrom, centred over [stickOff, stickOn), straight into the face from intoFrom, RT released from rtOff; -1
// for never. Else the stick is pushed forward (into the face, stickX to the side) and RT held. vel: the hero's velocity at the start of the flight.
struct Script {
  int pressA = 0, backFrom = -1, stickOff = -1, stickOn = 1 << 30, rtOff = -1, intoFrom = -1;
  Vec3 vel = {0.0f, 3.0f, 8.0f};
  float stickX = 0.0f;  // the stick's sideways part while pushed
  float camYaw = 0.0f;  // the camera's turn off the face normal, degrees towards +x
  bool swinging = false;  // the request comes from HeroStateSwing with its anchor at `anchor`
  Vec3 anchor{};
  bool seeded = false;
};

std::vector<char> readFile(const char* path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error(std::string("cannot open ") + path);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// One flight at the face, played by `s`. inputNow is the input clock, which keeps running across flights (the
// button cache keeps its times).
Run fly(HostWallRun& wr, SwingAnim& anim, HostTmInput& input, double& inputNow, Host& h, const Script& s,
        tslp::LedgeWorld& lw, msm2::ledge::Hunter& lh) {
  InputHost ih;
  ih.cam = cameraYawed(s.camYaw);
  st::TransitionManager tm{};
  wr.reset();
  resetLifts();
  Vec3 pos = {0.0f, 6.0f, -5.0f}, vel = s.vel, fwd = {0, 0, 1};
  if (s.seeded) pos.z = -0.6f;
  const float dt = 1.0f / 30.0f;
  double now = 100.0;
  Run r;
  newWebs(lw);
  heroCamera->place(ih.cam, heroMatrix(pos, fwd), now);
  for (int i = 0; i < 600; i++) {
    now += dt, inputNow += dt;
    anim.frameStart(dt);
    const int k = r.startFrame >= 0 ? i - r.startFrame : -1;
    const bool pressA = s.pressA > 0 && k == s.pressA;
    const bool back = s.backFrom >= 0 && k >= s.backFrom;
    const bool centred = s.stickOff >= 0 && k >= s.stickOff && k < s.stickOn;
    const bool into = s.intoFrom >= 0 && k >= s.intoFrom;
    const bool rt = !(s.rtOff >= 0 && k >= s.rtOff);
    const float stick = centred ? 0.0f : back ? -1.0f : into ? 1.0f : std::sqrt(1.0f - s.stickX * s.stickX);
    const float stickX = centred || back || into ? 0.0f : s.stickX;
    h.wallTime = r.startFrame >= 0 ? float(k) * dt : 0.0f;
    input.frame(RawPad{uint16_t(pressA ? 0x1000 : 0), 0, uint8_t(rt ? 255 : 0), int16_t(stickX * 32767.0f),
                       int16_t(stick * 32767.0f), 0, 0},
                inputNow, dt);
    const Mat4 hero = heroMatrix(pos, fwd);
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x6e0, &hero, sizeof hero);
    const Vec3 camFwd = {ih.cam.r[2].x, ih.cam.r[2].y, ih.cam.r[2].z};
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x740, &camFwd, 12);
    tm.heroVel = vel;
    tm.pos = pos;
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    input.update(tm, clk, ih);

    msm2::wallprobe::HunterInput hin{};
    hin.actor = hero;
    hin.stick = {stickX, 0, stick};
    hin.stickMag = std::sqrt(stickX * stickX + stick * stick);
    hin.vel = hin.vel1 = vel;
    hin.moveMode = 2;
    hin.groundValid = 1;
    hin.groundHeight = 0.0f;
    hin.tracker76f = 0x20;
    hin.tracker104 = h.info104, hin.tracker110 = h.info110;
    if (!(s.seeded && i == 0)) wr.hunterFrame(hin, {});
    if (wr.active()) {
      const msm2::WallRunSteeringAssistant& as = wr.assistant();
      r.assistFrames++;
      r.assistCollected += as.up.handle != 0;
      r.assistUpHits += as.up.hit;
      if (as.up.hit) r.assistUpMin = std::fmin(r.assistUpMin, as.f35c);
      r.assistPulls += std::fabs(as.f364) > 1e-4f;
    }
    msm2::ledge::HunterFrame(lh, pos, fwd, lw, lw);

    heroCamera->hero = hero;
    WallRunFrame f{now, dt, uint32_t(i), hero, vel, std::fmin(pos.y, 50.0f), ih.cam, &tm, &input, &ih, &lh,
                   &heroCamera->cam, heroCamera, &heroCamera->world, &heroCamera->mover,
                   s.swinging && r.startFrame < 0, s.anchor, webs.get(), &heroLifts};
    bool moving = false;
    const bool wasJumping = wr.jumping(), wasIdle = wr.idle(), wasAnimTo = wr.animToWallRun(), wasLeap = wr.leaping(),
               wasCorner = wr.cornerHook(), wasTopMount = wr.topMount(), wasAnimEntry = wr.animEntry(),
               wasSling = wr.cornerSling();
    if (!wr.active()) {
      bool requested = false;
      if (s.seeded && i == 0) {
        WallRunStart seed{};
        seed.input.dir = {0.0f, 0.0f, 1.0f};
        seed.input.vel = vel;
        seed.input.pos = pos;
        seed.input.wall_dir = seed.input.dir;
        seed.input.cam_z = 1.0f;
        seed.input.f7d4 = 1.0f;
        seed.input.f802 = 0x80;
        seed.input.g181c = 0.04f;
        seed.input.g1820 = 0.02f;
        seed.flags = 0x100;
        seed.point = {0.0f, 6.0f, 0.0f};
        seed.normal = {0.0f, 0.0f, -1.0f};
        seed.input.f7c0 = 1u << 22;
        r.seedRejects += !wr.requestSeeded(seed, f, h);
        seed.input.f7c0 = 0;
        seed.input.pos.z = -50.0f;
        r.seedRejects += !wr.requestSeeded(seed, f, h);
        seed.input.pos = pos;
        requested = wr.requestSeeded(seed, f, h);
      } else if (r.exitFrame < 0) {
        requested = wr.request(0x100, nullptr, 0, 0.0f, f, h);
      }
      if (requested) {
        wr.enter(f, h);
        r.startFrame = i;
        r.startY = pos.y;
        moving = true;
      }
    } else if (wr.check(f, h)) {
      r.exitFrame = i;
      r.exitPos = pos;
    } else {
      moving = true;
    }
    if (wr.idle() && !wasIdle && r.idleFrame < 0) r.idleFrame = i, r.idleY0 = pos.y;
    if (wasIdle && !wr.idle() && r.idleEnd < 0) r.idleEnd = i, r.idleY1 = pos.y, r.idleReentered = wr.active();
    if (wr.jumping() && !wasJumping && r.jumpFrame < 0) r.jumpFrame = i, r.jumpY0 = pos.y;
    if (wasJumping && !wr.jumping()) r.jumpEnd = i, r.jumpY1 = pos.y, r.reentered = wr.active();
    if (wr.jumping()) r.jumpFar += pos.z < -1.5f || pos.z > 0.0f;
    if (wr.animToWallRun() && !wasAnimTo && r.animToFrame < 0) {
      r.animToFrame = i;
      r.animToClip = anim.heroGraph().Current(0)->cls->hash();
    }
    if (wasAnimTo && !wr.animToWallRun()) r.animToReentered = wr.active(), r.animToExit = pos;
    r.animToFrames += wr.animToWallRun();
    if (wr.animToWallRun()) {
      const Vec3 a = heroCamera->cam.targetState().src.a;
      r.animToCamMoved += r.animToFrames > 1 && (a.x != r.animToCam.x || a.y != r.animToCam.y || a.z != r.animToCam.z);
      r.animToCam = a;
      r.animToCamGap = std::sqrt((a.x - pos.x) * (a.x - pos.x) + (a.y - pos.y) * (a.y - pos.y) +
                                 (a.z - pos.z) * (a.z - pos.z));
    }
    if (wr.leaping() && !wasLeap && r.leapFrame < 0)
      r.leapFrame = i, r.leapY0 = pos.y, r.leapTarget = wr.probe().state().fanA.point;
    if (wasLeap && !wr.leaping()) r.leapY1 = pos.y, r.leapReentered = wr.active();
    if (wr.leaping()) {
      r.leapFrames++, r.leapMinZ = std::fmin(r.leapMinZ, pos.z);
      const uint32_t c = anim.heroGraph().Current(0)->cls->hash();
      if (r.leapClips.empty() || r.leapClips.back() != c) r.leapClips.push_back(c);
    }
    if (wr.cornerHook() && !wasCorner && r.cornerFrame < 0)
      r.cornerFrame = i, r.cornerClip = anim.heroGraph().Current(0)->cls->hash();
    if (wasCorner && !wr.cornerHook()) r.cornerReentered = wr.active(), r.cornerFacing = fwd;
    r.cornerFrames += wr.cornerHook();
    if (wr.cornerSling() && !wasSling && r.slingFrame < 0)
      r.slingFrame = i, r.slingClip = anim.heroGraph().Current(0)->cls->hash(), r.slingEntry = pos,
      r.slingSpeed = std::sqrt(vel.x * vel.x + vel.z * vel.z);
    if (wasSling && !wr.cornerSling()) r.slingReentered = wr.active(), r.slingExit = pos, r.slingFacing = fwd;
    r.slingFrames += wr.cornerSling();
    if (wr.topMount() && !wasTopMount && r.topMountFrame < 0)
      r.topMountFrame = i, r.topMountClip = anim.heroGraph().Current(0)->cls->hash();
    if (wasTopMount && !wr.topMount()) r.topMountExit = pos;
    r.topMountFrames += wr.topMount();
    if (wr.animEntry() && !wasAnimEntry && r.animEntryFrame < 0)
      r.animEntryFrame = i, r.animEntryClip = anim.heroGraph().Current(0)->cls->hash();
    if (wasAnimEntry && !wr.animEntry()) r.animEntryReentered = wr.active(), r.animEntryExit = pos;
    r.animEntryFrames += wr.animEntry();
    if (moving && r.startFrame >= 0 && r.startFrame < i && !wr.jumping() && !wr.toLedge() && !wr.idle() &&
        !wr.animToWallRun() && !wr.leaping() && !wr.cornerHook() && !wr.cornerSling() && !wr.topMount() &&
        !wr.animEntry() && !wr.rangedEntry() && (r.lastNormal.x != 0.0f || r.lastNormal.z != 0.0f) &&
        r.lastNormal.x * wr.driver().normal.x + r.lastNormal.z * wr.driver().normal.z < 0.7f) {
      if (r.innerFrame < 0) r.innerFrame = i;
      r.innerCorners++, r.innerNormal = wr.driver().normal, r.innerPos = pos;
    }
    if (wr.active() && !wr.jumping()) r.lastNormal = wr.driver().normal;
    else r.lastNormal = {};
    if (moving) {
      const HostWallRun::Motion m = wr.motion(f, h);
      wr.batch(f, h);
      pos = pos + m.disp;
      vel = m.disp * (1.0f / dt);
      fwd = m.facing;
      r.wallFrames++;
      const msm2::Vec3 lift = heroLifts.capsule;
      const float liftLen = std::sqrt(lift.x * lift.x + lift.y * lift.y + lift.z * lift.z);
      r.liftMin = std::fmin(r.liftMin, liftLen), r.liftMax = std::fmax(r.liftMax, liftLen);
      r.liftInMover &= std::memcmp(&heroCamera->mover.capsule.offset, &lift, sizeof lift) == 0 &&
                       heroCamera->mover.capsule.worldOffset == 1;
      r.topY = std::fmax(r.topY, pos.y);
      r.maxZ = std::fmax(r.maxZ, pos.z);
      r.minZ = std::fmin(r.minZ, pos.z);
      r.minX = std::fmin(r.minX, pos.x), r.maxX = std::fmax(r.maxX, pos.x);
      r.farFrames += pos.z < -1.5f;
      if (const msm2::animgraph::Instance* in = anim.heroGraph().Current(0); in && !wr.jumping() && !wr.toLedge()) {
        if (r.clips.empty() || r.clips.back() != in->cls->hash()) r.clips.push_back(in->cls->hash());
        if (in->cls->hash() == 0x3397cc6a) {
          const float root = Len(anim.rootMotion(*in, 0.0f, in->duration - 1e-4f).t) / in->duration;
          r.loopFrames++;
          r.loopRateOff += std::fabs(in->rate - std::fmin(std::fmax(Len(f.moverVel) / root, 0.15f), 1.15f)) > 1e-4f;
        }
        if (const uint32_t c = in->cls->hash(); c == 0x3397cc6a || c == 0x0fb9fcee || c == 0xf5b6c18d) {
          const float angle = std::bit_cast<float>(anim.heroGraph().BoundBits(*in, 0x4c4ff823));
          r.angleMin = std::fmin(r.angleMin, angle), r.angleMax = std::fmax(r.angleMax, angle);
        }
      }
      if (wr.idle()) r.idleMinZ = std::fmin(r.idleMinZ, pos.z), r.idleMaxZ = std::fmax(r.idleMaxZ, pos.z);
    } else if (r.exitFrame >= 0) {
      break;
    } else {
      vel.y -= 20.0f * dt;
      pos = pos + vel * dt;
      if (pos.z > -0.4f) pos.z = -0.4f, vel.z = 0.0f;
      if (pos.y < 0.0f) pos.y = 0.0f, vel.y = 0.0f;
    }
    webFrame(pos, vel * dt, dt, r.lineFrames, r.lineEnd);
    wr.probeFrame(f);
    r.huntOk += wr.active() && wr.probe().state().hunt.ok;
    if (wr.active()) r.clearMax = std::fmax(r.clearMax, wr.probe().state().clearRaw);
    const msm2::wallprobe::ContourResult& c0 = wr.probe().state().contour[0].result;
    if (wr.active() && c0.ok) {
      if (r.topContourFrame < 0) r.topContourFrame = i, r.topContourHeroY = pos.y, r.topContourHeight = c0.height;
      r.topContourFrames++;
    }
    const msm2::wallprobe::ContourResult& c1 = wr.probe().state().contour[1].result;
    if (wr.active() && c1.ok) {
      if (r.ledgeFrame < 0) r.ledgeFrame = i, r.ledgeHeroY = pos.y, r.ledgePos = c1.pos;
      r.ledgeFrames++;
    }
    if (wr.toLedge()) {
      if (r.toLedgeFrame < 0) r.toLedgeFrame = i;
      r.toLedgeFrames++;
    }
  }
  return r;
}

// A ledge grab's hunter entry `e` handed to TransitionWallRunLedge with the hero at `pos`, then the state it asked
// for played with the stick forward and RT held until 10 frames after it ends.
struct RangedRun {
  bool requested = false, reentry = false;  // a request was taken; it was the WallRunMove one (in the wall run)
  int frames = 0, exitFrame = -1;           // frames in HeroStateWallRunRangedEntry, the frame it ended
  bool wallRun = false;                     // the exit went into the wall run
  std::vector<uint32_t> clips;              // layer 0 classes in RangedEntry, in order
  Vec3 exitPos{};
  float minZ = 1e30f;  // furthest out from the face in RangedEntry
  int lineFrames[2] = {};  // frames with hand 0 / 1's web line
  Vec3 lineEnd[2]{};
};

RangedRun ranged(HostWallRun& wr, SwingAnim& anim, HostTmInput& input, double& inputNow, Host& h, Vec3 pos,
                 const msm2::ledge::Entry& e, tslp::LedgeWorld& lw, msm2::ledge::Hunter& lh) {
  InputHost ih;
  st::TransitionManager tm{};
  wr.reset();
  resetLifts();
  Vec3 vel{}, fwd = {0, 0, 1};
  const float dt = 1.0f / 30.0f;
  double now = 100.0;
  RangedRun r;
  newWebs(lw);
  heroCamera->place(ih.cam, heroMatrix(pos, fwd), now);
  for (int i = 0; i < 300 && (r.exitFrame < 0 || i < r.exitFrame + 10); i++) {
    now += dt, inputNow += dt;
    anim.frameStart(dt);
    input.frame(RawPad{0, 0, 255, 0, 32767, 0, 0}, inputNow, dt);
    const Mat4 hero = heroMatrix(pos, fwd);
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x6e0, &hero, sizeof hero);
    const Vec3 camFwd = {ih.cam.r[2].x, ih.cam.r[2].y, ih.cam.r[2].z};
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x740, &camFwd, 12);
    tm.heroVel = vel;
    tm.pos = pos;
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    input.update(tm, clk, ih);
    msm2::wallprobe::HunterInput hin{};
    hin.actor = hero;
    hin.stick = {0, 0, 1};
    hin.stickMag = 1.0f;
    hin.vel = hin.vel1 = vel;
    hin.moveMode = 2;
    hin.groundValid = 1;
    hin.tracker76f = 0x20;
    hin.tracker104 = h.info104, hin.tracker110 = h.info110;
    wr.hunterFrame(hin, {});
    msm2::ledge::HunterFrame(lh, pos, fwd, lw, lw);

    heroCamera->hero = hero;
    WallRunFrame f{now, dt, uint32_t(i), hero, vel, std::fmin(pos.y, 50.0f), ih.cam, &tm, &input, &ih, &lh,
                   &heroCamera->cam, heroCamera, &heroCamera->world, &heroCamera->mover, false, {}, webs.get(), &heroLifts};
    bool moving = false;
    if (i == 0) {
      r.requested = wr.requestLedge(e, 0.35f, 1.0f, false, f, h);
      if (!r.requested) return r;
      wr.enterLedge(f, h);
      r.reentry = !wr.rangedEntry() && wr.active();
      moving = true;
    } else if (wr.active()) {
      const bool was = wr.rangedEntry();
      const bool out = wr.check(f, h);
      if (was && !wr.rangedEntry()) r.exitFrame = i, r.exitPos = pos, r.wallRun = !out;
      moving = !out;
    }
    if (wr.rangedEntry()) {
      r.frames++;
      r.minZ = std::fmin(r.minZ, pos.z);
      const uint32_t c = anim.heroGraph().Current(0)->cls->hash();
      if (r.clips.empty() || r.clips.back() != c) r.clips.push_back(c);
    }
    if (moving) {
      const HostWallRun::Motion m = wr.motion(f, h);
      wr.batch(f, h);
      pos = pos + m.disp;
      vel = m.disp * (1.0f / dt);
      fwd = m.facing;
    } else if (!wr.active()) {
      if (r.exitFrame < 0) r.exitFrame = i, r.exitPos = pos;
      break;
    }
    webFrame(pos, vel * dt, dt, r.lineFrames, r.lineEnd);
    wr.probeFrame(f);
  }
  return r;
}

struct CrawlRun {
  int requestFrame = -1;  // first frame requestFromCrawl answered
  HostWallRun::CrawlToWallRun q{};
  float wallTime = -1.0f;  // probe wallTime after the ToWallRun frames
  bool entered = false;    // reenter() left the wall run active
  int wallFrames = 0;
  float startY = 0, topY = 0, maxZ = -1e30f;
};

struct ReentryCapture final : msm2::wallrun::WallRunReentryCalls {
  msm2::wallrun::WallRunReentry q{};
  bool RequestWallRun(const msm2::wallrun::WallRunReentry& r) override {
    q = r;
    return true;
  }
};

// A hero crawling up the face (up -z, forward +y) asks for the wall run from the crawl's Move (TmWallRun(-up),
// flags 0x200), then 10 frames of the crawl's ToWallRun on the probe (its basis, 0xf55f30 timed), then its vf22
// into the wall run, which runs up the face.
CrawlRun crawl(HostWallRun& wr, HostTmInput& input, double& inputNow, Host& h, tslp::LedgeWorld& lw,
               msm2::ledge::Hunter& lh) {
  InputHost ih;
  st::TransitionManager tm{};
  tm.f7d4 = 0.05f;
  static msm2::wallcorner::Hunter corner;
  msm2::wallcorner::construct(corner);
  wr.reset();
  resetLifts();
  Vec3 pos = {0.0f, 8.0f, -0.45f}, vel = {0.0f, 1.0f, 0.0f};
  const float dt = 1.0f / 30.0f;
  double now = 200.0;
  CrawlRun r;
  heroCamera->place(ih.cam, heroMatrix(pos, {0, 0, 1}), now);
  int toWallRun = 0;
  newWebs(lw);
  int crawlLineFrames[2] = {};
  Vec3 crawlLineEnd[2]{};
  for (int i = 0; i < 120; i++) {
    now += dt, inputNow += dt;
    input.frame(RawPad{0, 0, 255, 0, 32767, 0, 0}, inputNow, dt);
    const Mat4 hero = r.entered ? heroMatrix(pos, {0, 0, 1})
                                : Mat4{{{1, 0, 0, 0}, {0, 0, -1, 0}, {0, 1, 0, 0}, {pos.x, pos.y, pos.z, 1}}};
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x6e0, &hero, sizeof hero);
    const Vec3 camFwd = {ih.cam.r[2].x, ih.cam.r[2].y, ih.cam.r[2].z};
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x740, &camFwd, 12);
    tm.heroVel = vel;
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    input.update(tm, clk, ih);
    msm2::wallprobe::HunterInput hin{};
    hin.actor = hero;
    hin.stick = {0, 0, 1.0f};
    hin.stickMag = 1.0f;
    hin.vel = hin.vel1 = vel;
    hin.moveMode = 2;
    hin.tracker76f = 0x20;
    hin.tracker104 = h.info104, hin.tracker110 = h.info110;
    wr.hunterFrame(hin, {});
    msm2::ledge::HunterFrame(lh, pos, {0, 1, 0}, lw, lw);
    heroCamera->hero = hero;
    WallRunFrame f{now, dt, uint32_t(i), hero, vel, 8.0f, kCamera, &tm, &input, &ih, &lh, &heroCamera->cam, heroCamera,
                   &heroCamera->world, &heroCamera->mover, false, {}, webs.get(), &heroLifts};

    if (r.requestFrame < 0) {
      if (wr.requestFromCrawl({0, 0, 1}, corner, f, h, &r.q)) {
        r.requestFrame = i;
        wr.probeWall(r.q.normal, {0, 0, 0}, true);
      }
    } else if (!r.entered && toWallRun < 10) {
      toWallRun++;
      wr.probeBasis({true, r.q.up, r.q.normal, {0, 0, 0}, 0.0f, 0, true});
    } else if (!r.entered) {
      r.wallTime = wr.probe().state().wallTime;
      msm2::wallrun::WallRunReentryOptions o;
      o.dir = r.q.up, o.keep_clip = 1, o.f25 = 1, o.use_dir = 1;
      ReentryCapture cap;
      msm2::wallrun::ReEnter(r.q.point, r.q.normal, r.q.handle, {0, 1, 0}, &o, wr.wallRunProbe(), {}, cap);
      wr.reenter(cap.q, f, h);
      r.entered = wr.active();
      r.startY = pos.y;
    } else if (wr.active() && !wr.check(f, h)) {
      const HostWallRun::Motion m = wr.motion(f, h);
      wr.batch(f, h);
      pos = pos + m.disp;
      vel = m.disp * (1.0f / dt);
      r.wallFrames++;
      r.topY = std::fmax(r.topY, pos.y);
      r.maxZ = std::fmax(r.maxZ, pos.z);
    }
    webFrame(pos, vel * dt, dt, crawlLineFrames, crawlLineEnd);
    wr.probeFrame(f);
  }
  return r;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun host"};
  BoxWorld boxes;
  boxes.boxes = {{{-20.0f, 0.0f, 0.0f}, {20.0f, 30.0f, 4.0f}}, {{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}}};
  if (argc != 10) {
    std::fprintf(stderr, "usage: wallrun_host wallrun.tswr8 buttons.tbc box.tslp overhang.tslp low.tslp "
                         "(tests/wallrun/gen_box_ledge.py) graph_dir camera.tct5 high_swings.tst webline.tswl2\n");
    return 2;
  }
  const std::vector<char> tst = readFile(argv[8]);
  if (tst.size() < 8 + 0x780 + 0x10a0 || std::memcmp(tst.data(), "TSTUNE02", 8) != 0)
    throw std::runtime_error(std::string("not a TSTUNE02 tuning file: ") + argv[8]);
  swingConfig = reinterpret_cast<const uint8_t*>(tst.data()) + 8 + 0x780;  // after the magic and the tracker
  weblinePath = argv[9];
  const CameraTuning camTuning = loadCameraTuning(argv[7]);
  HeroCamera camera(camTuning);
  heroCamera = &camera;
  HostTmInput input(argv[2]);
  const std::vector<char> ledgeFile = readFile(argv[3]);
  tslp::LedgeWorld ledges(ledgeFile.data());
  static msm2::ledge::Hunter lh;
  msm2::ledge::InitHunter(lh, {}, kWallClimbSearch);
  GraphSwingAnim anim(argv[6], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  HostWallRun wr(argv[1], boxes, ledges, anim);

  Host h;
  double inputNow = input.startTime();
  const Run a = fly(wr, anim, input, inputNow, h, {}, ledges, lh);
  std::printf("run: started frame %d at y %.2f, %d wall frames, top y %.2f, z %.2f..%.2f, %d frames > 1.5 m off, "
              "exit frame %d, locks %d, jump blends %d, jumps %d\n",
              a.startFrame, a.startY, a.wallFrames, a.topY, a.minZ, a.maxZ, a.farFrames, a.exitFrame, h.locks,
              h.jumpBlends, h.jumps);
  k.eq_u32(a.startFrame >= 0, 1, "wall run started", 0);
  k.eq_u32(a.wallFrames >= 20, 1, "wall run lasts 20 frames", 0);
  k.eq_u32(a.topY > a.startY + 3.0f, 1, "hero runs up the face", 0);
  k.eq_u32(a.maxZ < 0.0f && a.farFrames == 0, 1, "hero stays at the face", 0);
  // WallRunMove's Motion snaps the feet (0x350d190 / 0x350d2f0 / 0x350d030, world, rate 0) into the mover, from 0 at
  // the entry up to the recorded 0.45 m. Its OnExit's vf14 0x350ada0 (ManagerExit(4)) sends every channel's target to zero at 4 / s.
  const msm2::Vec3 exitTarget = heroLifts.capsuleTarget;
  std::printf("run lifts: capsule lift %.3f..%.3f m, in the mover %d; after the exit target (%.2f, %.2f, %.2f) rate "
              "%.1f\n", a.liftMin, a.liftMax, a.liftInMover, exitTarget.x, exitTarget.y, exitTarget.z,
              heroLifts.capsuleRate);
  k.eq_u32(a.liftMax > 0.26f && a.liftMax < 0.46f && a.liftInMover, 1, "the wall run's feet lift the capsule", 0);
  k.eq_u32(exitTarget.x == 0 && exitTarget.y == 0 && exitTarget.z == 0 && heroLifts.capsuleRate == 4.0f &&
               heroLifts.probe.rate == 4.0f && heroLifts.lift4.rate == 4.0f,
           1, "the wall run's OnExit zeroes the lifts at 4 / s", 0);
  k.eq_u32(a.exitFrame >= 0, 1, "wall run ends", 0);
  k.eq_u32(h.locks, 0, "ability lock released", 0);
  k.eq_u32(a.clearMax == 4.0f, 1, "the probe measures 4 m clear behind the hero", 0);
  std::printf("assistant: %d of %d wall frames collected, %d up hits, %d pulls\n", a.assistCollected, a.assistFrames,
              a.assistUpHits, a.assistPulls);
  k.eq_u32(a.assistFrames > 20 && a.assistCollected == a.assistFrames, 1,
           "the steering assistant collects on every frame in the wall run", 0);
  k.eq_u32(a.assistUpHits + a.assistPulls, 0, "nothing over the plain face: no up hit, no pull", 0);
  std::printf("ledge: contour 1 ok from frame %d (hero y %.2f) on %d frames, at (%.2f, %.2f, %.2f)\n", a.ledgeFrame,
              a.ledgeHeroY, a.ledgeFrames, a.ledgePos.x, a.ledgePos.y, a.ledgePos.z);
  k.eq_u32(a.ledgeFrame >= 0, 1, "contour 1 finds the roof edge", 0);
  k.eq_u32(std::fabs(a.ledgePos.y - 30.0f) < 0.5f && std::fabs(a.ledgePos.z - 0.1f) < 0.5f, 1, "contour 1 on the edge", 0);
  k.eq_u32(a.toLedgeFrame, uint32_t(-1), "no ToLedge on the plain box", 0);
  std::printf("top: contour 0 ok from frame %d (hero y %.2f, height %.2f) on %d frames, over ledge %d, mounts %d, "
              "TopMount frames %d from %d\n", a.topContourFrame, a.topContourHeroY, a.topContourHeight,
              a.topContourFrames, h.overLedges, h.mounts, a.topMountFrames, a.topMountFrame);
  std::printf("graph: layer 0 classes");
  for (uint32_t c : a.clips) std::printf(" %08x", c);
  std::printf(", %d loop clip frames, %d off the speed rate\n", a.loopFrames, a.loopRateOff);
  k.eq_u32(a.clips.size() >= 2 && a.clips[0] != 0x3397cc6a && a.clips.back() == 0x3397cc6a, 1,
           "the graph plays an entry clip, then the loop clip", 0);
  k.eq_u32(a.loopFrames >= 3 && a.loopRateOff == 0, 1, "the loop clip runs at the mover speed's rate", 0);

  // The run's direction follows the camera against the wall normal (demo30's runs: camera 64 deg off, sideways).
  for (float yaw : {0.0f, 90.0f}) {
    Host sw;
    const Run g = fly(wr, anim, input, inputNow, sw, {.vel = {8.76f, 20.0f, 14.57f}, .camYaw = yaw}, ledges, lh);
    std::printf("swing in (cam %.0f deg): started frame %d at y %.2f, %d wall frames, top y %.2f, exit (%.2f, %.2f, "
                "%.2f) frame %d, WallRun_Angle %.2f..%.2f\n",
                yaw, g.startFrame, g.startY, g.wallFrames, g.topY, g.exitPos.x, g.exitPos.y, g.exitPos.z, g.exitFrame,
                g.angleMin, g.angleMax);
    // WallRun_Angle picks the loop clip: 0.5 wall_run_up, 0 / 1 the sideways wall_run (mirrored at 1).
    const bool sampled = g.angleMin <= g.angleMax,
               up = sampled && g.topY > g.startY + 10.0f && g.angleMin > 0.4f && g.angleMax < 0.6f,
               side = sampled && g.topY < g.startY + 0.5f && std::fabs(g.exitPos.x) > 5.0f &&
                      (g.angleMax < 0.1f || g.angleMin > 0.9f);
    k.eq_u32(yaw == 0.0f ? up : side, 1,
             yaw == 0.0f ? "camera on the normal: runs up on wall_run_up" : "camera 90 deg off: runs sideways on wall_run",
             0);
  }

  Host j;
  const Run b = fly(wr, anim, input, inputNow, j, {.pressA = 15, .backFrom = 10}, ledges, lh);
  std::printf("jump: started frame %d, exit frame %d, jumps %d, type %u, dir (%.2f, %.2f, %.2f)\n", b.startFrame,
              b.exitFrame, j.jumps, uint32_t(j.jumpData.type), j.jumpData.dir.x,
              j.jumpData.dir.y, j.jumpData.dir.z);
  // The jump slot's press delay is 0.05 s: the press reads two frames after the tap at 30 fps.
  k.eq_u32(b.exitFrame >= b.startFrame + 15 && b.exitFrame <= b.startFrame + 18, 1, "A on the wall exits within 0.1 s", 0);
  k.eq_u32(j.jumps, 1, "wall jump requested", 0);
  k.eq_u32(j.jumpData.type, 0x14, "wall jump type 0x14", 0);
  k.eq_u32(j.jumpData.dir.z < 0.0f, 1, "wall jump away from the face", 0);

  Host u;
  const Run c = fly(wr, anim, input, inputNow, u, {.pressA = 9}, ledges, lh);
  std::printf("wall run jump: started frame %d, jump frames %d..%d, y %.2f -> %.2f, %d frames off the face, back in the "
              "wall run %d, exit frame %d, top y %.2f, falls %d, jumps %d, locks %d\n",
              c.startFrame, c.jumpFrame, c.jumpEnd, c.jumpY0, c.jumpY1, c.jumpFar, int(c.reentered), c.exitFrame,
              c.topY, u.falls, u.jumps, u.locks);
  std::printf("wall run jump lines: left %d frames end (%.2f, %.2f, %.2f), right %d frames end (%.2f, %.2f, %.2f)\n",
              c.lineFrames[0], c.lineEnd[0].x, c.lineEnd[0].y, c.lineEnd[0].z, c.lineFrames[1], c.lineEnd[1].x,
              c.lineEnd[1].y, c.lineEnd[1].z);
  k.eq_u32(c.jumpFrame >= 0, 1, "A low on the face enters HeroStateWallRunJump", 0);
  k.eq_u32(c.jumpEnd > c.jumpFrame && c.reentered, 1, "the jump lands back in the wall run", 0);
  k.eq_u32(c.jumpY1 > c.jumpY0 + 3.0f, 1, "the jump goes up the face", 0);
  k.eq_u32(c.jumpFar, 0, "the jump stays at the face", 0);
  k.eq_u32(c.lineFrames[0] > 0 && c.lineFrames[1] > 0 && c.lineFrames[0] < c.jumpEnd - c.jumpFrame &&
               c.lineFrames[1] < c.jumpEnd - c.jumpFrame && std::fabs(c.lineEnd[0].y - c.jumpY1) < 1.5f &&
               std::fabs(c.lineEnd[1].y - c.jumpY1) < 1.5f,
           1, "the jump clip's StartWebLineEvents shoot both hands' lines at the predicted landing", 0);
  k.eq_u32(u.falls, 0, "no fall", 0);
  k.eq_u32(u.locks, 0, "ability lock released (wall run jump)", 0);

  Host hi;
  const Run i = fly(wr, anim, input, inputNow, hi, {.stickOff = 10, .stickOn = 45}, ledges, lh);
  std::printf("idle: started frame %d, idle frames %d..%d, y %.2f -> %.2f, z %.2f..%.2f, back in the wall run %d, "
              "exit frame %d, top y %.2f, falls %d, jumps %d, timed locks %d, locks %d\n",
              i.startFrame, i.idleFrame, i.idleEnd, i.idleY0, i.idleY1, i.idleMinZ, i.idleMaxZ, int(i.idleReentered),
              i.exitFrame, i.topY, hi.falls, hi.jumps, hi.timedLocks, hi.locks);
  k.eq_u32(i.idleFrame >= 0 && i.idleFrame < i.startFrame + 45, 1, "the stick released on the face enters Idle", 0);
  k.eq_u32(i.idleEnd >= i.startFrame + 45 && i.idleReentered, 1, "the stick pushed again re-enters the wall run", 0);
  k.eq_u32(std::fabs(i.idleY1 - i.idleY0) < 0.5f, 1, "Idle holds the hero's height", 0);
  k.eq_u32(i.idleMinZ > -1.5f && i.idleMaxZ < 0.0f, 1, "Idle holds the hero at the face", 0);
  k.eq_u32(i.topY > i.idleY1 + 3.0f, 1, "the run goes on up the face", 0);
  k.eq_u32(hi.timedLocks, 0, "no timed lock after the re-entry (lock_time 0)", 0);

  // RT released in Idle: HeroStateWallRunIdle vf21 asks for the wall crawl from 0.75 m above the wall point first
  // (TM +0x520, the probe's ledge point 0xf509c0 found on the crawlable face); the box face takes it.
  Host hc;
  const Run lc = fly(wr, anim, input, inputNow, hc, {.stickOff = 10, .rtOff = 40}, ledges, lh);
  std::printf("idle crawl: idle frames %d..%d, exit frame %d, crawls %d at (%.2f, %.2f, %.2f) normal (%.2f, %.2f, %.2f), "
              "falls %d, timed locks %d, locks %d\n",
              lc.idleFrame, lc.idleEnd, lc.exitFrame, hc.crawls, hc.crawlPoint.x, hc.crawlPoint.y, hc.crawlPoint.z,
              hc.crawlNormal.x, hc.crawlNormal.y, hc.crawlNormal.z, hc.falls, hc.timedLocks, hc.locks);
  k.eq_u32(lc.idleFrame >= 0 && lc.idleEnd == lc.exitFrame, 1, "RT released in Idle leaves the wall run", 0);
  k.eq_u32(hc.crawls == 1 && hc.falls == 0, 1, "Idle's RT release enters the wall crawl", 0);
  k.eq_u32(hc.crawlNormal.x == 0.0f && hc.crawlNormal.y == 0.0f && hc.crawlNormal.z == -1.0f, 1,
           "the crawl on the face's normal", 0);
  k.eq_u32(std::fabs(hc.crawlPoint.y - (lc.idleY1 + 0.75f)) < 0.01f && hc.crawlPoint.z == 0.0f, 1,
           "the crawl from 0.75 m above the wall point", 0);
  k.eq_u32(hc.timedLocks == 1 && hc.locks == 0, 1, "OnExit locks ability 0x16 (crawl), lock released", 0);

  // The same release with the crawl declined falls off the face.
  Host hf;
  hf.crawlOk = false;
  const Run l = fly(wr, anim, input, inputNow, hf, {.stickOff = 10, .rtOff = 40}, ledges, lh);
  std::printf("idle fall: idle frames %d..%d, exit frame %d, crawls %d, falls %d, vel (%.2f, %.2f, %.2f), timed locks %d "
              "(%.2f s), locks %d\n",
              l.idleFrame, l.idleEnd, l.exitFrame, hf.crawls, hf.falls, hf.fallVel.x, hf.fallVel.y, hf.fallVel.z,
              hf.timedLocks, hf.lockTime, hf.locks);
  k.eq_u32(l.idleFrame >= 0 && l.idleEnd == l.exitFrame, 1, "RT released in Idle leaves the wall", 0);
  k.eq_u32(hf.crawls == 1 && hf.falls == 1, 1, "Idle falls when the crawl is declined", 0);
  k.eq_u32(hf.fallVel.x == 0.0f && hf.fallVel.y == 0.0f && hf.fallVel.z == -2.0f, 1,
           "the fall's velocity is twice the wall normal", 0);
  k.eq_u32(hf.timedLocks == 1 && hf.lockTime == 0.25f, 1, "OnExit locks ability 0x16 for 0.25 s", 0);
  k.eq_u32(hf.locks, 0, "ability lock released (Idle)", 0);

  BoxWorld over;
  over.boxes = boxes.boxes;
  over.boxes.push_back({{-20.0f, 30.0f, -1.5f}, {20.0f, 31.0f, 4.0f}});
  const std::vector<char> overFile = readFile(argv[4]);
  tslp::LedgeWorld overLedges(overFile.data());
  static msm2::ledge::Hunter oh;
  msm2::ledge::InitHunter(oh, {}, kWallClimbSearch);
  HostWallRun owr(argv[1], over, overLedges, anim);
  Host o;
  const Run d = fly(owr, anim, input, inputNow, o, {}, overLedges, oh);
  std::printf("to ledge: started frame %d, ToLedge frames %d..%d, exit at (%.2f, %.2f, %.2f), over ledge %d, falls "
              "%d, jumps %d, locks %d\n",
              d.startFrame, d.toLedgeFrame, d.toLedgeFrame + d.toLedgeFrames - 1, d.exitPos.x, d.exitPos.y,
              d.exitPos.z, o.overLedges, o.falls, o.jumps, o.locks);
  k.eq_u32(d.toLedgeFrame >= 0, 1, "the wall run enters HeroStateWallRunToLedge", 0);
  k.eq_u32(o.overLedges, 1, "ToLedge exits to JumpOverLedge", 0);
  k.eq_u32(d.exitFrame, uint32_t(d.toLedgeFrame + d.toLedgeFrames), "the exit ends ToLedge", 0);
  const Vec3 edge = d.exitPos - Vec3{d.exitPos.x, 31.0f, -1.4f};
  k.eq_u32(std::sqrt(edge.y * edge.y + edge.z * edge.z) < 1.0f, 1, "ToLedge ends within 1 m of the overhang edge", 0);
  k.eq_u32(o.falls + o.jumps, 0, "no fall or jump", 0);
  k.eq_u32(o.locks, 0, "ability lock released (ToLedge)", 0);
  std::printf("to ledge assistant: %d wall frames collected, %d up hits (least %.2f m), %d pulls\n", d.assistCollected,
              d.assistUpHits, d.assistUpMin, d.assistPulls);
  k.eq_u32(d.assistUpHits > 0 && d.assistUpMin > 0.0f && d.assistUpMin < 20.0f, 1,
           "the steering assistant's up sweep meets the overhang", 0);

  // An overhang over the right half of the run only: the assistant pulls the run to the clear side.
  BoxWorld side;
  side.boxes = boxes.boxes;
  side.boxes.push_back({{0.3f, 26.0f, -1.5f}, {20.0f, 27.0f, 4.0f}});
  static msm2::ledge::Hunter sideHunter;
  msm2::ledge::InitHunter(sideHunter, {}, kWallClimbSearch);
  HostWallRun sideRun(argv[1], side, ledges, anim);
  Host sideHost;
  const Run sd = fly(sideRun, anim, input, inputNow, sideHost, {}, ledges, sideHunter);
  std::printf("side overhang: %d of %d wall frames collected, %d up hits, %d pulls, x %.2f..%.2f, top y %.2f\n",
              sd.assistCollected, sd.assistFrames, sd.assistUpHits, sd.assistPulls, sd.minX, sd.maxX, sd.topY);
  k.eq_u32(sd.assistPulls > 0, 1, "the steering assistant pulls under a one-sided overhang", 0);
  k.eq_u32(sd.minX < -0.3f && sd.maxX < 0.3f, 1, "the run moves to the clear side", 0);

  Host q;
  const Run g = fly(wr, anim, input, inputNow, q, {.rtOff = 10}, ledges, lh);
  std::printf("to crawl: started frame %d, exit frame %d at (%.2f, %.2f, %.2f), crawls %d at (%.2f, %.2f, %.2f) "
              "normal (%.2f, %.2f, %.2f) dir (%.2f, %.2f, %.2f), jumps %d, locks %d\n",
              g.startFrame, g.exitFrame, g.exitPos.x, g.exitPos.y, g.exitPos.z, q.crawls, q.crawlPoint.x,
              q.crawlPoint.y, q.crawlPoint.z, q.crawlNormal.x, q.crawlNormal.y, q.crawlNormal.z, q.crawlDir.x,
              q.crawlDir.y, q.crawlDir.z, q.jumps, q.locks);
  k.eq_u32(q.crawls, 1, "letting go of the trigger asks for the wall crawl", 0);
  k.eq_u32(g.exitFrame > g.startFrame + 10, 1, "the crawl request ends the wall run after the release", 0);
  k.eq_u32(std::fabs(q.crawlPoint.z) < 0.05f && q.crawlPoint.y >= g.exitPos.y + 0.75f - 1e-4f &&
               q.crawlPoint.y < g.exitPos.y + 2.0f, 1, "the crawl point is on the face above the hero", 0);
  k.eq_u32(q.crawlNormal.z < -0.99f && q.crawlDir.y > 0.99f, 1, "the crawl gets the wall normal and the run's direction", 0);
  k.eq_u32(q.jumps + q.falls, 0, "no jump or fall (to crawl)", 0);
  k.eq_u32(q.locks, 0, "ability lock released (to crawl)", 0);

  Host w;
  const CrawlRun e = crawl(wr, input, inputNow, w, ledges, lh);
  std::printf("crawl to wall run: request frame %d, point (%.2f, %.2f, %.2f), normal (%.2f, %.2f, %.2f), up (%.2f, "
              "%.2f, %.2f), probe wallTime %.3f, re-entered %d, %d wall frames, y %.2f -> %.2f, max z %.2f, locks %d\n",
              e.requestFrame, e.q.point.x, e.q.point.y, e.q.point.z, e.q.normal.x, e.q.normal.y, e.q.normal.z, e.q.up.x,
              e.q.up.y, e.q.up.z, e.wallTime, int(e.entered), e.wallFrames, e.startY, e.topY, e.maxZ, w.locks);
  k.eq_u32(e.requestFrame >= 0, 1, "the crawl's TransitionWallRun asks for ToWallRun", 0);
  k.eq_u32(std::fabs(e.q.point.z) < 0.05f && e.q.normal.z < -0.99f, 1, "ToWallRun request on the face", 0);
  k.eq_u32(std::fabs(e.wallTime - 9.0f / 30.0f) < 1e-3f, 1, "wallTime runs on the ToWallRun basis", 0);
  k.eq_u32(e.entered && e.wallFrames >= 20, 1, "ToWallRun's vf22 re-enters the wall run", 0);
  k.eq_u32(e.topY > e.startY + 3.0f && e.maxZ < 0.0f, 1, "the re-entered wall run goes up the face", 0);

  BoxWorld storey;
  storey.boxes = boxes.boxes;
  storey.boxes.push_back({{-20.0f, 12.0f, -1.5f}, {20.0f, 27.0f, 4.0f}});
  HostWallRun swr(argv[1], storey, ledges, anim);
  Host s;
  const Run n = fly(swr, anim, input, inputNow, s, {}, ledges, lh);
  std::printf("anim to wall run: started frame %d, jump hunt ok on %d frames, AnimToWallRun frames %d..%d (clip "
              "%08x), back in the wall run %d at (%.2f, %.2f, %.2f), top y %.2f, exit frame %d, jumps %d, falls %d, "
              "locks %d; camera target moved on %d frames, %.2f m off the hero at the end\n",
              n.startFrame, n.huntOk, n.animToFrame, n.animToFrame + n.animToFrames - 1, n.animToClip,
              int(n.animToReentered), n.animToExit.x, n.animToExit.y, n.animToExit.z, n.topY, n.exitFrame, s.jumps,
              s.falls, s.locks, n.animToCamMoved, n.animToCamGap);
  std::printf("anim to wall run line: left %d frames end (%.2f, %.2f, %.2f), right %d frames end (%.2f, %.2f, %.2f)\n",
              n.lineFrames[0], n.lineEnd[0].x, n.lineEnd[0].y, n.lineEnd[0].z, n.lineFrames[1], n.lineEnd[1].x,
              n.lineEnd[1].y, n.lineEnd[1].z);
  k.eq_u32(n.animToFrame >= 0, 1, "the jump hunt under the storey enters HeroStateWallRunAnimToWallRun", 0);
  k.eq_u32(n.lineFrames[0] + n.lineFrames[1], 0, "Wall_Run_Out_2m has no StartWebLineEvent, so no web line", 0);
  k.eq_u32(n.animToClip, 0x8f3b38a1, "within 2.66 m out: Wall_Run_Out_2m", 0);
  k.eq_u32(n.animToFrames >= 5 && n.animToReentered, 1, "AnimToWallRun ends back in the wall run", 0);
  k.eq_u32(n.animToExit.y > 12.0f && n.animToExit.z > -2.1f && n.animToExit.z < -1.5f, 1,
           "the wall run resumes on the storey's face", 0);
  k.eq_u32(n.topY > 20.0f, 1, "the resumed wall run goes up the storey", 0);
  k.eq_u32(n.animToCamMoved >= n.animToFrames - 2 && n.animToCamGap < 0.25f, 1,
           "AnimToWallRun's camera event moves the camera target along its curve onto the hero", 0);
  k.eq_u32(s.falls, 0, "no fall (anim to wall run)", 0);
  k.eq_u32(s.locks, 0, "ability lock released (anim to wall run)", 0);

  BoxWorld tall;
  tall.boxes = {{{-20.0f, 0.0f, 0.0f}, {20.0f, 70.0f, 4.0f}}, boxes.boxes[1]};
  HostWallRun twr(argv[1], tall, ledges, anim);
  Host t;
  const Run p = fly(twr, anim, input, inputNow, t, {.pressA = 9}, ledges, lh);
  std::printf("leap: started frame %d, Leap frames %d..%d to (%.2f, %.2f, %.2f), y %.2f -> %.2f, min z %.2f, classes",
              p.startFrame, p.leapFrame, p.leapFrame + p.leapFrames - 1, p.leapTarget.x, p.leapTarget.y,
              p.leapTarget.z, p.leapY0, p.leapY1, p.leapMinZ);
  for (uint32_t c : p.leapClips) std::printf(" %08x", c);
  std::printf(", back in the wall run %d, top y %.2f, exit frame %d, jumps %d, falls %d, locks %d\n",
              int(p.leapReentered), p.topY, p.exitFrame, t.jumps, t.falls, t.locks);
  std::printf("leap lines: left %d frames end (%.2f, %.2f, %.2f), right %d frames end (%.2f, %.2f, %.2f)\n",
              p.lineFrames[0], p.lineEnd[0].x, p.lineEnd[0].y, p.lineEnd[0].z, p.lineFrames[1], p.lineEnd[1].x,
              p.lineEnd[1].y, p.lineEnd[1].z);
  k.eq_u32(p.leapFrame >= p.startFrame + 9 && p.leapFrame <= p.startFrame + 12, 1,
           "A with the stick into the face and no ledge above enters HeroStateWallRunLeap", 0);
  k.eq_u32(p.leapTarget.y > p.leapY0 + 18.0f && p.leapTarget.y < p.leapY0 + 22.0f && std::fabs(p.leapTarget.z) < 0.05f, 1,
           "the target is fan A's point on the face 20 m up", 0);
  const std::vector<uint32_t> leapClips = {0x370fd02e, 0x8fa5cff3, 0xe1561370, 0x6f4eda9f};
  k.eq_u32(p.leapClips == leapClips, 1, "the Leap plays the launch, flight, flight end and landing clips", 0);
  k.eq_u32(std::fabs(p.leapY1 - p.leapTarget.y) < 0.5f && p.leapMinZ > -2.0f, 1,
           "the Leap lands at the target's height within 2 m of the face", 0);
  k.eq_u32(p.leapReentered && p.topY > p.leapY1 + 3.0f, 1, "the Leap lands back in the wall run, which goes on up", 0);
  // 0x13460a0: the hands' lines 0.15 m either side of the target along the face (the target's side axis).
  k.eq_u32(p.lineFrames[0] > 0 && p.lineFrames[0] == p.lineFrames[1] && p.lineFrames[0] < p.leapFrames &&
               std::fabs(p.lineEnd[0].y - p.leapTarget.y) < 1e-3f && std::fabs(p.lineEnd[1].y - p.leapTarget.y) < 1e-3f &&
               std::fabs(std::fabs(p.lineEnd[0].x - p.lineEnd[1].x) - 0.3f) < 1e-3f,
           1, "the Leap shoots both hands' lines at the target", 0);
  k.eq_u32(t.falls, 0, "no fall (leap)", 0);
  k.eq_u32(t.locks, 0, "ability lock released (leap)", 0);

  // An inner corner: a second face at x 3 facing -x. Running +x along the first face the probe's lane fan finds it
  // and the wall run turns onto it (TransitionWallRunInnerCorner 0x1128a70).
  BoxWorld inner;
  inner.boxes = {boxes.boxes[0], {{3.0f, 0.0f, -20.0f}, {7.0f, 30.0f, 4.0f}}, boxes.boxes[1]};
  HostWallRun iwr(argv[1], inner, ledges, anim);
  Host ic;
  const Run ir = fly(iwr, anim, input, inputNow, ic, {.vel = {2.0f, 2.0f, 14.0f}, .stickX = -0.9f}, ledges, lh);
  std::printf("inner corner: started frame %d, %d turns from frame %d onto normal (%.2f, %.2f, %.2f) at (%.2f, %.2f, "
              "%.2f), x %.2f..%.2f, exit frame %d, jumps %d, falls %d, locks %d\n",
              ir.startFrame, ir.innerCorners, ir.innerFrame, ir.innerNormal.x, ir.innerNormal.y, ir.innerNormal.z,
              ir.innerPos.x, ir.innerPos.y, ir.innerPos.z, ir.minX, ir.maxX, ir.exitFrame, ic.jumps, ic.falls, ic.locks);
  k.eq_u32(ir.innerCorners >= 1 && ir.innerNormal.x < -0.9f, 1, "the run turns onto the second face at the inner corner", 0);
  k.eq_u32(ir.maxX < 3.0f, 1, "the hero stays in front of the second face", 0);
  k.eq_u32(ic.locks, 0, "ability lock released (inner corner)", 0);

  BoxWorld corner;
  corner.boxes = {{{-20.0f, 0.0f, 0.0f}, {1.5f, 30.0f, 4.0f}}, boxes.boxes[1]};
  HostWallRun ewr(argv[1], corner, ledges, anim);
  Host co;
  co.releaseBlend = 1.0f;
  const Run cr = fly(ewr, anim, input, inputNow, co, {.vel = {2.0f, 2.0f, 14.0f}, .stickX = -0.9f}, ledges, lh);
  std::printf("corner hook: started frame %d at y %.2f, CornerHook frames %d..%d (class %08x), back in the wall run %d, "
              "facing (%.2f, %.2f, %.2f), top y %.2f, exit frame %d at (%.2f, %.2f, %.2f), jumps %d (type %u), falls %d, "
              "locks %d\n",
              cr.startFrame, cr.startY, cr.cornerFrame, cr.cornerFrame + cr.cornerFrames - 1, cr.cornerClip,
              int(cr.cornerReentered), cr.cornerFacing.x, cr.cornerFacing.y, cr.cornerFacing.z, cr.topY, cr.exitFrame,
              cr.exitPos.x, cr.exitPos.y, cr.exitPos.z, co.jumps, uint32_t(co.jumpData.type), co.falls, co.locks);
  k.eq_u32(cr.cornerFrame > cr.startFrame && cr.cornerFrame <= cr.startFrame + 15, 1,
           "running head on off the face's side edge within 0.5 s enters HeroStateWallRunCornerHook", 0);
  k.eq_u32(cr.cornerClip, 0xa46429be, "CornerHook plays its clip", 0);
  std::printf("corner hook line: left %d frames, right %d frames, end (%.2f, %.2f, %.2f)\n", cr.lineFrames[0],
              cr.lineFrames[1], cr.lineEnd[1].x, cr.lineEnd[1].y, cr.lineEnd[1].z);
  // The face ends at x 1.5; the hero runs +x with the wall (z 0) on its right.
  k.eq_u32(cr.lineFrames[0] == 0 && cr.lineFrames[1] > 0 && cr.lineFrames[1] < cr.cornerFrames &&
               std::fabs(cr.lineEnd[1].x - 1.5f) < 1.0f && std::fabs(cr.lineEnd[1].z - 0.5f) < 1e-3f,
           1, "CornerHook shoots its right hand's line at the corner, 0.5 m into the wall", 0);
  // lead 0.03 + turn 0.23 (90 degrees from the run's +x to the camera's +z) + tail 0.15 = 0.41 s.
  k.eq_u32(cr.cornerFrames, 13, "CornerHook lasts lead + turn + tail", 0);
  k.eq_u32(cr.cornerFacing.z > 0.99f && cr.exitPos.x > 1.5f && cr.exitPos.z > 0.5f, 1,
           "the hero turns around the corner to the camera's way", 0);
  k.eq_u32(co.jumps == 1 && co.jumpData.type == 0x17 && co.jumpData.anim == 0xcf0bc855, 1,
           "the time up off the wall jumps (HeroStateJump type 0x17)", 0);
  k.eq_u32(co.jumpData.dir.z > 0.99f && co.jumpData.hspeed == 15.0f, 1, "the jump goes the camera's way at 15 m/s", 0);
  k.eq_u32(std::fabs(co.jumpData.vy - 2.0f * 0.5f / 0.15f) < 1e-4f && std::fabs(co.jumpData.gravity - co.jumpData.vy / 0.15f) < 1e-3f,
           1, "the jump reaches CornerSling's JumpHeight 0.5 in its TimeToPeak 0.15", 0);
  k.eq_u32(co.falls, 0, "no fall (corner hook)", 0);
  k.eq_u32(co.locks, 0, "ability lock released (corner hook)", 0);

  BoxWorld low;
  low.boxes = {{{-20.0f, 0.0f, 0.0f}, {20.0f, 7.0f, 4.0f}}, boxes.boxes[1]};
  const std::vector<char> lowFile = readFile(argv[5]);
  tslp::LedgeWorld lowLedges(lowFile.data());
  static msm2::ledge::Hunter loh;
  msm2::ledge::InitHunter(loh, {}, kWallClimbSearch);
  HostWallRun lwr(argv[1], low, lowLedges, anim);
  Host lo;
  const Run tm = fly(lwr, anim, input, inputNow, lo, {}, lowLedges, loh);
  std::printf("top mount: started frame %d at y %.2f, contour 0 ok from frame %d (hero y %.2f, height %.2f), TopMount "
              "frames %d..%d (class %08x), exit frame %d at (%.2f, %.2f, %.2f), over ledge %d, mounts %d, ground jumps "
              "%d, runs %d, idles %d, jumps %d, falls %d, locks %d\n",
              tm.startFrame, tm.startY, tm.topContourFrame, tm.topContourHeroY, tm.topContourHeight, tm.topMountFrame,
              tm.topMountFrame + tm.topMountFrames - 1, tm.topMountClip, tm.exitFrame, tm.exitPos.x, tm.exitPos.y,
              tm.exitPos.z, lo.overLedges, lo.mounts, lo.groundJumps, lo.runs, lo.idles, lo.jumps, lo.falls, lo.locks);
  k.eq_u32(tm.topContourFrame > tm.startFrame && tm.topContourHeight < 0.6f, 1,
           "contour 0 finds the low roof edge, flat behind it", 0);
  k.eq_u32(tm.topMountFrame >= tm.topContourFrame && tm.topMountFrame <= tm.topContourFrame + 1, 1,
           "within 6 m of the top TryTopMount takes the low ledge as HeroStateWallRunTopMount", 0);
  k.eq_u32(tm.topMountClip, 0x37f21edf, "TopMount plays wallrun_up_mount_r", 0);
  k.eq_u32(tm.exitFrame, uint32_t(tm.topMountFrame + tm.topMountFrames), "the clip's end ends TopMount", 0);
  k.eq_u32(std::fabs(tm.exitPos.y - 7.0f) < 0.05f && tm.exitPos.z > 0.3f && tm.exitPos.z < 1.5f, 1,
           "TopMount ends standing on the roof past the edge", 0);
  k.eq_u32(lo.groundJumps == 1 && lo.runs == 1 && lo.idles == 0, 1, "the ground jump declined, the exit runs", 0);
  k.eq_u32(lo.overLedges + lo.mounts + lo.jumps + lo.falls, 0, "no other exit (top mount)", 0);
  k.eq_u32(lo.trackerLedges == 1 && std::fabs(lo.trackerLedgePoint.y - 7.0f) < 0.05f, 1,
           "TopMount's OnEnter sets the tracker's standing ledge to the roof edge", 0);
  k.eq_u32(lo.locks, 0, "ability lock released (top mount)", 0);
  {
    Script swing;
    swing.swinging = true;
    swing.anchor = {0.0f, 40.0f, -20.0f};
    Host open;
    const Run roof = fly(lwr, anim, input, inputNow, open, swing, lowLedges, loh);
    BoxWorld stepped = low;
    stepped.boxes.push_back({{-20.0f, 0.0f, 2.0f}, {20.0f, 12.0f, 4.0f}});
    static msm2::ledge::Hunter steppedHunter;
    msm2::ledge::InitHunter(steppedHunter, {}, kWallClimbSearch);
    HostWallRun steppedRun(argv[1], stepped, lowLedges, anim);
    Host behind;
    const Run wall = fly(steppedRun, anim, input, inputNow, behind, swing, lowLedges, steppedHunter);
    std::printf("swing into the 7 m face: wall run from frame %d (not swinging %d); with a wall 2 m behind its roof "
                "edge: from frame %d\n", roof.startFrame, tm.startFrame, wall.startFrame);
    k.eq_u32(roof.startFrame < 0 && tm.startFrame >= 0, 1,
             "from a swing, ValidateWallRunPositionForSwing declines the wall run under an open roof edge", 0);
    k.eq_u32(wall.startFrame, uint32_t(tm.startFrame), "a wall within 3 m behind the roof edge lets it start", 0);
  }

  BoxWorld setback;
  setback.boxes = over.boxes;
  setback.boxes.push_back({{-20.0f, 31.0f, 0.5f}, {20.0f, 45.0f, 4.0f}});
  static msm2::ledge::Hunter sh;
  msm2::ledge::InitHunter(sh, {}, kWallClimbSearch);
  HostWallRun bwr(argv[1], setback, overLedges, anim);
  Host sb;
  const Run ae = fly(bwr, anim, input, inputNow, sb, {}, overLedges, sh);
  std::printf("anim entry: started frame %d, ToLedge frames %d..%d, AnimEntry frames %d..%d (class %08x), back in the "
              "wall run %d at (%.2f, %.2f, %.2f), top y %.2f, exit frame %d at (%.2f, %.2f, %.2f), over ledge %d, "
              "jumps %d, falls %d, locks %d\n",
              ae.startFrame, ae.toLedgeFrame, ae.toLedgeFrame + ae.toLedgeFrames - 1, ae.animEntryFrame,
              ae.animEntryFrame + ae.animEntryFrames - 1, ae.animEntryClip, int(ae.animEntryReentered),
              ae.animEntryExit.x, ae.animEntryExit.y, ae.animEntryExit.z, ae.topY, ae.exitFrame, ae.exitPos.x,
              ae.exitPos.y, ae.exitPos.z, sb.overLedges, sb.jumps, sb.falls, sb.locks);
  k.eq_u32(ae.toLedgeFrame >= 0 && ae.animEntryFrame == ae.toLedgeFrame + ae.toLedgeFrames, 1,
           "ToLedge's rays hit the setback face and it goes on as HeroStateWallRunAnimEntry", 0);
  k.eq_u32(ae.animEntryClip, 0x2b2ad57, "AnimEntry plays its clip", 0);
  k.eq_u32(ae.animEntryFrames >= 5 && ae.animEntryReentered, 1, "AnimEntry ends back in the wall run", 0);
  k.eq_u32(std::fabs(ae.animEntryExit.y - 33.9f) < 0.2f && ae.animEntryExit.z > -0.2f && ae.animEntryExit.z < 0.5f,
           1, "the wall run resumes on the setback face at ray 1's hit, 2.9 m over the ledge", 0);
  k.eq_u32(ae.topY > 40.0f, 1, "the resumed wall run goes up the setback face", 0);
  k.eq_u32(sb.overLedges + sb.falls, 0, "no jump over the ledge or fall (anim entry)", 0);
  k.eq_u32(sb.locks, 0, "ability lock released (anim entry)", 0);

  BoxWorld sling;
  sling.boxes = {{{-8.0f, 0.0f, 0.0f}, {20.0f, 30.0f, 4.0f}}, boxes.boxes[1]};
  HostWallRun cwr(argv[1], sling, ledges, anim);
  Host so;
  so.releaseBlend = 1.0f;
  const Run sr = fly(cwr, anim, input, inputNow, so, {.intoFrom = 17, .vel = {-4.0f, 0.0f, 14.0f}, .stickX = 1.0f},
                     ledges, lh);
  const msm2::wallrun::WallRunCornerData& cd = loadWallRunTuning(argv[1])->cornerSling;
  const float slingHs = std::fmax(sr.slingSpeed + std::fmin(std::fmax(sr.slingSpeed - cd.out_boost_cap, 0.0f), cd.out_boost),
                                  cd.out_floor);
  std::printf("corner sling: started frame %d, CornerSling frames %d..%d (class %08x) from (%.2f, %.2f, %.2f) at %.2f m/s, "
              "back in the wall run %d, left at (%.2f, %.2f, %.2f) facing (%.2f, %.2f, %.2f), jumps %d (type %u, anim "
              "%08x, dir %.2f %.2f %.2f, hspeed %.2f), falls %d, locks %d\n",
              sr.startFrame, sr.slingFrame, sr.slingFrame + sr.slingFrames - 1, sr.slingClip, sr.slingEntry.x,
              sr.slingEntry.y, sr.slingEntry.z, sr.slingSpeed, int(sr.slingReentered), sr.slingExit.x, sr.slingExit.y,
              sr.slingExit.z, sr.slingFacing.x, sr.slingFacing.y, sr.slingFacing.z, so.jumps,
              uint32_t(so.jumpData.type), so.jumpData.anim, so.jumpData.dir.x, so.jumpData.dir.y, so.jumpData.dir.z,
              so.jumpData.hspeed, so.falls, so.locks);
  k.eq_u32(sr.cornerFrame < 0 && sr.slingFrame > sr.startFrame + 15 && sr.slingEntry.x < -8.0f, 1,
           "losing the face past its side edge after 0.5 s, the stick into it, enters HeroStateWallRunCornerSling", 0);
  k.eq_u32(sr.slingClip, 0xc492023, "CornerSling plays WallRun_JumpOff_Corner", 0);
  std::printf("corner sling line: left %d frames, right %d frames, end (%.2f, %.2f, %.2f)\n", sr.lineFrames[0],
              sr.lineFrames[1], sr.lineEnd[0].x, sr.lineEnd[0].y, sr.lineEnd[0].z);
  // The face ends at x -8; the hero runs -x with the wall (z 0) on its left.
  k.eq_u32(sr.lineFrames[1] == 0 && sr.lineFrames[0] > 0 && sr.lineFrames[0] < sr.slingFrames &&
               std::fabs(sr.lineEnd[0].x + 8.0f) < 1.0f && std::fabs(sr.lineEnd[0].z - 0.5f) < 1e-3f,
           1, "CornerSling shoots its left hand's line at the corner, 0.5 m into the wall", 0);
  k.eq_u32(sr.slingEntry.x - sr.slingExit.x > 4.0f && sr.slingExit.z - sr.slingEntry.z > 4.0f, 1,
           "the sling carries the hero on along the run and around the corner", 0);
  k.eq_u32(sr.slingFacing.z > 0.99f, 1, "the hero faces the sling direction at the end", 0);
  k.eq_u32(so.jumps == 1 && so.jumpData.type == 0x14 && so.jumpData.anim == 0x33c1afdd && !sr.slingReentered, 1,
           "the clip's end with no wall jumps (HeroStateJump type 0x14)", 0);
  k.eq_u32(so.jumpData.dir.z > 0.99f && std::fabs(so.jumpData.hspeed - slingHs) < 1e-4f, 1,
           "the jump goes the sling's way at the CornerSlingData speed", 0);
  k.eq_u32(so.falls, 0, "no fall (corner sling)", 0);
  k.eq_u32(so.locks, 0, "ability lock released (corner sling)", 0);

  // A ledge on the face 4 m up, the hero on the ground 1.5 m out: the low pair from below (not above the ledge).
  msm2::ledge::Entry sill{};
  sill.point = {0.0f, 4.0f, 0.0f};
  sill.side = {0.0f, 0.0f, -1.0f};
  Host re;
  const RangedRun rr = ranged(wr, anim, input, inputNow, re, {0.0f, 0.0f, -1.5f}, sill, ledges, lh);
  std::printf("ranged entry: requested %d (WallRunMove %d), RangedEntry frames %d, classes", int(rr.requested),
              int(rr.reentry), rr.frames);
  for (uint32_t c : rr.clips) std::printf(" %08x", c);
  std::printf(", out to z %.2f, ended frame %d at (%.2f, %.2f, %.2f) into the wall run %d, falls %d, locks %d\n",
              rr.minZ, rr.exitFrame, rr.exitPos.x, rr.exitPos.y, rr.exitPos.z, int(rr.wallRun), re.falls, re.locks);
  std::printf("ranged entry lines: hand 0 %d frames to (%.2f, %.2f, %.2f), hand 1 %d frames to (%.2f, %.2f, %.2f)\n",
              rr.lineFrames[0], rr.lineEnd[0].x, rr.lineEnd[0].y, rr.lineEnd[0].z, rr.lineFrames[1], rr.lineEnd[1].x,
              rr.lineEnd[1].y, rr.lineEnd[1].z);
  k.eq_u32(rr.lineFrames[0] > 0 && rr.lineFrames[1] > 0 && rr.lineFrames[0] < rr.frames &&
               rr.lineFrames[1] < rr.frames && Len(rr.lineEnd[0] - Vec3{0.0f, 6.0f, 0.0f}) < 0.01f &&
               Len(rr.lineEnd[1] - Vec3{0.0f, 6.0f, 0.0f}) < 0.01f,
           1, "the clip's StartWebLineEvents shoot both hands' lines 1 m over the ledge", 0);
  k.eq_u32(rr.requested && !rr.reentry, 1, "TransitionWallRunLedge's sweeps pass and it asks for RangedEntry", 0);
  k.eq_u32(rr.clips.size() == 2 && rr.clips[0] == 0x93b546a1 && rr.clips[1] == 0xc97297d5, 1,
           "the low pair from below the ledge: clip 1, then clip 2", 0);
  k.eq_u32(Len(rr.exitPos - Vec3{0.0f, 5.0f, -0.5f}) < 0.15f, 1,
           "RangedEntry ends at its target, 1 m over the ledge and 0.5 m out", 0);
  k.eq_u32(rr.wallRun && re.falls == 0, 1, "clip 2's AllowEarlyTransition goes into the wall run (flags 0x13)", 0);
  // A ledge 2 m above the hero and in reach: the WallRunMove request instead.
  Host rm;
  const RangedRun rw = ranged(wr, anim, input, inputNow, rm, {0.0f, 2.0f, -0.6f}, sill, ledges, lh);
  std::printf("ranged entry close: requested %d (WallRunMove %d), RangedEntry frames %d\n", int(rw.requested),
              int(rw.reentry), rw.frames);
  k.eq_u32(rw.requested && rw.reentry && rw.frames == 0, 1, "a ledge in reach asks for the WallRunMove request", 0);
  boxes.boxes = {{{-20.0f, 0.0f, 0.0f}, {20.0f, 30.0f, 4.0f}}, {{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}}};
  anim.reset();
  Host seededHost;
  Script seededScript;
  seededScript.seeded = true;
  const Run seeded = fly(wr, anim, input, inputNow, seededHost, seededScript, ledges, lh);
  std::printf("seeded entry: frame %d, rejected gates %d, wall frames %d, top y %.2f, exit %d\n",
              seeded.startFrame, seeded.seedRejects, seeded.wallFrames, seeded.topY, seeded.exitFrame);
  k.eq_u32(seeded.seedRejects, 2, "seeded entry keeps ability and distance gates", 0);
  k.eq_u32(seeded.startFrame, 0, "seeded entry needs no hunter history", 0);
  k.eq_u32(seeded.wallFrames >= 20 && seeded.topY > seeded.startY + 3.0f, 1,
           "seeded entry continues through live wall motion and probes", 0);
  k.eq_u32(seeded.maxZ < 0.0f && seeded.farFrames == 0 && seeded.exitFrame >= 0, 1,
           "seeded entry stays on the facade and exits", 0);
  k.eq_u32(seededHost.locks, 0, "seeded entry releases the ability lock", 0);
  return k.report();
}

// GTA host wall crawl (gta/plugin/src/msm2host/wallcrawl.cpp) on Linux over a box world: a building face at z = 0
// (normal -z, 30 m high) and the ground, with the hero graph of GraphSwingAnim(data/anim/graph). The hero jumps at
// the face holding the stick toward it; the air entry 0x112bed0 must take the face (HeroStateWallCrawlEnter), the
// crawl must reach Move with the hero's up turned to the face normal, keep the hero on the face and climb it; near the
// top WallCornerHunter must find the roof edge with room to stand, WallCrawlSurfaceProbe must bend the hero forward
// toward it (graph variable 0xa1eeb2b6 above 0.5), and Move's TM +0x560 must turn the hero over the edge through
// HeroStateWallCrawlCorner onto the roof, upright, then hand over to the host's ground. In its Idle and Move frames the
// crawl's IK (the chain-target component, IKManager, WallCrawlCustomIKTargets and the solve on Peter's pose) must store
// all four limbs, find their wall contacts on the face and solve each end joint onto its target; on the flat face it
// leaves the hands where the clip puts them, and over a strip 2 cm proud of the face under the left hand's path it
// lifts the left hand onto the strip and leaves the right. A second climb taps A and must leave through
// ToJump into the host's jump, away from the face. A third climbs a little, then pulls the stick down; the crawl must
// turn around (Crawl_180 with the graph's facing request 0x28c8f30) and leave at the floor through ToStand into the
// host's ground state, standing. A fourth climbs, then the host's wall run side takes Move's TransitionWallRun; the
// crawl must run WallCrawlToWallRun (the hero turned upright on the face, the probe's basis from its states) and
// re-enter the wall run upward through the host. A fifth starts in the host's wall run up the face, which hands over
// through TransitionWallCrawl; the crawl must run WallRunToWallCrawl onto the face, hand over to Move and climb to
// the roof through Corner. A sixth climbs 3 m below a camera pitched up the face, then holds the stick sideways; the
// crawl must turn toward it within 1 s, crawl level to the face's side edge and turn round it through Corner onto the
// side face. With a pilaster 1 m out of the face in that path, the level crawl stops in Idle short of it, and one
// at 45 degrees up is held off its side by the crawl body (MoveProcessorBodyWallCrawl's casts over the box world)
// and climbs along it; with the face built of two coplanar boxes both cross the seam. A seventh flies into the face
// 20 degrees off square at 12 m/s; TransitionWallGrasp must take the hero
// mover's body contact (HeroStateWallGrasp), hold the hero 0.4 m off the face turned square to it, and after 0.65 s
// with the stick toward the face enter the crawl (HTM vf161) and climb; its OnEnter starts the wall grasp camera
// shake (HostShakes moves the camera from the entry frame on), and no other run shakes the camera. Then ground entries,
// the hero standing in front of a face with the stick held into it (the ground wall engage 0x112b6c0 every frame): a
// 3 m wall must be taken after the 0.2 s hold and climbed over through Corner; a 0.7 m box never; GTA's 1.02 m step
// with a panel behind it (phase1-fall-landing-20261005-035414) is taken, Enter's clip lifts the hero past its top and
// the crawl leaves through ToFall, with or without the canopy above it.
// Usage: wallcrawl_host <tuning .twc> <buttons .tbc> <graph dir> <hero_mover.tmv> <camera.tct5> <camerashake.tcs>
// (WC_DEBUG=1 prints the crawl state per frame)
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "../common/box_queries.h"
#include "aim.h"
#include "aimmanager.h"
#include "camera_shake.h"
#include "hero_camera.h"
#include "recording.h"
#include "msm2/state.h"
#include "msm2/state_perch_jump.h"
#include "surface.h"
#include "swing_anim_graph.h"
#include "wallcrawl.h"

using namespace msm2host;
namespace st = msm2::state;

namespace {

HeroCamera* heroCamera = nullptr;
HostShakes* shakes = nullptr;

using Box = boxq::Box;

// Segment a->b against boxes grown by `r` (sphere sweep as a ray against the Minkowski box); nearest entry.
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
    capsuleCasts(a, b, r, move, 1, h);
    if (h.empty()) return false;
    hit = h[0];
    return true;
  }
  // One hit per box (tests/common/box_queries.h), the limit's nearest.
  void rays(Vec3 a, Vec3 b, uint16_t n, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, 0.0f, h); });
  }
  void sweeps(Vec3 a, Vec3 b, float r, uint16_t n, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, r, h); });
  }
  void capsuleCasts(Vec3 a, Vec3 b, float r, Vec3 move, uint16_t n, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, out, [&](const Box& x, RayHit& h) { return capsuleBox(x, a, b, r, move, h); });
  }
  // The crawl body's cylinder (and any convex cast) as CollisionWorld::convex casts it, one hit per box.
  void convexCasts(const std::vector<Vec3>& pts, float r, Vec3 move, uint16_t n, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, out, [&](const Box& x, RayHit& h) { return boxq::convex(x, pts, r, move, h); });
  }
  // Each box closer than r: its closest point; from inside, the nearest face's point with the normal out of it.
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    for (const Box& x : boxes) {
      RayHit h{};
      if (boxq::touch(x, c, r, h)) out.push_back(h);
    }
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }

private:
  // CollisionWorld::capsule's rule over the capsule as 5 spheres along its axis: a box the capsule starts overlapping
  // does not hit, else the earliest contact of the spheres swept along `move`.
  static bool capsuleBox(const Box& x, const Vec3& a, const Vec3& b, float r, const Vec3& move, RayHit& best) {
    bool any = false;
    for (int i = 0; i <= 4; i++) {
      const float t = i * 0.25f;
      const Vec3 p = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
      RayHit h{};
      if (boxq::touch(x, p, r, h)) return false;
      if (advance(x, p, move, r, h) && (!any || h.dist < best.dist)) best = h, any = true;
    }
    return any;
  }
  // The sphere at c moved by `move` against box x, as CollisionWorld::capsule casts (conservative advancement along
  // the closest points, so an edge is met rounded): the first touch at most 1e-5 off, its closest point on the box and
  // the normal from it toward the sphere; none when the sphere moves away there.
  static bool advance(const Box& x, const Vec3& c, const Vec3& move, float r, RayHit& h) {
    const float len = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
    if (!(len > 0.0f)) return false;
    float t = 0.0f;
    for (int it = 0; it < 64; it++) {
      const Vec3 p = {c.x + move.x * t, c.y + move.y * t, c.z + move.z * t};
      const Vec3 q = {std::fmin(std::fmax(p.x, x.lo.x), x.hi.x), std::fmin(std::fmax(p.y, x.lo.y), x.hi.y),
                      std::fmin(std::fmax(p.z, x.lo.z), x.hi.z)};
      const Vec3 d = {p.x - q.x, p.y - q.y, p.z - q.z};
      const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
      if (!(l > 0.0f)) return false;
      const Vec3 n = {d.x / l, d.y / l, d.z / l};
      const float closing = -(move.x * n.x + move.y * n.y + move.z * n.z);
      if (closing <= 0.0f) return false;
      const float gap = l - r;
      if (gap <= 1e-5f) {
        h = {};
        h.pos = q, h.normal = n, h.dist = t * len;
        return true;
      }
      t += gap / closing;
      if (t > 1.0f) return false;
    }
    return false;
  }
};

// Level, looking straight at the face: its forward has no component in the face plane, so the crawl keeps its facing
// whatever the stick angle (StickRelative 0x144dd70 projects the view forward onto the hero's up plane).
const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 3, -6, 1}}};
// Pitched 26.6 degrees up the face, as the crawl camera behind a climbing hero: the stick steers on the face.
const Mat4 kCameraUp = {{{1, 0, 0, 0}, {0, 0.894427f, -0.447214f, 0}, {0, 0.447214f, 0.894427f, 0}, {0, 3, -6, 1}}};

struct InputHost final : TmInputHost {
  int32_t mode = 2;
  const Mat4* cam = &kCamera;
  msm2::Mat3 camera() override {
    return {{{cam->r[0].x, cam->r[0].y, cam->r[0].z}, {cam->r[1].x, cam->r[1].y, cam->r[1].z},
             {cam->r[2].x, cam->r[2].y, cam->r[2].z}}};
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
  int32_t moverMode() override { return mode; }
  bool inAirTrick() override { return false; }
};

struct Host final : WallCrawlHost {
  SwingAnim* anim = nullptr;
  float dt = 0.0f;
  bool advanced = false;  // the graph advanced this frame
  void animAdvance() override {
    if (advanced) return;
    anim->frameStart(dt);
    advanced = true;
  }
  int locks = 0, jumps = 0, falls = 0, swingJumps = 0, grounds = 0, wallRuns = 0, reentries = 0, probeWalls = 0,
      wallInfos = 0;
  Vec3 jumpUp{}, jumpVel{};
  bool grantWallRun = false;  // the wall run side takes TransitionWallRun from the crawl
  Vec3 heroPos{};
  msm2::wallrun::WallRunReentry reentry{};
  msm2::WallRunProbe probe{};
  msm2::WallRunConfig config{};
  float heroGravity() override { return -20.0f; }
  void lock(bool on) override { locks += on ? 1 : -1; }
  bool jump(const Vec3& up, const Vec3& vel) override {
    jumps++;
    jumpUp = up, jumpVel = vel;
    return true;
  }
  // The perch's TM +0x2d8 / +0x2e0: their button test (0x1112620 / 0x1112830 ask HeroButtonCache_Pressed first); the
  // request after it is the host's (ported.cpp, state_perch_jump_oracle).
  HostTmInput* input = nullptr;
  int perchJumps = 0, perchDrops = 0;
  Vec3 perchFwd{};
  float perchWindow = 0.0f;
  bool perchJump(const Vec3& fwd, float window) override { return perchPress(st::kPerchJumpButton, fwd, window, perchJumps); }
  bool perchDrop(const Vec3& fwd, float window) override { return perchPress(st::kPerchDropButton, fwd, window, perchDrops); }
  bool perchPress(uint32_t action, const Vec3& fwd, float window, int& n) {
    if (!input->pressed(action, window)) return false;
    n++;
    perchFwd = fwd, perchWindow = window;
    return true;
  }
  bool declineReentry = false;  // the wall run side refuses ToWallRun's re-entry and fall
  bool fall(const Vec3&, const st::FallRequest*) override {
    if (declineReentry) return false;
    falls++;
    return true;
  }
  bool swingJump(float) override {
    swingJumps++;
    return true;
  }
  bool ground() override {
    grounds++;
    return true;
  }
  bool webZip(uint32_t) override { return false; }
  bool wallRun(uint32_t, const Vec3*) override { return false; }
  bool groundWallRun(const msm2::wallrun::WallRunEntryRequest&) override { return false; }
  bool ledgeGrab(uint32_t) override { return false; }
  // The face's wall point level with the hero, normal -z, running up.
  bool wallRunFromCrawl(const Vec3&, msm2::wallcorner::Hunter&, msm2::wallcrawl::ToWallRunRequest* q) override {
    if (!grantWallRun) return false;
    wallRuns++;
    q->wall_ref = 0;
    q->point = {heroPos.x, heroPos.y, 0.0f};
    q->normal = {0, 0, -1};
    q->up = {0, 1, 0};
    return true;
  }
  bool reenterWallRun(const msm2::wallrun::WallRunReentry& q) override {
    if (declineReentry) return false;
    reentries++;
    reentry = q;
    return true;
  }
  // ToWallRun's TM +0x5f0 / +0x5f8 / +0x630: each call's arguments; grantSlot (1, 2, 3) lets that one take it.
  int grantSlot = 0, slotCalls[3] = {}, slotTaken = 0;
  Vec3 slotNormal{}, slotDir{};
  float slotSpeed = 0.0f, slotTime = 0.0f;
  bool slotLow = true;
  bool slot(int i, const Vec3& normal, const Vec3& dir) {
    slotCalls[i - 1]++;
    slotNormal = normal, slotDir = dir;
    if (grantSlot != i) return false;
    slotTaken = i;
    return true;
  }
  bool topMount(const Vec3& normal, const Vec3& dir, float speed, bool low) override {
    slotSpeed = speed, slotLow = low;
    return slot(1, normal, dir);
  }
  bool toLedge(const Vec3& normal, const Vec3& dir) override { return slot(2, normal, dir); }
  bool animToWallRun(const Vec3& normal, const Vec3& dir, uint32_t, float speed, float time) override {
    slotSpeed = speed, slotTime = time;
    return slot(3, normal, dir);
  }
  const msm2::WallRunProbe& wallRunProbe() override {
    probe.valid = 1;
    probe.point = {heroPos.x, heroPos.y + 1.0f, 0.0f};
    probe.normal = {0, 0, -1};
    probe.clearance = 0.3f;
    return probe;
  }
  void probeWall(const Vec3&, const Vec3&, bool) override { probeWalls++; }
  const msm2::WallRunConfig& wallRunConfig() override {
    config.fb0 = 0.5f;
    return config;
  }
  void trackerWallInfo(const Vec3&, const Vec3&) override { wallInfos++; }
};

Mat4 heroMatrix(const Vec3& p, const Vec3& fwd) {
  const Vec3 f = Norm(Vec3{fwd.x, 0.0f, fwd.z});
  return {{{f.z, 0, -f.x, 0}, {0, 1, 0, 0}, {f.x, 0, f.z, 0}, {p.x, p.y, p.z, 1}}};
}

const char* name(HostWallCrawl::State s) {
  static const char* n[] = {"None",        "Enter",  "Idle",  "Move",  "ToJump", "ToFall", "ToStand",
                            "ToWallRun",   "FromWallRun", "Corner", "Grasp", "Perch"};
  return n[int(s)];
}

struct Run {
  int entryFrame = -1, moveFrame = -1, exitFrame = -1, crawlFrames = 0, farFrames = 0, hunterOn = 0, edgeFrames = 0,
      edgeOff = 0, standFrames = 0, towFrames = 0, towOff = 0, basisOff = 0, fromFrames = 0, fromOff = 0,
      cornerFrames = 0, cornerOff = 0;
  bool fromRequested = false;
  HostWallCrawl::State fromNext = HostWallCrawl::State::None;
  Mat4 fromPose{};  // hero at the hand-over out of WallRunToWallCrawl
  int sideFrame = -1, turnFrame = -1;  // the stick goes sideways; the facing is within 25 degrees of -x
  float sideMinX = 1e30f;  // Idle and Move after the stick went sideways
  float sideMinY = 1e30f, sideMaxY = -1e30f;  // Move between the turn and the Corner
  HostWallCrawl::State cornerNext = HostWallCrawl::State::None;
  Mat4 cornerPose{};  // hero in the first state after Corner
  float entryY = 0, topY = -1e30f, maxZ = -1e30f, minZ = 1e30f, minUpDot = 1e30f, bendLo = 1.0f, bendHi = 0.0f,
        bendY = 0.0f;
  Mat4 exitPose{};
  HostWallCrawl::State exitState = HostWallCrawl::State::None;
  int graspFrames = 0;
  int shakeFrame = -1;  // the first frame HostShakes moves the camera
  HostWallCrawl::State graspNext = HostWallCrawl::State::None;
  Mat4 graspPose{};  // hero in the last Grasp frame
  // perch: the stick let go (releaseFrame), the first Idle after it, the first Perch, Perch frames off the face, the
  // stick up again, the state after Perch and the hero pose in the last Perch frame
  int releaseFrame = -1, idleFrame = -1, perchFrame = -1, perchFrames = 0, perchOff = 0, stickBackFrame = -1,
      perchExitFrame = -1;
  HostWallCrawl::State perchNext = HostWallCrawl::State::None;
  Mat4 perchPose{};
  int perchPressFrame = -1;  // perchButton's tap
  float perchClimbY = -1e30f;  // highest Move position after the perch
  // The crawl's IK in Idle and Move frames (the hero's IK rig chains: legs 0 / 1, arms 2 / 3): frames, frames with
  // all four chains stored, the largest |z| of a limb's wall contact (the face is z = 0), the largest distance of a
  // fully weighted end joint from its slot target after the solve, and per arm the distances in front of the face
  // (-z) of the hand locator (igLoc_LF / RT_gunAttach) and the wrist as stored and after the solve.
  int ikIdleMove = 0, ikFrames = 0, ikFull = 0;
  float contactZ = 0.0f, solveErr = 0.0f;
  struct Dist {
    double sum = 0;
    float lo = 1e30f, hi = -1e30f;
    int n = 0;
    void add(float d) { sum += d, lo = std::fmin(lo, d), hi = std::fmax(hi, d), n++; }
    float mean() const { return n ? float(sum / n) : 0.0f; }
  } hand[2], handSolved[2], wrist[2], wristSolved[2], lift[2], fingers[2];
  int fingerless = 0;  // fully weighted arm frames without a contact or a finger height (bones.h's rule needs both)
  int stripFrames = 0;  // the left arm's contact on the strip of the strip run (z -0.02)
};

// One jump at the face; pressJumpAfter > 0 taps A, downAfter > 0 pulls the stick down and wallRunAfter > 0 lets the
// host's wall run side take Move's TransitionWallRun that many frames after Move starts. fromWallRun starts in the
// host's wall run up the face instead of the jump: its TransitionWallCrawl hands over in the first frame. inputNow is
// the input clock, which keeps running across runs (the button cache keeps its times). grasp flies into the face for
// the wall grasp instead of jumping at it. diagonal holds the sideways stick at 45 degrees, up and to the side.
// perchButton (with perchAfter) keeps the stick let go and taps that pad button 1 s into the perch. swingGrasp (with
// grasp) flies into the face 10 degrees off square, as a swing, and asks the swing's 0x112c7e0 instead of the air's.
Run run(HostWallCrawl& wc, HostMover& mover, const msm2::mover::MoverStandard& heroMover, HostWallHunter& hunter,
        WallProbeWorld& pw, HostTmInput& input, double& inputNow, SwingAnim& anim, Host& h, int pressJumpAfter,
        int downAfter, int wallRunAfter, bool fromWallRun, float startX = 0.0f, int sideAfter = 0,
        const Mat4& cam = kCamera, bool grasp = false, int perchAfter = 0, bool diagonal = false,
        uint16_t perchButton = 0, bool swingGrasp = false) {
  h.input = &input;
  InputHost ih;
  ih.cam = &cam;
  st::TransitionManager tm{};
  HostAimManager aimManager;  // inactive: aim type 0
  HostAim aim(anim, aimManager, [] { return 0u; });
  wc.reset();
  hunter.reset();
  shakes->reset();
  Vec3 pos = fromWallRun ? Vec3{startX, 5.0f, -0.4f} : grasp ? Vec3{startX, 5.0f, -3.0f} : Vec3{startX, 2.0f, -3.0f};
  Vec3 vel = fromWallRun ? Vec3{0.0f, 6.0f, 0.0f}
             : grasp     ? (swingGrasp ? Vec3{2.083778f, 0.0f, 11.817693f} : Vec3{4.104242f, 0.0f, 11.276311f})
                         : Vec3{0.0f, 6.0f, 5.0f};
  Vec3 contactVel{};  // the velocity into the face at the contact (the swing's, for 0x112c7e0)
  Vec3 fwd = grasp ? Norm(vel) : Vec3{0, 0, 1};
  bool contact = false;
  Mat4 hero = heroMatrix(pos, fwd);
  *mover.mover = heroMover;
  mover.actor = hero;
  mover.place(pos);
  const float dt = 1.0f / 30.0f;
  h.anim = &anim;
  h.dt = dt;
  double now = 100.0;
  float a8c = 10.0f, af0 = 0.0f;
  Run r;
  for (int i = 0; i < (perchAfter > 0 ? 800 : 400); i++) {
    now += dt, inputNow += dt;
    const bool pressA = pressJumpAfter > 0 && r.moveFrame >= 0 && i == r.moveFrame + pressJumpAfter;
    // The stick let go perchAfter frames into Move, and up again 2 s into the perch.
    const bool released = perchAfter > 0 && r.moveFrame >= 0 && i >= r.moveFrame + perchAfter &&
                          (r.perchFrame < 0 || i < r.perchFrame + 60 || perchButton);
    const bool perchPress = perchButton && r.perchFrame >= 0 && i == r.perchFrame + 30;
    if (perchPress) r.perchPressFrame = i;
    if (released && r.releaseFrame < 0) r.releaseFrame = i;
    if (perchAfter > 0 && r.perchFrame >= 0 && !released && r.stickBackFrame < 0) r.stickBackFrame = i;
    const bool down = downAfter > 0 && r.moveFrame >= 0 && i >= r.moveFrame + downAfter;
    const bool side = sideAfter > 0 && r.moveFrame >= 0 && i >= r.moveFrame + sideAfter;
    if (side && r.sideFrame < 0) r.sideFrame = i;
    input.frame(RawPad{uint16_t(pressA ? 0x1000 : perchPress ? perchButton : 0), 0, 0, int16_t(down ? -6000 : side ? (diagonal ? 23170 : 32767) : 0),
                       int16_t(down ? -32000 : side ? (diagonal ? 23170 : 0) : released ? 0 : 32767), 0, 0},
                inputNow, dt);
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x6e0, &hero, sizeof hero);
    const Vec3 camFwd = {0, 0, 1};
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x740, &camFwd, 12);
    tm.heroVel = vel;
    // TmUpdate 0x113cf10's +0xa8c (time since a ground jump) and +0xaf0 (time +0xaf4 stayed set).
    uint8_t af4;
    std::memcpy(&af4, reinterpret_cast<uint8_t*>(&tm) + 0xaf4, 1);
    a8c += dt;
    af0 = af4 ? af0 + dt : 0.0f;
    af4 = 0;
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0xa8c, &a8c, 4);
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0xaf0, &af0, 4);
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0xaf4, &af4, 1);
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    ih.mode = wc.active() ? 0 : 2;
    wc.trackerFrame(input, ih, dt);
    input.update(tm, clk, ih);
    h.advanced = false;
    if (!wc.active()) h.animAdvance();  // the air frame's own advance

    msm2::wallprobe::HunterInput hin{};
    hin.actor = hero;
    hin.stick = {0, 0, 1};
    hin.stickMag = 1.0f;
    hin.vel = hin.vel1 = vel;
    hin.moveMode = uint8_t(ih.mode);
    hin.groundValid = 1;
    hin.groundHeight = 0.0f;
    hin.hasShapeConfig = true;
    hin.shapeConfig = kCrawlShapeRadius;
    pw.actor = pos;
    hunter.frame(hin, {}, pw);
    h.heroPos = pos;
    h.grantWallRun = wallRunAfter > 0 && r.moveFrame >= 0 && i >= r.moveFrame + wallRunAfter;
    heroCamera->hero = hero;
    static const std::array<uint8_t, 0x800> kTracker{};  // HeroTraversalTracker image: no air or landing state
    CameraHero ch{};
    ch.time = now, ch.dt = dt, ch.stateDt = dt, ch.frame = uint32_t(i);
    ch.actor = hero, ch.mover = mover.mover, ch.vel = vel, ch.tracker = kTracker.data();
    heroCamera->world.frame(ch, heroCamera->cam);
    WallCrawlFrame f{now, dt, uint32_t(i), hero, vel, cam, &tm, &input, &ih, &heroCamera->cam, &heroCamera->world,
                     heroCamera, shakes, &aim};
    bool crawling = false;
    if (fromWallRun && i == 0) {
      // TryWallCrawlTransition's wall point 0.5 m above the hero on the face, the run direction up.
      r.fromRequested = wc.requestFromWallRun(f, h, {pos.x, pos.y + 0.5f, 0.0f}, {0, 0, -1}, 0, {0, 1, 0});
      if (!r.fromRequested) break;
      wc.enterFromWallRun(f, h);
      r.entryFrame = i;
      r.entryY = pos.y;
      crawling = true;
    } else if (!wc.active()) {
      if (grasp) {
        if (r.exitFrame < 0 && contact &&
            (swingGrasp ? wc.swingGrasp(f, h, contactVel, {0, 0, -1}) : wc.airGrasp(f, h, -1.0f, false, -0.9f, 0))) {
          if (wc.active()) throw std::logic_error("grasp entered during request");
          wc.enterRequested(f, h);
          r.entryFrame = i;
          r.entryY = pos.y;
          crawling = true;
        }
      } else if (r.exitFrame < 0 && wc.airEntry(f, h)) {
        if (wc.active()) throw std::logic_error("crawl entered during request");
        wc.enterRequested(f, h);
        r.entryFrame = i;
        r.entryY = pos.y;
        crawling = true;
      }
    } else if (wc.frame(f, h)) {
      crawling = true;
      msm2::wallprobe::WallBasis b{};
      if (wc.wallBasis(f, h, &b)) {
        r.towFrames++;
        r.basisOff += !b.active || !b.timed || std::fabs(b.up.y - 1.0f) > 1e-4f || std::fabs(b.rawNormal.z + 1.0f) > 1e-4f;
      }
    } else {
      r.exitFrame = i;
      r.exitPose = wc.pose();
    }
    if (!crawling) wc.hunterFrame(f);
    if (wc.active()) wc.cameraCallback(f);
    Mat4 shaken = cam;
    shakes->update(dt, uint32_t(i), shaken, 1.0f);
    if (r.shakeFrame < 0 && std::memcmp(&shaken, &cam, sizeof cam) != 0) r.shakeFrame = i;
    const msm2::wallcorner::Hunter& c = wc.corner().state();
    r.hunterOn += c.on;
    for (const msm2::wallcorner::Record& e : c.rec[c.writeBank]) {
      // The roof edge: the face top at y = 30, the next surface's normal up (not the floor edge at y = 0). Seen from
      // the face only: during the Corner turn the records are built from the tilting hero up, off the edge.
      if (wc.state() == HostWallCrawl::State::Corner) continue;
      if (!e.valid || e.normal.y < 0.9f || e.point.y < 15.0f) continue;
      r.edgeFrames++;
      r.edgeOff += std::fabs(e.point.y - 30.0f) > 0.01f || e.point.z < -0.01f;
      if (std::getenv("WC_DEBUG") && (std::fabs(e.point.y - 30.0f) > 0.01f || e.point.z < -0.01f))
        std::fprintf(stderr, "%d edge off: point (%.3f %.3f %.3f) normal (%.2f %.2f %.2f) pos y %.3f\n", i, e.point.x,
                     e.point.y, e.point.z, e.normal.x, e.normal.y, e.normal.z, pos.y);
      r.standFrames += e.roomToStand;
    }
    if (crawling) {
      if (wc.state() == HostWallCrawl::State::Grasp) {
        r.graspFrames++;
        r.graspPose = wc.pose();
      } else if (r.graspFrames > 0 && r.graspNext == HostWallCrawl::State::None) {
        r.graspNext = wc.state();
      }
      if (wc.state() == HostWallCrawl::State::FromWallRun) {
        r.fromFrames++;
        r.fromPose = wc.pose();
        r.fromOff += wc.pose().r[3].z < -0.5f || wc.pose().r[3].z > 0.1f;
      } else if (r.fromFrames > 0 && r.fromNext == HostWallCrawl::State::None) {
        r.fromNext = wc.state();
      }
      if (wc.state() == HostWallCrawl::State::Move && r.moveFrame < 0) r.moveFrame = i;
      if (r.releaseFrame >= 0 && r.idleFrame < 0 && wc.state() == HostWallCrawl::State::Idle) r.idleFrame = i;
      if (wc.state() == HostWallCrawl::State::Perch) {
        if (r.perchFrame < 0) r.perchFrame = i;
        r.perchFrames++;
        r.perchPose = wc.pose();
        r.perchOff += wc.pose().r[3].z < -1.0f || wc.pose().r[3].z > 0.01f;
      } else if (r.perchFrame >= 0 && r.perchNext == HostWallCrawl::State::None) {
        r.perchNext = wc.state(), r.perchExitFrame = i;
      }
      if (r.perchExitFrame >= 0 && wc.state() == HostWallCrawl::State::Move)
        r.perchClimbY = std::fmax(r.perchClimbY, wc.pose().r[3].y);
      r.exitState = wc.state();
      hero = wc.pose();
      pos = {hero.r[3].x, hero.r[3].y, hero.r[3].z};
      vel = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(mover.mover), true);
      r.crawlFrames++;
      const float bend = anim.heroGraph().Var(0xa1eeb2b6);
      if (bend > r.bendHi) r.bendHi = bend, r.bendY = pos.y;
      r.bendLo = std::fmin(r.bendLo, bend);
      if (std::getenv("WC_DEBUG"))
        std::fprintf(stderr, "%d %s pos (%.3f %.3f %.3f) up (%.2f %.2f %.2f) fwd (%.2f %.2f %.2f) vel (%.2f %.2f %.2f)\n",
                     i, name(wc.state()), pos.x, pos.y, pos.z, hero.r[1].x, hero.r[1].y, hero.r[1].z, hero.r[2].x,
                     hero.r[2].y, hero.r[2].z, vel.x, vel.y, vel.z);
      if (wc.state() == HostWallCrawl::State::Idle || wc.state() == HostWallCrawl::State::Move) {
        r.ikIdleMove++;
        if (wc.ikMask() == 0xf) {
          r.ikFrames++;
          if (const msm2::wallcrawl::IkTargets* t = wc.ikTargets())
            for (int c = 0; c < 4; ++c)
              if (t->contacts[c].flags & 1) r.contactZ = std::fmax(r.contactZ, std::fabs(t->contacts[c].pos.z));
          if (const msm2::wallcrawl::IkTargets* t = wc.ikTargets())
            r.stripFrames += (t->contacts[2].flags & 1) && t->contacts[2].pos.z < -0.015f;
          for (int c = 0; c < 4; ++c) {
            const HostWallCrawl::IkChain& q = wc.ikChain(c);
            if (q.weight != 1.0f) continue;
            r.ikFull++;
            const float dx = q.endSolved.r[3].x - q.target.r[3].x, dy = q.endSolved.r[3].y - q.target.r[3].y,
                        dz = q.endSolved.r[3].z - q.target.r[3].z;
            r.solveErr = std::fmax(r.solveErr, std::sqrt(dx * dx + dy * dy + dz * dz));
          }
          for (int a = 0; a < 2; ++a) {
            const HostWallCrawl::IkChain& q = wc.ikChain(2 + a);
            r.lift[a].add(q.locator.r[3].z - q.locatorSolved.r[3].z);
            r.hand[a].add(-q.locator.r[3].z);
            r.handSolved[a].add(-q.locatorSolved.r[3].z);
            r.wrist[a].add(-q.end.r[3].z);
            r.wristSolved[a].add(-q.endSolved.r[3].z);
            if (q.contact && std::isfinite(q.fingerHeight)) r.fingers[a].add(q.fingerHeight);
            else r.fingerless += q.weight == 1.0f;
          }
        }
        r.topY = std::fmax(r.topY, pos.y);
        r.maxZ = std::fmax(r.maxZ, pos.z);
        r.minZ = std::fmin(r.minZ, pos.z);
        r.farFrames += pos.z < -1.0f || pos.z > 0.01f;
        r.minUpDot = std::fmin(r.minUpDot, -hero.r[1].z);
        if (r.sideFrame >= 0) r.sideMinX = std::fmin(r.sideMinX, pos.x);
      }
      // The turn's root motion ends 0.08 m into the face; the mover's body keeps the hero capsule off it.
      if (wc.state() == HostWallCrawl::State::ToWallRun) r.towOff += pos.z < -1.5f || pos.z > 0.1f;
      if (r.sideFrame >= 0 && r.turnFrame < 0 && hero.r[2].x < -0.906f) r.turnFrame = i;
      if (r.turnFrame >= 0 && r.cornerFrames == 0 && wc.state() == HostWallCrawl::State::Move)
        r.sideMinY = std::fmin(r.sideMinY, pos.y), r.sideMaxY = std::fmax(r.sideMaxY, pos.y);
      if (r.cornerFrames > 0 && r.cornerNext == HostWallCrawl::State::None &&
          wc.state() != HostWallCrawl::State::Corner)
        r.cornerNext = wc.state(), r.cornerPose = hero;
      if (wc.state() == HostWallCrawl::State::Corner) {
        r.cornerFrames++;
        r.cornerOff += pos.z < -0.5f || (pos.z > 0.01f && pos.y < 29.95f);  // off the face or inside the building
      }
    } else if (r.exitFrame >= 0) {
      break;
    } else {
      vel.y -= 20.0f * dt;
      const Vec3 step = vel * dt;
      pos = pos + step;
      contactVel = vel;
      // The hero stops 0.55 m off the face: inside the entry's 0.66 m, outside the hunter's 0.3 m shape sweep.
      if (pos.z > -0.55f) {
        pos.z = -0.55f, vel.z = 0.0f;
        if (grasp && !contact) {
          // The body contact the hero mover's sweep reports for the face (MoveProcessorBodyStandard, GTA map flags).
          msm2::mover::MoverStandard& m = *mover.mover;
          m.f1a8 = 1;
          m.contactEntity = 0;
          m.contact160 = {pos.x, pos.y + 1.0f, 0.0f};
          m.contact16c = {0, 0, -1};
          m.contactFlags = kMapHitFlags;
          m.move = step;
          m.moveTime = dt;
          contact = true;
        }
      }
      if (pos.y < 0.0f) pos.y = 0.0f, vel.y = 0.0f;
      hero = heroMatrix(pos, fwd);
      // The host's air states move the hero; the mover follows.
      mover.actor = hero;
      mover.place(pos);
    }
  }
  return r;
}


// The hero stands on the floor `gap` m in front of the face at z = 0, facing it (+z), the stick held toward it from
// the first frame; the ground wall engage 0x112b6c0 (TM +0x640, as Idle and Run run it last) is asked every frame
// until it requests the crawl's Enter, then the crawl runs until it leaves.
struct GroundRun {
  int entryFrame = -1, exitFrame = -1, moveFrame = -1, idleFrame = -1, cornerFrames = 0;
  HostWallCrawl::State exitState = HostWallCrawl::State::None;
  float topY = -1e30f;     // highest crawl position
  Mat4 exitPose{};
};

GroundRun groundRun(HostWallCrawl& wc, HostMover& mover, const msm2::mover::MoverStandard& heroMover,
                    HostWallHunter& hunter, WallProbeWorld& pw, HostTmInput& input, double& inputNow, SwingAnim& anim,
                    Host& h, float gap) {
  InputHost ih;
  st::TransitionManager tm{};
  HostAimManager aimManager;  // inactive: aim type 0
  HostAim aim(anim, aimManager, [] { return 0u; });
  wc.reset();
  hunter.reset();
  shakes->reset();
  Vec3 pos{0.0f, 0.0f, -gap}, vel{0.0f, 0.0f, 0.0f};
  Mat4 hero = heroMatrix(pos, {0, 0, 1});
  *mover.mover = heroMover;
  mover.actor = hero;
  mover.place(pos);
  const float dt = 1.0f / 30.0f;
  h.anim = &anim;
  h.dt = dt;
  double now = 100.0;
  GroundRun r;
  for (int i = 0; i < 150; i++) {
    now += dt, inputNow += dt;
    input.frame(RawPad{0, 0, 0, 0, 32767, 0, 0}, inputNow, dt);
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x6e0, &hero, sizeof hero);
    const Vec3 camFwd = {0, 0, 1};
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x740, &camFwd, 12);
    tm.heroVel = vel;
    // TmUpdate 0x113cf10: +0xa8c runs; +0xaa4 (+0xaf0) is the time +0xaa8 (+0xaf4) stayed set, which it clears.
    for (const auto [time, flag] : {std::pair{0xaa4, 0xaa8}, std::pair{0xaf0, 0xaf4}}) {
      float t;
      uint8_t set;
      std::memcpy(&t, reinterpret_cast<uint8_t*>(&tm) + time, 4);
      std::memcpy(&set, reinterpret_cast<uint8_t*>(&tm) + flag, 1);
      t = set ? t + dt : 0.0f;
      set = 0;
      std::memcpy(reinterpret_cast<uint8_t*>(&tm) + time, &t, 4);
      std::memcpy(reinterpret_cast<uint8_t*>(&tm) + flag, &set, 1);
    }
    const float a8c = 10.0f + float(i) * dt;
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0xa8c, &a8c, 4);
    st::FrameClock clk{};
    clk.now = now, clk.frameDt = dt, clk.inputDt = dt, clk.frameValue = float(i);
    ih.mode = wc.active() ? 0 : 1;  // the host's ground mover mode (1 in every recording)
    wc.trackerFrame(input, ih, dt);
    input.update(tm, clk, ih);
    h.advanced = false;
    if (!wc.active()) h.animAdvance();
    msm2::wallprobe::HunterInput hin{};
    hin.actor = hero;
    hin.stick = {0, 0, 1};
    hin.stickMag = 1.0f;
    hin.vel = hin.vel1 = vel;
    hin.moveMode = uint8_t(ih.mode);
    hin.groundValid = 1;
    hin.groundHeight = 0.0f;
    hin.hasShapeConfig = true;
    hin.shapeConfig = kCrawlShapeRadius;
    pw.actor = pos;
    hunter.frame(hin, {}, pw);
    h.heroPos = pos;
    heroCamera->hero = hero;
    static const std::array<uint8_t, 0x800> kTracker{};
    CameraHero ch{};
    ch.time = now, ch.dt = dt, ch.stateDt = dt, ch.frame = uint32_t(i);
    ch.actor = hero, ch.mover = mover.mover, ch.vel = vel, ch.tracker = kTracker.data();
    heroCamera->world.frame(ch, heroCamera->cam);
    WallCrawlFrame f{now, dt, uint32_t(i), hero, vel, kCamera, &tm, &input, &ih, &heroCamera->cam, &heroCamera->world,
                     heroCamera, shakes, &aim};
    bool crawling = false;
    if (!wc.active()) {
      if (wc.groundEngage(f, h)) {
        wc.enterRequested(f, h);
        r.entryFrame = i;
        crawling = true;
      }
    } else if (wc.frame(f, h)) {
      crawling = true;
    } else {
      r.exitFrame = i;
      r.exitPose = wc.pose();
      break;
    }
    if (!crawling) wc.hunterFrame(f);
    if (wc.active()) wc.cameraCallback(f);
    if (!crawling) continue;
    r.exitState = wc.state();
    if (wc.state() == HostWallCrawl::State::Move && r.moveFrame < 0) r.moveFrame = i;
    if (wc.state() == HostWallCrawl::State::Idle && r.idleFrame < 0) r.idleFrame = i;
    r.cornerFrames += wc.state() == HostWallCrawl::State::Corner;
    hero = wc.pose();
    pos = {hero.r[3].x, hero.r[3].y, hero.r[3].z};
    vel = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(mover.mover), true);
    r.topY = std::fmax(r.topY, pos.y);
    if (std::getenv("WC_DEBUG"))
      std::fprintf(stderr, "ground %d %s pos (%.3f %.3f %.3f) up (%.2f %.2f %.2f) contact %.3f\n", i, name(wc.state()),
                   pos.x, pos.y, pos.z, hero.r[1].x, hero.r[1].y, hero.r[1].z, mover.mover->contactTime);
  }
  return r;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallcrawl host"};
  if (argc != 7) {
    std::fprintf(stderr, "usage: wallcrawl_host wallcrawl.twc buttons.tbc data/anim/graph hero_mover.tmv camera.tct5 camerashake.tcs\n");
    return 2;
  }
  const CameraTuning camTuning = loadCameraTuning(argv[5]);
  HeroCamera camera(camTuning);
  heroCamera = &camera;
  uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
  HostShakes shakeManager(argv[6], rng);
  shakes = &shakeManager;
  BoxWorld boxes;
  boxes.boxes = {{{-20.0f, 0.0f, 0.0f}, {20.0f, 30.0f, 4.0f}}, {{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}}};
  HostTmInput input(argv[2]);
  GraphSwingAnim anim(argv[3], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  HostWallHunter hunter;
  WallProbeWorld pw;
  pw.world = &boxes;
  msm2::mover::MoverStandard heroMover, moverState;
  loadHeroMover(argv[4], heroMover);
  HostSurfaces surfaces;
  HostMover mover;
  mover.world = &boxes;
  mover.mover = &moverState;
  mover.surfaces = &surfaces;
  const msm2::mover::History history{};  // ToFall reads it; no case here reaches ToFall
  HostWallCrawl wc(argv[1], boxes, anim, hunter, pw, mover, history, rng);
  const std::vector<Box> world = boxes.boxes;  // the face and the ground
  double inputNow = input.startTime();

  Host h;
  const Run a = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, h, 0, 0, 0, false);
  std::printf("climb: entry frame %d at y %.2f, Move from frame %d, %d crawl frames, top y %.2f, z %.3f..%.3f, %d "
              "frames off the face, min up . -z %.3f, exit frame %d (%s), locks %d, jumps %d, falls %d, grounds %d; "
              "corner hunter on %d frames, roof edge records %d (%d off the edge, %d with room to stand); bend %.3f..%.3f "
              "(max at y %.2f); %d Corner frames (%d off), exit pos (%.3f %.3f %.3f) up (%.2f %.2f %.2f)\n",
              a.entryFrame, a.entryY, a.moveFrame, a.crawlFrames, a.topY, a.minZ, a.maxZ, a.farFrames, a.minUpDot,
              a.exitFrame, name(a.exitState), h.locks, h.jumps, h.falls, h.grounds, a.hunterOn, a.edgeFrames,
              a.edgeOff, a.standFrames, a.bendLo, a.bendHi, a.bendY, a.cornerFrames, a.cornerOff, a.exitPose.r[3].x,
              a.exitPose.r[3].y, a.exitPose.r[3].z, a.exitPose.r[1].x, a.exitPose.r[1].y, a.exitPose.r[1].z);
  k.eq_u32(a.entryFrame >= 0, 1, "air entry takes the face", 0);
  k.eq_u32(a.moveFrame > a.entryFrame, 1, "the crawl reaches Move", 0);
  k.eq_u32(a.topY > a.entryY + 2.0f, 1, "hero climbs the face", 0);
  k.eq_u32(a.farFrames, 0, "hero stays on the face", 0);
  k.eq_u32(a.minUpDot > 0.9f, 1, "hero up along the face normal", 0);
  k.eq_u32(a.topY > 29.0f && a.topY < 30.0f, 1, "crawls up to the roof edge", 0);
  k.eq_u32(a.hunterOn > 0, 1, "corner hunter on while crawling", 0);
  k.eq_u32(a.edgeFrames > 0, 1, "corner hunter finds the roof edge", 0);
  k.eq_u32(a.edgeOff, 0, "roof edge point on the edge", 0);
  k.eq_u32(a.standFrames > 0, 1, "room to stand on the roof", 0);
  k.eq_u32(a.bendHi > 0.5f && a.bendY > 25.0f && a.bendLo >= 0.5f, 1, "surface probe bends forward toward the roof edge",
           0);
  k.eq_u32(a.exitState == HostWallCrawl::State::Corner && h.grounds == 1 && h.falls == 0, 1,
           "turns over the roof edge through Corner, then the ground state", 0);
  k.eq_u32(a.cornerFrames > 10 && a.cornerFrames < 90 && a.cornerOff == 0, 1,
           "Corner runs for its clip, on the face or above the roof", 0);
  k.eq_u32(a.exitPose.r[1].y > 0.95f && a.exitPose.r[3].z > 0.1f && std::fabs(a.exitPose.r[3].y - 30.0f) < 0.01f, 1,
           "upright on the roof", 0);
  std::printf("climb IK: %d Idle / Move frames, %d with the four chains stored (%d fully weighted chains); contacts "
              "|z| <= %.5f; solved end joint to target <= %.4f m\n",
              a.ikIdleMove, a.ikFrames, a.ikFull, a.contactZ, a.solveErr);
  std::printf("  solve moved the hand locators off the face by left %.4f (%.4f..%.4f), right %.4f (%.4f..%.4f)\n",
              a.lift[0].mean(), a.lift[0].lo, a.lift[0].hi, a.lift[1].mean(), a.lift[1].lo, a.lift[1].hi);
  for (int s = 0; s < 2; ++s)
    std::printf("  %s arm in front of the face (m): hand locator %.3f (%.3f..%.3f) -> %.3f (%.3f..%.3f), wrist %.3f "
                "(%.3f..%.3f) -> %.3f (%.3f..%.3f)\n",
                s ? "right" : "left", a.hand[s].mean(), a.hand[s].lo, a.hand[s].hi, a.handSolved[s].mean(),
                a.handSolved[s].lo, a.handSolved[s].hi, a.wrist[s].mean(), a.wrist[s].lo, a.wrist[s].hi,
                a.wristSolved[s].mean(), a.wristSolved[s].lo, a.wristSolved[s].hi);
  for (int s = 0; s < 2; ++s)
    std::printf("  %s hand's lowest finger joint above its contact after the solve (m): %.3f (%.3f..%.3f), %d frames\n",
                s ? "right" : "left", a.fingers[s].mean(), a.fingers[s].lo, a.fingers[s].hi, a.fingers[s].n);
  k.eq_u32(a.ikFrames + 2 >= a.ikIdleMove && a.ikFrames > 100, 1, "the crawl's IK stores all four limbs in Idle and Move",
           0);
  k.eq_u32(a.fingerless == 0 && a.fingers[0].n > 100 && a.fingers[1].n > 100 && a.fingers[0].mean() > 0.0f &&
               a.fingers[1].mean() > 0.0f && a.fingers[0].mean() < 0.06f && a.fingers[1].mean() < 0.06f,
           1, "each weighted arm has a contact and a finger height, Peter's fingers on the face (bones.h's hand rule)", 0);
  k.eq_u32(a.contactZ < 1e-4f, 1, "the limbs' wall contacts lie on the face", 0);
  k.eq_u32(a.solveErr < 1e-3f, 1, "the solve puts each fully weighted end joint on its target", 0);
  k.eq_u32(std::fabs(a.lift[0].mean()) < 1e-4f && std::fabs(a.lift[1].mean()) < 1e-4f, 1,
           "on a flat face the IK leaves the hands where the clip puts them", 0);

  // The climb again with a strip 2 cm proud of the face under the left hand's path (x 0.2..0.7; the hands reach x
  // 0.2..0.34 and -0.26..-0.46, the feet -0.15..0.18): the crawl's IK lifts the left hand onto it.
  boxes.boxes.push_back({{0.2f, 2.0f, -0.02f}, {0.7f, 25.0f, 0.0f}});
  Host hs;
  const Run sr = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, hs, 0, 0, 0, false);
  boxes.boxes = world;
  std::printf("strip climb IK: %d frames with the left hand's contact on the strip; hand locator moved off the face "
              "by the solve: left %.4f (%.4f..%.4f), right %.4f (%.4f..%.4f); wrist left %.3f -> %.3f, right %.3f -> "
              "%.3f; solved end joint to target <= %.4f m; exit %s\n",
              sr.stripFrames, sr.lift[0].mean(), sr.lift[0].lo, sr.lift[0].hi, sr.lift[1].mean(), sr.lift[1].lo,
              sr.lift[1].hi, sr.wrist[0].mean(), sr.wristSolved[0].mean(), sr.wrist[1].mean(),
              sr.wristSolved[1].mean(), sr.solveErr, name(sr.exitState));
  k.eq_u32(sr.stripFrames > 50, 1, "the left hand's ray finds the strip", 0);
  k.eq_u32(sr.lift[0].mean() > 0.005f && sr.lift[0].hi > 0.015f && sr.lift[0].hi < 0.021f, 1,
           "the IK lifts the left hand onto the 2 cm strip", 0);
  k.eq_u32(std::fabs(sr.lift[1].mean()) < 0.003f, 1, "the right hand off the strip stays", 0);
  k.eq_u32(sr.solveErr < 1e-3f, 1, "the solve puts each end joint on its target over the strip", 0);
  k.eq_u32(sr.exitState == HostWallCrawl::State::Corner, 1, "the strip climb still reaches the roof", 0);

  Host j;
  const Run b = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, j, 10, 0, 0, false);
  std::printf("jump: Move from frame %d, exit frame %d (%s), jumps %d, up (%.2f, %.2f, %.2f), vel (%.2f, %.2f, %.2f), "
              "locks %d\n",
              b.moveFrame, b.exitFrame, name(b.exitState), j.jumps, j.jumpUp.x, j.jumpUp.y, j.jumpUp.z, j.jumpVel.x,
              j.jumpVel.y, j.jumpVel.z, j.locks);
  k.eq_u32(b.exitState == HostWallCrawl::State::ToJump, 1, "A leaves through ToJump", 0);
  k.eq_u32(j.jumps, 1, "host jump requested", 0);
  k.eq_u32(j.jumpVel.z < 0.0f, 1, "jump away from the face", 0);
  k.eq_u32(j.locks, 0, "ability lock released", 0);


  Host d;
  const Run c = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, d, 0, 30, 0, false);
  std::printf("down: Move from frame %d, top y %.2f, exit frame %d (%s), grounds %d, falls %d, exit pos (%.3f %.3f "
              "%.3f) up (%.2f %.2f %.2f), bend %.3f..%.3f\n",
              c.moveFrame, c.topY, c.exitFrame, name(c.exitState), d.grounds, d.falls, c.exitPose.r[3].x,
              c.exitPose.r[3].y, c.exitPose.r[3].z, c.exitPose.r[1].x, c.exitPose.r[1].y, c.exitPose.r[1].z, c.bendLo,
              c.bendHi);
  k.eq_u32(c.exitState == HostWallCrawl::State::ToStand && d.grounds == 1 && d.falls == 0, 1,
           "down to the floor: ToStand, then the ground state", 0);
  k.eq_u32(std::fabs(c.exitPose.r[3].y) < 0.05f && c.exitPose.r[1].y > 0.95f, 1, "standing on the floor", 0);

  Host w;
  const Run e = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, w, 0, 0, 20, false);
  const msm2::wallrun::WallRunReentry& q = w.reentry;
  std::printf("wall run: Move from frame %d, exit frame %d (%s), %d ToWallRun frames (%d off the face, %d basis off), "
              "wall runs %d, re-entries %d, falls %d, locks %d, probe walls %d, wall infos %d, exit pos (%.3f %.3f "
              "%.3f) up (%.2f %.2f %.2f) fwd (%.2f %.2f %.2f); re-entry point (%.2f %.2f %.2f) normal (%.2f %.2f "
              "%.2f) vel_dir (%.2f %.2f %.2f)\n",
              e.moveFrame, e.exitFrame, name(e.exitState), e.towFrames, e.towOff, e.basisOff, w.wallRuns, w.reentries,
              w.falls, w.locks, w.probeWalls, w.wallInfos, e.exitPose.r[3].x, e.exitPose.r[3].y, e.exitPose.r[3].z,
              e.exitPose.r[1].x, e.exitPose.r[1].y, e.exitPose.r[1].z, e.exitPose.r[2].x, e.exitPose.r[2].y,
              e.exitPose.r[2].z, q.point.x, q.point.y, q.point.z, q.normal.x, q.normal.y, q.normal.z, q.vel_dir.x,
              q.vel_dir.y, q.vel_dir.z);
  k.eq_u32(w.wallRuns == 1 && e.exitState == HostWallCrawl::State::ToWallRun, 1, "Move leaves through ToWallRun", 0);
  k.eq_u32(e.towFrames > 3 && e.towFrames < 60, 1, "the turn runs for its clip's blend", 0);
  k.eq_u32(e.towOff, 0, "hero within 0.1 m of the face while turning", 0);
  k.eq_u32(e.basisOff, 0, "probe basis: up (0, 1, 0), raw normal -z, timed", 0);
  k.eq_u32(w.reentries == 1 && w.falls == 0, 1, "re-enters the wall run", 0);
  k.eq_u32(std::fabs(q.normal.z + 1.0f) < 1e-4f && std::fabs(q.vel_dir.y - 1.0f) < 1e-4f, 1,
           "re-entry on the face, running up", 0);
  k.eq_u32(e.exitPose.r[1].y > 0.9f, 1, "hero upright after the turn", 0);
  k.eq_u32(w.locks, 0, "ability lock released", 0);
  // ToWallRun's TM +0x5f0 / +0x5f8 / +0x630 once its window opens (Crawl_ToWallRun's 0x3bff28c9 at 0.667 s, after
  // its blend at 0.366 s, so only with the re-entry and the fall refused), with the state's normal and up; then each
  // taken in turn.
  Host wd;
  wd.declineReentry = true;
  const Run ed = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, wd, 0, 0, 20, false);
  (void)ed;
  const Host& w2 = wd;
  std::printf("wall run slots: top mount %d, to ledge %d, anim to wall run %d calls; last normal (%.3f %.3f %.3f) dir "
              "(%.3f %.3f %.3f) speed %.1f time %.1f low %d\n",
              w2.slotCalls[0], w2.slotCalls[1], w2.slotCalls[2], w2.slotNormal.x, w2.slotNormal.y, w2.slotNormal.z,
              w2.slotDir.x, w2.slotDir.y, w2.slotDir.z, w2.slotSpeed, w2.slotTime, int(w2.slotLow));
  k.eq_u32(w.slotCalls[0] == 0 && w2.slotCalls[0] > 0 && w2.slotCalls[0] == w2.slotCalls[1] &&
               w2.slotCalls[1] == w2.slotCalls[2],
           1, "ToWallRun offers TM +0x5f0, +0x5f8, +0x630 every frame from its window", 0);
  k.eq_u32(std::fabs(w2.slotNormal.z + 1.0f) < 1e-3f && std::fabs(w2.slotDir.y - 1.0f) < 1e-3f && w2.slotSpeed == 8.0f &&
               w2.slotTime == 5.0f && !w2.slotLow,
           1, "with the face's normal, up, speed 8 (anim to wall run: time 5), not low", 0);
  for (int slot = 1; slot <= 3; slot++) {
    Host ws;
    ws.grantSlot = slot;
    ws.declineReentry = true;
    const Run es = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, ws, 0, 0, 20, false);
    std::printf("wall run slot %d taken: exit frame %d (%s), ToWallRun frames %d, calls %d %d %d, re-entries %d, falls "
                "%d, locks %d\n",
                slot, es.exitFrame, name(es.exitState), es.towFrames, ws.slotCalls[0], ws.slotCalls[1], ws.slotCalls[2],
                ws.reentries, ws.falls, ws.locks);
    k.eq_u32(es.exitState == HostWallCrawl::State::ToWallRun && ws.slotTaken == slot && ws.slotCalls[slot - 1] == 1 &&
                 ws.reentries == 0 && ws.falls == 0 && ws.locks == 0 && !wc.active(),
             1, slot == 1 ? "TM +0x5f0 taken: ToWallRun leaves through the host" :
                slot == 2 ? "TM +0x5f8 taken: ToWallRun leaves through the host" :
                            "TM +0x630 taken: ToWallRun leaves through the host", 0);
  }

  Host v;
  const Run g = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, v, 0, 0, 0, true);
  const Mat4& hp = g.fromPose;
  std::printf("from wall run: requested %d, %d WallRunToWallCrawl frames (%d off the face), then %s, Move from frame "
              "%d, top y %.2f, z %.3f..%.3f, %d frames off the face, min up . -z %.3f, exit frame %d, hand-over pos "
              "(%.3f %.3f %.3f) up (%.2f %.2f %.2f) fwd (%.2f %.2f %.2f), locks %d, falls %d\n",
              g.fromRequested, g.fromFrames, g.fromOff, name(g.fromNext), g.moveFrame, g.topY, g.minZ, g.maxZ,
              g.farFrames, g.minUpDot, g.exitFrame, hp.r[3].x, hp.r[3].y, hp.r[3].z, hp.r[1].x, hp.r[1].y, hp.r[1].z,
              hp.r[2].x, hp.r[2].y, hp.r[2].z, v.locks, v.falls);
  k.eq_u32(g.fromRequested, 1, "TransitionWallCrawl requests WallRunToWallCrawl", 0);
  k.eq_u32(g.fromFrames > 3 && g.fromFrames < 60, 1, "WallRunToWallCrawl runs for its clip", 0);
  k.eq_u32(g.fromOff, 0, "hero between 0.5 m off and 0.1 m into the face", 0);
  k.eq_u32(g.fromNext == HostWallCrawl::State::Move, 1, "hands over to Move", 0);
  k.eq_u32(-hp.r[1].z > 0.9f && hp.r[2].y > 0.9f && std::fabs(hp.r[3].z) < 0.1f, 1,
           "hero on the face, up along its normal, facing up", 0);
  k.eq_u32(g.exitState == HostWallCrawl::State::Corner && g.farFrames == 0 && g.minUpDot > 0.9f &&
               g.topY > g.entryY + 2.0f,
           1, "then crawls up the face and over the roof edge", 0);
  k.eq_u32(v.falls == 0 && v.locks == 0, 1, "no fall; ability lock released at the hand-over", 0);

  Host s;
  const Run o = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, s, 0, 0, 0, false, 17.0f, 20, kCameraUp);
  const Mat4& cp = o.cornerPose;
  std::printf("side: Move from frame %d, stick sideways at %d, facing -x at %d, y %.3f..%.3f along the face, %d Corner "
              "frames, then %s at (%.3f %.3f %.3f) up (%.2f %.2f %.2f), falls %d\n",
              o.moveFrame, o.sideFrame, o.turnFrame, o.sideMinY, o.sideMaxY, o.cornerFrames, name(o.cornerNext),
              cp.r[3].x, cp.r[3].y, cp.r[3].z, cp.r[1].x, cp.r[1].y, cp.r[1].z, s.falls);
  k.eq_u32(o.turnFrame > o.sideFrame && o.turnFrame < o.sideFrame + 30, 1,
           "turns toward the sideways stick within 1 s (component time scale 1, game time scale 1)", 0);
  k.eq_u32(o.sideMaxY - o.sideMinY < 0.5f, 1, "crawls level along the face to its side edge", 0);
  k.eq_u32(o.cornerFrames > 10 && o.cornerFrames < 90 && o.cornerNext == HostWallCrawl::State::Move, 1,
           "turns round the outside edge through Corner, then Move", 0);
  k.eq_u32(std::fabs(cp.r[3].x + 20.0f) < 0.01f && cp.r[3].z > 0.0f && cp.r[3].z < 4.0f && cp.r[1].x < -0.99f, 1,
           "on the side face, up along its normal", 0);
  k.eq_u32(s.falls, 0, "no fall", 0);

  // A pilaster 1 m out of the face at x 10..11 in the side run's path (GTA's dt1_09_0.ybn at -291, -705, 58:
  // sbs-perch-c3-20261005-100755, where Trevor crawled up and sideways into one). Level, the edge test of Move's
  // CheckTransitions stops the crawl in Idle short of it; at 45 degrees up only the crawl body does: it must hold the
  // hero the crawl shape's 0.75 m off the pilaster's side, climbing along it.
  boxes.boxes.push_back({{10.0f, 0.0f, -1.0f}, {11.0f, 30.0f, 0.0f}});
  Host pl1, pl2;
  const Run pa = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, pl1, 0, 0, 0, false, 17.0f, 20, kCameraUp);
  const Run pb = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, pl2, 0, 0, 0, false, 17.0f, 20, kCameraUp,
                     false, 0, true);
  std::printf("pilaster: level: exit %s, min x %.3f; 45 degrees up: exit %s, min x %.3f, top y %.2f, falls %d\n",
              name(pa.exitState), pa.sideMinX, name(pb.exitState), pb.sideMinX, pb.topY, pl2.falls);
  k.eq_u32(pa.exitState == HostWallCrawl::State::Idle && pa.sideMinX > 11.0f, 1, "level into a pilaster: Idle short of it",
           0);
  k.eq_u32(pb.sideMinX > 11.7f && pb.topY > 15.0f && pl2.falls == 0, 1,
           "45 degrees up into a pilaster: held 0.75 m off its side, climbing along it", 0);
  // The face in two coplanar boxes meeting at x 8: the crawl shape reaches the seam edge-on, on the face's plane.
  boxes.boxes = {{{-20.0f, 0.0f, 0.0f}, {8.0f, 30.0f, 4.0f}}, {{8.0f, 0.0f, 0.0f}, {20.0f, 30.0f, 4.0f}}, world[1]};
  Host sm1, sm2;
  const Run sa = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, sm1, 0, 0, 0, false, 17.0f, 20, kCameraUp);
  const Run sb = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, sm2, 0, 0, 0, false, 17.0f, 20, kCameraUp,
                     false, 0, true);
  std::printf("seam: level: %d Corner frames, then %s at x %.3f; 45 degrees up: min x %.3f, exit %s, falls %d %d\n",
              sa.cornerFrames, name(sa.cornerNext), sa.cornerPose.r[3].x, sb.sideMinX, name(sb.exitState), sm1.falls,
              sm2.falls);
  k.eq_u32(sa.cornerNext == HostWallCrawl::State::Move && std::fabs(sa.cornerPose.r[3].x + 20.0f) < 0.01f, 1,
           "level across a coplanar seam to the side edge, round it through Corner", 0);
  k.eq_u32(sb.sideMinX < 7.0f && sb.exitState == HostWallCrawl::State::Corner && sm1.falls == 0 && sm2.falls == 0, 1,
           "45 degrees up across the seam, then over the roof edge", 0);
  boxes.boxes = world;

  Host gh;
  const Run gr = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, gh, 0, 0, 0, false, 0.0f, 0, kCamera, true);
  const Mat4& gp = gr.graspPose;
  std::printf("grasp: entry frame %d at y %.2f, %d Grasp frames, then %s, last Grasp pos (%.3f %.3f %.3f) fwd (%.2f "
              "%.2f %.2f), Move from frame %d, top y %.2f, %d frames off the face, exit %s, falls %d, locks %d\n",
              gr.entryFrame, gr.entryY, gr.graspFrames, name(gr.graspNext), gp.r[3].x, gp.r[3].y, gp.r[3].z, gp.r[2].x,
              gp.r[2].y, gp.r[2].z, gr.moveFrame, gr.topY, gr.farFrames, name(gr.exitState), gh.falls, gh.locks);
  k.eq_u32(gr.entryFrame >= 0 && gr.graspFrames > 0, 1, "TransitionWallGrasp takes the body contact", 0);
  k.eq_u32(gr.graspFrames >= 19 && gr.graspFrames <= 22, 1, "Grasp holds until the 0.65 s stick test", 0);
  k.eq_u32(std::fabs(gp.r[3].z + 0.4f) < 0.01f, 1, "held 0.4 m off the face", 0);
  k.eq_u32(gp.r[2].z > 0.995f, 1, "turned square to the face", 0);
  k.eq_u32(gr.graspNext == HostWallCrawl::State::Enter && gr.moveFrame > gr.entryFrame, 1,
           "enters the crawl (HTM vf161), then Move", 0);
  k.eq_u32(gr.topY > gr.entryY + 2.0f && gr.farFrames == 0 && gh.falls == 0, 1, "then climbs the face", 0);
  // The swing's wall grasp (HTM vf206 0x112c7e0 on the swing collider's wall normal) on the same contact.
  Host sgh;
  const Run sg = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, sgh, 0, 0, 0, false, 0.0f, 0, kCamera, true,
                     0, false, 0, true);
  const Mat4& sgp = sg.graspPose;
  std::printf("swing grasp: entry frame %d at y %.2f, %d Grasp frames, then %s, last Grasp pos (%.3f %.3f %.3f) fwd "
              "(%.2f %.2f %.2f), Move from frame %d, top y %.2f, %d frames off the face, wall runs %d, falls %d, locks %d\n",
              sg.entryFrame, sg.entryY, sg.graspFrames, name(sg.graspNext), sgp.r[3].x, sgp.r[3].y, sgp.r[3].z,
              sgp.r[2].x, sgp.r[2].y, sgp.r[2].z, sg.moveFrame, sg.topY, sg.farFrames, sgh.wallRuns, sgh.falls, sgh.locks);
  k.eq_u32(sg.entryFrame == gr.entryFrame && sg.graspFrames >= 19 && sg.graspFrames <= 22, 1,
           "the swing's TransitionWallGrasp takes the contact; Grasp until the stick test", 0);
  k.eq_u32(std::fabs(sgp.r[3].z + 0.4f) < 0.01f && sgp.r[2].z > 0.995f, 1, "held 0.4 m off the face, square to it", 0);
  k.eq_u32(sg.graspNext == HostWallCrawl::State::Enter && sg.topY > sg.entryY + 2.0f && sg.farFrames == 0 &&
               sgh.falls == 0,
           1, "enters the crawl and climbs", 0);
  Host ph;
  const Run pr = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, ph, 0, 0, 0, false, 0.0f, 0, kCamera,
                     false, 40);
  const Mat4& pp = pr.perchPose;
  std::printf("perch: Move from frame %d, stick let go at %d, Idle at %d, Perch at %d (%.2f s of Idle), %d Perch frames "
              "(%d off the face), stick up at %d, then %s at %d, climbs to y %.2f; last Perch pos (%.3f %.3f %.3f) up "
              "(%.2f %.2f %.2f) fwd (%.2f %.2f %.2f), falls %d, jumps %d\n",
              pr.moveFrame, pr.releaseFrame, pr.idleFrame, pr.perchFrame, (pr.perchFrame - pr.idleFrame) / 30.0f,
              pr.perchFrames, pr.perchOff, pr.stickBackFrame, name(pr.perchNext), pr.perchExitFrame, pr.perchClimbY,
              pp.r[3].x, pp.r[3].y, pp.r[3].z, pp.r[1].x, pp.r[1].y, pp.r[1].z, pp.r[2].x, pp.r[2].y, pp.r[2].z, ph.falls,
              ph.jumps);
  k.eq_u32(pr.idleFrame > pr.releaseFrame && pr.perchFrame > pr.idleFrame, 1, "Idle, then Perch", 0);
  k.eq_u32(pr.perchFrame - pr.idleFrame == 241, 1, "Perch after 8 s of Idle (TM +0x570: TimeInState > 8)", 0);
  k.eq_u32(pr.perchOff, 0, "the perch keeps the hero on the face", 0);
  k.eq_u32(pr.perchNext == HostWallCrawl::State::Enter && pr.perchExitFrame > pr.stickBackFrame, 1,
           "the stick held up leaves the perch through TM +0x500 into Enter", 0);
  k.eq_u32(pr.perchClimbY > pp.r[3].y + 1.0f && ph.falls == 0 && ph.jumps == 0, 1, "then climbs the face", 0);
  // The perch's jumps: A (TM +0x2d8, 0x1112620) and B (TM +0x2e0, 0x1112830) 1 s into the perch, the stick let go.
  for (const uint16_t button : {uint16_t(0x1000), uint16_t(0x2000)}) {
    const bool a = button == 0x1000;
    Host jh;
    const Run jr = run(wc, mover, heroMover, hunter, pw, input, inputNow, anim, jh, 0, 0, 0, false, 0.0f, 0, kCamera,
                       false, 40, false, button);
    const Mat4& jp = jr.perchPose;
    std::printf("perch %s: Perch at %d, pressed at %d, left at %d from %s (%d jumps, %d drops), fwd (%.3f %.3f %.3f) window "
                "%.3f; last Perch fwd (%.3f %.3f %.3f) pos z %.3f, active after %d, falls %d, jumps %d\n",
                a ? "A" : "B", jr.perchFrame, jr.perchPressFrame, jr.exitFrame, name(jr.exitState), jh.perchJumps,
                jh.perchDrops, jh.perchFwd.x, jh.perchFwd.y, jh.perchFwd.z, jh.perchWindow, jp.r[2].x, jp.r[2].y,
                jp.r[2].z, jp.r[3].z, int(wc.active()), jh.falls, jh.jumps);
    // The press reaches HeroButtonCache_Pressed two frames after the pad (as the ground jump's, perch_takeoff_host).
    k.eq_u32(jr.perchFrame >= 0 && jr.exitState == HostWallCrawl::State::Perch && jr.exitFrame == jr.perchPressFrame + 2,
             1, a ? "A in the perch: left through TM +0x2d8" : "B in the perch: left through TM +0x2e0", 0);
    k.eq_u32(a ? jh.perchJumps == 1 && jh.perchDrops == 0 : jh.perchJumps == 0 && jh.perchDrops == 1, 1,
             a ? "one TransitionPerchJump, no drop" : "one TransitionPerchDrop, no jump", 0);
    k.eq_u32(!wc.active() && jh.falls == 0 && jh.jumps == 0 && jh.locks == 0, 1,
             "the crawl's OnExits ran (lock released), no other exit", 0);
    k.eq_u32(std::fabs(jh.perchFwd.x - jp.r[2].x) < 1e-4f && std::fabs(jh.perchFwd.y - jp.r[2].y) < 1e-4f &&
                 std::fabs(jh.perchFwd.z - jp.r[2].z) < 1e-4f && jh.perchFwd.z < -0.9f,
             1, "the jump direction is the perch's forward, away from the face", 0);
  }
  std::printf("shake from frame: climb %d, jump %d, down %d, wall run %d, from wall run %d, side %d, grasp %d\n", a.shakeFrame,
              b.shakeFrame, c.shakeFrame, e.shakeFrame, g.shakeFrame, o.shakeFrame, gr.shakeFrame);
  k.eq_u32(gr.shakeFrame == gr.entryFrame, 1, "the grasp's OnEnter starts the camera shake", 0);
  k.eq_u32(a.shakeFrame < 0 && b.shakeFrame < 0 && c.shakeFrame < 0 && e.shakeFrame < 0 && g.shakeFrame < 0 &&
               o.shakeFrame < 0,
           1, "no shake without the grasp", 0);

  // Ground entries: the stick held into a face from the floor (GTA host phase1-fall-landing-20261005-035414,
  // 4373..4498: Trevor after a landing roll, held into a step, crawled, fell off and landed, three times).
  auto ground = [&](const char* what, float gap, std::vector<Box> extra, Host& gh) {
    boxes.boxes = {{{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}}};
    boxes.boxes.insert(boxes.boxes.end(), extra.begin(), extra.end());
    const GroundRun g = groundRun(wc, mover, heroMover, hunter, pw, input, inputNow, anim, gh, gap);
    std::printf("ground, %s: entry frame %d, Move from %d, %d Corner frames, top y %.3f, exit frame %d (%s) at (%.3f "
                "%.3f %.3f) up (%.2f %.2f %.2f), falls %d, grounds %d, locks %d\n",
                what, g.entryFrame, g.moveFrame, g.cornerFrames, g.topY, g.exitFrame, name(g.exitState),
                g.exitPose.r[3].x, g.exitPose.r[3].y, g.exitPose.r[3].z, g.exitPose.r[1].x, g.exitPose.r[1].y,
                g.exitPose.r[1].z, gh.falls, gh.grounds, gh.locks);
    return g;
  };
  // GTA's step at (321.05, -127.6, 67.13) (collision record 154 of the map bounds there): its face 0.35 m in front of
  // Trevor, 0.87 m high, then a lip 6 cm back up to 1.02 m; a panel rises from the step's top 0.72 m behind the face;
  // a canopy 1.85 m above the floor. The ground wall engage's fan sweeps (0.4 m, starting inside the face's reach)
  // hit the lip and the panel, its crawl sweep at 1 m the lip, and ValidatePointForWallCrawl's sweep 0.47 m above
  // the panel.
  const std::vector<Box> step = {{{-3.0f, 0.0f, 0.0f}, {3.0f, 0.87f, 0.6f}},
                                 {{-3.0f, 0.87f, 0.06f}, {3.0f, 1.02f, 0.6f}},
                                 {{-3.0f, 1.02f, 0.72f}, {3.0f, 2.5f, 0.8f}}};
  std::vector<Box> canopy = step;
  canopy.push_back({{-3.0f, 1.85f, -3.0f}, {3.0f, 2.05f, 0.8f}});
  Host g1, g2, g3, g4, g5;
  const GroundRun tall = ground("3 m wall 0.5 m off", 0.5f, {{{-3.0f, 0.0f, 0.0f}, {3.0f, 3.0f, 0.6f}}}, g1);
  const GroundRun low = ground("0.7 m box 0.5 m off", 0.5f, {{{-3.0f, 0.0f, 0.0f}, {3.0f, 0.7f, 0.6f}}}, g2);
  const GroundRun lowNear = ground("0.7 m box 0.35 m off", 0.35f, {{{-3.0f, 0.0f, 0.0f}, {3.0f, 0.7f, 0.6f}}}, g3);
  const GroundRun gta = ground("GTA's 1.02 m step under its canopy", 0.35f, canopy, g4);
  const GroundRun open = ground("the step without the canopy", 0.35f, step, g5);
  boxes.boxes = world;
  k.eq_u32(tall.entryFrame >= 6 && tall.entryFrame <= 8, 1,
           "a wall: the ground engage takes it once the stick held 0.2 s (CrawlGroundConfig +0x1bc)", 0);
  k.eq_u32(tall.moveFrame > tall.entryFrame && tall.exitState == HostWallCrawl::State::Corner && g1.grounds == 1 &&
               g1.falls == 0 && std::fabs(tall.exitPose.r[3].y - 3.0f) < 0.01f,
           1, "climbs it and turns over its top through Corner onto it", 0);
  k.eq_u32(low.entryFrame < 0 && lowNear.entryFrame < 0, 1,
           "a 0.7 m box: never taken (the crawl sweep 1 m up passes over it)", 0);
  k.eq_u32(gta.entryFrame >= 0 && gta.topY > 1.02f && gta.cornerFrames == 0 &&
               gta.exitState == HostWallCrawl::State::ToFall && g4.falls == 1,
           1, "GTA's step: taken; Enter's clip lifts the hero past its top, contact lost, ToFall into the fall", 0);
  k.eq_u32(open.entryFrame == gta.entryFrame && open.exitFrame == gta.exitFrame &&
               open.exitState == HostWallCrawl::State::ToFall && g5.falls == 1,
           1, "the same without the canopy", 0);
  return k.report();
}

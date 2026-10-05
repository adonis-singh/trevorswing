// GTA host perched takeoffs through the whole traversal (msm2host::makePorted, as the plugin and tse_game run it),
// with no recorded request: Seed::perch (plugin swing_enter_perch, tse_game --enter-perch) starts HeroStateBeamIdle
// on an LS point perch (data/gta/ledgepaths, perch type 4: perch mode 4, the charge jump) of a box world whose only
// geometry is a street plane 20 m below the perch. The camera looks along the hero's forward. Frames at 30 Hz.
//   jump:    A on frames 30 and 31: BeamIdle's TransitionGroundJump (type 0x1c, flags 0x104), the jump every Peter
//            test-set opening but peter_ground takes (their HeroStateJumpLocal OnEnter requests: type 0x1c, +0x94 0).
//   freerun: from frame 30 RT (the free-run button) and the stick forward: BeamIdle's side exit 0x1204be0 takes TM
//            vf102 0x1114d00, whose ledge drop over the 20 m street is the type-2 ground jump (peter_ground's
//            opening: RT + forward, request type 2, +0x94 0x20).
//   drop:    from frame 30 RT and the stick toward the perch's side: TM vf104 (no free-run target on the box world)
//            and, once TM +0xaa0 reaches 0.25 s, vf99's TransitionJumpDownFromLedge along the stick, which asks
//            HeroStateParkourPivotToDismountJump (the stick turned 90 degrees from the hero). Only its entry is checked:
//            HostPivotDismount's rate from layer 0's looping BeamIdle clip is 0 (docs/log/claude-perch.md).
// Checked: no host query throws; the hero is in beam_idle and within 0.01 m of the perch point on frames 1..29; the
// jump state starts on the expected frame with one HeroStateJumpLocal OnEnter request (answers log) up to it, of the
// expected type and +0x94 flags; drop enters pivot_dismount on its frame.
// Hand pose (no input, 80 frames): BeamIdle's hand-pose ray (0x1209580, a ray 0.15 m ahead of the hero from 0.1 m
// above to 0.1 m below) over the street finds no surface under the hands, so vf23 plays LedgePerch_ToPointPerch
// 0xee09575 with the graph's Perch_Grip 0x67421fec at 1 and then LedgePerch_Idle 0x90f34330 at Perch_Grip 1 (the
// point perch's grip, baked column ledgeperch_idle_x10000_l*); on a roof (the half space below the perch point) the ray
// hits and LedgePerch_Idle keeps Perch_Grip 0 (ledgeperch_idle_x0_l*) throughout.
// Usage: perch_takeoff_host <data/gta/tuning/<tuning>.tst> <data/anim/graph> <gta_ledgepaths.tslp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "answers.h"
#include "ledgeworld.h"
#include "msm2/ledge.h"
#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"

using namespace msm2host;
namespace lg = msm2::ledge;

namespace {

// The half space y < height.
class Street final : public World {
public:
  explicit Street(float h) : h_(h) {}
  void gather(Vec3, float, std::vector<Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    if (!(a.y - h_ >= r) || !(b.y - h_ <= r) || a.y == b.y) return false;
    const float t = (a.y - h_ - r) / (a.y - b.y);
    hit = {};
    hit.pos = {a.x + t * (b.x - a.x), h_, a.z + t * (b.z - a.z)};
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = t * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
    return true;
  }
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    const Vec3 low = a.y < b.y ? a : b;
    const float gap = low.y - h_ - r;
    if (gap < -1e-5f || (gap > 0.0f ? !(move.y < -gap) : !(move.y < 0.0f))) return false;
    const float s = gap > 0.0f ? gap / -move.y : 0.0f;
    hit = {};
    hit.pos = {low.x + s * move.x, h_, low.z + s * move.z};
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = s * std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
    return true;
  }
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    if (!(c.y - h_ < r)) return;
    RayHit hit{};
    hit.pos = {c.x, h_, c.z};
    hit.normal = {0.0f, 1.0f, 0.0f};
    hit.dist = std::fmax(c.y - h_, 0.0f);
    out.push_back(hit);
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}

private:
  float h_;
};

enum class Kind { Jump, FreeRun, Drop };
// The frames the takeoffs start on. The jump: the press reaches TransitionGroundJump through the button cache two
// 30 Hz frames after it (MSM2 peter_fall_rt140: A on script frame 90, the takeoff on 93 at 60 Hz; tse_game on the same
// pad takes off on 93). The free-run exit: on the first frame of RT and the stick. The drop: once TM +0xaa0 (the
// HTM input update's free-run hold time) reaches 0.25 s.
constexpr int kJumpFrame = 32, kFreeRunFrame = 30, kDropFrame = 38;
const char* name(Kind k) { return k == Kind::Jump ? "jump" : k == Kind::FreeRun ? "freerun" : "drop"; }

[[noreturn]] void fail(Kind k, int frame, const char* msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", name(k), frame, msg);
  std::abort();
}

float dist(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

struct Perch {
  Vec3 point, forward, side;
  uint32_t path;
};

// The first LS point perch whose path has a side exit (flags bit 8 clear).
Perch firstPointPerch(const std::string& tslpPath) {
  std::ifstream f(tslpPath, std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  const tslp::View& v = world.view();
  for (uint32_t i = 0; i < v.header->path_count; i++) {
    const tslp::Path& p = v.paths[i];
    if (p.perch_type != 4 || p.point_count < 2 || ((p.flags >> 8) & 1)) continue;
    lg::Entry e{};
    lg::SetRef(e, i + 1, 0.5f, 0, nullptr, world);
    const float tl = std::hypot(e.tangent.x, e.tangent.z), sl = std::hypot(e.side.x, e.side.z);
    if (!(tl > 0.5f) || !(sl > 0.5f)) continue;
    return {e.point, {e.tangent.x / tl, 0.0f, e.tangent.z / tl}, {e.side.x / sl, 0.0f, e.side.z / sl}, i};
  }
  std::fprintf(stderr, "no LS point perch with a side exit\n");
  std::abort();
}

void scenario(Kind kind, const char* tuning, const char* graph, const Perch& perch) {
  Street street(perch.point.y - 20.0f);
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  const Vec3 f = perch.forward;
  Mat4 camera = msm2::BasisFromDirPos({perch.point.x - 4.0f * f.x, perch.point.y + 2.0f, perch.point.z - 4.0f * f.z},
                                      f, {0.0f, 1.0f, 0.0f});
  Seed seed{{perch.point.x, perch.point.y + kPedOrigin, perch.point.z}, {}, f, camera, 0.0f, 0.0f};
  seed.perch = true;
  seed.perchCameraIdle = 0.0f;  // the Follower's input time is the start
  const std::string log = std::string("perch_takeoff_") + name(kind) + ".answers";
  answers::open(log);
  traversal->enter(seed, street);
  Observed observed{seed.pos, seed.vel};
  int jumped = -1, pivoted = -1, pivotLeft = -1;
  std::string afterPivot;
  // The perch's side relative to the camera's right (camera row 0).
  const float sideX = perch.side.x * camera.r[0].x + perch.side.z * camera.r[0].z;
  for (int i = 0; i < 45 || (kind == Kind::Drop && pivotLeft < 0 && i < kDropFrame + 30); i++) {
    answers::frame(uint32_t(i));
    Pad pad;
    if (kind == Kind::Jump && (i == 30 || i == 31)) pad.buttons = Pad::A;
    if (kind != Kind::Jump && i >= 30) {
      pad.rt = 1.0f;
      if (kind == Kind::FreeRun) pad.ly = 1.0f;
      else pad.lx = sideX > 0.0f ? 1.0f : -1.0f;
    }
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, street);
    observed = {out.pos, out.vel};
    if (out.grounded || out.cancelled) fail(kind, i, "handed back to GTA");
    const Vec3 feet{out.pos.x, out.pos.y - kPedOrigin, out.pos.z};
    if (jumped < 0 && std::strcmp(out.state, "jump") == 0) jumped = i;
    if (pivoted < 0 && std::strcmp(out.state, "pivot_dismount") == 0) pivoted = i;
    if (pivoted >= 0 && pivotLeft < 0 && std::strcmp(out.state, "pivot_dismount") != 0) {
      pivotLeft = i;
      afterPivot = out.state;
    }
    if (i >= 1 && i < 30) {
      if (std::strcmp(out.state, "beam_idle")) fail(kind, i, "not in beam_idle before the input");
      if (dist(feet, perch.point) > 0.01f) fail(kind, i, "hero off the perch point");
    }
  }
  answers::close();
  if (kind == Kind::Drop) {
    if (pivoted != kDropFrame) fail(kind, pivoted, "no pivot_dismount on the drop frame");
    // MSM2 leaves the pivot after 8-9 frames (corners_turns 4577-4585 from a landing, swing_hang 8510-8519 from
    // BeamIdle): the processor batch's layer rate 1 runs the clip after OnEnter's rate 0.
    if (pivotLeft < 0 || pivotLeft - pivoted > 15) fail(kind, pivotLeft, "pivot_dismount did not end");
    std::printf("perch_takeoff drop: LS path %u, pivot_dismount on frame %d, %s on frame %d\n", perch.path, pivoted,
                afterPivot.c_str(), pivotLeft);
    std::remove(log.c_str());
    return;
  }
  const int want = kind == Kind::Jump ? kJumpFrame : kFreeRunFrame;
  if (jumped != want) fail(kind, jumped, "jump state not on the expected frame");
  int requests = 0;
  uint8_t type = 0;
  uint16_t flags94 = 0;
  for (const answers::Record& r : answers::read(log)) {
    if (r.kind != answers::Kind::JumpEnter || r.frame > uint32_t(want)) continue;
    if (r.frame != uint32_t(want)) fail(kind, int(r.frame), "jump request before the jump state");
    requests++;
    type = r.data[0x91];
    std::memcpy(&flags94, r.data.data() + 0x94, 2);
  }
  const uint8_t wantType = kind == Kind::Jump ? 0x1c : 2;
  const uint16_t want94 = kind == Kind::Jump ? 0 : 0x20;
  if (requests != 1 || type != wantType || flags94 != want94) {
    std::fprintf(stderr, "%s: %d requests, type 0x%x +0x94 0x%x\n", name(kind), requests, type, flags94);
    fail(kind, jumped, "jump request");
  }
  std::printf("perch_takeoff %s: LS path %u, jump on frame %d, request type 0x%x +0x94 0x%x\n", name(kind), perch.path,
              jumped, type, flags94);
  std::remove(log.c_str());
}

constexpr uint32_t kPerchGrip = 0x67421fec, kLedgePerchIdle = 0x90f34330, kToPointPerch = 0xee09575;
// The street's hand-pose run: the seed's first BeamIdle update issues the ray and frame 0's reads its miss, so layer 0's
// newest class is LedgePerch_ToPointPerch from frame 0 and Perch_Grip 1 from frame 0; its 47 frames at 30 fps end on
// frame 47, which requests LedgePerch_Idle, the clip shown from frame 48.
constexpr int kPointIdleFrame = 47;

void handPose(bool roof, const char* tuning, const char* graph, const Perch& perch) {
  const char* what = roof ? "roof" : "street";
  Street world(roof ? perch.point.y : perch.point.y - 20.0f);
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  const Vec3 f = perch.forward;
  Mat4 camera = msm2::BasisFromDirPos({perch.point.x - 4.0f * f.x, perch.point.y + 2.0f, perch.point.z - 4.0f * f.z},
                                      f, {0.0f, 1.0f, 0.0f});
  Seed seed{{perch.point.x, perch.point.y + kPedOrigin, perch.point.z}, {}, f, camera, 0.0f, 0.0f};
  seed.perch = true;
  seed.perchCameraIdle = 0.0f;
  traversal->enter(seed, world);
  Observed observed{seed.pos, seed.vel};
  for (int i = 0; i < 80; i++) {
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, Pad{}, observed, world);
    observed = {out.pos, out.vel};
    if (std::strcmp(out.state, "beam_idle")) {
      std::fprintf(stderr, "%s frame %d: %s, not beam_idle\n", what, i, out.state);
      std::abort();
    }
    const ClipPlay c = anim.current();
    const uint32_t cls = anim.hero().Layer(0).back()->cls->hash();
    const float grip = anim.hero().Var(kPerchGrip);
    const uint32_t wantCls = !roof && i < kPointIdleFrame ? kToPointPerch : kLedgePerchIdle;
    const bool shown = roof || i > kPointIdleFrame;  // LedgePerch_Idle is the clip shown
    // The Perch_Grip column of LedgePerch_Idle's grid (its Y is Aim_Vertical: clips <column>_l<bp>) holding the blend:
    // the graph clamps the 1-D blend's input to its top range end - 1e-5 (0x28dc4e0), so Perch_Grip 1 puts 0.99999 on
    // the x10000 column and 1e-5 on x0.
    const std::string wantColumn = roof ? "ledgeperch_idle_x0_l" : "ledgeperch_idle_x10000_l";
    float column = 0.0f;
    for (int k = 0; k < 3; k++) column += c.clips[k].rfind(wantColumn, 0) == 0 ? c.weights[k] : 0.0f;
    const bool ok = cls == wantCls && grip == (roof ? 0.0f : 1.0f) && (!shown || column > 0.9999f);
    if (!ok) {
      std::fprintf(stderr, "%s frame %d: class %08x Perch_Grip %g clips %s %s %s, column %s weight %g\n", what, i,
                   cls, grip, c.clips[0].c_str(), c.clips[1].c_str(), c.clips[2].c_str(), wantColumn.c_str(), column);
      std::abort();
    }
  }
  std::printf("perch_takeoff hand pose %s: LS path %u, %s\n", what, perch.path,
              roof ? "LedgePerch_Idle at Perch_Grip 0 on frames 0-79"
                   : "LedgePerch_ToPointPerch on frames 0-46 at Perch_Grip 1, then LedgePerch_Idle at Perch_Grip 1");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  const Perch perch = firstPointPerch(argv[3]);
  for (Kind k : {Kind::Jump, Kind::FreeRun, Kind::Drop}) scenario(k, argv[1], argv[2], perch);
  for (bool roof : {false, true}) handPose(roof, argv[1], argv[2], perch);
  return 0;
}

// GTA host aim mode through the whole traversal (msm2host::makePorted, Phase 1) on a flat floor: HeroAimManagerLocal's
// update 0x104c100 (HostAimManager) sets the aim type once LT has been held longer than its 0.11 s threshold, and the
// readers of [cache+0x128] +0x68 take it: JumpLandIdle's transition window takes AnimTransition's AimIdle slot (TM
// +0x298 0x110f3c0) into HeroStateAimModeIdle (HostGround), whose vf20 0x1357600 reaches TransitionWebZip(2) ->
// TransitionSlingshot (kAimMode and kJump down) or, with LT let go, whose vf21 0x1357640 asks TransitionIdle once the
// aim type has been 0 for over 1 s. Frames at 30 Hz.
//   aim_slingshot: a fall from 40 m with the stick released (gta_fall_landing's): JumpLandIdle; LT from the landing's
//                  next frame; A with LT 10 frames into AimModeIdle: HeroStateSlingshotPlant.
//   aim_release:   the same with LT let go 10 frames into AimModeIdle: AimModeIdle -> Idle after 1 s, the hand-back.
//   melee_air:     a fall from 40 m with X held from frame 5: the air melee windup (HeroStateMeleeAir, class Combo_Air_1
//                  from the air tuning's jump data), then the swing kick (HeroStateMeleeTweakSync) on its class SwingKick.
//   aim_weights:   aim_release's AimModeIdle with LT held and Aim_Horizontal / Aim_Vertical set on the graph each frame
//                  for 40 frames: the baked clips' weights put the pose at the graph's own values, Aim_Horizontal
//                  read back from the root 1-D blend's children and weight (0x28dc4e0, instance blob +0x34/+0x35/+0x38)
//                  and Aim_Vertical from the pitch sweeps' bound phase.
//   aim_view:      aim_release's AimModeIdle with LT held and the right stick turning the camera from 10 frames in:
//                  AimAngleGeneratorLocal's source 0x40 aims at the aim manager's camera view point, so the graph's
//                  Aim_Horizontal (Idle's vf28 0x13615e0 from the driver's look message) leaves the centre with the
//                  camera and Aim_Vertical follows the camera's pitch; the baked clips' weights put the pose there.
// Checked: no host query throws; the states in that order, no hand-back before the expected one; AimModeIdle plays a
// graph class on a baked GTA clip (so does the melee windup's); the hero stays upright on the floor in the ground
// states.
// Usage: aim_host <high_swings.tst> <data/anim/graph>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"

using namespace msm2host;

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

[[noreturn]] void fail(const char* scenario, int frame, const std::string& msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg.c_str());
  std::abort();
}

void scenario(const char* name, bool sling, const char* tuning, const char* graph) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + 40.0f, 0}, {0, 0, 8}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  int landed = -1, aimed = -1, after = -1, back = -1;
  std::string sequence, last;
  uint32_t aimClass = 0;
  const char* expect = sling ? "slingshot" : "idle";
  Output out{};
  for (int f = 0; f < 600 && after < 0; ++f) {
    Pad pad;
    if (landed >= 0 && (sling || aimed < 0 || f < aimed + 10)) pad.lt = 1.0f;
    if (sling && aimed >= 0 && f >= aimed + 10) pad.buttons = Pad::A;
    out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (out.cancelled) fail(name, f, "cancelled: " + sequence);
    if (landed < 0 && last == "jump_land_idle") landed = f;
    if (aimed < 0 && last == "aim_mode_idle") {
      if (landed < 0) fail(name, f, "AimModeIdle before the landing: " + sequence);
      aimed = f;
      const auto* c = anim.heroGraph().Current(0);
      if (!c) fail(name, f, "AimModeIdle plays no graph class");
      aimClass = c->cls->hash();
      if (anim.current().clips[0].empty()) fail(name, f, "AimModeIdle has no baked clip");  // throws without one
    }
    if (out.anim.move == Move::Ground && !(out.up.y > 0.999f && std::fabs(out.pos.y - kPedOrigin) < 0.01f))
      fail(name, f, "ground state off the floor: " + sequence);
    if (out.grounded) {
      if (sling) fail(name, f, "handed back: " + sequence);
      back = f;
    }
    if (aimed >= 0 && last == expect && (sling || back >= 0)) after = f;
  }
  if (landed < 0 || aimed < 0 || after < 0) fail(name, -1, "states: " + sequence);
  if (!sling && last != "idle") fail(name, back, "hand-back from " + last + ": " + sequence);
  std::printf("%s: %s; AimModeIdle class %08x\n", name, sequence.c_str(), aimClass);
  std::fflush(stdout);
}

// X held in the air from frame 5: HostAirDriver's melee windup plays its graph class on a baked clip.
void meleeAir(const char* tuning, const char* graph) {
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + 40.0f, 0}, {0, 0, 8}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  std::string sequence, last;
  uint32_t windup = 0;
  float windupTime = 0.0f;
  for (int f = 0; f < 120; ++f) {
    Pad pad;
    if (f >= 5) pad.buttons = Pad::X;
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (out.cancelled) fail("melee_air", f, "cancelled: " + sequence);
    if (last == "melee_air" || last == "swing_kick") {
      const uint32_t cls = anim.heroGraph().Current(0)->cls->hash();
      if (anim.current().clips[0].empty()) fail("melee_air", f, "no baked clip");
      if (last == "melee_air") windup = cls, windupTime = anim.heroGraph().LayerTime(0);
      // The kick's class is the melee OnEnter's request (TweakSync +0x150, SwingKick), on the graph from its first
      // frame; the windup's clip does not stay held through the kick.
      else if (cls != 0x932e8f5du) fail("melee_air", f, "swing kick without its graph class: " + sequence);
      // MeleeAir OnEnter sets layer 0's rate to 1 after JumpOnEnter's 0.001: the windup clip plays.
      else if (!(windupTime > 0.1f)) fail("melee_air", f, "windup clip held: " + std::to_string(windupTime));
      else {
        std::printf("melee_air: %s; class %08x played to %.3f s, kick class %08x\n", sequence.c_str(), windup,
                    windupTime, cls);
        return;
      }
    }
  }
  fail("melee_air", -1, "no melee windup and swing kick: " + sequence);
}

// The graph's Aim_Horizontal as its root 1-D blend holds it after the clock: children A (+0x34) and B (+0x35) and B's
// weight (+0x38) over the children's ranges (+0x2e).
float blendInput(const msm2::animgraph::Instance& in) {
  const uint32_t off = in.cls->root();
  const auto* b = in.blob.data();
  auto f32 = [&](uint32_t at) { float v; std::memcpy(&v, b + at, 4); return v; };
  if (b[off + 4] != 5) fail("aim_weights", -1, "AimModeIdle's root is not a 1-D blend");
  uint16_t ranges;
  std::memcpy(&ranges, b + off + 0x2e, 2);
  auto lo = [&](int i) { return f32(ranges * 4u + 8 * i); };
  auto hi = [&](int i) { return f32(ranges * 4u + 8 * i + 4); };
  const int a = int8_t(b[off + 0x34]), c = int8_t(b[off + 0x35]);
  const float w = f32(off + 0x38);
  if (c < 0) fail("aim_weights", -1, "AimModeIdle's root blend holds one child");
  const int first = std::min(a, c), second = std::max(a, c);
  const float ws = c == second ? w : 1.0f - w;
  return lo(second) + ws * (hi(first) - lo(second));
}

// AimModeIdle with Aim_Horizontal / Aim_Vertical set each frame: the baked corners' weights interpolate the graph's
// values exactly (the bake's grid is the blends' range ends and the sweep phases).
void aimWeights(const char* tuning, const char* graph) {
  constexpr uint32_t kAimH = 0xb9381d66, kAimV = 0x9de5bef1, kAimModeIdle = 0xa75c7bf0;
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + 40.0f, 0}, {0, 0, 8}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  const std::regex cellName(".*_x([0-9]+)_l([0-9]+)");
  bool landed = false;
  int aimed = -1, checked = 0;
  std::set<int> cells;
  std::string last, sequence;
  for (int f = 0; f < 400 && checked < 40; ++f) {
    Pad pad;
    if (landed) pad.lt = 1.0f;
    const int k = aimed < 0 ? 0 : f - aimed;
    const float h = std::fmod(0.13f + 0.071f * float(k), 1.0f), v = std::fmod(0.05f + 0.113f * float(k), 1.0f);
    if (aimed >= 0) {
      anim.heroGraph().SetVar(kAimH, h);
      anim.heroGraph().SetVar(kAimV, v);
    }
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (out.cancelled) fail("aim_weights", f, "cancelled: " + sequence);
    landed |= last == "jump_land_idle";
    if (last != "aim_mode_idle") {
      if (aimed >= 0) fail("aim_weights", f, "left AimModeIdle: " + sequence);
      continue;
    }
    if (aimed < 0) {
      aimed = f;
      continue;
    }
    const auto* in = anim.hero().Current(0);
    if (!in || in->cls->hash() != kAimModeIdle) fail("aim_weights", f, "AimModeIdle class is not current");
    const float gh = blendInput(*in);
    const float gv = std::min(1.0f - 1e-5f, std::max(0.0f, std::bit_cast<float>(anim.hero().BoundBits(*in, kAimV))));
    if (std::fabs(gh - std::min(h, 1.0f - 1e-5f)) > 1e-5f || std::fabs(gv - v) > 1e-5f)
      fail("aim_weights", f, "the graph does not hold the set Aim values");
    const ClipPlay c = anim.current();
    float x = 0, y = 0, sum = 0;
    for (int i = 0; i < 3; i++) {
      std::smatch m;
      if (!std::regex_match(c.clips[i], m, cellName)) fail("aim_weights", f, "clip " + c.clips[i] + " has no grid cell");
      x += c.weights[i] * std::stof(m[1]) / 10000.0f;
      y += c.weights[i] * std::stof(m[2]) / 10000.0f;
      sum += c.weights[i];
    }
    char msg[160];
    std::snprintf(msg, sizeof msg, "weights put the pose at (%.6f, %.6f), the graph at (%.6f, %.6f)", x, y, gh, gv);
    if (std::fabs(sum - 1.0f) > 1e-5f || std::fabs(x - gh) > 2e-5f || std::fabs(y - gv) > 2e-5f)
      fail("aim_weights", f, msg);
    cells.insert(int(gh * 4.0f) * 16 + int(gv * 10.0f));
    ++checked;
  }
  if (checked < 40 || cells.size() < 20) fail("aim_weights", -1, "too few AimModeIdle frames or grid cells: " + sequence);
  std::printf("aim_weights: %s; %d frames, %zu grid cells, weights at the graph's Aim values\n", sequence.c_str(),
              checked, cells.size());
  std::fflush(stdout);
}

// AimModeIdle with the camera turned by the right stick: the graph's Aim values follow the camera's view point.
void aimView(const char* tuning, const char* graph) {
  constexpr uint32_t kAimH = 0xb9381d66, kAimV = 0x9de5bef1;
  Floor floor;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + 40.0f, 0}, {0, 0, 8}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, floor);
  Observed observed{seed.pos, seed.vel};
  const std::regex cellName(".*_x([0-9]+)_l([0-9]+)");
  bool landed = false;
  int aimed = -1, checked = 0;
  float h0 = -1.0f, hMin = 1.0f, hMax = 0.0f, vMin = 1.0f, vMax = 0.0f;
  std::string last, sequence;
  for (int f = 0; f < 400 && checked < 60; ++f) {
    Pad pad;
    if (landed) pad.lt = 1.0f;
    if (aimed >= 0 && f >= aimed + 10) pad.rx = f < aimed + 40 ? 1.0f : -1.0f, pad.ry = f < aimed + 25 ? 0.5f : -0.5f;
    const Output out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, floor);
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (out.cancelled) fail("aim_view", f, "cancelled: " + sequence);
    landed |= last == "jump_land_idle";
    if (last != "aim_mode_idle") {
      if (aimed >= 0) fail("aim_view", f, "left AimModeIdle: " + sequence);
      continue;
    }
    if (aimed < 0) aimed = f;
    const float h = anim.hero().Var(kAimH), v = anim.hero().Var(kAimV);
    if (!(h >= 0.0f && h <= 1.0f && v >= 0.0f && v <= 1.0f)) fail("aim_view", f, "Aim values outside [0, 1]");
    if (f == aimed + 9) h0 = h;
    if (f >= aimed + 10) {
      hMin = std::min(hMin, h), hMax = std::max(hMax, h), vMin = std::min(vMin, v), vMax = std::max(vMax, v);
      const ClipPlay c = anim.current();
      float x = 0, y = 0;
      for (int i = 0; i < 3; i++) {
        std::smatch m;
        if (!std::regex_match(c.clips[i], m, cellName)) fail("aim_view", f, "clip " + c.clips[i] + " has no grid cell");
        x += c.weights[i] * std::stof(m[1]) / 10000.0f;
        y += c.weights[i] * std::stof(m[2]) / 10000.0f;
      }
      const auto* in = anim.hero().Current(0);
      const float gh = blendInput(*in);
      const float gv = std::min(1.0f - 1e-5f, std::max(0.0f, std::bit_cast<float>(anim.hero().BoundBits(*in, kAimV))));
      if (std::fabs(x - gh) > 2e-5f || std::fabs(y - gv) > 2e-5f) fail("aim_view", f, "weights off the graph's Aim values");
      ++checked;
    }
  }
  char msg[200];
  std::snprintf(msg, sizeof msg, "Aim_Horizontal %.4f before, %.4f..%.4f turning; Aim_Vertical %.4f..%.4f", h0, hMin,
                hMax, vMin, vMax);
  if (checked < 60 || h0 < 0.0f) fail("aim_view", -1, "too few AimModeIdle frames: " + sequence);
  if (!(hMax - hMin > 0.1f) || !(vMax - vMin > 0.02f)) fail("aim_view", -1, std::string("Aim values do not follow the camera: ") + msg);
  std::printf("aim_view: %s; %d frames; %s\n", sequence.c_str(), checked, msg);
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: aim_host <high_swings.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  scenario("aim_slingshot", true, argv[1], argv[2]);
  scenario("aim_release", false, argv[1], argv[2]);
  meleeAir(argv[1], argv[2]);
  aimWeights(argv[1], argv[2]);
  aimView(argv[1], argv[2]);
  return 0;
}

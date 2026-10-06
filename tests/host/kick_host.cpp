// GTA host swing kick through the whole traversal (msm2host::makePorted, Phase 1): X held in the air takes the windup
// HeroStateMeleeAir, then the swing kick HeroStateMeleeTweakSync (HostSwingKick), whose CheckTransitions is the melee
// driver's 0x1249e80 every kick frame (HostKickCheck): TweakSyncLocal vf27's TransitionDodgeToWall over the
// targeting's dodge-to-wall probes and TransitionWallGrasp, then 0x11a0420 on the ground and 0x119fb80 in the air.
// Frames at 30 Hz, from a fall seeded at the height below with 6 m/s forward, X held from the first frame until the
// kick starts (held on, the kick's window takes TM +0x170's next windup at 1.2 s).
//   kick_ground: from 6 m over a flat floor: the kick meets the floor and plays on the ground until its window lets
//                it go (0x11a0420), the hand-back from Idle.
//   kick_air:    from 60 m: the kick's window lets the fall go at its kFall event (0x119fb80, TM +0xb0).
//   kick_behind / kick_side: from 60 m with a wall 5 m behind / 8 m to the side: the web line ends on it (the hunter
//                keeps hits on the aim point's side of the hero; the kick_wall wall ahead is not one of them).
//   kick_wall:   from 30 m with a wall 7 m ahead: the dodge-to-wall probes find it, TransitionDodgeToWall requests
//                HeroStateDodgeToWall (HostDodgeToWall): the hero dodges to 0.3 m off the wall, holds there for
//                HeroDodgeConfig's MaxTimeOnWall after its clip's 0x3bff28c9 event and falls off at 3 m/s along the
//                wall's normal, lands and is handed back from Idle.
// Checked: the states in order, no host query throws, the kick never more than 5 cm into the floor, the dodge never
// closer to the wall than its target and holding at it, the fall moving off the wall; prints each run's states, the
// kick's ground contact and its lowest feet height, and the dodge's hold.
// Usage: kick_host <high_swings.tst> <data/anim/graph>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "webropes.h"

using namespace msm2host;

namespace {

struct Plane {
  Vec3 n;
  float d;  // solid where n . p < d
};

float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 add(const Vec3& a, const Vec3& b, float s) { return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }
float len(const Vec3& v) { return std::sqrt(dot(v, v)); }

// Half spaces: the floor y < 0 and the planes given.
class Planes final : public World {
public:
  std::vector<Plane> planes{{{0, 1, 0}, 0}};

  void gather(Vec3, float, std::vector<Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    bool any = false;
    float best = 2.0f;
    for (const Plane& p : planes) {
      const float da = dot(p.n, a) - p.d - r, db = dot(p.n, b) - p.d - r;
      if (!(da >= 0.0f) || !(db <= 0.0f) || da == db) continue;
      const float t = da / (da - db);
      if (t >= best) continue;
      best = t;
      any = true;
      hit = {};
      hit.pos = add(add(a, {b.x - a.x, b.y - a.y, b.z - a.z}, t), p.n, -r);
      hit.normal = p.n;
      hit.dist = t * len({b.x - a.x, b.y - a.y, b.z - a.z});
    }
    return any;
  }
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    bool any = false;
    float best = 2.0f;
    for (const Plane& p : planes) {
      const Vec3 low = dot(p.n, a) < dot(p.n, b) ? a : b;
      const float gap = dot(p.n, low) - p.d - r, nm = dot(p.n, move);
      if (gap < -1e-5f || (gap > 0.0f ? !(nm < -gap) : !(nm < 0.0f))) continue;
      const float s = gap > 0.0f ? gap / -nm : 0.0f;
      if (s >= best) continue;
      best = s;
      any = true;
      hit = {};
      hit.pos = add(add(low, move, s), p.n, -r);
      hit.normal = p.n;
      hit.dist = s * len(move);
    }
    return any;
  }
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    for (const Plane& p : planes) {
      const float dist = dot(p.n, c) - p.d;
      if (!(dist < r)) continue;
      RayHit h{};
      h.pos = add(c, p.n, -dist);
      h.normal = p.n;
      h.dist = std::fmax(dist, 0.0f);
      out.push_back(h);
    }
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 2, -4, 1}}};

[[noreturn]] void fail(const char* scenario, int frame, const std::string& msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg.c_str());
  std::abort();
}

void scenario(const char* name, float height, const std::vector<Plane>& extra, const std::vector<std::string>& expect,
              const char* tuning, const char* graph) {
  Planes world;
  for (const Plane& p : extra) world.planes.push_back(p);
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + height, 0}, {0, 0, 6}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, world);
  Observed observed{seed.pos, seed.vel};
  std::string sequence, last, thrown;
  std::vector<std::string> states;
  int kicked = -1, contact = -1, end = -1;
  float lowest = 1e30f;  // the kick's lowest feet height
  // The dodge to wall: its closest gap to the wall (the last plane), the frames it holds 0.3 m off it, the velocity
  // along the wall's normal on the fall's first frame.
  float closest = 1e30f, offWall = 0.0f;
  int holdFrom = -1, holdTo = -1, fallFrame = -1;
  // The kick's web line (HostKickWeb: a kind-2 rope of the hero's WebRopes): the frames it is live and its far end.
  int lineFrom = -1, lineTo = -1;
  Vec3 lineFar{};
  for (int f = 0; f < 600 && end < 0; ++f) {
    Pad pad;
    if (kicked < 0) pad.buttons = Pad::X;
    Output out{};
    try {
      out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, world);
    } catch (const std::exception& e) {
      thrown = e.what();
      end = f;
      break;
    }
    observed = {out.pos, out.vel};
    // host.cpp's rope manager update after the step, with the hands at the hero.
    WebRopes::Hand hands[2];
    for (int i = 0; i < 2; ++i) {
      const Vec3 h{out.pos.x + (i ? 0.3f : -0.3f), out.pos.y + 0.5f, out.pos.z};
      hands[i] = {h, h, h};
    }
    out.webs->update(hands, 1.0f / 30.0f);
    out.webs->forEachLive([&](const msm2::webline::Rope& r) {
      if (r.kind != 2) return;
      if (lineFrom < 0) lineFrom = f;
      lineTo = f;
      lineFar = r.far_world;
    });
    if (last != out.state) {
      if (last == "dodge_to_wall" && out.state == "fall") {
        fallFrame = f;
        offWall = dot(world.planes.back().n, out.vel);
      }
      last = out.state;
      states.push_back(last);
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (last == "dodge_to_wall") {
      const Plane& w = world.planes.back();
      const float gap = dot(w.n, out.pos) - w.d;
      closest = std::fmin(closest, gap);
      if (std::fabs(gap - 0.3f) < 1e-4f) {
        if (holdFrom < 0) holdFrom = f;
        holdTo = f;
      }
    }
    if (out.cancelled) fail(name, f, "cancelled: " + sequence);
    if (kicked < 0 && last == "swing_kick") kicked = f;
    if (kicked >= 0 && contact < 0 && last == "swing_kick" && out.pos.y - kPedOrigin < 0.05f) contact = f;
    if (last == "swing_kick") lowest = std::fmin(lowest, out.pos.y - kPedOrigin);
    if (out.grounded || (kicked >= 0 && last == expect.back())) end = f;
  }
  if (kicked < 0) fail(name, end, "no swing kick: " + sequence);
  if (!thrown.empty()) fail(name, end, "threw: " + thrown + ": " + sequence);
  if (states != expect) fail(name, end, "states " + sequence);
  if (lowest < -0.05f) fail(name, end, "the kick went " + std::to_string(-lowest) + " m into the floor: " + sequence);
  std::string dodge;
  if (closest < 1e30f) {
    if (closest < 0.3f - 1e-4f) fail(name, end, "the dodge went " + std::to_string(closest) + " m from the wall");
    if (holdFrom < 0) fail(name, end, "the dodge never held 0.3 m off the wall: " + sequence);
    if (!(offWall > 0.0f) && fallFrame >= 0) fail(name, end, "the fall off the wall does not move off it");
    char b[160];
    std::snprintf(b, sizeof b, "; dodge held 0.300 m off the wall @%d..@%d, fall off it at %.3f m/s", holdFrom,
                  holdTo, offWall);
    dodge = b;
  }
  if (lineFrom < 0) fail(name, end, "no web line during the kick: " + sequence);
  char web[160];
  std::snprintf(web, sizeof web, "; web line @%d..@%d (kick+%d) far end (%.2f, %.2f, %.2f)", lineFrom, lineTo, lineFrom - kicked, lineFar.x,
                lineFar.y, lineFar.z);
  std::printf("%s: %s; kick ground contact %s, lowest feet %.3f m%s%s\n", name, sequence.c_str(),
              contact < 0 ? "none" : ("@" + std::to_string(contact)).c_str(), lowest, dodge.c_str(), web);
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: kick_host <high_swings.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  scenario("kick_ground", 6.0f, {}, {"fall", "melee_air", "swing_kick", "idle"}, argv[1], argv[2]);
  scenario("kick_air", 60.0f, {{{0, -1, 0}, -80.0f}}, {"fall", "melee_air", "swing_kick", "fall"}, argv[1], argv[2]);
  scenario("kick_behind", 60.0f, {{{0, 0, 1}, -5.0f}}, {"fall", "melee_air", "swing_kick", "fall"}, argv[1], argv[2]);
  scenario("kick_side", 60.0f, {{{-1, 0, 0}, -8.0f}}, {"fall", "melee_air", "swing_kick", "fall"}, argv[1], argv[2]);
  scenario("kick_wall", 30.0f, {{{0, 0, -1}, -7.0f}},
           {"fall", "melee_air", "swing_kick", "dodge_to_wall", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  return 0;
}

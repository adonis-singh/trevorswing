// GTA host swing kick through the whole traversal (msm2host::makePorted, Phase 1), as testset/swing_kick plays it:
// X held 23 frames (its 45 at 60 Hz) in the air. The press is the WAM picker's air tap (combo_air_1, HeroStateMeleeAir);
// held, the MeleeAir check's picker query takes the swing kick move (selector kSwingKick: the swing point hunter has a
// result or SPH_GetAttachPoint finds a point), HeroStateMeleeTweakSync (HostSwingKick), whose CheckTransitions is the
// melee driver's 0x1249e80 every kick frame (HostKickCheck): TweakSyncLocal vf27's TransitionDodgeToWall over the
// targeting's dodge-to-wall probes and TransitionWallGrasp, then 0x11a0420 on the ground and 0x119fb80 in the air.
// Frames at 30 Hz, from a fall seeded at the height below with 6 m/s forward. Every world has a ceiling the swing
// hunter attaches to (80 m, kick_wall 50 m); without one there is no swing kick.
//   kick_air:    from 60 m: the kick's window lets the fall go at its kFall event (0x119fb80, TM +0xb0).
//   kick_behind / kick_side: from 60 m with a wall 5 m behind / 8 m to the side as well.
//   kick_wall:   from 30 m with a wall 7 m ahead: the dodge-to-wall probes find it, TransitionDodgeToWall requests
//                HeroStateDodgeToWall (HostDodgeToWall): the hero dodges to 0.3 m off the wall, holds there for
//                HeroDodgeConfig's MaxTimeOnWall after its clip's 0x3bff28c9 event and falls off at 3 m/s along the
//                wall's normal, lands and is handed back from Idle.
// Checked: the states in order, no host query throws, the kick never more than 5 cm into the floor, the dodge never
// closer to the wall than its target and holding at it, the fall moving off the wall; prints each run's states, the
// kick's ground contact and its lowest feet height, and the dodge's hold.
// After a hand-back (Host::handedBackWebs: Traversal::handedBack each GTA frame, the host's rope manager update while
// it returns the manager): the kick's line, stopped before the hand-back (its rope released), keeps updating every
// frame until 2 s after its stop (WebShooterLine's Die 0x1033870 at the end of its timer, its rope's dissolve), and
// then nothing is left.
// Usage: kick_host <high_swings.tst> <data/anim/graph>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "planes_world.h"
#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "webropes.h"

using namespace msm2host;

namespace {

using planes::Plane;
using planes::Planes;
using planes::dot;

const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 2, -4, 1}}};
constexpr float kDt = 1.0f / 30.0f;

// The hands' locators the host gives the rope manager, at the hero.
const WebRopes::Hand (&handsAt(const Vec3& pos))[2] {
  static WebRopes::Hand hands[2];
  for (int i = 0; i < 2; ++i) {
    const Vec3 h{pos.x + (i ? 0.3f : -0.3f), pos.y + 0.5f, pos.z};
    hands[i] = {h, h, h};
  }
  return hands;
}

[[noreturn]] void fail(const char* scenario, int frame, const std::string& msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg.c_str());
  std::abort();
}

// X held as testset/swing_kick holds it: 45 of its 60 Hz frames.
constexpr int kHoldFrames = 23;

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
  int stopped = -1;  // the frame its rope was released (the line's Stop)
  bool grounded = false;
  // Output::strike (ours: the host's throw of the vehicles and props at the hero's hit): the frames it is set and the state of each.
  std::string strikes;
  int kickStrikes = 0, otherStrikes = 0;
  for (int f = 0; f < 600 && end < 0; ++f) {
    Pad pad;
    if (kicked < 0 && f < kHoldFrames) pad.buttons = Pad::X;
    Output out{};
    try {
      out = traversal->step(kDt, kDt, pad, observed, world);
    } catch (const std::exception& e) {
      thrown = e.what();
      end = f;
      break;
    }
    observed = {out.pos, out.vel};
    // host.cpp's rope manager update after the step, with the hands at the hero.
    out.webs->update(handsAt(out.pos), kDt);
    out.webs->forEachLive([&](const msm2::webline::Rope& r) {
      if (r.kind != 2) return;
      if (lineFrom < 0) lineFrom = f;
      lineTo = f;
      lineFar = r.far_world;
      if (stopped < 0 && (r.flags & 2)) stopped = f;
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
    if (out.strike) {
      strikes += " " + last + "@" + std::to_string(f);
      (last == "swing_kick" ? kickStrikes : otherStrikes)++;
    }
    if (kicked < 0 && last == "swing_kick") kicked = f;
    if (kicked >= 0 && contact < 0 && last == "swing_kick" && out.pos.y - kPedOrigin < 0.05f) contact = f;
    if (last == "swing_kick") lowest = std::fmin(lowest, out.pos.y - kPedOrigin);
    grounded = out.settled;
    if (out.settled || (kicked >= 0 && last == expect.back())) end = f;
  }
  if (!thrown.empty()) fail(name, end, "threw: " + thrown + ": " + sequence);
  if (kicked < 0) fail(name, end, "no swing kick: " + sequence);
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
  char fade[200] = "";
  if (grounded && lineTo == end) {
    if (stopped < 0) fail(name, end, "the kick's line was not stopped before the hand-back: " + sequence);
    int updated = -1, gone = -1;
    float released = -1.0f;
    for (int f = end + 1; f < end + 200; ++f) {
      WebRopes* webs = traversal->handedBack(kDt, observed.pos, {0, 0, 0});
      if (!webs) {
        gone = f;
        break;
      }
      webs->update(handsAt(observed.pos), kDt);
      const msm2::webline::Rope* line = nullptr;
      webs->forEachLive([&](const msm2::webline::Rope& r) {
        if (r.kind == 2) line = &r;
      });
      if (!line) continue;
      if (!(line->flags & 2)) fail(name, f, "the line's rope is not released after the hand-back");
      if (std::fabs(line->released - (released < 0 ? line->released : released + kDt)) > 1e-4f)
        fail(name, f, "the line's rope did not update after the hand-back");
      released = line->released;
      updated = f;
    }
    if (updated < 0) fail(name, end, "no line update after the hand-back");
    if (gone < 0) fail(name, end, "the line still dying 200 frames after the hand-back");
    if (traversal->handedBack(kDt, observed.pos, {0, 0, 0})) fail(name, gone + 1, "a line or rope after nothing was left");
    // The frame before `gone` ran the batch in which the line died (its timer, 2 s from the stop frame's batch).
    const float life = float(gone - 1 - stopped) * kDt;
    if (std::fabs(life - 2.0f) > 0.5f * kDt)
      fail(name, gone, "the line died " + std::to_string(life) + " s after its stop, not 2 s");
    std::snprintf(fade, sizeof fade, "; hand-back @%d %.3f s after the line's stop @%d: updated to @%d, died @%d (%.3f s)",
                  end, float(end - stopped) * kDt, stopped, updated, gone - 1, life);
  }
  // The swing kick strikes once, on the frame after its clip crosses its SyncedAnimImpactEvent (a kick that leaves for the wall dodge before that does not).
  const bool leftEarly = std::find(states.begin(), states.end(), "dodge_to_wall") != states.end();
  if (kickStrikes > 1 || otherStrikes > 1 || (kickStrikes == 0 && !leftEarly)) fail(name, end, "the kick's strike:" + strikes + " in " + sequence);
  std::printf("%s: %s; kick ground contact %s, lowest feet %.3f m%s%s%s; strikes:%s\n", name, sequence.c_str(),
              contact < 0 ? "none" : ("@" + std::to_string(contact)).c_str(), lowest, dodge.c_str(), web, fade, strikes.empty() ? " none" : strikes.c_str());
  std::fflush(stdout);
}

// The air melee alone (X tapped in a fall, no target: combo_air_1 in HeroStateMeleeAir): Output::strike once, in melee_air, when its clip crosses its
// SyncedAnimImpactEvent (ours: the host throws the vehicles and props in reach there).
void airTap(const char* tuning, const char* graph) {
  Planes world;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + 60.0f, 0}, {0, 0, 6}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, world);
  Observed observed{seed.pos, seed.vel};
  std::string sequence, last, strikes;
  int inAir = 0, elsewhere = 0, entered = -1;
  for (int f = 0; f < 120; ++f) {
    Pad pad;
    if (f < 3) pad.buttons = Pad::X;
    Output out{};
    try {
      out = traversal->step(kDt, kDt, pad, observed, world);
    } catch (const std::exception& e) {
      fail("air_tap", f, std::string("threw: ") + e.what() + ": " + sequence);
    }
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
      if (last == "melee_air" && entered < 0) entered = f;
    }
    if (out.strike) {
      strikes += " " + last + "@" + std::to_string(f);
      (last == "melee_air" ? inAir : elsewhere)++;
    }
  }
  if (entered < 0) fail("air_tap", 0, "no air melee: " + sequence);
  if (inAir != 1 || elsewhere != 0) fail("air_tap", entered, "the air melee's strike:" + strikes + " in " + sequence);
  std::printf("air_tap: %s; strikes:%s\n", sequence.c_str(), strikes.c_str());
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: kick_host <high_swings.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  scenario("kick_air", 60.0f, {{{0, -1, 0}, -80.0f}}, {"fall", "melee_air", "swing_kick", "fall"}, argv[1], argv[2]);
  scenario("kick_behind", 60.0f, {{{0, -1, 0}, -80.0f}, {{0, 0, 1}, -5.0f}}, {"fall", "melee_air", "swing_kick", "fall"}, argv[1], argv[2]);
  scenario("kick_side", 60.0f, {{{0, -1, 0}, -80.0f}, {{-1, 0, 0}, -8.0f}}, {"fall", "melee_air", "swing_kick", "fall"}, argv[1], argv[2]);
  scenario("kick_wall", 30.0f, {{{0, -1, 0}, -50.0f}, {{0, 0, -1}, -7.0f}},
           {"fall", "melee_air", "swing_kick", "dodge_to_wall", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  airTap(argv[1], argv[2]);
  return 0;
}

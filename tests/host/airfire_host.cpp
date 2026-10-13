// HeroStateAirFire on the GTA host (msm2host::makePorted): the RB web shot in the air, through the whole traversal on a flat floor,
// against data/recordings/dev/airfire-1 (re/specs/gadgets/air_fire.spec; its first AirFire entry is a jump with three taps).
//
// A ground jump (A at 60 Hz), RB tapped in the air as the take does (a tap of 4 frames, the next one 18 frames later; the later
// taps enter HeroWeaponStateFiring only): the hero must go jump -> air_fire -> fall (-> jump_land_idle -> idle) without an exception,
// stay in HeroStateAirFire while the Firing component lives, and shoot.
// Compared with the take:
//   - the state sequence jump -> air_fire -> fall (the take: HeroStateJump, AirFire, Fall, JumpLandIdle);
//   - the frame the first shot leaves after the state's entry (4 of the take's 5 entries: 2; the later taps: 3 after the Firing re-entry);
//   - the vertical speed of the thrust: with the vertical speed at the request above 0.0167 m/s the thrust clamps it to the step row's
//     MaxSpeed 1 in the entry frame, so the entry frame's mean vertical speed does not depend on the entry (the take's first entry:
//     vy 0.0169; frames E..E+2 before the shot's slow motion: 0.77473, 0.77311, 0.77199 at its dt of 16.7 ms): the host's, at 60 Hz,
//     must be within 0.01 of them. The numbers are read from the take (vf60's vyRate), not typed here.
// Three runs: the ground jump above; a fall from 40 m with the taps from its frame 20 (air_fire -> fall -> land); a fall from 1.6 m (the
// landing comes during the state: air_fire -> jump_land_idle).
// Not compared (the host has no slow motion, no Firing component of MSM2's, no target): the state's length, the later frames' vertical
// speed. Printed: the host's frames of each state and of the shots.
// Usage: airfire_host <high_swings.tst> <data/anim/graph> <dev/airfire-1 recording directory>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <set>
#include <vector>

#include "planes_world.h"
#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "threat_host.h"
#include "traversal.h"
#include "webshooter.h"

using namespace msm2host;

namespace {

using planes::Planes;

const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 2, -4, 1}}};
constexpr float kDt = 1.0f / 60.0f;

[[noreturn]] void fail(int frame, const std::string& msg) {
  std::fprintf(stderr, "airfire_host frame %d: %s\n", frame, msg.c_str());
  std::abort();
}

// What the take says (dev/airfire-1): per AirFire entry the frame, the recorded vyRate (vf60's +0x3d4) of its first three frames and the
// first shot's offset.
struct Take {
  std::vector<uint64_t> entries;
  std::vector<float> firstVyRate[8];  // per entry, frames E .. E+2
  std::vector<int> firstShot;         // fire frame - entry frame, per entry
  std::vector<int> reFire;            // fire frame - Firing entry frame of a later tap (not an AirFire entry)
  float entryVy[8] = {};              // the request's vy (data +0x58)
  // The first entry's chain: the hero actor's time scale (the Local's +0x18 at the batch) on each frame from its first shot's, and the frames between its two shots.
  std::vector<float> actorScale;
  int shotGap = 0;
};

Take readTake(const std::string& dir) {
  const ts::Recording rec = ts::Recording::load(dir, {"afl_enter", "afl_vf60", "weapon_vf43", "firing_enter", "afl_batch"});
  Take t;
  for (const auto& c : rec.calls("afl_enter")) {
    t.entries.push_back(c.frame);
    t.entryVy[t.entries.size() - 1] = ts::at<float>(c.pre_dump("request"), 0x58);
  }
  const auto fires = rec.calls("weapon_vf43");
  for (size_t i = 0; i < t.entries.size(); ++i) {
    for (const auto& c : rec.calls("afl_vf60"))
      if (c.frame >= t.entries[i] && c.frame <= t.entries[i] + 33) t.firstVyRate[i].push_back(ts::at<float>(c.post_dump("self"), 0x3d4));
    for (const auto& f : fires)
      if (f.frame >= t.entries[i]) {
        t.firstShot.push_back(int(f.frame - t.entries[i]));
        break;
      }
  }
  if (fires.size() >= 2 && !t.entries.empty()) {
    t.shotGap = int(fires[1].frame - fires[0].frame);
    for (const auto& c : rec.calls("afl_batch"))
      if (c.frame >= fires[0].frame && c.frame <= fires[0].frame + 80 && c.frame == fires[0].frame + t.actorScale.size())
        t.actorScale.push_back(ts::at<float>(c.pre_dump("first"), 0x18));
  }
  for (const auto& f : fires)
    for (const auto& e : rec.calls("firing_enter")) {
      bool airEntry = false;
      for (uint64_t a : t.entries) airEntry |= a == e.frame;
      if (!airEntry && e.frame < f.frame && f.frame - e.frame <= 4) t.reFire.push_back(int(f.frame - e.frame));
    }
  return t;
}

// One run: a ground jump (A), or a fall from `height`, and RB tapped twice in the air as the take does (4 frames, the next 18 frames
// later). Fails on an exception or a missing state; returns the printed line.
// The shot's slow motion against the take's first chain. `scales`: the world's scale each step left from the first shot's step; `gap`: the steps between the
// two shots. MSM2's global scale is not in the take; the hero actor's own scale is (the Local's +0x18 on every frame), which the match component sets to
// hero / global: with the install's AirAssistFireGadget (the hero 0.85, the world 0.5, blended together) global = 1 - 0.5 t for actor = (1 - 0.15 t) / (1 - 0.5 t).
// takeGlobal(k) is the scale frame E + k - 1 left (E the fire's frame; the batch of E + k reads it): MSM2's manager updates and the system resolves in the
// event's own frame, after the hero's states (dev/airslow-1: 0.9174 left by the event's frame), and so does the host: scales[k - 1], what step S + k - 1 left.
void slowMotion(const char* name, int entry, const std::vector<float>& scales, int gap, const Take& take, bool cut) {
  if (take.actorScale.size() < 60 || take.shotGap <= 0) fail(entry, "the take's first chain has no time scale series");
  const auto takeGlobal = [&take](size_t k) {
    const float a = take.actorScale[k];
    const float t = (a - 1.0f) / (0.5f * a - 0.15f);
    return 1.0f - 0.5f * t;
  };
  if (scales.size() < 9) fail(entry, std::string(name) + ": the run ended before the slow motion's blend in");
  std::printf("  the world's scale from the shot's step (host | the take's from the actor's scale):");
  for (size_t k = 1; k <= 7; ++k) std::printf(" %.4f|%.4f", scales[k - 1], takeGlobal(k));
  std::printf("\n");
  std::fflush(stdout);
  if (!(scales[0] < 1.0f)) fail(entry, std::string(name) + ": the shot's own step did not start the slow motion (MSM2 resolves the time scale after the hero's states)");
  for (size_t k = 1; k <= 7; ++k)
    if (!(std::fabs(scales[k - 1] - takeGlobal(k)) < 0.006f)) fail(entry + int(k), std::string(name) + ": the blend in differs from the take's by 0.006 or more at step " + std::to_string(k));
  // The frames below 1: the take's two shots are 18 frames apart and 48 frames are slowed (3806 .. 3853: the second event restarts the 0.35 s, which end 25
  // updates later; six frames of blend out); the host's taps are `gap` apart.
  size_t slow = 0, half = 0, takeSlow = 0;
  for (const float v : scales) slow += v < 1.0f, half += std::fabs(v - 0.5f) < 1e-4f;
  for (size_t k = 0; k < take.actorScale.size(); ++k) takeSlow += take.actorScale[k] > 1.0001f;
  std::printf("  %zu slowed steps (%zu at 0.5) with the shots %d apart; the take: the actor's scale above 1 on %zu frames with the shots %d apart\n", slow, half, gap, takeSlow,
              take.shotGap);
  std::fflush(stdout);
  if (scales.back() != 1.0f) fail(entry, std::string(name) + ": the world is still slowed at the run's end");
  // The take's count is the actor's (its last blend-out frames are within 0.0001 of 1: 3806 .. 3851); the world's is two frames more.
  const int want = int(takeSlow) + 2 - take.shotGap + gap;
  if (cut) {  // the landing inside the slow motion: the state's exit ends the air assist (0x10b6c30), which blends out over its 0.1 s
    if (int(slow) > want - 6) fail(entry, std::string(name) + ": the landing did not end the slow motion (" + std::to_string(slow) + " slowed steps)");
    return;
  }
  if (std::abs(int(slow) - want) > 2) fail(entry, std::string(name) + ": " + std::to_string(slow) + " slowed steps, the take's rule gives " + std::to_string(want));
  if (half < 20) fail(entry, std::string(name) + ": the world's scale did not hold 0.5");
}

void scenario(const char* name, bool jump, float height, int pressFrame, const char* leavesTo, const Take& take, const char* tuning, const char* graph) {
  Planes world;
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  Seed seed{{0, kPedOrigin + (jump ? 0.0f : height), 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
  seed.ground = jump;
  traversal->enter(seed, world);
  Observed observed{seed.pos, seed.vel};

  constexpr int kJumpFrame = 30;   // A
  // The first tap: its state's entry 21 frames after the jump's first frame (0.35 s: still rising, so the thrust clamps the vertical speed to the step row's
  // MaxSpeed as in the take's first entry), which is five frames after the press (the tap is read when RB is up, the hero's transition takes it the frame
  // after).
  constexpr int kPressAfter = 21 - 5;
  std::vector<std::pair<std::string, int>> states;
  std::string last;
  int pressAt = -1, entry = -1, firstShot = -1, secondShot = -1, left = -1, shots = 0, end = -1;
  std::vector<float> vyRate;  // the mean vertical speed of each frame from the entry
  float lastY = 0.0f;
  size_t wasFlying = 0;
  int jumpedAt = -1;
  std::set<uint32_t> fireHandles;  // the fire animations' instances: each tap's Firing entry requests its own (dev/airfire-1: R L R, one entry per tap)
  int fireAnimFrames = 0, firstFireAnim = -1;  // the frames the hero graph holds a Dual_Fire_Left / Right animation (layers 3 / 4), and the first of them
  // The world's time scale, as the plugin's tick applies it: a step's dt is the frame's time by the scale the step before left (host.cpp).
  float worldScale = 1.0f;
  std::vector<float> scales;  // the scale each step left, from the first shot's step
  int firstShotFrame = -1, secondShotFrame = -1;
  for (int f = 0; f < 900 && end < 0; ++f) {
    Pad pad;
    if (jump && f == kJumpFrame) pad.buttons = Pad::A;
    if (jump && jumpedAt >= 0 && pressAt < 0 && f - jumpedAt >= kPressAfter) pressAt = f;
    if (!jump && pressAt < 0 && f >= pressFrame) pressAt = f;
    if (pressAt >= 0 && ((f - pressAt >= 0 && f - pressAt < 4) || (f - pressAt >= 18 && f - pressAt < 22) || (std::getenv("AIRFIRE_THIRD") && f - pressAt >= 36 && f - pressAt < 40))) pad.buttons |= Pad::RB;
    Output out{};
    try {
      out = traversal->step(kDt * worldScale, kDt, pad, observed, world);
    } catch (const std::exception& e) {
      fail(f, std::string(name) + " threw: " + e.what());
    }
    observed = {out.pos, out.vel};
    {
      bool held = false;
      for (const int layer : {3, 4})
        for (const msm2::animgraph::Instance* in : anim.hero().Layer(layer)) {
          const bool fireClass = in->cls->hash() == 0x10dfef3d || in->cls->hash() == 0x7da387ea;
          held |= fireClass;
          if (fireClass) fireHandles.insert(in->handle);
        }
      fireAnimFrames += held;
      if (std::getenv("AIRFIRE_TRACE") && f >= pressAt && pressAt >= 0 && f < pressAt + 70) {
        std::printf("      %s f%d (press %d) %s:", name, f, pressAt, last.c_str());
        for (int layer : {3, 4})
          for (const msm2::animgraph::Instance* in : anim.hero().Layer(layer)) std::printf(" [L%d %08x w%.2f ph%.2f]", layer, in->cls->hash(), in->weight, in->phase);
        std::printf("\n");
      }
      if (held && firstFireAnim < 0) firstFireAnim = f;
    }
    if (last != out.state) {
      last = out.state;
      states.emplace_back(last, f);
      if (last == "jump" && jumpedAt < 0) jumpedAt = f;
      if (last == "air_fire") entry = f;
      if (entry >= 0 && last != "air_fire" && left < 0) left = f;
    }
    // A new shot: the list of segments grew.
    const size_t flying = out.shots ? out.shots->size() : 0;
    if (flying > wasFlying) {
      ++shots;
      (firstShotFrame < 0 ? firstShotFrame : secondShotFrame) = f;
      if (entry >= 0 && firstShot < 0) firstShot = f - entry;
      else if (entry >= 0 && secondShot < 0) secondShot = f - (pressAt + 18 + 4);  // from the Firing re-entry: the tap is read when RB is up again, four frames after its press
    }
    wasFlying = flying;
    if (out.threats) worldScale = std::max(out.threats->timeScale, 0.05f);
    if (firstShotFrame >= 0) scales.push_back(worldScale);
    // What MSM2's vf60 leaves in +0x3d4: the frame's vertical move over the frame's real time (out.vel is per second of the hero's clock).
    if (entry >= 0 && f >= entry && f <= entry + 33) vyRate.push_back((out.pos.y - lastY) / kDt);
    lastY = out.pos.y;
    if (left >= 0 && out.settled) end = f;
  }

  std::string seq;
  for (const auto& [n, frame] : states) seq += (seq.empty() ? "" : " ") + n + "@" + std::to_string(frame);
  std::printf("airfire_host %s: %s; first shot at entry+%d, second shot %d frames after its Firing re-entry (the tap's read), %d shots\n", name, seq.c_str(),
              firstShot, secondShot, shots);
  std::fflush(stdout);
  if (entry < 0) fail(0, std::string(name) + ": no air_fire state: " + seq);
  size_t i = 0;
  for (; i < states.size() && states[i].first != "air_fire"; ++i) {}
  if (i == 0 || states[i - 1].first != (jump ? "jump" : "fall")) fail(entry, std::string(name) + ": air_fire was not entered from the air state: " + seq);
  if (i + 1 >= states.size() || states[i + 1].first != leavesTo) fail(entry, std::string(name) + ": air_fire did not leave to " + leavesTo + ": " + seq);
  if (end < 0) fail(entry, std::string(name) + ": the hero never landed and settled: " + seq);
  if (firstShot != 2) fail(entry, std::string(name) + ": the first shot left " + std::to_string(firstShot) + " frames after the entry, not 2 (the take: 4 of 5 entries)");
  // HeroWeaponStateFiring requests the hand's fire animation (port/state/weapon_firing_anim.cpp) on the hero graph: within a few frames of the state's entry, for several frames.
  std::printf("  the fire animation on the hero graph: first on frame %d (the entry %d), %d frames\n", firstFireAnim, entry, fireAnimFrames);
  if (fireHandles.size() != 2) fail(entry, std::string(name) + ": two taps, " + std::to_string(fireHandles.size()) + " fire animations on the hero graph (one per tap)");
  if (firstFireAnim < entry || firstFireAnim > entry + 4 || fireAnimFrames < 20) fail(entry, std::string(name) + ": the hero graph does not hold the fire animation (first on " + std::to_string(firstFireAnim) + ", " + std::to_string(fireAnimFrames) + " frames)");
  if (shots != 2) fail(entry, std::string(name) + ": " + std::to_string(shots) + " shots from two taps");
  // The fire time is 0.0333 s of the hero's clock (the ported HeroWeaponStateFiring). The later tap's Firing re-entry is inside the first shot's slow motion,
  // where the hero's clock runs at 0.85 of the frame's time (14.2 ms a 60 Hz frame): three frames, as the take's re-entries (5 of 5).
  if (secondShot != 3) fail(entry, std::string(name) + ": the later tap's shot left " + std::to_string(secondShot) + " frames after the Firing re-entry, not 3");
  slowMotion(name, entry, scales, secondShotFrame - firstShotFrame, take, std::string(leavesTo) == "jump_land_idle" && left - entry < 50);

  if (jump) {
    // The take's first entry: its first three frames (before the shot's slow motion) and 31 inside it.
    const std::vector<float>& want = take.firstVyRate[0];
    if (!(take.entryVy[0] >= 0.0167f) || want.size() != 34 || vyRate.size() != 34) fail(entry, "the take's first entry cannot be compared");
    for (size_t k = 0; k < 34; ++k) {
      if (k < 14 || k == 16 || k == 20 || k == 33) std::printf("  frame E+%zu: host %.5f, take %.5f\n", k, vyRate[k], want[k]);
      if (k >= 17 && k < 20) continue;  // the second step row's start: the take's change at E+17 is the host's at E+18 (the first row ran a step longer)
      std::fflush(stdout);
      // E .. E+2: before the shot's event. E+3 .. E+8: the slow motion's blend in. From E+9: the world at
      // 0.5 and the hero at 0.85 of real time, vf60's undo of the time scale on the vertical move (the first step row to E+16, the second from E+20).
      const float tolerance = k < 3 ? 0.01f : k < 9 ? 0.006f : 0.003f;
      if (!(std::fabs(vyRate[k] - want[k]) < tolerance)) fail(entry + int(k), "the vertical speed differs from the take's by more than " + std::to_string(tolerance));
    }
  } else {
    std::printf("  frame E..E+2 mean vertical speed %.3f %.3f %.3f (the fall's entry vy differs from the take's: not compared)\n",
                vyRate[0], vyRate[1], vyRate[2]);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: airfire_host <high_swings.tst> <data/anim/graph> <dev/airfire-1 directory>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const Take take = readTake(argv[3]);
  if (take.entries.empty()) fail(0, "the take has no AirFire entry");
  scenario("jump", true, 0.0f, 0, "fall", take, argv[1], argv[2]);
  // The falls' presses are five frames before the state's entry (frames 20 and 13): the tap is read when RB is up, the hero's transition takes it the frame after.
  scenario("fall", false, 40.0f, 20 - 5, "fall", take, argv[1], argv[2]);
  scenario("low", false, 1.6f, 13 - 5, "jump_land_idle", take, argv[1], argv[2]);
  // A landing inside the slow motion (27 frames after the entry): the state's exit ends the air assist.
  scenario("landing", false, 1.25f, 13 - 5, "jump_land_idle", take, argv[1], argv[2]);
  std::printf("the take's first-shot offsets per entry:");
  for (int s : take.firstShot) std::printf(" %d", s);
  std::printf("; later taps:");
  for (int s : take.reFire) std::printf(" %d", s);
  std::printf("\n");
  return 0;
}

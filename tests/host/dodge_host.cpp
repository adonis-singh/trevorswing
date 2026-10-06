// GTA host dodges through the whole traversal (msm2host::makePorted) over half-space worlds: B in the air takes
// TM +0xe0 TransitionJump 0x1105420 (HostDodge), near a wall the AirDodge's vf12 takes HeroStateDodgeToWall, and there
// A is TM +0x158 0x1108580 (HeroStateJumpDodge 0x21 off the wall) and B is TM +0xc8
// TransitionRoll 0x11048d0 (TransitionJump: an AirDodge away from the wall). Frames at 30 Hz from a fall seeded at the
// height below, moving 2 m/s forward (under TransitionTraversalDodge's 4 m/s).
//   dodge_air:       from 30 m: B 0.5 s in: AirDodge, its fall, the landing.
//   dodge_wall_jump: from 3 m with a wall 5 m ahead: B at once toward it, A in DodgeToWall: JumpDodge 0x21 away
//                    from the wall, landing in HeroStateJumpDodgeLand.
//   dodge_wall_roll: from 30 m with the wall, B 0.5 s in, B in DodgeToWall: an AirDodge away from the wall.
//   dodge_ground_wall: from 1.5 m with a wall 3 m ahead: B with the stick toward it in JumpLandIdle: TM +0xd8
//                    0x1105280 over the dodge button's wall probes (targeting block +0x14b60): DodgeToWall.
//   dodge_ground_wall_roll: dodge_ground_wall with B in DodgeToWall: TM +0xc8 on the ground, HeroStateRoll away
//                    from the wall, B 22 frames in (dev/air_dodge: JumpLandIdle 904, DodgeToWall 907 30.40 s, B again
//                    at 31.12 s, Roll 925 31.19 s).
//   dodge_ground_roll: from 1.5 m, no wall: B with the stick neutral in JumpLandIdle: HeroStateRoll (type 1) along
//                    the hero's facing, at least 1 m.
//   dodge_ground_roll_dir: the same with the stick forward: HeroStateRoll along the stick.
// Checked: the states in order, no host query throws, the JumpDodge and the second AirDodge moving at least 1 m off the
// wall.
// Usage: dodge_host <high_swings.tst> <data/anim/graph>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include "planes_world.h"
#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "webropes.h"
#include "msm2/web_look.h"
#include "msm2/assets.h"

using namespace msm2host;
using planes::dot;
using planes::Plane;
using planes::Planes;

namespace {

const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 2, -4, 1}}};

[[noreturn]] void fail(const char* scenario, int frame, const std::string& msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg.c_str());
  std::abort();
}

// press: the frame B goes down in the air (-1 none). onWall: A (wall jump) or B (roll) in DodgeToWall from its frame
// wallAt, 0 nothing.
// onLand: B 2 frames into the first landing state with the stick forward (1) or neutral (2), 0 nothing.
void scenario(const char* name, float height, int press, const std::vector<Plane>& extra, uint32_t onWall, int onLand,
              const std::vector<std::string>& expect, const char* tuning, const char* graph, int wallAt = 6) {
  Planes world;
  for (const Plane& p : extra) world.planes.push_back(p);
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  // The web drawer's assets (Host::init): the knot list and end cone, and the World the ropes' rays hit.
  static const msm2::WebLook look = msm2::LoadWebLook(msm2::assets::Archives(std::string(std::getenv("HOME")) + "/Games/MSM2"));
  traversal->webs().assets(look, world);
  Seed seed{{0, kPedOrigin + height, 0}, {0, 0, 2}, {0, 0, 1}, kCamera, 0.0f, 0.0f, {}};
  traversal->enter(seed, world);
  Observed observed{seed.pos, seed.vel};
  std::string sequence, last;
  std::vector<std::string> states;
  int end = -1, enteredAt = -1;
  // The state after DodgeToWall: where it starts, how far it gets along the wall's normal.
  Vec3 leftAt{};
  bool left = false;
  float offWall = 0.0f;
  // HeroStateRoll's travel: where it starts, its horizontal (x, z) displacement when it ends.
  Vec3 rollAt{}, rollMove{};
  // The AirDodge's web (Dodge_Air's HeroRopeAttachEvent / HeroRopeReleaseEvent): the frames a kind-7 rope is held
  // (live, not released) and the state it starts in.
  int ropeFirst = -1, ropeLast = -1;
  std::string ropeState;
  for (int f = 0; f < 600 && end < 0; ++f) {
    Pad pad;
    if (press >= 0 && f >= press && f < press + 4) pad.buttons = Pad::B;
    if (onLand && states.size() == 2 && last.rfind("jump_land", 0) == 0 && f - enteredAt >= 2 && f - enteredAt < 6)
      pad.buttons = Pad::B, pad.ly = onLand == 1 ? 1.0f : 0.0f;
    if (last == "dodge_to_wall" && f - enteredAt >= wallAt && f - enteredAt < wallAt + 4) pad.buttons = onWall;
    Output out{};
    try {
      out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, world);
    } catch (const std::exception& e) {
      fail(name, f, std::string("threw: ") + e.what() + ": " + sequence);
    }
    observed = {out.pos, out.vel};
    // The host draws the webs after the step (Host::webFrame): the manager update with hands at the hero.
    const WebRopes::Hand hand{out.pos, out.pos, out.pos, out.pos + Vec3{0, 0, 6}};
    const WebRopes::Hand hands[2] = {hand, hand};
    traversal->webs().update(hands, 1.0f / 30.0f);
    bool held = false;
    traversal->webs().forEachLive([&](const msm2::webline::Rope& r) { held |= r.kind == 7 && !(r.flags & 2); });
    if (held) {
      if (ropeFirst < 0) ropeFirst = f, ropeState = out.state;
      ropeLast = f;
    }
    if (last != out.state) {
      if (last == "dodge_to_wall") left = true, leftAt = out.pos;
      if (last == "roll") rollMove = {out.pos.x - rollAt.x, 0.0f, out.pos.z - rollAt.z};
      if (out.state == "roll") rollAt = out.pos;
      last = out.state;
      enteredAt = f;
      states.push_back(last);
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (left && states.size() >= 2 && states[states.size() - 2] == "dodge_to_wall")
      offWall = std::fmax(offWall, dot(world.planes.back().n, {out.pos.x - leftAt.x, out.pos.y - leftAt.y, out.pos.z - leftAt.z}));
    if (out.cancelled) fail(name, f, "cancelled: " + sequence);
    if (out.grounded) end = f;
  }
  if (states != expect) fail(name, end, "states " + sequence);
  const bool airDodge = std::find(states.begin(), states.end(), "air_dodge") != states.end();
  if (airDodge != (ropeFirst >= 0)) fail(name, end, "a kind-7 web exactly when an AirDodge runs");
  if (ropeFirst >= 0 && ropeState != "air_dodge") fail(name, ropeFirst, "the kind-7 web starts in " + ropeState);
  if (onWall && !(offWall > 1.0f)) fail(name, end, "the state after DodgeToWall does not move 1 m off the wall");
  std::printf("%s: %s", name, sequence.c_str());
  if (onWall) std::printf("; %.2f m off the wall in %s", offWall, states[3].c_str());
  if (ropeFirst >= 0) std::printf("; kind-7 web held frames %d-%d", ropeFirst, ropeLast);
  if (onLand == 2) {
    // The roll's clips (layer-0 classes the GTA plugin needs baked, anim/bake_classes.py).
    const auto& e = anim.heroDodgeConfig().groundEntry(1);
    std::printf("; DodgeGround AnimName %08x RecoveryAnimName %08x WaitForDodgeRecovery %u",
                msm2::state::NameRecordHash(e.animName), msm2::state::NameRecordHash(e.recoveryAnimName),
                e.waitForDodgeRecovery);
  }
  if (onLand == 2 || (onLand == 1 && extra.empty())) {
    // Neutral: the hero's facing (+z; Peter's DodgeGround NoInputGoesBackward is 0, no dodge hint); forward: the stick.
    const float along = rollMove.z;
    if (!(along > 1.0f && std::fabs(rollMove.x) < 0.25f * along))
      fail(name, end, "the roll moves (" + std::to_string(rollMove.x) + ", " + std::to_string(rollMove.z) + ")");
    std::printf("; the roll moves (%.2f, %.2f)", rollMove.x, rollMove.z);
  }
  std::printf("\n");
  std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: dodge_host <high_swings.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const std::vector<Plane> wall{{{0, 0, -1}, -5.0f}};
  scenario("dodge_air", 30.0f, 15, {}, 0, 0, {"fall", "air_dodge", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  scenario("dodge_wall_jump", 3.0f, 2, wall, Pad::A, 0,
           {"fall", "air_dodge", "dodge_to_wall", "jump_dodge", "jump_dodge_land", "idle"}, argv[1], argv[2]);
  scenario("dodge_wall_roll", 30.0f, 15, wall, Pad::B, 0,
           {"fall", "air_dodge", "dodge_to_wall", "air_dodge", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  scenario("dodge_ground_wall", 1.5f, -1, {{{0, 0, -1}, -3.0f}}, 0, 1, {"fall", "jump_land_idle", "dodge_to_wall", "fall", "jump_land_idle", "idle"},
           argv[1], argv[2]);
  scenario("dodge_ground_wall_roll", 1.5f, -1, {{{0, 0, -1}, -3.0f}}, Pad::B, 1, {"fall", "jump_land_idle", "dodge_to_wall", "roll", "idle"},
           argv[1], argv[2], 22);
  scenario("dodge_ground_roll", 1.5f, -1, {}, 0, 2, {"fall", "jump_land_idle", "roll", "idle"}, argv[1], argv[2]);
  scenario("dodge_ground_roll_dir", 1.5f, -1, {}, 0, 1, {"fall", "jump_land_idle", "roll", "idle"}, argv[1], argv[2]);
  return 0;
}

// GTA host dodges through the whole traversal (msm2host::makePorted) over half-space worlds: B in the air takes
// TM +0xe0 TransitionJump 0x1105420 (HostDodge), near a wall the AirDodge's vf12 takes HeroStateDodgeToWall, and there
// A is TM +0x158 0x1108580 (HeroStateJumpDodge 0x21 off the wall) and B is TM +0xc8
// TransitionRoll 0x11048d0 (TransitionJump: an AirDodge away from the wall). Frames at 30 Hz from a fall seeded at the
// height below, moving 2 m/s forward (under TransitionTraversalDodge's 4 m/s).
//   dodge_air:       from 30 m: B 0.5 s in: AirDodge, its fall, the landing.
//   dodge_wall_jump: from 3 m with a wall 5 m ahead: B at once toward it, A in DodgeToWall: JumpDodge 0x21 away
//                    from the wall, its fall, the landing.
//   dodge_wall_roll: from 30 m with the wall, B 0.5 s in, B in DodgeToWall: an AirDodge away from the wall.
//   dodge_ground_wall: from 1.5 m with a wall 3 m ahead: B with the stick toward it in JumpLandIdle: TM +0xd8
//                    0x1105280 over the dodge button's wall probes (targeting block +0x14b60): DodgeToWall.
// Checked: the states in order, no host query throws, the JumpDodge and the second AirDodge moving at least 1 m off the
// wall. The JumpDodge leaves for HeroStateFall 0.9 s in, before it lands (from 3 m), so these runs do not reach
// HeroStateJumpDodgeLand.
// Usage: dodge_host <high_swings.tst> <data/anim/graph>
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

// press: the frame B goes down in the air (-1 none). onWall: A (wall jump) or B (roll) in DodgeToWall, 0 nothing.
// onLand: B with the stick forward 2 frames into the first landing state.
void scenario(const char* name, float height, int press, const std::vector<Plane>& extra, uint32_t onWall, bool onLand,
              const std::vector<std::string>& expect, const char* tuning, const char* graph) {
  Planes world;
  for (const Plane& p : extra) world.planes.push_back(p);
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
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
  for (int f = 0; f < 600 && end < 0; ++f) {
    Pad pad;
    if (press >= 0 && f >= press && f < press + 4) pad.buttons = Pad::B;
    if (onLand && states.size() == 2 && last.rfind("jump_land", 0) == 0 && f - enteredAt >= 2 && f - enteredAt < 6)
      pad.buttons = Pad::B, pad.ly = 1.0f;
    if (last == "dodge_to_wall" && f - enteredAt >= 6 && f - enteredAt < 10) pad.buttons = onWall;
    Output out{};
    try {
      out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, world);
    } catch (const std::exception& e) {
      fail(name, f, std::string("threw: ") + e.what() + ": " + sequence);
    }
    observed = {out.pos, out.vel};
    if (last != out.state) {
      if (last == "dodge_to_wall") left = true, leftAt = out.pos;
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
  if (onWall && !(offWall > 1.0f)) fail(name, end, "the state after DodgeToWall does not move 1 m off the wall");
  std::printf("%s: %s", name, sequence.c_str());
  if (onWall) std::printf("; %.2f m off the wall in %s", offWall, states[3].c_str());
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
  scenario("dodge_air", 30.0f, 15, {}, 0, false, {"fall", "air_dodge", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  scenario("dodge_wall_jump", 3.0f, 2, wall, Pad::A, false,
           {"fall", "air_dodge", "dodge_to_wall", "jump_dodge", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  scenario("dodge_wall_roll", 30.0f, 15, wall, Pad::B, false,
           {"fall", "air_dodge", "dodge_to_wall", "air_dodge", "fall", "jump_land_idle", "idle"}, argv[1], argv[2]);
  scenario("dodge_ground_wall", 1.5f, -1, {{{0, 0, -1}, -3.0f}}, 0, true, {"fall", "jump_land_idle", "dodge_to_wall", "fall", "jump_land_idle", "idle"},
           argv[1], argv[2]);
  return 0;
}

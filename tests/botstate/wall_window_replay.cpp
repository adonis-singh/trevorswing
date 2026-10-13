// Replay of the webbed bot's wall window on the take data/recordings/dev/webopen-1 (hooks re/specs/gadgets/wall_window.spec with shot_target2 / 3): MSM2 webbing
// hunters, 125 updates of the reaction kinds 0 / 8 and 501 default seeds of the trajectory check.
// 1. WallWindowStep (the head of the behavior's update 0x4a84d0): on every recorded update that started no reaction (no react_pick answering 1 inside it: a start
//    sets the words up anew) the port, on the recorded words and the call's own dt (xmm1), leaves the recorded delay +0x3b4 and window +0x3b8, by bits.
// 2. ReactKindUpdate (0x4bfa40): on the recorded behavior, with the recorded answer of the pending reaction (react_pick's al), the port asks the wall check exactly
//    when the take calls 0x4b2810 inside that update (and takes its recorded answer). The later steps' answers are not recorded (0x4bd070, 0x4b6110, 0x4b2750,
//    0x4bc740's component, the hit react state): they answer no and are not checks.
// 3. TrajectoryDefaultSeed (0x62d5d0): on the component as recorded before the call, the port leaves the recorded seed (+0x684 .. +0x6a4: the flag, the
//    displacement, the velocity, the gravity) and the time test's flag +0x6c9, by bits. The mover's velocity and gravity are not recorded on their own: they are
//    taken from the recorded result, so the checks are the displacement (the look-ahead under gravity), the kept longer seed and the flags.
// Usage: botstate_wall_window_replay <recordings dir> [session; default dev/webopen-1]
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/wall_hit.h"
#include "msm2/wall_trajectory.h"
#include "recording.h"

using namespace msm2;

namespace {
bool Inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre->tid == outer.pre->tid && inner.pre > outer.pre && inner.pre < outer.post;  // the records are in the take's order
}
const ts::Call* Nested(const std::vector<ts::Call>& calls, const ts::Call& outer) {
  for (const ts::Call& c : calls)
    if (c.frame == outer.frame && Inside(c, outer)) return &c;
  return nullptr;
}
struct KindEnv final : botstate::ReactUpdateEnv {
  bool pending = false, wall = false;
  int asked = 0;
  alignas(8) uint8_t component[0x3b8] = {};
  KindEnv() {
    const double never = -1.0;
    std::memcpy(component + 0x3b0, &never, 8);
  }
  const uint8_t* HitReactState() override { return nullptr; }
  bool PendingReaction() override { return pending; }
  bool WallCheck() override { return ++asked, wall; }
  bool PlummetRescue() override { return false; }
  bool Step4b2eb0(float) override { return false; }
  bool SecondResult() override { return false; }
  bool Step4b2750() override { return false; }
  bool TimedStep(float, float, float, const Vec3*) override { return false; }
  const uint8_t* HitReactComponent() override { return component; }
  double Now() override { return 0.0; }
  const uint8_t* ActorComponent(uint32_t) override { return nullptr; }
  bool StampedReaction(uint32_t, const uint8_t*, float) override { return false; }
  bool HitReactDone(const uint8_t*) override { return false; }
  bool AfterHitReact() override { return false; }
  bool StateOver() override { return false; }
  void End(bool) override {}
};
struct SeedEnv final : botstate::DefaultSeedEnv {
  Vec3 velocity{};
  Vec3 MoverVelocity() override { return velocity; }
  bool FlungState(Vec3*, float*) override { return false; }
  bool KnockUpState(Vec3*, float*) override { return false; }
  bool ThirdState() override { return false; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"botstate_wall_window_replay"};
  const std::string name = argc > 2 ? argv[2] : "dev/webopen-1";
  const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name,
                                                {"react_graph_update", "react_update", "react_pick", "webbed_try", "traj_default"});
  const auto picks = rec.calls("react_pick"), tries = rec.calls("webbed_try");
  // 1. the countdown
  long steps = 0, started = 0, counting = 0;
  for (const auto& c : rec.calls("react_graph_update")) {
    const ts::Call* pick = Nested(picks, c);
    if (pick && (pick->post_regs().rax & 0xff)) {
      ++started;
      continue;
    }
    alignas(8) uint8_t b[0x500];
    std::memcpy(b, c.pre_dump("this").data(), sizeof b);
    const float dt = c.pre_regs().xmm_f(1);
    counting += ts::at<float>({b, sizeof b}, 0x3b8) > dt;
    botstate::WallWindowStep(b, dt);
    k.eq_bytes({b + 0x3b4, 8}, c.post_dump("this").subspan(0x3b4, 8), "the delay and the window after the update's head", c.frame);
    ++steps;
  }
  // 2. the kinds' update
  long updates = 0, withCheck = 0, pendings = 0, sticks = 0;
  for (const auto& c : rec.calls("react_update")) {
    const ts::Call* pick = Nested(picks, c);
    const ts::Call* wall = Nested(tries, c);
    if (!pick) {
      std::fprintf(stderr, "%s frame %llu: no react_pick inside the update\n", name.c_str(), (unsigned long long)c.frame);
      k.eq_u32(0, 1, "the update asks the pending reaction", c.frame);
      continue;
    }
    KindEnv env;
    env.pending = (pick->post_regs().rax & 0xff) != 0;
    env.wall = wall && (wall->post_regs().rax & 0xff) != 0;
    alignas(8) uint8_t b[0x500];
    std::memcpy(b, c.pre_dump("this").data(), sizeof b);
    botstate::ReactKindUpdate(b, env);
    k.eq_u32(uint32_t(env.asked), wall ? 1u : 0u, "the wall check asked", c.frame);
    k.eq_u32(uint32_t(env.pending), wall ? 0u : 1u, "no wall check exactly in the update that starts a reaction", c.frame);
    ++updates, withCheck += wall != nullptr, pendings += env.pending, sticks += env.wall;
  }
  // 3. the default seed
  long seeds = 0, kept = 0;
  for (const auto& c : rec.calls("traj_default")) {
    alignas(8) uint8_t comp[0x748], mover[0x720] = {};
    std::memcpy(comp, c.pre_dump("comp").data(), sizeof comp);
    const auto want = c.post_dump("comp");
    SeedEnv env;
    env.velocity = ts::at<Vec3>(want, 0x694);
    mover[0x716] = 1;
    std::memcpy(mover + 0x61c, want.data() + 0x6a0, 4);
    kept += comp[0x684] != 0;
    botstate::TrajectoryDefaultSeed(comp, mover, env);
    k.eq_bytes({comp + 0x684, 0x20}, want.subspan(0x684, 0x20), "the seed (+0x684 .. +0x6a4)", c.frame);
    k.eq_u32(comp[0x6c9], want[0x6c9], "the time test's flag", c.frame);
    k.eq_bytes({comp, 0x684}, want.first(0x684), "the component before the seed's words", c.frame);
    ++seeds;
  }
  std::fprintf(stderr, "%s: %ld countdowns replayed (%ld with the window above the dt; %ld updates that started a reaction left out), %ld kind updates (%ld with the wall check, %ld of them a "
                       "stick; %ld started a reaction), %ld default seeds (%ld on a seeded component)\n",
               name.c_str(), steps, counting, started, updates, withCheck, sticks, pendings, seeds, kept);
  if (!steps || !updates || !seeds) return std::fprintf(stderr, "the take lacks the calls\n"), 1;
  return k.report();
}

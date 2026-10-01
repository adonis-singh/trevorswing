// HeroTraversalTracker fall speed update 0xf34660 (port/tracker/fall_speed.cpp). The tracker is not hooked;
// its terminal speed +0x154 is recorded through every 0xf2fd50 read (air motion vf60 and Jump OnEnter). For
// each frame with a read whose previous frame also has one, the update is replayed from the previous value
// and must reproduce the recorded value. The tracker runs after the mover at the end of a frame: its velocity
// and dt are MoverStandard's (GetVelocity and +0x44c) as the next frame's vf41 pre dump holds them. The tracker's ability overrides (+0x148..+0x150, +0x1a0..+0x1ac, +0x76d) are
// left unset; HeroTraversalConfig +0x68..+0x77 from the extracted config (27, 55, 100, 10).
#include <algorithm>
#include <cstring>

#include "../state/tree.h"
#include "msm2/state.h"
#include "msm2/tracker_fall.h"

using namespace msm2;
using msm2::state::MoverStandard;
using msm2::state::MoverVelocity;

namespace {

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr tracker::FallSpeedConfig kCfg{27.0f, 55.0f, 100.0f, 10.0f};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"tracker_fall_speed"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"tracker_fall_speed"};
    st::Tree tree(rec, {"JumpLocal_vf41", "fn_f2fd50"});
    std::map<uint64_t, float> terminal;  // frame -> value read
    for (const st::Node* k : tree.calls("fn_f2fd50")) {
      float v = k->post_regs().xmm_f(0);
      auto [it, fresh] = terminal.emplace(k->frame, v);
      if (!fresh) chk.eq_u32(U(v), U(it->second), "reads within a frame agree", k->frame);
    }
    std::map<uint64_t, const st::Node*> motion;  // frame -> first vf41
    for (const st::Node* c : tree.calls("JumpLocal_vf41")) motion.emplace(c->frame, c);
    int checked = 0, grown = 0;
    for (auto& [frame, value] : terminal) {
      auto prev = terminal.find(frame - 1);
      auto m = motion.find(frame);
      if (prev == terminal.end() || m == motion.end()) continue;
      MoverStandard mover{};
      auto md = m->second->pre_dump("mover");
      std::memcpy(&mover, md.data(), std::min(md.size(), sizeof mover));
      float vy = MoverVelocity(mover, false).y;
      float dt = mover.dt;
      tracker::FallSpeed t;
      t.terminal = prev->second;
      tracker::FallSpeedUpdate(t, kCfg, vy, dt);
      chk.eq_u32(U(t.terminal), U(value), "terminal speed +0x154", frame);
      checked++;
      grown += value != 55.0f;
    }
    std::printf("%s: %zu frames read, %d replayed (%d above 55)\n", st::session_name(dir).c_str(), terminal.size(),
                checked, grown);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

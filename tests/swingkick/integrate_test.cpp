// Swing kick integrator 0x125aa10 (HeroStateMeleeTweakSync): from the recorded state before each call and dt
// (xmm2), the returned displacement and the state after (velocity +0x580..+0x588; the rest unchanged).
#include <cstdio>
#include <cstring>

#include "../state/tree.h"
#include "msm2/abilities_swing_kick.h"
#include "recording.h"

using namespace msm2::swingkick;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"swingkick_integrate"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, {"tws_integrate"});
    if (!rec.hook_by_name("tws_integrate")) {
      std::printf("%s: no swing kick hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    ts::Checker chk{"swingkick_integrate " + st::session_name(dir)};
    for (auto& c : rec.calls("tws_integrate")) {
      TweakSync s;
      std::memcpy(&s, c.pre_dump("this").data(), sizeof s);
      const msm2::Vec3 out = Integrate(s, c.pre_regs().xmm_f(2));
      chk.eq_bytes({(const uint8_t*)&out, 12}, c.post_dump("out"), "displacement", c.frame);
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c.post_dump("this"), "state", c.frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

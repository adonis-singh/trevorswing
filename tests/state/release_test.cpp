// Differential test of Swing_ComputeRelease 0x1338830: every recorded call is replayed from its pre-state;
// the release velocity, both gravities and the whole driver object after the call must match bit for bit.
#include "release_inputs.h"

using namespace msm2::state;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_release"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_release"};
    st::Tree tree(rec, {"Swing_ComputeRelease"});
    for (const st::Node* c : tree.calls("Swing_ComputeRelease")) {
      st::ReleaseInputs in(*c);
      SwingLocal s = in.drv;
      if (in.gravitySource == in.gravitySource)
        chk.eq_f32(in.w.heroGravity, in.gravitySource, "hero gravity source", c->frame);
      Release out = ComputeRelease(s, in.tun, in.trk, in.w, in.autoRelease, in.lineBroken, in.requested);

      auto place = [&](uint64_t p, const void* v, size_t n) {
        if (p >= in.drvAddr && p + n <= in.drvAddr + sizeof(SwingLocal))
          std::memcpy((uint8_t*)&s + (p - in.drvAddr), v, n);
      };
      place(c->dump_addr(1, "vel"), &out.vel, 12);
      place(c->dump_addr(1, "grav"), &out.gravity, 4);
      place(c->dump_addr(1, "jgrav"), &out.jumpGravity, 4);

      auto vel = c->post_dump("vel");
      chk.eq_f32(out.vel.x, st::load<float>(vel, 0), "vel.x", c->frame);
      chk.eq_f32(out.vel.y, st::load<float>(vel, 4), "vel.y", c->frame);
      chk.eq_f32(out.vel.z, st::load<float>(vel, 8), "vel.z", c->frame);
      chk.eq_f32(out.gravity, st::load<float>(c->post_dump("grav")), "gravity", c->frame);
      chk.eq_f32(out.jumpGravity, st::load<float>(c->post_dump("jgrav")), "jump gravity", c->frame);
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c->post_dump("drv"), "driver post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

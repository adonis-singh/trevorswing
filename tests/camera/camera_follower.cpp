// FollowModifierFollower vf 0x50 0x9aa660 up to its FollowModifierTargetFacing call
// (FollowModifierFollower_Prepare). Game queries come from the fol_* mid hooks and the game time from the
// enclosing mover_mods call. When the original calls TargetFacing (mod_tfacing nested), the modifier's base
// part (0..0x2c8) and the context are compared with the TargetFacing pre dumps and the Follower part with the
// Follower post dump; otherwise modifier and context are compared with the Follower post dumps.
#include <cstdio>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"follower"}, total_ctx{"follower_ctx"}, total_step{"follower_step"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("fol_tgt")) {
      std::printf("  no Follower hooks in this session\n");
      rc = 1;
      continue;
    }
    auto fol = rec.calls("mod_follower"), st = rec.calls("fol_state"), vel = rec.calls("fol_vel"),
         up = rec.calls("fol_up"), tgt = rec.calls("fol_tgt"), cmp = rec.calls("fol_cmp_on"),
         tf = rec.calls("mod_tfacing");
    auto n_fol = camtest::nested(rec, fol), n_st = camtest::nested(rec, st), n_vel = camtest::nested(rec, vel),
         n_up = camtest::nested(rec, up), n_tgt = camtest::nested(rec, tgt), n_cmp = camtest::nested(rec, cmp),
         n_tf = camtest::nested(rec, tf);
    ts::Checker chk{"follower"}, cctx{"follower_ctx"}, cstep{"follower_step"};
    for (auto& mm : rec.calls("mover_mods")) {
      const ts::Call* c = n_fol.inside(rec, mm);
      if (!c) continue;
      auto m = camtest::load<FollowModFollower>(c->pre_dump("mod"));
      auto ctx = camtest::load<FollowModCtx>(c->pre_dump("ctx"));
      bool last = (c->pre_regs().r8 & 0xff) != 0;
      FollowerGame g{};
      g.time = ts::at<double>(mm.pre_dump("t"), 0);
      g.state = n_st.inside(rec, *c)->pre_regs().rax & 0xff;
      g.cmp_on = n_cmp.inside(rec, *c) != nullptr;
      if (const ts::Call* v = n_vel.inside(rec, *c)) g.vel = camtest::load<Vec3>(v->pre_dump("vel"));
      if (const ts::Call* u = n_up.inside(rec, *c)) g.up = camtest::load<Vec3>(u->pre_dump("up"));
      if (const ts::Call* t = n_tgt.inside(rec, *c)) {
        g.cam = camtest::load<Mat4>(t->pre_dump("m"));
        std::memcpy(g.tgt, t->pre_dump("tgt").data(), sizeof(g.tgt));
      }
      FollowerStep step = FollowModifierFollower_Prepare(m, ctx, last, g);
      auto want = camtest::load<FollowModFollower>(c->post_dump("mod"));
      auto want_ctx = camtest::load<FollowModCtx>(c->post_dump("ctx"));
      const ts::Call* t = n_tf.inside(rec, *c);
      cstep.checked++;
      if ((step == FollowerStep::TargetFacing) != (t != nullptr)) {
        if (cstep.failed < 20)
          std::printf("  follower_step frame %llu: got %d want %d\n", (unsigned long long)c->frame, (int)step,
                      t != nullptr);
        cstep.failed++;
        continue;
      }
      if (t) {
        std::memcpy(&want, t->pre_dump("mod").data(), sizeof(FollowModTF));
        want_ctx = camtest::load<FollowModCtx>(t->pre_dump("ctx"));
      }
      camtest::eq_words(chk, m, want, "mod", c->frame);
      camtest::eq_words(cctx, ctx, want_ctx, "ctx", c->frame);
    }
    chk.report();
    cctx.report();
    cstep.report();
    for (auto [tot, one] : {std::pair{&total, &chk}, {&total_ctx, &cctx}, {&total_step, &cstep}}) {
      tot->checked += one->checked;
      tot->failed += one->failed;
      if (one->failed) rc = 1;
    }
  }
  std::printf("== total\n");
  total.report();
  total_ctx.report();
  total_step.report();
  return rc;
}

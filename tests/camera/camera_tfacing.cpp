// FollowModifierTargetFacing vf 0x50 0x9ad3c0 (mod_tfacing, called by the Follower and TargetSettle) and
// FollowModifierTargetSettle vf 0x50 0x9b0430 (mod_tsettle): recorded pre modifier and context in, modifier,
// context and result compared bit for bit. A Follower's fields past the TargetFacing base (0x2c8) are taken
// from the Follower's post dump (TargetFacing only writes constants there, in vf 0x98).
#include <cstdio>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

constexpr uint64_t kVtFollower = 0x5381040, kVtSettle = 0x5380e18, kVtTF = 0x5380c48;

struct Inputs {
  const ts::Recording& rec;
  camtest::Enclosing mods;
  camtest::Nested gls, q, vel, t8;

  double time(const ts::Call& c) const { return ts::at<double>(mods.of(rec, c)->pre_dump("t"), 0); }
  TargetFacingGame tf(const ts::Call& c) const {
    TargetFacingGame g{};
    g.time = time(c);
    g.frame = ts::at<uint32_t>(mods.of(rec, c)->pre_dump("clk"), 0);
    g.loading = (gls.inside(rec, c)->pre_regs().rax & 0xff) != 0;
    if (const ts::Call* k = q.inside(rec, c)) g.cam_q = camtest::load<Quat>(k->pre_dump("q"));
    camtest::tf_type_inputs(rec, c, t8, g);
    return g;
  }
};

void check_result(ts::Checker& chk, bool got, const ts::Call& c) {
  bool want = (c.post_regs().rax & 0xff) != 0;
  chk.checked++;
  if (got == want) return;
  if (chk.failed < 20)
    std::printf("  %s frame %llu: result got %d want %d\n", chk.name.c_str(), (unsigned long long)c.frame, got, want);
  chk.failed++;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"tfacing"}, total_s{"tsettle"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("set_vel")) {
      std::printf("  no TargetFacing input hooks in this session\n");
      rc = 1;
      continue;
    }
    auto mm = rec.calls("mover_mods"), gls = rec.calls("tf_gls"), q = rec.calls("tft_q"), vel = rec.calls("set_vel"),
         fol = rec.calls("mod_follower"), t8 = camtest::calls_if(rec, "tf8_pos");
    Inputs in{rec, camtest::enclosing(rec, mm), camtest::nested(rec, gls), camtest::nested(rec, q),
              camtest::nested(rec, vel), camtest::nested(rec, t8)};
    auto n_fol = camtest::enclosing(rec, fol);
    ts::Checker chk{"tfacing"}, cs{"tsettle"};
    for (auto& c : rec.calls("mod_tfacing")) {
      auto pre = c.pre_dump("mod");
      uint64_t vt = ts::at<uint64_t>(pre, 0) - rec.image_base;
      auto ctx = camtest::load<FollowModCtx>(c.pre_dump("ctx"));
      auto want_ctx = camtest::load<FollowModCtx>(c.post_dump("ctx"));
      TargetFacingGame g = in.tf(c);
      bool got;
      if (vt == kVtFollower) {
        const ts::Call* f = n_fol.of(rec, c);
        auto m = camtest::load<FollowModFollower>(f->post_dump("mod"));
        std::memcpy(&m, pre.data(), sizeof(FollowModTF));
        got = FollowModifierTargetFacing_Update(m.tf, FollowModKind::Follower, ctx, g);
        camtest::eq_words(chk, m, camtest::load<FollowModFollower>(f->post_dump("mod")), "follower", c.frame);
      } else if (vt == kVtSettle) {
        auto m = camtest::load<FollowModSettle>(pre);
        got = FollowModifierTargetFacing_Update(m.tf, FollowModKind::TargetSettle, ctx, g);
        camtest::eq_words(chk, m, camtest::load<FollowModSettle>(c.post_dump("mod")), "settle", c.frame);
      } else if (vt == kVtTF) {
        auto m = camtest::load<FollowModTF>(pre.first(sizeof(FollowModTF)));
        got = FollowModifierTargetFacing_Update(m, FollowModKind::TargetFacing, ctx, g);
        camtest::eq_words(chk, m, camtest::load<FollowModTF>(c.post_dump("mod").first(sizeof(FollowModTF))), "tfacing", c.frame);
      } else {
        std::fprintf(stderr, "frame %llu: TargetFacing on vtable %llx\n", (unsigned long long)c.frame,
                     (unsigned long long)vt);
        return 1;
      }
      camtest::eq_words(chk, ctx, want_ctx, "ctx", c.frame);
      check_result(chk, got, c);
    }
    auto tf_calls = rec.calls("mod_tfacing");
    auto n_tf = camtest::nested(rec, tf_calls);
    for (auto& c : rec.calls("mod_tsettle")) {
      auto m = camtest::load<FollowModSettle>(c.pre_dump("mod"));
      auto ctx = camtest::load<FollowModCtx>(c.pre_dump("ctx"));
      TargetSettleGame g{};
      g.time = in.time(c);
      if (const ts::Call* v = in.vel.inside(rec, c)) g.vel = camtest::load<Vec3>(v->pre_dump("vel"));
      if (const ts::Call* t = n_tf.inside(rec, c)) g.tf = in.tf(*t);
      bool got = FollowModifierTargetSettle_Update(m, ctx, (c.pre_regs().r8 & 0xff) != 0, g);
      camtest::eq_words(cs, m, camtest::load<FollowModSettle>(c.post_dump("mod")), "mod", c.frame);
      camtest::eq_words(cs, ctx, camtest::load<FollowModCtx>(c.post_dump("ctx")), "ctx", c.frame);
      check_result(cs, got, c);
    }
    chk.report();
    if (cs.checked)
      cs.report();
    else
      std::printf("tsettle: no calls in this session\n");
    for (auto [tot, one] : {std::pair{&total, &chk}, {&total_s, &cs}}) {
      tot->checked += one->checked;
      tot->failed += one->failed;
      if (one->failed) rc = 1;
    }
  }
  std::printf("== total\n");
  total.report();
  total_s.report();
  return rc;
}

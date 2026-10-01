// FollowModifier driver vf 0xe8 0x999ae0 (FollowCameraMover_Modifiers) with the modifiers replayed from their
// recorded calls (mod_follower / mod_tsettle / plain mod_tfacing nested in the driver call): the context each modifier receives is
// compared with its recorded pre context (mods_ctx), then the recorded post context and result are handed back.
// Mover after the call compared bit for bit (mover_mods).
#include <algorithm>
#include <cstdio>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

constexpr uint64_t kVtTF = 0x5380c48;  // plain FollowModifierTargetFacing, run directly by the driver

// Bytes of the context not written by the driver: the camera object pointer and the three stack bytes
// copied after each view's flags byte.
bool ctx_eq(ts::Checker& chk, FollowModCtx got, FollowModCtx want, uint64_t frame) {
  got.camobj = want.camobj;
  uint8_t* g = reinterpret_cast<uint8_t*>(&got);
  const uint8_t* w = reinterpret_cast<const uint8_t*>(&want);
  for (size_t o : {0x69, 0x6a, 0x6b, 0xcd, 0xce, 0xcf}) g[o] = w[o];
  return camtest::eq_words(chk, got, want, "ctx", frame);
}

struct RecordedMod : FollowModifier {
  const ts::Call* call;
  ts::Checker* chk;
  RecordedMod(const ts::Call* c, ts::Checker* k) : call(c), chk(k) {}
  bool Update(FollowModCtx& ctx, bool last) override {
    ctx_eq(*chk, ctx, camtest::load<FollowModCtx>(call->pre_dump("ctx")), call->frame);
    if (last != ((call->pre_regs().r8 & 0xff) != 0)) {
      std::fprintf(stderr, "frame %llu: last flag differs\n", (unsigned long long)call->frame);
      std::exit(1);
    }
    ctx = camtest::load<FollowModCtx>(call->post_dump("ctx"));
    return (call->post_regs().rax & 0xff) != 0;
  }
  float FadeTime() const override { return ts::at<float>(call->pre_dump("mod"), 0x168); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"mover_mods"}, total_ctx{"mods_ctx"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mod_follower")) {
      std::printf("  no FollowModifier hooks in this session\n");
      rc = 1;
      continue;
    }
    auto fol = rec.calls("mod_follower"), set = rec.calls("mod_tsettle"), bq = rec.calls("mover_basis_q"),
         piv = rec.calls("mover_pivot");
    std::vector<ts::Call> tfp;
    for (auto& c : rec.calls("mod_tfacing"))
      if (ts::at<uint64_t>(c.pre_dump("mod"), 0) - rec.image_base == kVtTF) tfp.push_back(c);
    std::vector<std::pair<size_t, const ts::Call*>> mods;
    for (auto* v : {&fol, &set, &tfp})
      for (auto& c : *v) mods.push_back({camtest::pre_index(rec, c), &c});
    std::sort(mods.begin(), mods.end());
    auto n_bq = camtest::nested(rec, bq), n_piv = camtest::nested(rec, piv);
    ts::Checker chk{"mover_mods"}, cctx{"mods_ctx"};
    for (auto& c : camtest::follow_mover_calls(rec, "mover_mods")) {
      size_t a = camtest::pre_index(rec, c), b = camtest::post_index(rec, c);
      std::vector<RecordedMod> rm;
      for (auto& [i, m] : mods)
        if (i > a && i < b) rm.emplace_back(m, &cctx);
      std::vector<FollowModifier*> ptrs;
      for (auto& m : rm) ptrs.push_back(&m);
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto want = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      FollowModsGame g{};
      g.frame = ts::at<uint32_t>(c.pre_dump("fc"), 0);
      g.pivot = camtest::load<Vec3>(n_piv.inside(rec, c)->post_dump("p"));
      if (const ts::Call* q = n_bq.inside(rec, c)) g.basis_q = camtest::load<Quat>(q->pre_dump("q"));
      else if (!rm.empty() && mv.basis_frame != g.frame) {
        std::fprintf(stderr, "frame %llu: basis update without a recorded quaternion\n", (unsigned long long)c.frame);
        return 1;
      }
      const ts::Regs& r = c.pre_regs();
      FollowCameraMover_Modifiers(mv, r.xmm_f(2), r.xmm_f(3), ts::at<float>(c.pre_dump("dt"), 0), g, ptrs.data(),
                                  (int)ptrs.size());
      camtest::eq_words(chk, mv, want, "mv", c.frame);
    }
    chk.report();
    cctx.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    total_ctx.checked += cctx.checked;
    total_ctx.failed += cctx.failed;
    if (chk.failed || cctx.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  total_ctx.report();
  return rc;
}

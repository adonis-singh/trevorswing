// FollowCameraMover step vf 0x78 0x3345550 (mover_step) end to end: stick config refresh, stick speed, the
// ported FollowModifiers (Follower, TargetSettle) run on their recorded pre state with their game queries from
// the mid hooks, turn speed, integration and the rotation. Mover, each modifier and the rotation (mover_rot_out
// inside the step) compared bit for bit.
#include <cstdio>
#include <memory>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

constexpr uint64_t kVtFollower = 0x5381040, kVtSettle = 0x5380e18;

struct Hooks {
  const ts::Recording& rec;
  camtest::Nested st, vel, up, tgt, cmp, tf, gls, q, svel;
  Hooks(const ts::Recording& r)
      : rec(r),
        st(camtest::nested(r, r.calls("fol_state"))),
        vel(camtest::nested(r, r.calls("fol_vel"))),
        up(camtest::nested(r, r.calls("fol_up"))),
        tgt(camtest::nested(r, r.calls("fol_tgt"))),
        cmp(camtest::nested(r, r.calls("fol_cmp_on"))),
        tf(camtest::nested(r, r.calls("mod_tfacing"))),
        gls(camtest::nested(r, r.calls("tf_gls"))),
        q(camtest::nested(r, r.calls("tft_q"))),
        svel(camtest::nested(r, r.calls("set_vel"))) {}

  TargetFacingGame tf_game(const ts::Call* c, double t, uint32_t clk) const {
    TargetFacingGame g{};
    g.time = t;
    g.frame = clk;
    if (!c) return g;
    g.loading = (gls.inside(rec, *c)->pre_regs().rax & 0xff) != 0;
    if (const ts::Call* k = q.inside(rec, *c)) g.cam_q = camtest::load<Quat>(k->pre_dump("q"));
    return g;
  }
};

struct PortFollower : FollowModifier {
  FollowModFollower m;
  FollowerGame g{};
  TargetFacingGame tg{};
  bool Update(FollowModCtx& ctx, bool last) override {
    if (FollowModifierFollower_Prepare(m, ctx, last, g) == FollowerStep::Inactive) return false;
    FollowModifierTargetFacing_Update(m.tf, FollowModKind::Follower, ctx, tg);
    return true;
  }
  float FadeTime() const override { return m.tf.fade_time; }
};

struct PortSettle : FollowModifier {
  FollowModSettle m;
  TargetSettleGame g{};
  bool Update(FollowModCtx& ctx, bool last) override { return FollowModifierTargetSettle_Update(m, ctx, last, g); }
  float FadeTime() const override { return m.tf.fade_time; }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  camtest::CurveDb db(std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig");
  ts::Checker total{"mover_step"}, total_m{"step_mods"}, total_r{"step_rot"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("set_vel")) {
      std::printf("  no modifier input hooks in this session\n");
      rc = 1;
      continue;
    }
    Hooks h(rec);
    auto fol = rec.calls("mod_follower"), set = rec.calls("mod_tsettle");
    std::vector<std::pair<size_t, const ts::Call*>> mods;
    for (auto* v : {&fol, &set})
      for (auto& c : *v) mods.push_back({camtest::pre_index(rec, c), &c});
    std::sort(mods.begin(), mods.end());
    auto n_mm = camtest::nested(rec, rec.calls("mover_mods")), n_src = camtest::nested(rec, rec.calls("mover_cfg_src")),
         n_bq = camtest::nested(rec, rec.calls("mover_basis_q")), n_piv = camtest::nested(rec, rec.calls("mover_pivot")),
         n_gyro = camtest::nested(rec, camtest::calls_if(rec, "mover_gyro")),
         n_lim = camtest::nested(rec, rec.calls("mover_limiter")), n_rot = camtest::nested(rec, rec.calls("mover_rot_out"));
    ts::Checker chk{"mover_step"}, cm{"step_mods"}, cr{"step_rot"};
    for (auto& c : rec.calls("mover_step")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      const ts::Regs& r = c.pre_regs();
      float dt = r.xmm_f(2), fov = r.xmm_f(3);
      MoverStepGame g{};
      g.cfg = camtest::load<CameraStickConfig>(n_src.inside(rec, c)->pre_dump("cfg"));
      auto src = camtest::load<CameraStickConfig>(c.pre_dump("cfg"));
      g.src_cfg = mv.src_cfg ? &src : nullptr;
      g.curves = CameraStickCurves{db.find(mv.stick_cfg.HorizontalSpeedCurve), db.find(mv.stick_cfg.VerticalSpeedCurve),
                                   db.find(mv.stick_cfg.DiagonalSpeedCurve)};
      if (const ts::Call* lim = n_lim.inside(rec, c); lim && lim->pre_regs().rax) {
        std::fprintf(stderr, "frame %llu: rotation limiter present\n", (unsigned long long)c.frame);
        return 1;
      }
      g.gyro_setting = n_gyro.inside(rec, c) != nullptr;
      const ts::Call* mm = n_mm.inside(rec, c);
      double t = ts::at<double>(mm->pre_dump("t"), 0);
      uint32_t clk = ts::at<uint32_t>(mm->pre_dump("clk"), 0);
      g.mods.frame = ts::at<uint32_t>(mm->pre_dump("fc"), 0);
      g.mods.pivot = camtest::load<Vec3>(n_piv.inside(rec, *mm)->post_dump("p"));
      if (const ts::Call* bq = n_bq.inside(rec, *mm)) g.mods.basis_q = camtest::load<Quat>(bq->pre_dump("q"));
      size_t a = camtest::pre_index(rec, *mm), b = camtest::post_index(rec, *mm);
      std::vector<std::unique_ptr<FollowModifier>> own;
      std::vector<FollowModifier*> ptrs;
      std::vector<const ts::Call*> calls;
      for (auto& [i, mc] : mods) {
        if (i <= a || i >= b) continue;
        auto pre = mc->pre_dump("mod");
        uint64_t vt = ts::at<uint64_t>(pre, 0) - 0x140000000ull;
        const ts::Call* tfc = h.tf.inside(rec, *mc);
        if (vt == kVtFollower) {
          auto p = std::make_unique<PortFollower>();
          p->m = camtest::load<FollowModFollower>(pre);
          p->g.time = t;
          p->g.state = h.st.inside(rec, *mc)->pre_regs().rax & 0xff;
          p->g.cmp_on = h.cmp.inside(rec, *mc) != nullptr;
          if (const ts::Call* v = h.vel.inside(rec, *mc)) p->g.vel = camtest::load<Vec3>(v->pre_dump("vel"));
          if (const ts::Call* u = h.up.inside(rec, *mc)) p->g.up = camtest::load<Vec3>(u->pre_dump("up"));
          if (const ts::Call* tg = h.tgt.inside(rec, *mc)) {
            p->g.cam = camtest::load<Mat4>(tg->pre_dump("m"));
            std::memcpy(p->g.tgt, tg->pre_dump("tgt").data(), sizeof(p->g.tgt));
          }
          p->tg = h.tf_game(tfc, t, clk);
          ptrs.push_back(p.get());
          own.push_back(std::move(p));
        } else if (vt == kVtSettle) {
          auto p = std::make_unique<PortSettle>();
          p->m = camtest::load<FollowModSettle>(pre);
          p->g.time = t;
          if (const ts::Call* v = h.svel.inside(rec, *mc)) p->g.vel = camtest::load<Vec3>(v->pre_dump("vel"));
          p->g.tf = h.tf_game(tfc, t, clk);
          ptrs.push_back(p.get());
          own.push_back(std::move(p));
        } else {
          std::fprintf(stderr, "frame %llu: modifier vtable %llx\n", (unsigned long long)c.frame, (unsigned long long)vt);
          return 1;
        }
        calls.push_back(mc);
      }
      g.mod_list = ptrs.data();
      g.n_mods = (int)ptrs.size();
      g.mods.camobj = c.pre_regs().rdx;
      Mat3 rot = FollowCameraMover_Step(mv, dt, fov, g);
      camtest::eq_words(chk, mv, camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      for (size_t i = 0; i < calls.size(); i++) {
        if (auto* f = dynamic_cast<PortFollower*>(ptrs[i]))
          camtest::eq_words(cm, f->m, camtest::load<FollowModFollower>(calls[i]->post_dump("mod")), "follower", c.frame);
        else
          camtest::eq_words(cm, static_cast<PortSettle*>(ptrs[i])->m,
                            camtest::load<FollowModSettle>(calls[i]->post_dump("mod")), "settle", c.frame);
      }
      camtest::eq_words(cr, rot, camtest::load<Mat3>(n_rot.inside(rec, c)->pre_dump("rot")), "rot", c.frame);
    }
    chk.report();
    cm.report();
    cr.report();
    for (auto [tot, one] : {std::pair{&total, &chk}, {&total_m, &cm}, {&total_r, &cr}}) {
      tot->checked += one->checked;
      tot->failed += one->failed;
      if (one->failed) rc = 1;
    }
  }
  std::printf("== total\n");
  total.report();
  total_m.report();
  total_r.report();
  return rc;
}

// Game inputs of the FollowCameraMover chain rebuilt from the mid hooks nested in a recorded call: stick input
// (mover_input), position chain (mover_pos) with the collision query results, and the mover step
// (mover_step) with the ported Follower / TargetSettle modifiers on their recorded pre state.
#pragma once
#include <algorithm>
#include <memory>

#include "camera_common.h"

namespace camtest {

using namespace msm2;
using namespace msm2::camera;

struct Hook {
  std::vector<ts::Call> calls;
  Nested n;
  Hook(const ts::Recording& rec, const char* name) : calls(calls_if(rec, name)), n(nested(rec, calls)) {}
  const ts::Call* in(const ts::Recording& rec, const ts::Call& outer) const { return n.inside(rec, outer); }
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

struct MoverInputs {
  static constexpr uint64_t kVtFollower = 0x5381040, kVtSettle = 0x5380e18;

  const ts::Recording& rec;
  CurveDb db;
  Hook gate{rec, "mover_gate"}, ax{rec, "mover_act_x"}, ay{rec, "mover_act_y"}, inv{rec, "mover_inv"};
  Hook pin{rec, "mover_pivot_in"}, coll{rec, "coll"}, cq{rec, "coll_query"}, spd{rec, "coll_spd"};
  Hook st{rec, "fol_state"}, vel{rec, "fol_vel"}, up{rec, "fol_up"}, tgt{rec, "fol_tgt"}, cmp{rec, "fol_cmp_on"};
  Hook tf{rec, "mod_tfacing"}, gls{rec, "tf_gls"}, tq{rec, "tft_q"}, svel{rec, "set_vel"};
  Hook mm{rec, "mover_mods"}, src{rec, "mover_cfg_src"}, bq{rec, "mover_basis_q"}, piv{rec, "mover_pivot"};
  Hook gyro{rec, "mover_gyro"}, lim{rec, "mover_limiter"};
  std::vector<ts::Call> fol = calls_if(rec, "mod_follower"), set = calls_if(rec, "mod_tsettle");
  std::vector<std::pair<size_t, const ts::Call*>> mods;

  CameraCollision comp{};
  CameraStickConfig src_cfg{};
  std::vector<std::unique_ptr<FollowModifier>> own;
  std::vector<FollowModifier*> ptrs;
  std::vector<const ts::Call*> mod_calls;

  MoverInputs(const ts::Recording& r, const std::string& curves) : rec(r), db(curves) {
    for (auto* v : {&fol, &set})
      for (auto& c : *v) mods.push_back({pre_index(rec, c), &c});
    std::sort(mods.begin(), mods.end());
  }

  // mover_input call (0x3345800).
  CameraStickInput stick(const ts::Call& c) const {
    CameraStickInput in;
    const ts::Call* g = gate.in(rec, c);
    in.device = g != nullptr;
    if (g) {
      in.gate = (g->pre_regs().rax & 0xff) != 0;
      in.act_x = ax.in(rec, c)->pre_regs().xmm_f(0);
      in.act_y = -ay.in(rec, c)->pre_regs().xmm_f(0);
      float x0 = in.gate ? in.act_x : 0.0f, y0 = in.gate ? -in.act_y : 0.0f;
      auto xy = inv.in(rec, c)->pre_dump("xy");
      in.invert_x = bits(ts::at<float>(xy, 0)) != bits(x0);
      in.invert_y = bits(ts::at<float>(xy, 4)) != bits(y0);
    }
    in.unclamped = ts::at<uint8_t>(c.pre_dump("g"), 0) != 0;
    in.snap = ts::at<uint8_t>(c.pre_dump("g"), 1) != 0;
    return in;
  }

  // mover_pos call (0x3343510); coll points at this->comp (loaded from the nested coll call) when present.
  MoverPosGame pos(const ts::Call& c) {
    MoverPosGame g{};
    g.look = load<Mat4>(c.pre_dump("m"));
    const ts::Call* p = pin.in(rec, c);
    g.target = load<Vec3>(p->pre_dump("tp"));
    g.cam = load<Mat4>(p->pre_dump("m"));
    const ts::Call* k = coll.in(rec, c);
    if (!k) return g;
    comp = load<CameraCollision>(k->pre_dump("comp"));
    g.coll = &comp;
    g.cg.gdt = ts::at<double>(k->pre_dump("gdt"), 0);
    const ts::Call* qc = cq.in(rec, *k);
    auto qpre = load<CameraCollision>(qc->pre_dump("comp"));
    g.cg.lim_a = qpre.lim_a;
    g.cg.lim_b = qpre.lim_b;
    g.cg.d1 = ts::at<float>(qc->post_dump("d1"), 0);
    g.cg.d2 = ts::at<float>(qc->post_dump("d2"), 0);
    if (const ts::Call* s = spd.in(rec, *k)) g.cg.speed = s->pre_regs().xmm_f(0);
    return g;
  }

  // mover_step call (0x3345550). The modifiers run by it are in ptrs / mod_calls afterwards.
  MoverStepGame step(const ts::Call& c, const FollowCameraMover& mv) {
    MoverStepGame g{};
    g.cfg = load<CameraStickConfig>(src.in(rec, c)->pre_dump("cfg"));
    src_cfg = load<CameraStickConfig>(c.pre_dump("cfg"));
    g.src_cfg = mv.src_cfg ? &src_cfg : nullptr;
    g.curves = CameraStickCurves{db.find(mv.stick_cfg.HorizontalSpeedCurve), db.find(mv.stick_cfg.VerticalSpeedCurve),
                                 db.find(mv.stick_cfg.DiagonalSpeedCurve)};
    if (const ts::Call* l = lim.in(rec, c); l && l->pre_regs().rax) {
      std::fprintf(stderr, "frame %llu: rotation limiter present\n", (unsigned long long)c.frame);
      std::exit(1);
    }
    g.gyro_setting = gyro.in(rec, c) != nullptr;
    const ts::Call* m = mm.in(rec, c);
    double t = ts::at<double>(m->pre_dump("t"), 0);
    uint32_t clk = ts::at<uint32_t>(m->pre_dump("clk"), 0);
    g.mods.frame = ts::at<uint32_t>(m->pre_dump("fc"), 0);
    g.mods.pivot = load<Vec3>(piv.in(rec, *m)->post_dump("p"));
    if (const ts::Call* b = bq.in(rec, *m)) g.mods.basis_q = load<Quat>(b->pre_dump("q"));
    g.mods.camobj = c.pre_regs().rdx;
    size_t a = pre_index(rec, *m), b = post_index(rec, *m);
    own.clear();
    ptrs.clear();
    mod_calls.clear();
    for (auto& [i, mc] : mods) {
      if (i <= a || i >= b) continue;
      auto pre = mc->pre_dump("mod");
      uint64_t vt = ts::at<uint64_t>(pre, 0) - 0x140000000ull;
      const ts::Call* tfc = tf.in(rec, *mc);
      if (vt == kVtFollower) {
        auto p = std::make_unique<PortFollower>();
        p->m = load<FollowModFollower>(pre);
        p->g.time = t;
        p->g.state = st.in(rec, *mc)->pre_regs().rax & 0xff;
        p->g.cmp_on = cmp.in(rec, *mc) != nullptr;
        if (const ts::Call* v = vel.in(rec, *mc)) p->g.vel = load<Vec3>(v->pre_dump("vel"));
        if (const ts::Call* u = up.in(rec, *mc)) p->g.up = load<Vec3>(u->pre_dump("up"));
        if (const ts::Call* k = tgt.in(rec, *mc)) {
          p->g.cam = load<Mat4>(k->pre_dump("m"));
          std::memcpy(p->g.tgt, k->pre_dump("tgt").data(), sizeof(p->g.tgt));
        }
        p->tg = tf_game(tfc, t, clk);
        ptrs.push_back(p.get());
        own.push_back(std::move(p));
      } else if (vt == kVtSettle) {
        auto p = std::make_unique<PortSettle>();
        p->m = load<FollowModSettle>(pre);
        p->g.time = t;
        if (const ts::Call* v = svel.in(rec, *mc)) p->g.vel = load<Vec3>(v->pre_dump("vel"));
        p->g.tf = tf_game(tfc, t, clk);
        ptrs.push_back(p.get());
        own.push_back(std::move(p));
      } else {
        std::fprintf(stderr, "frame %llu: modifier vtable %llx\n", (unsigned long long)c.frame, (unsigned long long)vt);
        std::exit(1);
      }
      mod_calls.push_back(mc);
    }
    g.mod_list = ptrs.data();
    g.n_mods = (int)ptrs.size();
    return g;
  }

  // Modifier states after the step against the recorded post dumps.
  void check_mods(ts::Checker& chk, uint64_t frame) const {
    for (size_t i = 0; i < mod_calls.size(); i++) {
      if (auto* f = dynamic_cast<PortFollower*>(ptrs[i]))
        eq_words(chk, f->m, load<FollowModFollower>(mod_calls[i]->post_dump("mod")), "follower", frame);
      else
        eq_words(chk, static_cast<PortSettle*>(ptrs[i])->m, load<FollowModSettle>(mod_calls[i]->post_dump("mod")),
                 "settle", frame);
    }
  }

 private:
  static uint32_t bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
  }

  TargetFacingGame tf_game(const ts::Call* c, double t, uint32_t clk) const {
    TargetFacingGame g{};
    g.time = t;
    g.frame = clk;
    if (!c) return g;
    g.loading = (gls.in(rec, *c)->pre_regs().rax & 0xff) != 0;
    if (const ts::Call* k = tq.in(rec, *c)) g.cam_q = load<Quat>(k->pre_dump("q"));
    return g;
  }
};

}  // namespace camtest

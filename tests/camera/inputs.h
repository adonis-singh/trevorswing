// Game inputs of the FollowCameraMover chain rebuilt from the mid hooks nested in a recorded call: stick input
// (mover_input), position chain (mover_pos) with the collision query results, and the mover step
// (mover_step) with the ported Follower / TargetSettle modifiers on their recorded pre state.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>

#include "camera_common.h"

namespace camtest {

using namespace msm2;
using namespace msm2::camera;

struct Hook {
  const char* name;
  std::vector<ts::Call> calls;
  Nested n;
  Hook(const ts::Recording& rec, const char* nm) : name(nm), calls(calls_if(rec, nm)), n(nested(rec, calls)) {}
  const ts::Call* in(const ts::Recording& rec, const ts::Call& outer) const { return n.inside(rec, outer); }
  // The nested call that the path being ported must have made.
  const ts::Call& need(const ts::Recording& rec, const ts::Call& outer) const {
    const ts::Call* k = n.inside(rec, outer);
    if (!k) {
      std::fprintf(stderr, "frame %llu: no %s call inside the outer call\n", (unsigned long long)outer.frame, name);
      std::abort();
    }
    return *k;
  }
};

// Spring gate 0x2983a60 of a camera effect apply call (hook fx_active nested in it): true without a nested query
// (the actor lacks component 0xbae3190); every query of one call must agree.
inline bool fx_gate(const ts::Recording& rec, const Hook& h, const ts::Call& c, ts::Checker& chk) {
  bool active = true, first = true;
  for (auto& [i, k] : h.n.all_inside(rec, c)) {
    const bool a = (k->post_regs().rax & 0xff) != 0;
    if (!first && a != active) chk.eq_u32(a, active, "gate disagrees within one call", c.frame);
    active = a;
    first = false;
  }
  return active;
}

// Blend queries (0x105e270 || 0x105e100 per blend, short-circuit) nested in one fc_blend call (cam_q1a8 /
// cam_q1ac). skip: snap or frozen (0xf7e8c0 makes no queries then).
inline std::array<bool, 2> blend_queries(const ts::Recording& rec, const Nested& n_q1, const Nested& n_q2,
                                         const ts::Call& c, bool skip) {
  std::vector<std::tuple<size_t, bool, bool>> all;  // (index, 0x105e100 call, result) in call order
  for (auto& [i, k] : n_q1.all_inside(rec, c)) all.push_back({i, false, (k->post_regs().rax & 0xff) != 0});
  for (auto& [i, k] : n_q2.all_inside(rec, c)) all.push_back({i, true, (k->post_regs().rax & 0xff) != 0});
  std::sort(all.begin(), all.end());
  std::array<bool, 2> q{false, false};
  size_t p = 0;
  for (int e = 0; e < 2 && !skip; e++) {
    if (std::get<2>(all.at(p++))) {
      q[e] = true;
      continue;
    }
    q[e] = std::get<2>(all.at(p++));
  }
  return q;
}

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

struct PortTF : FollowModifier {
  FollowModTF m;
  TargetFacingGame g{};
  bool Update(FollowModCtx& ctx, bool) override {
    return FollowModifierTargetFacing_Update(m, FollowModKind::TargetFacing, ctx, g);
  }
  float FadeTime() const override { return m.fade_time; }
};

// The sphere sweeps of recorded CameraCollisionLine queries (cq_line calls) and their sweep sets: cq_sweep endpoints,
// radius and result, the cq_n / cq_pos / cq_flags hits (each belongs to the latest sweep before it). Replayed in
// order; the endpoints, radius and set the port asks for are compared with the recorded ones.
struct SweepReplay final : CollisionSweeps {
  struct Sweep {
    Vec3 from, to;
    float radius;
    SweepSet set;
    bool result;
    std::vector<CollisionHit> hits;
  };
  struct Hooks {
    Hook sweep, n, pos, flags;
    explicit Hooks(const ts::Recording& r) : sweep(r, "cq_sweep"), n(r, "cq_n"), pos(r, "cq_pos"), flags(r, "cq_flags") {}
  };
  std::vector<Sweep> rec;
  size_t next = 0;
  ts::Checker* chk = nullptr;
  uint64_t frame = 0;
  uint64_t soft = 0;  // hits with flag 0x40 loaded

  // Appends the sweeps of `line`.
  void load(const ts::Recording& r, const Hooks& h, const ts::Call& line, SweepSet set) {
    frame = line.frame;
    const uint32_t tid = line.pre->tid;
    const size_t base = rec.size();
    std::vector<size_t> starts;
    for (auto& [i, s] : h.sweep.n.all_inside(r, line)) {
      if (s->pre->tid != tid) continue;
      rec.push_back({camtest::load<Vec3>(s->pre_dump("a")), camtest::load<Vec3>(s->pre_dump("b")),
                     ts::at<float>(s->pre_dump("r"), 0), set, s->post_regs().rax != 0, {}});
      starts.push_back(i);
    }
    auto owner = [&](size_t i) {
      size_t k = 0;
      while (k + 1 < starts.size() && starts[k + 1] < i) k++;
      return base + k;
    };
    for (auto& [i, k] : h.n.n.all_inside(r, line))
      if (k->pre->tid == tid) rec[owner(i)].hits.resize(int32_t(uint32_t(k->post_regs().rax)));
    for (auto& [i, k] : h.pos.n.all_inside(r, line))
      if (k->pre->tid == tid) rec[owner(i)].hits.at(uint32_t(k->pre_regs().rdx)).pos = camtest::load<Vec3>(k->post_dump("p"));
    for (auto& [i, k] : h.flags.n.all_inside(r, line))
      if (k->pre->tid == tid) {
        uint32_t f = uint32_t(k->post_regs().rax);
        rec[owner(i)].hits.at(uint32_t(k->pre_regs().rdx)).flags = f;
        soft += (f & 0x40) != 0;
      }
  }
  // The sweeps of the cq_line calls inside `query` (a coll_query call), the second one's against the platform.
  void load_query(const ts::Recording& r, const Hooks& h, const Nested& lines, const ts::Call& query) {
    rec.clear();
    next = 0;
    auto ls = lines.all_inside(r, query);
    for (size_t i = 0; i < ls.size(); i++)
      load(r, h, *ls[i].second, ls.size() == 1 ? SweepSet::All : i == 0 ? SweepSet::NotPlatform : SweepSet::Platform);
  }
  bool sweep(const Vec3& from, const Vec3& to, float radius, SweepSet set, std::vector<CollisionHit>& hits) override {
    if (next == rec.size()) {
      chk->checked++;
      chk->failed++;
      std::printf("  frame %llu: sweep %zu not made by the game\n", (unsigned long long)frame, next);
      hits.clear();
      return false;
    }
    const Sweep& s = rec[next++];
    eq_words(*chk, from, s.from, "sweep.from", frame);
    eq_words(*chk, to, s.to, "sweep.to", frame);
    eq_words(*chk, radius, s.radius, "sweep.radius", frame);
    chk->eq_u32(uint32_t(set), uint32_t(s.set), "sweep.set", frame);
    hits = s.hits;
    return s.result;
  }
  // After the query: sweeps the game made and the port did not.
  void done() {
    if (next == rec.size()) return;
    chk->checked++;
    chk->failed++;
    std::printf("  frame %llu: %zu of %zu recorded sweeps made\n", (unsigned long long)frame, next, rec.size());
  }
};

struct MoverInputs {
  static constexpr uint64_t kVtFollower = 0x5381040, kVtSettle = 0x5380e18, kVtTF = 0x5380c48;

  const ts::Recording& rec;
  CurveDb db;
  Hook gate{rec, "mover_gate"}, ax{rec, "mover_act_x"}, ay{rec, "mover_act_y"}, inv{rec, "mover_inv"};
  Hook pin{rec, "mover_pivot_in"}, coll{rec, "coll"}, cq{rec, "coll_query"}, spd{rec, "coll_spd"};
  Hook st{rec, "fol_state"}, vel{rec, "fol_vel"}, up{rec, "fol_up"}, tgt{rec, "fol_tgt"}, cmp{rec, "fol_cmp_on"};
  Hook tf{rec, "mod_tfacing"}, gls{rec, "tf_gls"}, tq{rec, "tft_q"}, svel{rec, "set_vel"}, t8{rec, "tf8_pos"};
  Hook mm{rec, "mover_mods"}, src{rec, "mover_cfg_src"}, cfgh{rec, "mover_cfg"}, bq{rec, "mover_basis_q"}, piv{rec, "mover_pivot"};
  Hook gyro{rec, "mover_gyro"}, lim{rec, "mover_limiter"};
  Hook late{rec, "fc_late"}, late80{rec, "fc_late80"}, late120{rec, "fc_late120"}, blend{rec, "fc_blend"};
  Hook pab{rec, "pl_ab"}, pcomp{rec, "pl_comp"}, panim{rec, "pl_anim"}, pstand{rec, "pl_stand"};
  Hook q1{rec, "cam_q1a8"}, q2{rec, "cam_q1ac"}, cql{rec, "cq_line"};
  bool late_present = rec.hook_by_name("pl_stand") != nullptr;
  std::vector<ts::Call> fol = calls_if(rec, "mod_follower"), set = calls_if(rec, "mod_tsettle"),
                        tfp = plain_tf(rec);
  std::vector<std::pair<size_t, const ts::Call*>> mods;

  // The recorded world query (coll_query); its inputs must be the ones cq_line recorded, when it did.
  struct ReplayQuery final : CollisionQuery {
    const ts::Call* qc = nullptr;
    const ts::Call* lc = nullptr;
    CollisionLine line{};
    const CollisionLine& query(const Vec3& from, const Vec3& dir, float margin, float min_dist, float& d_target,
                               float& d_limit) override {
      d_target = ts::at<float>(qc->post_dump("d2"), 0);
      d_limit = ts::at<float>(qc->post_dump("d1"), 0);
      line = load<CollisionLine>(qc->post_dump("line"));
      if (lc && (std::memcmp(&from, lc->pre_dump("from").data(), sizeof from) ||
                 std::memcmp(&dir, lc->pre_dump("dir").data(), sizeof dir) ||
                 bits(margin) != bits(lc->pre_regs().xmm_f(3)) ||
                 bits(min_dist) != bits(ts::at<float>(lc->pre_dump("mind"), 0)))) {
        std::fprintf(stderr, "frame %llu: collision query inputs differ from cq_line\n", (unsigned long long)qc->frame);
        std::abort();
      }
      return line;
    }
  } rq;
  CameraCollision comp{};
  FollowController hero{};
  bool late_missing = false;  // last pos(): the late update ran in a session recorded without its input hooks
  CameraStickConfig src_cfg{};
  std::vector<std::unique_ptr<FollowModifier>> own;
  std::vector<FollowModifier*> ptrs;
  std::vector<const ts::Call*> mod_calls;
  // The camera object's velocity (vf 0x68) when a modifier of the last step read it (fol_vel / set_vel).
  std::optional<Vec3> obj_vel;

  MoverInputs(const ts::Recording& r, const std::string& curves) : rec(r), db(curves) {
    for (auto* v : {&fol, &set, &tfp})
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

  // fc_late call (0xf7f6d0): this->hero from its pre state (src / module as offsets) and the late update inputs.
  void late_in(const ts::Call& l, MoverPosGame& g) {
    hero = load<FollowController>(l.pre_dump("ctrl"));
    const uint64_t base = l.pre_regs().rcx;
    if (hero.src) hero.src -= base;
    if (hero.module) hero.module -= base;
    g.hero = &hero;
    g.late.view = load<Mat4>(late80.need(rec, l).pre_dump("m"));
    g.late.out_cam = load<Mat4>(late120.need(rec, l).pre_dump("m"));
    if (hero.mode != 3) return;
    const ts::Call& ab = pab.need(rec, l);
    g.late.m3.a = load<Vec3>(ab.pre_dump("a"));
    g.late.m3.b = load<Vec3>(ab.pre_dump("b"));
    g.late.m3.posed = pcomp.in(rec, l) != nullptr;
    if (g.late.m3.posed) {
      auto an = panim.n.all_inside(rec, l);
      for (int i = 0; i < 2; i++) g.late.m3.pose[i] = load<Vec3>(an.at(i).second->post_dump("out"));
    }
    g.late.m3.stand = pstand.in(rec, l) != nullptr;
    const ts::Call& b = blend.need(rec, l);
    auto q = blend_queries(rec, q1.n, q2.n, b, load<FollowController>(b.pre_dump("ctrl")).frozen);
    g.late.query_blend = q[0];
    g.late.query_out = q[1];
  }

  // mover_pos call (0x3343510); coll points at this->comp (loaded from the nested coll call) when present, hero
  // at this->hero when the late update ran.
  MoverPosGame pos(const ts::Call& c) {
    MoverPosGame g{};
    g.look = load<Mat4>(c.pre_dump("m"));
    const ts::Call* p = pin.in(rec, c);
    g.target = load<Vec3>(p->pre_dump("tp"));
    g.cam = load<Mat4>(p->pre_dump("m"));
    late_missing = !late_present && blend.in(rec, c) != nullptr;
    if (const ts::Call* l = late.in(rec, c)) late_in(*l, g);
    const ts::Call* k = coll.in(rec, c);
    if (!k) return g;
    comp = load<CameraCollision>(k->pre_dump("comp"));
    g.coll = &comp;
    g.cg.gdt = ts::at<double>(k->pre_dump("gdt"), 0);
    const ts::Call* qc = cq.in(rec, *k);
    rq.qc = qc;
    rq.lc = cql.in(rec, *qc);
    g.cg.query = &rq;
    if (const ts::Call* s = spd.in(rec, *k)) g.cg.speed = s->pre_regs().xmm_f(0);
    return g;
  }

  // mover_step call (0x3345550). The modifiers run by it are in ptrs / mod_calls afterwards.
  MoverStepGame step(const ts::Call& c, const FollowCameraMover& mv) {
    MoverStepGame g{};
    src_cfg = load<CameraStickConfig>(c.pre_dump("cfg"));
    g.src_cfg = mv.src_cfg ? &src_cfg : nullptr;
    // Recenter 0x3347250 runs while a request is set and the mover has a source config; the step then only
    // rotates.
    auto set = [](float v) { return v < 0.0f || v > 0.0f; };
    if ((set(mv.recenter.x) || set(mv.recenter.y) || set(mv.recenter.z)) && mv.src_cfg) {
      own.clear();
      ptrs.clear();
      mod_calls.clear();
      obj_vel.reset();
      return g;
    }
    g.cfg = load<CameraStickConfig>(src.need(rec, c).pre_dump("cfg"));
    curve_str(load<FollowCameraMover>(cfgh.need(rec, c).post_dump("mv")), g.curve_str);
    g.curves = CameraStickCurves{db.find(mv.stick_cfg.HorizontalSpeedCurve), db.find(mv.stick_cfg.VerticalSpeedCurve),
                                 db.find(mv.stick_cfg.DiagonalSpeedCurve)};
    if (const ts::Call* l = lim.in(rec, c); l && l->pre_regs().rax) {
      std::fprintf(stderr, "frame %llu: rotation limiter present\n", (unsigned long long)c.frame);
      std::exit(1);
    }
    g.gyro_setting = gyro.in(rec, c) != nullptr;
    const ts::Call* m = &mm.need(rec, c);
    double t = ts::at<double>(m->pre_dump("t"), 0);
    uint32_t clk = ts::at<uint32_t>(m->pre_dump("clk"), 0);
    g.mods.frame = ts::at<uint32_t>(m->pre_dump("fc"), 0);
    g.mods.pivot = load<Vec3>(piv.need(rec, *m).post_dump("p"));
    if (const ts::Call* b = bq.in(rec, *m)) g.mods.basis_q = load<Quat>(b->pre_dump("q"));
    g.mods.camobj = c.pre_regs().rdx;
    size_t a = pre_index(rec, *m), b = post_index(rec, *m);
    own.clear();
    ptrs.clear();
    mod_calls.clear();
    obj_vel.reset();
    for (auto& [i, mc] : mods) {
      if (i <= a || i >= b) continue;
      auto pre = mc->pre_dump("mod");
      uint64_t vt = ts::at<uint64_t>(pre, 0) - rec.image_base;
      const ts::Call* tfc = tf.in(rec, *mc);
      if (vt == kVtFollower) {
        auto p = std::make_unique<PortFollower>();
        p->m = load<FollowModFollower>(pre);
        p->g.time = t;
        p->g.state = st.need(rec, *mc).pre_regs().rax & 0xff;
        p->g.cmp_on = cmp.in(rec, *mc) != nullptr;
        if (const ts::Call* v = vel.in(rec, *mc)) obj_vel = p->g.vel = load<Vec3>(v->pre_dump("vel"));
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
        if (const ts::Call* v = svel.in(rec, *mc)) obj_vel = p->g.vel = load<Vec3>(v->pre_dump("vel"));
        p->g.tf = tf_game(tfc, t, clk);
        ptrs.push_back(p.get());
        own.push_back(std::move(p));
      } else if (vt == kVtTF) {
        auto p = std::make_unique<PortTF>();
        p->m = load<FollowModTF>(pre.first(sizeof(FollowModTF)));
        p->g = tf_game(mc, t, clk);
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
      else if (auto* p = dynamic_cast<PortTF*>(ptrs[i]))
        eq_words(chk, p->m, load<FollowModTF>(mod_calls[i]->post_dump("mod").first(sizeof(FollowModTF))), "tfacing", frame);
      else
        eq_words(chk, static_cast<PortSettle*>(ptrs[i])->m, load<FollowModSettle>(mod_calls[i]->post_dump("mod")),
                 "settle", frame);
    }
  }

 private:
  // mod_tfacing calls on plain FollowModifierTargetFacing components (run directly by the modifier loop).
  static std::vector<ts::Call> plain_tf(const ts::Recording& rec) {
    std::vector<ts::Call> v;
    for (auto& c : calls_if(rec, "mod_tfacing"))
      if (ts::at<uint64_t>(c.pre_dump("mod"), 0) - rec.image_base == kVtTF) v.push_back(c);
    return v;
  }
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
    tf_type_inputs(rec, *c, t8.n, g);
    return g;
  }
};

// Modes whose FollowController module update gets active = true (0xf7ee30 module list).
inline bool module_mode(int32_t mode) {
  switch (mode) {
    case 1: case 2: case 3: case 6: case 7: case 8: case 0xb: case 0xf: case 0x18: case 0x19: case 0x1a: case 0x1b:
      return true;
    default:
      return false;
  }
}

// SwingCam::Update (swingcam call) inputs: the config (BaseOffset's cfg argument) and the engine reads of the
// update and its sub-updates, from the hooks nested in the call. Values the update copies unchanged from
// engine objects (swing component values, matrices, wingsuit state) come from the module after the call.
// Airborne sub-state reads of one BaseOffset call (hooks nested in it) and its host calls (0xf77ad0 aim
// context update or creation, 0x105f7f0). Sessions recorded before these hooks have no aim_new hook.
// Actor clock of the SwingCam StateValue m+0x20 in one BaseOffset call: the actor fields read by a nested
// sv_clk_* call (none: the handle did not resolve, or no clock was read). Sessions recorded before those
// hooks give the change time of a nested statevalue_set instead (rate 0, base = the time).
struct ActorClockInputs {
  const ts::Recording& rec;
  bool present = rec.hook_by_name("sv_clk_e") != nullptr;
  Hook e{rec, "sv_clk_e"}, s{rec, "sv_clk_s"}, r{rec, "sv_clk_r"}, set{rec, "statevalue_set"};

  void fill(SwingCamWorld& w, const ts::Call& base) const {
    w.actor_live = false;
    if (!present) {
      if (const ts::Call* k = set.in(rec, base)) {
        w.actor = ActorClock{0.0f, 0, 0.0, ts::at<float>(k->post_dump("sv"), 4)};
        w.actor_live = true;
      }
      return;
    }
    for (const Hook* h : {&e, &s, &r})
      if (const ts::Call* k = h->in(rec, base)) {
        w.actor = load<ActorClock>(k->pre_dump("a"));
        w.actor_live = true;
        return;
      }
  }
};

struct AirInputs {
  const ts::Recording& rec;
  bool present;
  Hook obj{rec, "air_obj"}, q{rec, "air_q"}, velq{rec, "air_velq"}, cfgv{rec, "air_cfg"}, aim{rec, "swingcam_aim"};
  Hook comp{rec, "aim_comp"}, f50{rec, "aim_f50"}, isa{rec, "aim_isa"}, dir{rec, "aim_dir"}, set{rec, "aim_set"};
  Hook made{rec, "aim_new"}, rel{rec, "bo_release"};

  explicit AirInputs(const ts::Recording& r) : rec(r), present(r.hook_by_name("aim_new") != nullptr) {}

  void fill(SwingCamWorld& w, const ts::Call& b) const {
    if (const ts::Call* o = obj.in(rec, b)) {
      w.air_104 = ts::at<Vec3>(o->pre_dump("o"), 0);
      w.air_110 = ts::at<Vec3>(o->pre_dump("o"), 0xc);
      w.air_11c = ts::at<Vec3>(o->pre_dump("o"), 0x18);
    }
    if (const ts::Call* k = q.in(rec, b)) {
      w.air_hit = (k->pre_regs().rax & 0xff) != 0;
      w.air_dist = ts::at<float>(k->pre_dump("v"), 0);
    }
    if (const ts::Call* k = velq.in(rec, b)) w.air_q = load<Quat>(k->pre_dump("q"));
    if (const ts::Call* k = cfgv.in(rec, b)) {
      w.air_cfg[0] = load<Vec3>(k->pre_dump("a"));
      w.air_cfg[1] = load<Vec3>(k->pre_dump("b"));
      w.air_cfg[2] = load<Vec3>(k->pre_dump("c"));
    }
    if (const ts::Call* k = aim.in(rec, b)) w.aim_h = load<SwingCam>(k->post_dump("m")).h_aim;
    if (const ts::Call* k = comp.in(rec, b)) w.aim_88 = ts::at<uint8_t>(k->pre_dump("c"), 0) != 0;
    if (const ts::Call* k = f50.in(rec, b)) w.aim_f50 = k->pre_regs().xmm_f(0);
  }
};

// SwingCam's HeroCameraManager calls in a recording: answers from the hooks of one update (begin: its BaseOffset
// call), and the aim context and 0x105f7f0 calls the port made, compared with the recorded ones by check. The
// releases (0xf73890) have no hook and are not compared.
struct RecordedSwingCamCalls : SwingCamCalls {
  enum Op : uint64_t { None, Update, Create };
  struct Cmp {
    uint64_t op = None;
    CameraSettleDesc desc{};  // Update: dir, acc, dec, vmax
    uint64_t input_now = 0;
  };
  static_assert(sizeof(Cmp) == 0x58);
  const AirInputs& air;
  const ts::Call* base = nullptr;
  bool follow = true, h120 = false;  // 0x105e120 as SwingCam_Pitch read it; swingcam_h120
  Cmp got;

  explicit RecordedSwingCamCalls(const AirInputs& a) : air(a) {}
  void begin(const ts::Call& b) {
    base = &b;
    got = Cmp{};
  }
  bool aimLive(uint32_t) override { return air.isa.in(air.rec, *base) != nullptr; }
  void aimUpdate(uint32_t, const Vec3& dir, float a, float b, float c) override {
    got.op = Update;
    got.desc.dir = dir;
    got.desc.acc = a, got.desc.dec = b, got.desc.vmax = c;
  }
  uint32_t aimCreate(const CameraSettleDesc& d) override {
    got.op = Create;
    got.desc = d;
    return load<SwingCam>(base->post_dump("m")).h_120;
  }
  void aimRelease(uint32_t) override {}
  void inputNow() override { got.input_now = 1; }
  bool followActive() override { return follow; }
  bool resolves(uint32_t) override { return h120; }

  void check(ts::Checker& chk) const {
    Cmp want;
    want.input_now = air.rel.in(air.rec, *base) != nullptr;
    if (const ts::Call* k = air.made.in(air.rec, *base)) {
      want.op = Create;
      std::memcpy(&want.desc, k->pre_dump("p").data(), sizeof want.desc);
      want.desc.name = 0;
      want.desc.pad44 = 0;
    } else if (const ts::Call* k = air.set.in(air.rec, *base)) {
      want.op = Update;
      want.desc.dir = load<Vec3>(air.dir.in(air.rec, *base)->pre_dump("d"));
      want.desc.acc = k->pre_regs().xmm_f(1), want.desc.dec = k->pre_regs().xmm_f(2), want.desc.vmax = k->pre_regs().xmm_f(3);
    }
    eq_words(chk, got, want, "aim", base->frame);
  }
};

// An up-check segment is vertical, so its hit has the segment's x / z: within 1 mm, as the physics hit position is up
// to an ulp off it (abilities_ground frame 7323); successive segments are 2-5 cm apart.
inline bool on_up_segment(const Vec3& hit, const Vec3& from) {
  return std::fabs(hit.x - from.x) < 1e-3f && std::fabs(hit.z - from.z) < 1e-3f;
}

// The mode 2 up-check queries from the recording: the hit position the module read (m2_hit inside the update) and
// the handle the update left in m2_probe. A hit lies on the segment of the pending query (the previous issue) or,
// when that was not ready, of the query made now.
struct RecordedMode2Calls : Mode2Calls {
  struct Cmp {
    uint32_t hit_read = 0, on_segment = 0;
  };
  const ts::Recording& rec;
  Hook hit_h{rec, "m2_hit"};
  const ts::Call* call = nullptr;
  uint32_t probe = 0;
  bool asked = false, issued = false;
  Vec3 now_from{}, prev_from{}, issue_from{};

  explicit RecordedMode2Calls(const ts::Recording& r) : rec(r) {}
  void begin(const ts::Call& c, uint32_t post_probe) {
    call = &c;
    probe = post_probe;
    asked = issued = false;
  }
  bool upHit(uint32_t, const Vec3& a, const Vec3& b, Vec3& hit) override {
    asked = true;
    Vec3 to;
    Mode2_UpCheckSegment(a, b, now_from, to);
    const ts::Call* h = hit_h.in(rec, *call);
    if (h) hit = load<Vec3>(h->pre_dump("h"));
    return h != nullptr;
  }
  uint32_t upIssue(const Vec3& a, const Vec3& b) override {
    issued = true;
    prev_from = issue_from;
    Vec3 to;
    Mode2_UpCheckSegment(a, b, issue_from, to);
    return probe;
  }

  // After an update that ran the module.
  void check(ts::Checker& chk) const {
    const ts::Call* h = hit_h.in(rec, *call);
    Cmp got{1, 1};
    if (h) {
      const Vec3 p = load<Vec3>(h->pre_dump("h"));
      got = {asked, asked && (on_up_segment(p, prev_from) || on_up_segment(p, now_from))};
    }
    eq_words(chk, got, Cmp{1, 1}, "up-check", call->frame);
  }
};

struct SwingInputs {
  enum class State { Inactive, Air, Glide, Ok };

  const ts::Recording& rec;
  Hook base{rec, "swingcam_base"}, swing{rec, "swingcam_swing"}, st{rec, "swingcam_states"}, vel{rec, "swingcam_vel"};
  Hook h120{rec, "swingcam_h120"}, camq{rec, "swingcam_camq"}, pitch{rec, "swingcam_pitch"};
  Hook follow{rec, "cam_follow_active"}, pclamp{rec, "swingcam_pclamp"}, glide{rec, "swx_glide"};
  bool glide_present = rec.hook_by_name("swx_glide") != nullptr;
  AirInputs air{rec};
  RecordedSwingCamCalls calls{air};
  ActorClockInputs clk{rec};
  const ts::Call* base_call = nullptr;
  bool has_time = false, has_pitch_queries = false;

  HeroSwingCameraConfig cfg{};
  SwingCamUpdateGame g;
  SwingCamWorld w;
  SwingCamWorld::PitchClamp pc;

  explicit SwingInputs(const ts::Recording& r) : rec(r) {
    if (auto* h = rec.hook_by_name("swingcam"))
      for (auto& l : h->dumps) has_time |= l.label == "time";
    has_pitch_queries = rec.hook_by_name("cam_follow_active") && rec.hook_by_name("swingcam_pclamp");
  }

  // Follow-active and pitch-clamp query results nested in one SwingCam_Pitch call.
  void pitch_world(SwingCamWorld& pw, SwingCamWorld::PitchClamp& ppc, const ts::Call& c, bool act) const {
    if (!has_pitch_queries || !act) return;
    const ts::Call* fa = follow.in(rec, c);
    pw.follow_active = fa && (fa->post_regs().rax & 0xff) != 0;
    const ts::Call* cl = pclamp.in(rec, c);
    ppc.out = cl->post_regs().xmm_f(0);
    ppc.w = ts::at<float>(cl->post_dump("w"), 0);
    ppc.pitch = ts::at<float>(cl->post_dump("w"), 4);
    if (ppc.w != 0.0f || ppc.pitch != 0.0f || ppc.out != cl->pre_regs().xmm_f(1)) pw.pclamp = &ppc;
  }

  // Inactive: the update returns at once (no nested reads). Air: airborne, in a session without the
  // airborne hooks.
  State build(const ts::Call& top) {
    g = SwingCamUpdateGame{};
    w = SwingCamWorld{};
    pc = SwingCamWorld::PitchClamp{};
    w.calls = &calls;
    const ts::Call* s = st.in(rec, top);
    if (!s) return State::Inactive;
    const ts::Call* b = base.in(rec, top);
    base_call = b;
    calls.begin(*b);
    cfg = load<HeroSwingCameraConfig>(b->pre_dump("cfg"));
    if (load<SwingCam>(b->pre_dump("m")).air && !air.present) return State::Air;
    air.fill(w, *b);
    bool act = (top.pre_regs().r8 & 0xff) != 0;
    auto want = load<SwingCam>(top.post_dump("m"));
    if (want.wingsuit && !want.swinging && !glide_present) return State::Glide;
    if (const ts::Call* gl = glide.in(rec, top)) {
      w.has_glide = true;
      w.glide_vel = load<Vec3>(gl->pre_dump("v"));
      w.glide_turn = ts::at<float>(gl->pre_dump("t"), 0);
      w.glide_state = ts::at<uint8_t>(gl->pre_dump("s"), 0);
      w.glide_774 = ts::at<float>(gl->pre_dump("s"), 4);
    }

    if (has_time) {
      w.clock = ts::at<double>(top.pre_dump("time"), 0);
      w.clock_6f8 = ts::at<double>(top.pre_dump("time"), 0x18);
    }
    if (const ts::Call* sw = swing.in(rec, top)) {
      w.has_swing = true;
      w.swing_turn_rate = ts::at<float>(sw->pre_dump("swing"), 0x634);
    }
    clk.fill(w, *b);
    if (!has_time) {
      float t = load<SwingCam>(b->post_dump("m")).sub_time;
      w.clock = w.clock_6f8 = t;
      w.actor = ActorClock{0.0f, 0, 0.0, t};
      w.actor_live = true;
    }
    pitch_world(w, pc, *pitch.in(rec, top), act);
    calls.follow = w.follow_active;

    const ts::Regs& sr = s->pre_regs();
    g.swing = sr.r14 != 0;
    g.wsglide = ts::at<uint64_t>(s->pre_dump("wsg"), 0) != 0;
    g.fall_dive = sr.rbx != 0 && ts::at<uint8_t>(s->pre_dump("fall"), 0) != 0;
    g.jump = sr.r15 != 0;
    g.wallrun_idle = sr.r13 != 0;
    g.corner = sr.r12 != 0 || sr.rsi != 0;
    g.hero_flags = ts::at<uint32_t>(s->pre_dump("hflags"), 0);
    g.vel = load<Vec3>(vel.in(rec, top)->pre_dump("vel"));
    g.swing_vel = want.swing_vel;
    g.swing_dir = want.swing_dir;
    g.mode1 = want.mode1;
    g.mode3 = want.mode3;
    g.mode2 = want.mode2;
    g.swing_e0 = want.swing_e0;
    g.swing_angle_raw = want.swing_angle_raw;
    g.ws_flag = want.ws_flag;
    g.ws_29c = __builtin_bit_cast(float, want.ws_29c);
    g.actor_mat = want.actor_mat;
    g.cam_mat = want.cam_mat;
    calls.h120 = h120.in(rec, top)->pre_regs().rax != 0;
    if (act) g.cam_q = g.cam_q_dive = camq.in(rec, top)->pre_regs().xmm_f(0);
    return State::Ok;
  }
};

// FollowController_PivotVec 0xf7f790 inputs of one fc_f790 call: fc_f790_in, and for pivot modes 1 / 2 the
// camera matrix (pv_cam2 / pv_cam1), component vectors (pv_comp) and the 0x3533c10 result (pv_xf; live when it
// differs from its input pv_xf_in, else the port's own value is the same).
struct PivotInputs {
  const ts::Recording& rec;
  Hook pin{rec, "fc_f790_in"}, cam2{rec, "pv_cam2"}, cam1{rec, "pv_cam1"}, comp{rec, "pv_comp"};
  Hook xin{rec, "pv_xf_in"}, xf{rec, "pv_xf"}, e18{rec, "pv_e18"}, pcam{rec, "fc_pivot_m"};
  bool present = rec.hook_by_name("pv_cam1") != nullptr;
  bool e18_present = rec.hook_by_name("pv_e18") != nullptr;

  // Fills g for the call (pre controller ctrl); returns the reason when it cannot run, else "".
  std::string build(const ts::Call& c, const FollowController& ctrl, PivotGame& g) const {
    g = PivotGame{};
    const ts::Call* k = pin.in(rec, c);
    g.q = load<Quat>(k->pre_dump("q"));
    g.target = load<Vec3>(k->pre_dump("tgt"));
    int32_t pm = ctrl.pivot_mode;
    if (pm == 5) {
      if (!e18_present) return "pivot mode 5 without pv_e18";
      g.e18_xf = load<Vec3>(e18.need(rec, c).pre_dump("r"));
      g.out_cam = load<Mat4>(pcam.need(rec, c).pre_dump("m"));
      return "";
    }
    if (pm != 1 && pm != 2) return "";
    if (!present) return "pivot mode " + std::to_string(pm) + " without pivot hooks";
    if (const ts::Call* m = (pm == 2 ? cam2 : cam1).in(rec, c)) g.cam = load<Mat4>(m->pre_dump("m"));
    if (pm == 1) {
      if (const ts::Call* p = comp.in(rec, c)) {
        g.comp_pos = load<Vec3>(p->pre_dump("p"));
        g.comp_a = load<Vec3>(p->pre_dump("a"));
        g.comp_b = load<Vec3>(p->pre_dump("b"));
      }
      if (const ts::Call* x = xf.in(rec, c)) {
        g.xform = load<Vec3>(x->pre_dump("r"));
        Vec3 f = load<Vec3>(xin.in(rec, c)->pre_dump("f"));
        g.xform_live = std::memcmp(&f, &g.xform, sizeof(Vec3)) != 0;
      }
    }
    return "";
  }
};

// FollowController::Update 0xf7ee30 inputs of one fc_update call: mode / override selection results
// (fc_cd10 / fc_d710 after the call), fc_load / fc_pos / fc_b170 / fc_dc8 / cam_q1ac, SwingCam inputs, the
// pivot inputs (fc_f790_in) and the blend queries.
// Mode selection 0xf7cd10 inputs from the mid-function hooks inside an fc_cd10 call (ms_a: macro bits, tracker,
// state and drag queries; ms_b: aim / transition / weapon / config manager queries and the config holder; ms_vol:
// camera volume config; ms_wpn: weapon vf 0x428) and the session's blend table (the first ms_bd and its ms_be
// entries; the mode change reads it).
struct ModeSelInputs {
  const ts::Recording& rec;
  bool present = rec.hook_by_name("ms_a") != nullptr;
  std::vector<ts::Call> a = calls_if(rec, "ms_a"), b = calls_if(rec, "ms_b"), vol = calls_if(rec, "ms_vol"),
                        wpn = calls_if(rec, "ms_wpn");
  Nested n_a = nested(rec, a), n_b = nested(rec, b), n_vol = nested(rec, vol), n_wpn = nested(rec, wpn);
  ModeBlendTable table{};
  const ModeBlendTable* blend = nullptr;
  std::vector<uint8_t> holder;

  explicit ModeSelInputs(const ts::Recording& r) : rec(r) {
    auto bd = calls_if(rec, "ms_bd"), be = calls_if(rec, "ms_be");
    if (bd.empty()) return;
    const ts::Call& d = bd.front();
    auto dump = d.pre_dump("d");
    table.gain = ts::at<float>(dump, 0x38);
    table.damp = ts::at<float>(dump, 0x3c);
    table.speed = ts::at<float>(dump, 0x40);
    const uint32_t n = ts::at<uint32_t>(dump, 0x50);
    const size_t from = pre_index(rec, d);
    for (auto& e : be)
      if (table.e.size() < n && pre_index(rec, e) > from) table.e.push_back(load<ModeBlend>(e.pre_dump("e")));
    if (table.e.size() != n) {
      std::fprintf(stderr, "blend table: %zu of %u entries recorded\n", table.e.size(), n);
      std::abort();
    }
    blend = &table;
  }

  const ts::Call* inner(const Nested& n, const ts::Call& outer) const {
    for (auto& [i, k] : n.all_inside(rec, outer))
      if (k->pre->tid == outer.pre->tid) return k;
    return nullptr;
  }
  // Without ms_wpn (sessions before it) the weapon test is false: it would have picked mode 0x14.
  void build(const ts::Call& cd10, ModeSelectGame& g) {
    g = ModeSelectGame{};
    const ts::Call* ka = inner(n_a, cd10);
    const ts::Call* kb = inner(n_b, cd10);
    const ts::Regs& ra = ka->pre_regs();
    auto sa = ka->pre_dump("s");
    auto a0 = ka->pre_dump("a0");
    g.macro = ts::at<uint32_t>(ka->pre_dump("mac"), 0);
    g.indoor = sa[5] != 0;
    g.trk_3ec = (ra.r15 & 0xff) != 0;
    g.trk_3f0 = (ra.r14 & 0xff) != 0;
    g.state_8 = (ra.rdi & 0xff) != 0;
    g.trk_770 = sa[0xf];
    g.drag = a0[0] ? 1 : a0[0x18] ? 2 : 0;
    const ts::Regs& rb = kb->pre_regs();
    auto sb = kb->pre_dump("s");
    g.aim = (rb.rbp & 0xff) != 0;
    g.transition = (rb.r14 & 0xff) != 0;
    g.weapon_a = (rb.r13 & 0xff) != 0;
    g.cfg_554 = sb[0xd] != 0;
    g.weapon_b = sb[0xe] != 0;
    g.weapon = rb.r15 != 0;
    g.anim = ts::at<uint32_t>(sb, 0x10);
    auto h = kb->pre_dump("h");
    holder.assign(h.begin(), h.end());
    g.holder = reinterpret_cast<const uint64_t*>(holder.data());
    g.default_cfg = rec.image_base + 0xb1f6c40;
    g.blend = blend;
    if (const ts::Call* k = inner(n_vol, cd10)) g.volume = k->pre_regs().rax != 0;
    if (const ts::Call* k = inner(n_wpn, cd10)) g.weapon_aim = (k->pre_regs().rax & 0xff) != 0;
  }
};

// Camera configs as the recorded mode changes copied them (fc_b170, by the chosen config ctrl.cfg): the fields
// CamBlock_Copy reads. A config whose recorded blocks differ aborts.
struct RecordedConfigs final : CameraConfigs {
  std::map<uint64_t, CamBlockConfig> m;
  const CamBlockConfig& config(uint64_t a) const override {
    auto it = m.find(a);
    if (it == m.end()) {
      std::fprintf(stderr, "camera config %llx: no recorded mode change to it\n", (unsigned long long)a);
      std::abort();
    }
    return it->second;
  }
  void add(uint64_t a, const CamBlock& b) {
    CamBlockConfig k{};
    k.fov = b.v[0];
    k.height = b.v[1];
    k.side = b.v[2];
    k.v3 = b.v[3];
    std::memcpy(k.off_level, &b.v[4], 12);
    std::memcpy(k.off_neg, &b.v[7], 12);
    std::memcpy(k.off_pos, &b.v[10], 12);
    auto [it, fresh] = m.emplace(a, k);
    if (!fresh && std::memcmp(&it->second, &k, sizeof k)) {
      std::fprintf(stderr, "camera config %llx: recorded mode change blocks differ\n", (unsigned long long)a);
      std::abort();
    }
  }
};

struct CtrlInputs {
  const ts::Recording& rec;
  std::vector<ts::Call> q1 = calls_if(rec, "cam_q1a8"), q2 = calls_if(rec, "cam_q1ac");
  Nested n_q1 = nested(rec, q1), n_q2 = nested(rec, q2);
  PivotInputs piv{rec};
  Hook ld_h{rec, "fc_load"}, pos{rec, "fc_pos"}, cd{rec, "fc_cd10"}, b170{rec, "fc_b170"}, dc8{rec, "fc_dc8"};
  Hook d7{rec, "fc_d710"}, sc{rec, "swingcam"}, pv{rec, "fc_f790"}, bl{rec, "fc_blend"};
  Hook m1c{rec, "m1_comp"}, m1g{rec, "m1_cfg"};
  bool m1_present = rec.hook_by_name("m1_cfg") != nullptr;
  Hook m2ab{rec, "m2_ab"}, m2m1{rec, "m2_m1"}, m2m2{rec, "m2_m2"}, m2vol{rec, "m2_vol"};
  RecordedMode2Calls m2calls{rec};
  Hook bcfg{rec, "fc_blockcfg"};
  bool m2_present = rec.hook_by_name("m2_vol") != nullptr;
  Hook m3ok{rec, "m3_ok"}, m3pos{rec, "m3_pos"};
  bool m3_present = rec.hook_by_name("m3_pos") != nullptr;
  Hook m6q{rec, "m6_q"}, m6m{rec, "m6_mat"}, m6e{rec, "m6_end"};
  bool m6_present = rec.hook_by_name("m6_end") != nullptr;
  Hook aim_sel{rec, "aim_sel"};
  bool mf_present = rec.hook_by_name("aim_sel") != nullptr;
  SwingInputs sin{rec};
  ModeSelInputs ms{rec};
  FollowControllerGame g;
  RecordedConfigs cfgs;
  CamBlockConfig m1_cfg, m2_cfg_a, m2_cfg_b, m6_cfg, mf_cfg;
  // Sessions recorded before the update input hooks (the fc_load clock dump) or the mode selection hooks lack it.
  bool present = false;

  explicit CtrlInputs(const ts::Recording& r) : rec(r) {
    if (auto* h = rec.hook_by_name("fc_load"))
      for (auto& l : h->dumps) present |= l.label == "clock";
    present = present && ms.present;
  }

  std::array<bool, 2> blend_queries(const ts::Call& c, bool skip) const {
    return camtest::blend_queries(rec, n_q1, n_q2, c, skip);
  }

  // Fills g for the call; returns the reason when the call takes a path that is not ported, else "".
  std::string build(const ts::Call& c, const FollowController& ctrl) {
    static const HeroSwingCameraConfig no_cfg{};
    g = FollowControllerGame{};
    g.configs = &cfgs;
    const ts::Call* ld = ld_h.in(rec, c);
    g.clock_dt = ts::at<double>(ld->pre_dump("clock"), 0);
    g.time_scale = ts::at<float>(ld->pre_dump("scale"), 0);
    g.loading = (ld->pre_regs().rax & 0xff) != 0;
    if (const ts::Call* p = pos.in(rec, c)) g.pos = load<Vec3>(p->pre_dump("p"));
    g.hold = (c.pre_regs().r9 & 0xff) != 0;
    const ts::Call* k = cd.in(rec, c);
    ms.build(*k, g.sel);
    if ((k->post_regs().rax & 0xff) != 0) {
      cfgs.add(load<FollowController>(k->post_dump("ctrl")).cfg, load<CamBlock>(b170.in(rec, c)->pre_dump("b")));
      g.dc8_live = dc8.in(rec, c)->pre_regs().rax != 0;
    }
    const ts::Call* o = d7.in(rec, c);
    auto d7p = load<FollowController>(o->post_dump("ctrl"));
    g.ovr = {(o->post_regs().rax & 0xff) != 0, d7p.out_hold, d7p.override, d7p.h_override};
    size_t after = post_index(rec, *o);
    for (auto& [i, q] : n_q2.all_inside(rec, c))
      if (i > after) {
        g.q1ac = (q->post_regs().rax & 0xff) != 0;
        break;
      }
    bool idle = g.q1ac && !g.loading;
    const int32_t mode = load<FollowController>(k->post_dump("ctrl")).mode;
    if (ctrl.need_handles) return "need_handles";
    if (mode == 0xf && !mf_present) return "mode 0xf without aim_sel";
    if (!idle && mode != 8 && mode != 1 && mode != 2 && mode != 3 && mode != 6 && mode != 7 && mode != 0xf &&
        module_mode(mode))
      return "module of mode " + std::to_string(mode);
    if (ctrl.m19_on) return "mode 0x19 module release";
    if (mode == 1 && !idle) {
      if (!m1_present) return "mode 1 without m1 hooks";
      if (ctrl.m1_block != c.pre_regs().rcx + 0x1a4) {
        std::fprintf(stderr, "mode 1 module block is not mode_blocks[1]\n");
        std::abort();
      }
      const ts::Call* mc = m1c.in(rec, c);
      const ts::Regs& mr = mc->pre_regs();
      g.m1_h = ts::at<uint32_t>(mc->pre_dump("h"), 0);
      g.m1_target = mr.rcx && (ts::at<uint8_t>(mc->pre_dump("fl"), 0) & 1) ? ts::at<float>(mc->pre_dump("v"), 0) : 0.0f;
      m1_cfg = load<CamBlockConfig>(m1g.in(rec, c)->pre_dump("cfg"));
      g.m1_cfg = &m1_cfg;
    }
    if (mode == 2 && !idle) {
      if (!m2_present) return "mode 2 without m2 hooks";
      if (ctrl.m2_block != c.pre_regs().rcx + 0x274) {
        std::fprintf(stderr, "mode 2 module block is not mode_blocks[5]\n");
        std::abort();
      }
      const ts::Call* ab = &m2ab.need(rec, c);
      Mode2Game& m = g.m2;
      m.a_actor = m.a_xf = load<Vec3>(ab->pre_dump("a"));
      m.b_comp = m.b_xf = load<Vec3>(ab->pre_dump("b"));
      m.cm_307 = ts::at<uint8_t>(ab->pre_dump("f"), 0);
      m2calls.begin(c, load<FollowController>(c.post_dump("ctrl")).m2_probe);
      m.calls = &m2calls;
      std::memcpy(m.m1, m2m1.need(rec, c).pre_dump("m").data(), sizeof m.m1);
      std::memcpy(m.m2, m2m2.need(rec, c).pre_dump("m").data(), sizeof m.m2);
      const ts::Call* bc = nullptr;
      for (auto& [i, k] : bcfg.n.all_inside(rec, c))
        if (i > pre_index(rec, *ab)) {
          bc = k;
          break;
        }
      if (!bc) {
        std::fprintf(stderr, "frame %llu: no fc_blockcfg call after m2_ab\n", (unsigned long long)c.frame);
        std::abort();
      }
      m2_cfg_a = load<CamBlockConfig>(bc->pre_dump("a"));
      m.cfg_a = &m2_cfg_a;
      if (bc->pre_regs().r8) {
        m2_cfg_b = load<CamBlockConfig>(bc->pre_dump("b"));
        m.cfg_b = &m2_cfg_b;
      }
      const auto& k = m2vol.need(rec, c).post_dump("k");
      m.h_dd8 = ts::at<uint32_t>(k, 0);
      m.dd8_keep = ts::at<uint8_t>(k, 4);
    }
    if (mode == 3 && !idle) {
      if (!m3_present) return "mode 3 without m3 hooks";
      g.m3.perch_ok = m3ok.in(rec, c) != nullptr;
      g.m3.volume_pos = load<Vec3>(m3pos.need(rec, c).pre_dump("p"));
      const auto& k = m2vol.need(rec, c).post_dump("k");
      g.m3.h_dd8 = ts::at<uint32_t>(k, 0);
      g.m3.dd8_keep = ts::at<uint8_t>(k, 4);
    }
    if (mode == 0xf) {
      g.clock_ui = ts::at<double>(ld->pre_dump("clock_ui"), 0);
      if (!idle) {
        if (ctrl.mf_block != c.pre_regs().rcx + 0x240) {
          std::fprintf(stderr, "mode 0xf module block is not mode_blocks[4]\n");
          std::abort();
        }
        const ts::Call* sel = aim_sel.in(rec, c);
        if (!sel) return "AimMode 0x100000 path (0xf70d40)";
        const ts::Regs& sr = sel->pre_regs();
        g.mf.cfg_addr = sr.rbx;
        g.mf.heavy = sr.rbx - sr.rsi == 0x2f8;
        const ts::Call* bc = nullptr;
        for (auto& [i, k] : bcfg.n.all_inside(rec, c))
          if (i > pre_index(rec, *sel)) {
            bc = k;
            break;
          }
        if (!bc) {
          std::fprintf(stderr, "frame %llu: no fc_blockcfg call after aim_sel\n", (unsigned long long)c.frame);
          std::abort();
        }
        mf_cfg = load<CamBlockConfig>(bc->pre_dump("a"));
        g.mf.cfg = &mf_cfg;
      }
    }
    if (mode == 6 || mode == 7) {
      if (!m6_present) return "mode 6/7 without m6 hooks";
      if (ctrl.m6_block != c.pre_regs().rcx + 0x2a8) {
        std::fprintf(stderr, "mode 6/7 module block is not mode_blocks[6]\n");
        std::abort();
      }
      const ts::Call* q = &m6q.need(rec, c);
      const auto& qd = q->pre_dump("q");
      g.m6.v68 = ts::at<Vec3>(qd, 0);
      g.m6.v74 = ts::at<Vec3>(qd, 0xc);
      g.m6.target = ts::at<Vec3>(qd, 0x24);
      const ts::Call* mm = &m6m.need(rec, c);
      g.m6.mat = load<Mat4>(mm->pre_dump("m"));
      g.m6.e8 = ts::at<uint8_t>(m6e.need(rec, c).pre_dump("e8"), 0);
      const ts::Call* bc = nullptr;
      for (auto& [i, k] : bcfg.n.all_inside(rec, c))
        if (i > pre_index(rec, *mm)) {
          bc = k;
          break;
        }
      if (!bc) {
        std::fprintf(stderr, "frame %llu: no fc_blockcfg call after m6_mat\n", (unsigned long long)c.frame);
        std::abort();
      }
      m6_cfg = load<CamBlockConfig>(bc->pre_dump("a"));
      g.m6.cfg[0] = g.m6.cfg[1] = nullptr;
      g.m6.cfg[mode - 6] = &m6_cfg;
    }
    auto st = sin.build(*sc.in(rec, c));
    if (st == SwingInputs::State::Air) return "SwingCam airborne without airborne hooks";
    if (st == SwingInputs::State::Glide) return "SwingCam wingsuit glide without swx_glide";
    g.swing_cfg = st == SwingInputs::State::Ok ? &sin.cfg : &no_cfg;
    g.swing = sin.g;
    g.swing_world = sin.w;
    const ts::Call* pvc = pv.in(rec, c);
    if (auto no = piv.build(*pvc, load<FollowController>(pvc->pre_dump("ctrl")), g.pivot); !no.empty()) return no;
    const ts::Call* b = bl.in(rec, c);
    auto q = blend_queries(*b, (b->pre_regs().r8 & 0xff) != 0 || load<FollowController>(b->pre_dump("ctrl")).frozen);
    g.query_blend = q[0];
    g.query_out = q[1];
    return "";
  }
};

}  // namespace camtest

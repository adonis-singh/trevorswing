// SwingCam sub-updates (0xf75120 FOV, 0xf76160 X, 0xf76630 Y, 0xf76cf0 Z, 0xf75470 Pitch): recorded module
// state before the call plus dt/active and the config in, whole module (0x308 bytes) after the call
// compared bit for bit. Engine queries made inside a call are replayed from hooks nested in it.
// Recorded with harness/hook/specs/testset/camera.spec.
#include <algorithm>
#include <cstdio>
#include <tuple>
#include <map>
#include <memory>

#include "camera_common.h"

using namespace msm2::camera;

namespace {

struct FrameCtx {
  HeroSwingCameraConfig cfg;
  SwingCamWorld world;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::map<std::string, ts::Checker> total;
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("swingcam")) {
      std::printf("  no camera hooks in this session\n");
      rc = 1;
      continue;
    }
    // Per SwingCam::Update call: config (BaseOffset's cfg argument) and the swing component query.
    auto top = rec.calls("swingcam");
    auto base = rec.calls("swingcam_base");
    auto swing = rec.calls("swingcam_swing");
    camtest::Nested n_base = camtest::nested(rec, base), n_swing = camtest::nested(rec, swing);
    bool has_time = false;
    for (auto& l : rec.hook_by_name("swingcam")->dumps) has_time |= l.label == "time";
    // Frame context per SwingCam::Update call, keyed by its record span.
    std::vector<std::tuple<size_t, size_t, std::unique_ptr<FrameCtx>>> ctxs;
    for (auto& c : top) {
      const ts::Call* b = n_base.inside(rec, c);
      if (!b) continue;  // module inactive this frame: no sub-updates
      auto f = std::make_unique<FrameCtx>();
      f->cfg = camtest::load<HeroSwingCameraConfig>(b->pre_dump("cfg"));
      if (has_time) {
        f->world.clock = ts::at<double>(c.pre_dump("time"), 0);
        f->world.clock_6f8 = ts::at<double>(c.pre_dump("time"), 0x18);
      }
      if (const ts::Call* s = n_swing.inside(rec, c)) {
        f->world.has_swing = true;
        f->world.swing_turn_rate = ts::at<float>(s->pre_dump("swing"), 0x634);
      }
      ctxs.emplace_back(camtest::pre_index(rec, c), camtest::post_index(rec, c), std::move(f));
    }
    auto ctx_of = [&](const ts::Call& c) -> FrameCtx& {
      size_t i = camtest::pre_index(rec, c);
      auto it = std::upper_bound(ctxs.begin(), ctxs.end(), i, [](size_t v, auto& e) { return v < std::get<0>(e); });
      if (it == ctxs.begin() || std::get<1>(*(it - 1)) < i) {
        std::fprintf(stderr, "call at frame %llu outside SwingCam::Update\n", (unsigned long long)c.frame);
        std::abort();
      }
      return *std::get<2>(*(it - 1));
    };

    std::vector<std::string> order;
    std::map<std::string, ts::Checker> per;
    auto run = [&](const char* hook, auto fn) {
      if (!rec.hook_by_name(hook)) return;
      order.push_back(hook);
      ts::Checker& chk = per.emplace(hook, ts::Checker{hook}).first->second;
      for (auto& c : rec.calls(hook)) {
        FrameCtx& f = ctx_of(c);
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        const ts::Regs& r = c.pre_regs();
        fn(m, c, r.xmm_f(1), (r.r8 & 0xff) != 0, f);
        camtest::eq_words(chk, m, want, "m", c.frame);
      }
    };
    run("swingcam_fov", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_Fov(m, dt, act, f.cfg);
    });
    run("swingcam_x", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_XOffset(m, dt, act, f.cfg, f.world);
    });
    run("swingcam_y", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_YOffset(m, dt, act, f.cfg);
    });
    run("swingcam_z", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_ZOffset(m, dt, act, f.cfg);
    });
    bool has_pitch_queries = rec.hook_by_name("cam_follow_active") && rec.hook_by_name("swingcam_pclamp");
    if (!has_pitch_queries) std::printf("  pitch: no follow/clamp query hooks, assuming follow active, no clamp\n");
    auto follow = has_pitch_queries ? rec.calls("cam_follow_active") : std::vector<ts::Call>{};
    auto pclamp = has_pitch_queries ? rec.calls("swingcam_pclamp") : std::vector<ts::Call>{};
    camtest::Nested n_follow = camtest::nested(rec, follow), n_pclamp = camtest::nested(rec, pclamp);
    // Follow-active and pitch-clamp query results nested in one SwingCam_Pitch call.
    auto pitch_world = [&](SwingCamWorld& w, SwingCamWorld::PitchClamp& pc, const ts::Call& c, bool act) {
      if (!has_pitch_queries || !act) return;
      const ts::Call* fa = n_follow.inside(rec, c);
      w.follow_active = fa && (fa->post_regs().rax & 0xff) != 0;
      const ts::Call* cl = n_pclamp.inside(rec, c);
      pc.out = cl->post_regs().xmm_f(0);
      pc.w = ts::at<float>(cl->post_dump("w"), 0);
      pc.pitch = ts::at<float>(cl->post_dump("w"), 4);
      if (pc.w != 0.0f || pc.pitch != 0.0f || pc.out != cl->pre_regs().xmm_f(1)) w.pclamp = &pc;
    };
    run("swingcam_pitch", [&](SwingCam& m, const ts::Call& c, float dt, bool act, FrameCtx& f) {
      SwingCamWorld w = f.world;
      SwingCamWorld::PitchClamp pc;
      pitch_world(w, pc, c, act);
      bool snap = ts::at<uint8_t>(c.pre_dump("snap"), 0) != 0;
      SwingCam_Pitch(m, dt, act, f.cfg, snap, w);
    });
    run("swingcam_roll", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_Roll(m, dt, act, f.cfg, f.world);
    });
    // Blend: dt in xmm3, config in r8; compares the module and the result block.
    if (rec.hook_by_name("swingcam_blend")) {
      order.push_back("swingcam_blend");
      ts::Checker& chk = per.emplace("swingcam_blend", ts::Checker{"swingcam_blend"}).first->second;
      for (auto& c : rec.calls("swingcam_blend")) {
        FrameCtx& f = ctx_of(c);
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto blk = camtest::load<CamBlock>(c.pre_dump("blk"));
        SwingCam_Blend(m, blk, f.cfg, c.pre_regs().xmm_f(3), f.world);
        camtest::eq_words(chk, m, camtest::load<SwingCam>(c.post_dump("m")), "m", c.frame);
        camtest::eq_words(chk, blk, camtest::load<CamBlock>(c.post_dump("blk")), "blk", c.frame);
      }
    }
    // BaseOffset (m rcx, cfg rdx, &m.cam_mat r8, dt xmm3). Airborne frames are not ported: counted as
    // failures without running.
    {
      if (!has_time) std::printf("  base: no clock dump, StateValue times taken from the recorded result\n");
      order.push_back("swingcam_base");
      ts::Checker& chk = per.emplace("swingcam_base", ts::Checker{"swingcam_base"}).first->second;
      uint64_t air = 0;
      auto svs = rec.hook_by_name("statevalue_set") ? rec.calls("statevalue_set") : std::vector<ts::Call>{};
      camtest::Nested n_sv = camtest::nested(rec, svs);
      for (auto& c : base) {
        FrameCtx& f = ctx_of(c);
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        if (m.air) {
          air++;
          chk.checked++;
          chk.failed++;
          continue;
        }
        SwingCamWorld w = f.world;
        const ts::Call* sv = n_sv.inside(rec, c);
        if (sv) w.actor_clock = ts::at<float>(sv->post_dump("sv"), 4);
        if (!has_time) w.clock = w.clock_6f8 = w.actor_clock = want.sub_time;
        SwingCam_BaseOffset(m, f.cfg, c.pre_regs().xmm_f(3), w);
        camtest::eq_words(chk, m, want, "m", c.frame);
      }
      if (air) std::printf("  base: %llu airborne calls not ported (counted as mismatches)\n", (unsigned long long)air);
    }
    // Whole SwingCam::Update (0xf74650): module and result block after the call. Hero state from
    // swingcam_states / swingcam_vel / swingcam_h120 / swingcam_camq; values the update copies unchanged
    // from engine objects (swing component values, matrices, wingsuit state) from the module after the call.
    if (rec.hook_by_name("swingcam_states")) {
      order.push_back("swingcam_update");
      ts::Checker& chk = per.emplace("swingcam_update", ts::Checker{"swingcam_update"}).first->second;
      auto n_st = camtest::nested(rec, rec.calls("swingcam_states"));
      auto n_vel = camtest::nested(rec, rec.calls("swingcam_vel"));
      auto n_h120 = camtest::nested(rec, rec.calls("swingcam_h120"));
      auto n_camq = camtest::nested(rec, rec.calls("swingcam_camq"));
      auto pitch_calls = rec.calls("swingcam_pitch");
      auto n_pitch = camtest::nested(rec, pitch_calls);
      auto svs = rec.hook_by_name("statevalue_set") ? rec.calls("statevalue_set") : std::vector<ts::Call>{};
      auto n_sv = camtest::nested(rec, svs);
      static const HeroSwingCameraConfig no_cfg{};
      uint64_t air = 0;
      for (auto& c : top) {
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        const ts::Regs& r = c.pre_regs();
        float dt = r.xmm_f(1);
        bool act = (r.r8 & 0xff) != 0, snap = (r.r9 & 0xff) != 0;
        CamBlock blk{};
        SwingCamUpdateOut out;
        const ts::Call* st = n_st.inside(rec, c);
        if (!st) {
          SwingCam_Update(m, dt, act, snap, no_cfg, blk, SwingCamUpdateGame{}, SwingCamWorld{}, out);
          camtest::eq_words(chk, m, want, "m", c.frame);
          continue;
        }
        const ts::Call* b = n_base.inside(rec, c);
        if (camtest::load<SwingCam>(b->pre_dump("m")).air) {
          air++;
          chk.checked++;
          chk.failed++;
          continue;
        }
        FrameCtx& f = ctx_of(*b);
        const ts::Regs& sr = st->pre_regs();
        SwingCamUpdateGame g;
        g.swing = sr.r14 != 0;
        g.wsglide = ts::at<uint64_t>(st->pre_dump("wsg"), 0) != 0;
        g.fall_dive = sr.rbx != 0 && ts::at<uint8_t>(st->pre_dump("fall"), 0) != 0;
        g.jump = sr.r15 != 0;
        g.wallrun_idle = sr.r13 != 0;
        g.corner = sr.r12 != 0 || sr.rsi != 0;
        g.hero_flags = ts::at<uint32_t>(st->pre_dump("hflags"), 0);
        g.vel = camtest::load<msm2::Vec3>(n_vel.inside(rec, c)->pre_dump("vel"));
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
        g.h120 = n_h120.inside(rec, c)->pre_regs().rax != 0;
        if (act) g.cam_q = n_camq.inside(rec, c)->pre_regs().xmm_f(0);
        SwingCamWorld w = f.world;
        const ts::Call* sv = n_sv.inside(rec, *b);
        if (sv) w.actor_clock = ts::at<float>(sv->post_dump("sv"), 4);
        if (!has_time) w.clock = w.clock_6f8 = w.actor_clock = camtest::load<SwingCam>(b->post_dump("m")).sub_time;
        SwingCamWorld::PitchClamp pc;
        pitch_world(w, pc, *n_pitch.inside(rec, c), act);
        SwingCam_Update(m, dt, act, snap, f.cfg, blk, g, w, out);
        camtest::eq_words(chk, m, want, "m", c.frame);
        camtest::eq_words(chk, blk, camtest::load<CamBlock>(c.post_dump("blk")), "blk", c.frame);
      }
      if (air) std::printf("  update: %llu airborne calls not ported (counted as mismatches)\n", (unsigned long long)air);
    }
    for (auto& n : order) {
      ts::Checker& chk = per.at(n);
      std::printf("  ");
      if (chk.report()) rc = 1;
      auto& t = total.emplace(n, ts::Checker{n}).first->second;
      t.checked += chk.checked;
      t.failed += chk.failed;
    }
  }
  std::printf("== total\n");
  for (auto& [n, chk] : total) {
    std::printf("  ");
    if (chk.report()) rc = 1;
  }
  return rc;
}

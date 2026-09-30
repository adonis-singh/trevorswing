// SwingCam sub-updates (0xf75120 FOV, 0xf76160 X, 0xf76630 Y, 0xf76cf0 Z, 0xf75470 Pitch): recorded module
// state before the call plus dt/active and the config in, whole module (0x308 bytes) after the call
// compared bit for bit. Engine queries made inside a call are replayed from hooks nested in it.
// Recorded with harness/hook/specs/testset/camera.spec.
#include <algorithm>
#include <cstdio>
#include <tuple>
#include <map>
#include <type_traits>
#include <memory>

#include "inputs.h"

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
    auto glide = camtest::calls_if(rec, "swx_glide");
    camtest::Nested n_base = camtest::nested(rec, base), n_swing = camtest::nested(rec, swing);
    camtest::Nested n_glide = camtest::nested(rec, glide);
    const bool glide_present = rec.hook_by_name("swx_glide") != nullptr;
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
      if (const ts::Call* g = n_glide.inside(rec, c)) {
        f->world.has_glide = true;
        f->world.glide_vel = camtest::load<msm2::Vec3>(g->pre_dump("v"));
        f->world.glide_turn = ts::at<float>(g->pre_dump("t"), 0);
        f->world.glide_state = ts::at<uint8_t>(g->pre_dump("s"), 0);
        f->world.glide_774 = ts::at<float>(g->pre_dump("s"), 4);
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
      std::map<std::string, uint64_t> why;
      for (auto& c : rec.calls(hook)) {
        FrameCtx& f = ctx_of(c);
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        const ts::Regs& r = c.pre_regs();
        if constexpr (std::is_same_v<decltype(fn(m, c, 0.0f, false, f)), std::string>) {
          if (auto no = fn(m, c, r.xmm_f(1), (r.r8 & 0xff) != 0, f); !no.empty()) {
            why[no]++;
            continue;
          }
        } else {
          fn(m, c, r.xmm_f(1), (r.r8 & 0xff) != 0, f);
        }
        camtest::eq_words(chk, m, want, "m", c.frame);
      }
      for (auto& [w, n] : why) {
        std::printf("  %s: %llu calls not ported (%s), counted as mismatches\n", hook, (unsigned long long)n, w.c_str());
        chk.checked += n;
        chk.failed += n;
      }
    };
    run("swingcam_fov", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_Fov(m, dt, act, f.cfg);
    });
    // Wingsuit without swinging reads the glide component (swx_glide, filled into the frame context).
    auto glide_missing = [&](const SwingCam& m) { return !m.swinging && m.wingsuit && !glide_present; };
    run("swingcam_x", [&](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) -> std::string {
      if (glide_missing(m)) return "wingsuit glide without swx_glide";
      SwingCam_XOffset(m, dt, act, f.cfg, f.world);
      return "";
    });
    run("swingcam_y", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_YOffset(m, dt, act, f.cfg);
    });
    run("swingcam_z", [](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) {
      SwingCam_ZOffset(m, dt, act, f.cfg);
    });
    camtest::SwingInputs in(rec);
    if (!in.has_pitch_queries) std::printf("  pitch: no follow/clamp query hooks, assuming follow active, no clamp\n");
    run("swingcam_pitch", [&](SwingCam& m, const ts::Call& c, float dt, bool act, FrameCtx& f) {
      SwingCamWorld w = f.world;
      SwingCamWorld::PitchClamp pc;
      in.pitch_world(w, pc, c, act);
      bool snap = ts::at<uint8_t>(c.pre_dump("snap"), 0) != 0;
      SwingCam_Pitch(m, dt, act, f.cfg, snap, w);
    });
    run("swingcam_roll", [&](SwingCam& m, const ts::Call&, float dt, bool act, FrameCtx& f) -> std::string {
      if (act && glide_missing(m)) return "wingsuit glide without swx_glide";
      SwingCam_Roll(m, dt, act, f.cfg, f.world);
      return "";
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
    // BaseOffset (m rcx, cfg rdx, &m.cam_mat r8, dt xmm3) and its host calls. Airborne calls in sessions
    // without the airborne hooks are counted as failures without running.
    {
      if (!has_time) std::printf("  base: no clock dump, StateValue times taken from the recorded result\n");
      order.push_back("swingcam_base");
      ts::Checker& chk = per.emplace("swingcam_base", ts::Checker{"swingcam_base"}).first->second;
      uint64_t air = 0;
      for (auto& c : base) {
        FrameCtx& f = ctx_of(c);
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        if (m.air && !in.air.present) {
          air++;
          chk.checked++;
          chk.failed++;
          continue;
        }
        SwingCamWorld w = f.world;
        in.clk.fill(w, c);
        if (!has_time) {
          w.clock = w.clock_6f8 = want.sub_time;
          w.actor = ActorClock{0.0f, 0, 0.0, want.sub_time};
          w.actor_live = true;
        }
        in.air.fill(w, c);
        SwingCamAimOut out;
        SwingCam_BaseOffset(m, f.cfg, c.pre_regs().xmm_f(3), w, out);
        if (out.op == SwingCamAimOut::Create) m.h_120 = want.h_120;
        camtest::eq_words(chk, m, want, "m", c.frame);
        if (in.air.present) in.air.check(chk, out, c);
      }
      if (air) std::printf("  base: %llu airborne calls without airborne hooks (counted as mismatches)\n", (unsigned long long)air);
    }
    // Whole SwingCam::Update (0xf74650): module and result block after the call, inputs from inputs.h.
    if (rec.hook_by_name("swingcam_states")) {
      order.push_back("swingcam_update");
      ts::Checker& chk = per.emplace("swingcam_update", ts::Checker{"swingcam_update"}).first->second;
      static const HeroSwingCameraConfig no_cfg{};
      uint64_t air = 0;
      for (auto& c : top) {
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        const ts::Regs& r = c.pre_regs();
        bool act = (r.r8 & 0xff) != 0, snap = (r.r9 & 0xff) != 0;
        CamBlock blk{};
        SwingCamUpdateOut out;
        auto st = in.build(c);
        if (st == camtest::SwingInputs::State::Air || st == camtest::SwingInputs::State::Glide) {
          air++;
          chk.checked++;
          chk.failed++;
          continue;
        }
        bool live = st == camtest::SwingInputs::State::Ok;
        SwingCam_Update(m, r.xmm_f(1), act, snap, live ? in.cfg : no_cfg, blk, in.g, in.w, out);
        if (out.aim.op == SwingCamAimOut::Create) m.h_120 = want.h_120;
        camtest::eq_words(chk, m, want, "m", c.frame);
        if (live && in.air.present) in.air.check(chk, out.aim, *in.base_call);
        if (live) camtest::eq_words(chk, blk, camtest::load<CamBlock>(c.post_dump("blk")), "blk", c.frame);
      }
      if (air) std::printf("  update: %llu airborne calls without airborne hooks (counted as mismatches)\n", (unsigned long long)air);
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

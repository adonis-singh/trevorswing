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

// Calls of one hook by pre record index, for finding the call nested inside another call.
struct Nested {
  std::vector<std::pair<size_t, const ts::Call*>> calls;  // sorted by pre record index
  const ts::Call* inside(const ts::Recording& rec, const ts::Call& outer) const {
    size_t a = camtest::pre_index(rec, outer), b = camtest::post_index(rec, outer);
    auto it = std::upper_bound(calls.begin(), calls.end(), a, [](size_t v, auto& e) { return v < e.first; });
    return it != calls.end() && it->first < b ? it->second : nullptr;
  }
};

Nested nested(const ts::Recording& rec, const std::vector<ts::Call>& calls) {
  Nested n;
  for (auto& c : calls) n.calls.push_back({camtest::pre_index(rec, c), &c});
  return n;
}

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
    Nested n_base = nested(rec, base), n_swing = nested(rec, swing);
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
    Nested n_follow = nested(rec, follow), n_pclamp = nested(rec, pclamp);
    run("swingcam_pitch", [&](SwingCam& m, const ts::Call& c, float dt, bool act, FrameCtx& f) {
      SwingCamWorld w = f.world;
      SwingCamWorld::PitchClamp pc;
      if (has_pitch_queries && act) {
        const ts::Call* fa = n_follow.inside(rec, c);
        w.follow_active = fa && (fa->post_regs().rax & 0xff) != 0;
        const ts::Call* cl = n_pclamp.inside(rec, c);
        pc.out = cl->post_regs().xmm_f(0);
        pc.w = ts::at<float>(cl->post_dump("w"), 0);
        pc.pitch = ts::at<float>(cl->post_dump("w"), 4);
        if (pc.w != 0.0f || pc.pitch != 0.0f || pc.out != cl->pre_regs().xmm_f(1)) w.pclamp = &pc;
      }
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
        auto blk = camtest::load<SwingCamBlock>(c.pre_dump("blk"));
        SwingCam_Blend(m, blk, f.cfg, c.pre_regs().xmm_f(3), f.world);
        camtest::eq_words(chk, m, camtest::load<SwingCam>(c.post_dump("m")), "m", c.frame);
        camtest::eq_words(chk, blk, camtest::load<SwingCamBlock>(c.post_dump("blk")), "blk", c.frame);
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
      Nested n_sv = nested(rec, svs);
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

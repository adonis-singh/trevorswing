// SwingCam sub-updates (0xf75120 FOV, 0xf76160 X, 0xf76630 Y, ...): recorded module state before the
// call plus dt/active and the config in, whole module (0x308 bytes) after the call compared bit for bit.
// Recorded with harness/hook/specs/testset/camera.spec.
#include <cstdio>
#include <map>
#include <memory>

#include "camera_common.h"

using namespace msm2::camera;

namespace {

struct FrameCtx {
  bool has_cfg = false;
  HeroSwingCameraConfig cfg;
  SwingCamWorld world;
};

struct Totals {
  std::map<std::string, ts::Checker> by_fn;
  ts::Checker& operator[](const std::string& n) {
    auto it = by_fn.find(n);
    if (it == by_fn.end()) it = by_fn.emplace(n, ts::Checker{n}).first;
    return it->second;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  Totals total;
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("swingcam")) {
      std::printf("  no camera hooks in this session\n");
      rc = 1;
      continue;
    }
    // Per SwingCam::Update call: config (from BaseOffset's cfg argument) and world queries.
    auto top = rec.calls("swingcam");
    std::map<uint64_t, std::unique_ptr<FrameCtx>> ctx;  // key: SwingCam::Update pre record index
    std::vector<std::pair<size_t, size_t>> spans;
    for (auto& c : top) {
      spans.push_back({camtest::pre_index(rec, c), camtest::post_index(rec, c)});
      ctx[spans.back().first] = std::make_unique<FrameCtx>();
    }
    auto owner = [&](size_t idx) -> FrameCtx* {
      for (auto& [a, b] : spans)
        if (a < idx && idx < b) return ctx[a].get();
      return nullptr;
    };
    for (auto& c : rec.calls("swingcam_base")) {
      FrameCtx* f = owner(camtest::pre_index(rec, c));
      f->cfg = camtest::load<HeroSwingCameraConfig>(c.pre_dump("cfg"));
      f->has_cfg = true;
    }
    for (auto& c : rec.calls("swingcam_swing")) {
      FrameCtx* f = owner(camtest::pre_index(rec, c));
      if (!f) continue;
      f->world.has_swing = true;
      f->world.swing_turn_rate = ts::at<float>(c.pre_dump("swing"), 0x634);
    }

    std::map<std::string, ts::Checker> per;
    auto run = [&](const char* hook, auto fn) {
      ts::Checker& chk = per.emplace(hook, ts::Checker{hook}).first->second;
      for (auto& c : rec.calls(hook)) {
        FrameCtx* f = owner(camtest::pre_index(rec, c));
        auto m = camtest::load<SwingCam>(c.pre_dump("m"));
        auto want = camtest::load<SwingCam>(c.post_dump("m"));
        const ts::Regs& r = c.pre_regs();
        fn(m, r, *f);
        camtest::eq_words(chk, m, want, "m", c.frame);
      }
    };
    run("swingcam_fov", [](SwingCam& m, const ts::Regs& r, FrameCtx& f) {
      SwingCam_Fov(m, r.xmm_f(1), r.r8 & 0xff, f.cfg);
    });
    run("swingcam_x", [](SwingCam& m, const ts::Regs& r, FrameCtx& f) {
      SwingCam_XOffset(m, r.xmm_f(1), r.r8 & 0xff, f.cfg, f.world);
    });
    run("swingcam_y", [](SwingCam& m, const ts::Regs& r, FrameCtx& f) {
      SwingCam_YOffset(m, r.xmm_f(1), r.r8 & 0xff, f.cfg);
    });
    run("swingcam_z", [](SwingCam& m, const ts::Regs& r, FrameCtx& f) {
      SwingCam_ZOffset(m, r.xmm_f(1), r.r8 & 0xff, f.cfg);
    });
    for (auto& [n, chk] : per) {
      std::printf("  ");
      if (chk.report()) rc = 1;
      total[n].checked += chk.checked;
      total[n].failed += chk.failed;
    }
  }
  std::printf("== total\n");
  for (auto& [n, chk] : total.by_fn) {
    std::printf("  ");
    if (chk.report()) rc = 1;
  }
  return rc;
}

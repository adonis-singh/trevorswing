// HeroStateWebZip processor: vf22 duration, vf23 motion setup (0x1391670), vf25 per-frame motion (0x1391b30).
// Per call: recorded pre-state in, port output and post-state compared bit for bit.
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

static void check_proc(ts::Checker& chk, const WebZipProc& got, std::span<const uint8_t> want, uint64_t f) {
  WebZipProc w = zt::load<WebZipProc>(want);
  zt::eq_vec(chk, got.vin, w.vin, "vin", f);
  zt::eq_vec(chk, got.vel, w.vel, "vel", f);
  chk.eq_f32(got.g, w.g, "g", f);
  chk.eq_f32(got.a, w.a, "a", f);
  chk.eq_f32(got.floor, w.floor, "floor", f);
  chk.eq_f32(got.T, w.T, "T", f);
  chk.eq_f32(got.max_drop, w.max_drop, "max_drop", f);
  chk.eq_f32(got.max_rise, w.max_rise, "max_rise", f);
  chk.eq_f32(got.rise, w.rise, "rise", f);
  chk.eq_bytes({(const uint8_t*)&got, sizeof got}, want.first(sizeof got), "proc bytes", f);
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker setup{"zip_setup"}, dur{"zip_duration"}, motion{"zip_motion"};
  uint64_t n_setup = 0, n_motion = 0, n_rootmotion = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, setup, dur, motion);
    auto rec = ts::Recording::load(dir, {"zip_falldata", "zip_motion", "zip_setup"});
    if (!rec.hook_by_name("zip_setup")) continue;
    auto fall = rec.calls("zip_falldata");
    for (auto& c : rec.calls("zip_setup")) {
      WebZipProc p = zt::load<WebZipProc>(c.pre_dump("proc"));
      HeroSlingData s = zt::load<HeroSlingData>(c.pre_dump("sling"));
      std::vector<HeroSlingFallData> arr;
      if (const ts::Call* fc = zt::inner(rec, fall, c)) {
        uint32_t i = (uint32_t)fc->pre_regs().rdx;
        arr.resize(i + 1);
        arr[i] = zt::load<HeroSlingFallData>(fc->post_dump("elem"));
      }
      s.FallDataReZip = arr.data();
      WebZipProc d = p;
      uint64_t vt = ts::at<uint64_t>(c.pre_dump("proc"), 0) - rec.image_base;
      if (vt == kVtAutoLaunchSling) SetDurationAutoLaunchSling(d);
      else if (vt == kVtWebZip) SetDuration(d, s);
      else __builtin_trap();
      dur.eq_f32(d.T, p.T, "T", c.frame);
      SetupMotion(p, s, zt::vec(c.pre_dump("pos")));
      check_proc(setup, p, c.post_dump("proc"), c.frame);
      n_setup++;
    }
    for (auto& c : rec.calls("zip_motion")) {
      WebZipProc p = zt::load<WebZipProc>(c.pre_dump("proc"));
      if (p.root_motion) n_rootmotion++;
      float dt = c.pre_regs().xmm_f(2);
      auto mover = c.pre_dump("mover");
      auto xform = c.pre_dump("xform");
      GroundClamp g{ts::at<uint8_t>(mover, 0x460 - 0x398) != 0, ts::at<float>(mover, 0), ts::at<float>(xform, 0x34)};
      motion.eq_u32(__builtin_bit_cast(uint32_t, ts::at<float>(c.pre_dump("gtol"), 0)),
                    __builtin_bit_cast(uint32_t, kGroundClampDepth), "ground clamp depth", c.frame);
      Mat4 M = zt::load<Mat4>(xform);
      Vec3 disp = Motion(p, dt, &g, Vec3{0, 0, 0}, M);
      zt::eq_vec(motion, disp, zt::vec(c.post_dump("disp")), "disp", c.frame);
      check_proc(motion, p, c.post_dump("proc"), c.frame);
      n_motion++;
    }
  }
  std::printf("zip calls: %llu setup, %llu motion (%llu with root motion, not replayable)\n",
              (unsigned long long)n_setup, (unsigned long long)n_motion, (unsigned long long)n_rootmotion);
  int r = setup.report();
  r |= dur.report();
  r |= motion.report();
  return r;
}

// HeroStateWebZipLocal vf19 0x1394c10's camera re-aim (WebZip_CameraReaim) and the TargetSettle HeroCameraManager
// 0x105fa00 builds from its description (FollowModifierTargetSettle_Create), against the recorded entry effects
// (zip_effects): the driver's +0x310, whether 0x105fce0 is called (zip_cam_mod2), and the first recorded update
// pre-state of the TargetSettle it created (mod_tsettle; words the init never writes are masked, start_time is
// the recorded one). Inputs: the driver pre-state, the HeroCameraManager vf16 matrix read inside (cam_matrix),
// SwingCam's state (the last swingcam post-state) and the ground camera asset (cam_sel refs, cam_settings image).
// Entry effects that return before the re-aim (the +0x305 timer) must not call 0x105fce0 or write +0x310.
#include <cstdio>
#include <cstring>

#include "inputs.h"
#include "msm2/zip.h"

namespace {

using namespace camtest;

// Words of FollowModSettle the init writes (0x9ad000 from +0x48, 0x9b03d0), byte masks for the partly written
// ones; the debug name +0x1c4.. is not kept.
uint32_t InitMask(size_t off) {
  if (off < 0x48 || off == 0x4c || (off >= 0x1c4 && off < 0x2c8) || off == 0x2dc) return 0;
  if (off == 0xb8 || off == 0x138) return 0xff;
  if (off == 0x1bc) return 0xffff00ff;
  return 0xffffffff;
}

void CheckInit(ts::Checker& chk, const FollowModSettle& got, const FollowModSettle& want, uint64_t frame) {
  chk.checked++;
  uint32_t g[sizeof got / 4], w[sizeof want / 4];
  std::memcpy(g, &got, sizeof got);
  std::memcpy(w, &want, sizeof want);
  int bad = 0;
  for (size_t i = 0; i < sizeof got / 4; i++) {
    const uint32_t m = InitMask(i * 4);
    if ((g[i] & m) == (w[i] & m)) continue;
    if (chk.failed < 20 && bad < 6)
      std::printf("  %s frame %llu settle+0x%zx: got %08x want %08x\n", chk.name.c_str(), (unsigned long long)frame,
                  i * 4, g[i] & m, w[i] & m);
    bad++;
  }
  if (bad) chk.failed++;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"override"};
  int rc = 0;
  for (auto& dir : sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    auto eff = calls_if(rec, "zip_effects");
    if (eff.empty()) {
      std::printf("  no web-zip entry effects in this session\n");
      continue;
    }
    Hook cm{rec, "cam_matrix"}, mod2{rec, "zip_cam_mod2"};
    auto sc = rec.calls("swingcam"), ts_calls = rec.calls("mod_tsettle");
    std::vector<size_t> sc_post, ts_pre;
    for (auto& c : sc) sc_post.push_back(post_index(rec, c));
    for (auto& c : ts_calls) ts_pre.push_back(pre_index(rec, c));
    // The ground camera asset (0x107d9e0, +0x140 of the settings references) and its image.
    auto sel = calls_if(rec, "cam_sel");
    const uint64_t ground = sel.empty() ? 0 : ts::at<uint64_t>(sel.front().pre_dump("refs"), 0);
    const FollowCameraUserConfig* gcfg = nullptr;
    FollowCameraUserConfig img{};
    for (auto& k : calls_if(rec, "cam_settings"))
      if (k.pre_regs().rdx == ground) {
        img = load<FollowCameraUserConfig>(k.pre_dump("s"));
        gcfg = &img;
        break;
      }
    ts::Checker chk{"override"};
    uint64_t skipped = 0;
    for (auto& e : eff) {
      auto d = load<zip::WebZipDrv>(e.pre_dump("drv"));
      auto post = load<zip::WebZipDrv>(e.post_dump("drv"));
      const ts::Call* m2 = mod2.in(rec, e);
      const ts::Call* mat = cm.in(rec, e);
      const bool timer = d.f305 && !(d.u2e0 < -1e30f || d.u2e0 > -1e30f);
      if (timer || d.full_dir || !mat) {
        chk.checked++;
        if (m2 || post.f310 != d.f310) {
          std::printf("  frame %llu: entry effects without the re-aim called 0x105fce0 or wrote +0x310\n",
                      (unsigned long long)e.frame);
          chk.failed++;
        }
        continue;
      }
      if (d.f309 || d.f2fc || d.f2fd) {
        skipped++;
        continue;
      }
      if (!gcfg) {
        std::printf("  frame %llu: no image of the ground camera asset %llx (no cam_sel hook, or never applied)\n",
                    (unsigned long long)e.frame, (unsigned long long)ground);
        chk.checked++;
        chk.failed++;
        continue;
      }
      auto si = std::upper_bound(sc_post.begin(), sc_post.end(), pre_index(rec, e)) - sc_post.begin();
      SwingCam s = load<SwingCam>(sc[si - 1].post_dump("m"));
      WebZipReaimIn in{};
      in.dir = d.dir;
      in.target = d.target;
      in.f305 = d.f305;
      in.camera = load<Mat4>(mat->post_dump("m"));
      in.default_pitch = gcfg->VelocityFollowData.DefaultPitch;
      in.swing_flag = s.was_active;
      in.sc_w = s.pclamp_w;
      in.sc_pitch = s.pclamp_pitch;
      WebZipReaimOut o = WebZip_CameraReaim(in);
      eq_words(chk, uint32_t(o.f310), uint32_t(post.f310), "f310", e.frame);
      eq_words(chk, uint32_t(o.add), uint32_t(m2 != nullptr), "0x105fce0 called", e.frame);
      if (!o.add || !m2 || !ts::at<uint32_t>(m2->post_dump("h"), 0)) continue;
      auto ti = std::upper_bound(ts_pre.begin(), ts_pre.end(), post_index(rec, e)) - ts_pre.begin();
      if (ti == (ptrdiff_t)ts_calls.size()) continue;  // the session ends before its first update
      auto want = load<FollowModSettle>(ts_calls[ti].pre_dump("mod"));
      CheckInit(chk, FollowModifierTargetSettle_Create(o.desc, 0, want.tf.start_time), want, e.frame);
    }
    if (skipped) std::printf("  %llu entry effects on the entity / force-return path (0x1060330), not checked\n", (unsigned long long)skipped);
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  total.report();
  return rc;
}

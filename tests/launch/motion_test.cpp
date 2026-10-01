// Differential test of the exit direction part of HeroStateZipToPointLaunchLocal::UpdateMotion 0x13ab400.
// Each recorded call is replayed from the driver at entry with the processor target (vf22 0x1398fd0), the
// hero position, dt, the launch window (0x13a0000) and the stick query (0x144e060) replayed from their
// hooks. The jump press is inferred from PressTimer going from 1e30 to 0. Compared: driver +0x300..+0x324,
// +0x388, +0x390 after the call.
#include <cstdio>
#include <cstring>

#include "msm2/launch.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

// First call of `cs` whose pre record lies inside the call `outer`.
const ts::Call* first_inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  for (auto& c : cs)
    if (pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) return &c;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pl_motion")) {
      std::printf("%s: no launch hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_motion " + dir};
    auto motions = rec.calls("pl_motion");
    auto targets = rec.calls("pl_target");
    auto windows = rec.calls("pl_window");
    auto sticks = rec.calls("stick_world_dir");
    int nWindow = 0, nStick = 0, nPress = 0, nSteer = 0, nClamp = 0, nBack = 0;
    for (auto& c : motions) {
      auto d0 = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      auto d1 = load<ZipToPointLaunchLocal>(c.post_dump("drv"));
      const ts::Call* tg = first_inside(targets, c);
      const ts::Call* wn = first_inside(windows, c);
      if (!tg || !wn) {
        std::fprintf(stderr, "frame %llu: pl_motion without processor target or window call\n",
                     (unsigned long long)c.frame);
        std::abort();
      }
      auto p = load<ZipToPointLaunch>(tg->pre_dump("proc"));
      MotionInputs in{};
      auto xf = c.pre_dump("xform");
      in.HeroPos = {ts::at<float>(xf, 0x30), ts::at<float>(xf, 0x34), ts::at<float>(xf, 0x38)};
      in.Dt = c.pre_regs().xmm_f(1);
      const bool window = (wn->post_regs().rax & 0xff) != 0;
      chk.eq_u32(WindowPhase(p), window, "0x13a0000(p, 0) window", c.frame);
      if (window && !(d0.Flags3a7 & 0x40)) {
        const ts::Call* st = first_inside(sticks, c);
        if (!st || pre_ix(*st) < pre_ix(*wn)) {
          std::fprintf(stderr, "frame %llu: open window without a stick query\n", (unsigned long long)c.frame);
          std::abort();
        }
        auto sd = st->post_dump("dir");
        in.StickDir = {ts::at<float>(sd, 0), ts::at<float>(sd, 4), ts::at<float>(sd, 8)};
        in.StickMag = ts::at<float>(st->post_dump("mag"), 0);
        nStick++;
      }
      const float k1e30 = __builtin_bit_cast(float, 0x7149f2cau);
      in.Pressed = d0.PressTimer == k1e30 && d1.PressTimer == 0.0f;
      nWindow += window;
      nPress += in.Pressed;

      ZipToPointLaunchLocal d = d0;
      UpdateExitDir(d, p, in);
      if (window && !(d0.Flags3a7 & 0x40) && in.StickMag > 0.05f) {
        if (d.Stick < 0) nBack++;
        else if (!std::memcmp(&d.ExitDir, &in.StickDir, 12)) nSteer++;
        else nClamp++;
      }
      uint64_t f = c.frame;
      auto bytes = [](const auto& v) { return std::span<const uint8_t>((const uint8_t*)&v, sizeof(v)); };
      chk.eq_f32(d.TargetDistXZ, d1.TargetDistXZ, "+0x390 target distance", f);
      chk.eq_bytes(bytes(d.DirToTarget), bytes(d1.DirToTarget), "+0x300 dir to target", f);
      chk.eq_bytes(bytes(d.BaseExitDir), bytes(d1.BaseExitDir), "+0x30c base exit dir", f);
      chk.eq_bytes(bytes(d.ExitDir), bytes(d1.ExitDir), "+0x318 exit dir", f);
      chk.eq_f32(d.Stick, d1.Stick, "+0x324 stick", f);
      chk.eq_f32(d.PressTimer, d1.PressTimer, "+0x388 press timer", f);
    }
    std::printf("%s: %zu UpdateMotion calls, %d with the window open, %d stick queries (%d steer, %d clamped, "
                "%d back), %d presses\n",
                dir.c_str(), motions.size(), nWindow, nStick, nSteer, nClamp, nBack, nPress);
    if (motions.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_motion: no UpdateMotion calls in the test set\n");
    return 1;
  }
  return rc;
}

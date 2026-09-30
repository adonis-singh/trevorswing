// Camera stick input 0x3345800 (FollowCameraMover_Input): recorded mover before the call plus the input
// gate, the two action values and the invert settings (mid-function hooks mover_gate / mover_act_x /
// mover_act_y / mover_inv, nested in the call) in, whole mover (0x3d8 bytes) after the call compared bit
// for bit. The globals img+0xbb50cf8/cf9 come from the `g` dump; sessions recorded before it existed take
// the first from the mover's post +0x39a copy and take the second as set (its value in camera-stick1).
#include <algorithm>
#include <cstdio>
#include <map>

#include "camera_common.h"

using namespace msm2::camera;

namespace {

uint32_t bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

// Pre-only calls of one hook by pre record index.
struct Nested {
  std::vector<std::pair<size_t, const ts::Call*>> calls;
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
  ts::Checker total{"mover_input"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mover_act_x")) {
      std::printf("  no camera stick hooks in this session\n");
      rc = 1;
      continue;
    }
    bool has_g = false;
    for (auto& l : rec.hook_by_name("mover_input")->dumps) has_g |= l.label == "g";
    auto top = rec.calls("mover_input");
    auto gate = rec.calls("mover_gate"), ax = rec.calls("mover_act_x"), ay = rec.calls("mover_act_y"),
         inv = rec.calls("mover_inv");
    Nested n_gate = nested(rec, gate), n_ax = nested(rec, ax), n_ay = nested(rec, ay), n_inv = nested(rec, inv);
    ts::Checker chk{"mover_input"};
    for (auto& c : top) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto want = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      CameraStickInput in;
      const ts::Call* g = n_gate.inside(rec, c);
      in.device = g != nullptr;
      if (g) {
        in.gate = (g->pre_regs().rax & 0xff) != 0;
        in.act_x = n_ax.inside(rec, c)->pre_regs().xmm_f(0);
        in.act_y = -n_ay.inside(rec, c)->pre_regs().xmm_f(0);
        float x0 = in.gate ? in.act_x : 0.0f, y0 = in.gate ? -in.act_y : 0.0f;
        auto xy = n_inv.inside(rec, c)->pre_dump("xy");
        in.invert_x = bits(ts::at<float>(xy, 0)) != bits(x0);
        in.invert_y = bits(ts::at<float>(xy, 4)) != bits(y0);
      }
      if (has_g) {
        in.unclamped = ts::at<uint8_t>(c.pre_dump("g"), 0) != 0;
        in.snap = ts::at<uint8_t>(c.pre_dump("g"), 1) != 0;
      } else {
        in.unclamped = want.f39a != 0;
        in.snap = true;
      }
      FollowCameraMover_Input(mv, in);
      camtest::eq_words(chk, mv, want, "mv", c.frame);
    }
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}

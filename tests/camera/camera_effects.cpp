// Camera effects on the camera actor's transform: CameraRollEffect apply batch 0x9bdfb0 (fx_roll) and remove
// 0x9bdd90 (fx_roll_rm), CameraPitchEffect apply 0x9bd580 (fx_pitch) and remove 0x9bd370 (fx_pitch_rm). Recorded
// pre component, actor transform and dt (xmm2) in; the spring gate 0x2983a60 results nested in the call (fx_active,
// none = the actor lacks component 0xbae3190 = active); the component (apply) and the transform compared with
// the post dumps.
#include <cstdio>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

// The gate result of an apply call: true without a nested query; every query of one call must agree.
bool gate(const ts::Recording& rec, const camtest::Hook& h, const ts::Call& c, ts::Checker& chk) {
  bool active = true, first = true;
  for (auto& [i, k] : h.n.all_inside(rec, c)) {
    const bool a = (k->post_regs().rax & 0xff) != 0;
    if (!first && a != active) chk.eq_u32(a, active, "gate disagrees within one call", c.frame);
    active = a;
    first = false;
  }
  return active;
}

template <class E, class Apply, class Remove>
void run(const ts::Recording& rec, const char* apply_hook, const char* remove_hook, ts::Checker& chk, Apply apply,
         Remove remove) {
  const camtest::Hook gates{rec, "fx_active"};
  uint64_t n_apply = 0, n_remove = 0, n_snap = 0;
  for (auto& c : rec.calls(apply_hook)) {
    const ts::Regs& r = c.pre_regs();
    if ((r.rdx & 0xffffffff) != 1) {
      chk.eq_u32(uint32_t(r.rdx), 1, "component count", c.frame);
      continue;
    }
    E e = camtest::load<E>(c.pre_dump("c"));
    const bool active = gate(rec, gates, c, chk);
    n_snap += !active;
    const Mat4 m = apply(e, camtest::load<Mat4>(c.pre_dump("m")), r.xmm_f(2), active);
    camtest::eq_words(chk, e, camtest::load<E>(c.post_dump("c")), "component", c.frame);
    camtest::eq_words(chk, m, camtest::load<Mat4>(c.post_dump("m")), "transform", c.frame);
    n_apply++;
  }
  for (auto& c : rec.calls(remove_hook)) {
    const ts::Regs& r = c.pre_regs();
    if ((r.rdx & 0xffffffff) != 1) {
      chk.eq_u32(uint32_t(r.rdx), 1, "component count", c.frame);
      continue;
    }
    const E e = camtest::load<E>(c.pre_dump("c"));
    const Mat4 m = remove(e, camtest::load<Mat4>(c.pre_dump("m")));
    camtest::eq_words(chk, m, camtest::load<Mat4>(c.post_dump("m")), "transform", c.frame);
    n_remove++;
  }
  std::printf("  %s: %llu applies (%llu snapped), %llu removes\n", apply_hook, (unsigned long long)n_apply,
              (unsigned long long)n_snap, (unsigned long long)n_remove);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker t_roll{"effects_roll"}, t_pitch{"effects_pitch"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("fx_roll")) {
      std::printf("  no camera effect hooks in this session\n");
      rc = 1;
      continue;
    }
    ts::Checker roll{"effects_roll"}, pitch{"effects_pitch"};
    run<CameraRollEffect>(rec, "fx_roll", "fx_roll_rm", roll, CameraRollEffect_Apply, CameraRollEffect_Remove);
    run<CameraPitchEffect>(rec, "fx_pitch", "fx_pitch_rm", pitch, CameraPitchEffect_Apply, CameraPitchEffect_Remove);
    roll.report();
    pitch.report();
    t_roll.checked += roll.checked, t_roll.failed += roll.failed;
    t_pitch.checked += pitch.checked, t_pitch.failed += pitch.failed;
  }
  std::printf("== total\n");
  rc |= t_roll.report();
  rc |= t_pitch.report();
  return rc;
}

// CameraTargetBlender update 0x33343f0 (ctb_update): recorded pre blender, owner matrix and the engine reads
// taken right after each call (ctb_dt State_Dt, ctb_p / ctb_m / ctb_v target vf 0x50 / 0x58 / 0x60 on the
// holding path, ctb_o / ctb_m2 / ctb_v2 / ctb_vel vf 0x98 / 0x58 / 0x60 / 0x68 in the tracking step) in,
// blender and returned position compared bit for bit with the post dumps.
#include <cstdio>
#include <set>

#include "camera_common.h"
#include "msm2/camera_target.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

// The call of a mid-function hook inside `outer` on the same thread.
const ts::Call* inner(const ts::Recording& rec, const camtest::Nested& n, const ts::Call& outer) {
  for (auto& [i, k] : n.all_inside(rec, outer))
    if (k->pre->tid == outer.pre->tid) return k;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"target_blender"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("ctb_update")) {
      std::printf("  no CameraTargetBlender hooks in this session\n");
      rc = 1;
      continue;
    }
    auto up = rec.calls("ctb_update"), dts = rec.calls("ctb_dt"), p = rec.calls("ctb_p"), m = rec.calls("ctb_m"),
         v = rec.calls("ctb_v"), o = rec.calls("ctb_o"), m2 = rec.calls("ctb_m2"), v2 = rec.calls("ctb_v2"),
         vel = rec.calls("ctb_vel");
    auto n_dt = camtest::nested(rec, dts), n_p = camtest::nested(rec, p), n_m = camtest::nested(rec, m),
         n_v = camtest::nested(rec, v), n_o = camtest::nested(rec, o), n_m2 = camtest::nested(rec, m2),
         n_v2 = camtest::nested(rec, v2), n_vel = camtest::nested(rec, vel);
    ts::Checker chk{"target_blender"};
    std::set<uint64_t> vts;
    uint64_t tracking = 0, holding = 0;
    for (auto& c : up) {
      const ts::Regs& r = c.pre_regs();
      auto b = camtest::load<CameraTargetBlender>(c.pre_dump("b"));
      CameraTargetGame g{};
      g.has_target = r.r8 != 0;
      g.hold_req = (r.r9 & 0xff) != 0;
      g.actor = camtest::load<Mat4>(c.pre_dump("am"));
      if (g.has_target) vts.insert(ts::at<uint64_t>(c.pre_dump("tgt"), 0) - rec.image_base);
      g.dt = inner(rec, n_dt, c)->pre_regs().xmm_f(0);
      if (const ts::Call* k = inner(rec, n_p, c)) g.pos = camtest::load<Vec3>(k->pre_dump("p"));
      if (const ts::Call* k = inner(rec, n_m, c)) std::memcpy(&g.mat, k->pre_dump("m").data(), 0x30);
      if (const ts::Call* k = inner(rec, n_v, c)) g.up = camtest::load<Vec3>(k->pre_dump("v"));
      if (const ts::Call* k = inner(rec, n_o, c)) {
        g.offset = camtest::load<Vec3>(k->pre_dump("o"));
        g.mat = camtest::load<Mat4>(inner(rec, n_m2, c)->pre_dump("m"));
        g.up = camtest::load<Vec3>(inner(rec, n_v2, c)->pre_dump("v"));
        g.vel = camtest::load<Vec3>(inner(rec, n_vel, c)->pre_dump("v"));
        tracking++;
      } else if (g.has_target) {
        holding++;
      }
      Vec3 out = CameraTargetBlender_Update(b, g);
      camtest::eq_words(chk, b, camtest::load<CameraTargetBlender>(c.post_dump("b")), "blender", c.frame);
      camtest::eq_words(chk, out, camtest::load<Vec3>(c.post_dump("out")), "out", c.frame);
    }
    std::printf("  %zu updates (%llu tracking, %llu holding), CameraTarget vtables:", up.size(),
                (unsigned long long)tracking, (unsigned long long)holding);
    for (uint64_t vt : vts) std::printf(" %llx", (unsigned long long)vt);
    std::printf("\n");
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}

// swing_physics: the port of HeroStateSwingLocal::Physics (0x1334640) on every recorded call, world queries
// answered from the recording, compared bit for bit with the recorded outputs: every driver word (pointer
// words excepted), the displacement, the camera hint, the tracker flags, the query sequence.
#include <cstdio>
#include <cstring>

#include "compare.h"
#include "oracle.h"

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swing_physics"};
  ts::FieldStats st;
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::physics_cases(rec);
    uint64_t before = chk.failed, n0 = chk.checked;
    for (auto& c : cases) {
      auto& w = ts::physics_world();
      w.load(c);
      ts::query_replay().reset(&c);
      ts::ReplayWorld world;
      msm2::SwingEnv env = ts::physics_env(c, w, &world);
      auto& d = *reinterpret_cast<msm2::SwingDriver*>(w.drv);
      msm2::Vec3 disp = msm2::Swing_Physics(d, env, c.dt);
      auto& q = ts::query_replay();
      chk.eq_u32((uint32_t)(q.errors + q.leftover()), 0, "world query count", c.frame);
      ts::compare_drv(chk, st, {w.drv, 0x730}, c.drv_post, c.frame);
      chk.eq_f32(disp.x, c.disp[0], "disp.x", c.frame);
      chk.eq_f32(disp.y, c.disp[1], "disp.y", c.frame);
      chk.eq_f32(disp.z, c.disp[2], "disp.z", c.frame);
      chk.eq_bytes({w.camera + 0x14c, 16}, c.camhint_post, "camhint", c.frame);
      uint32_t t76c;
      std::memcpy(&t76c, w.trk + 0x76c, 4);
      chk.eq_u32(t76c, c.trk76c_post, "trk+0x76c", c.frame);
    }
    std::printf("%s: %zu Physics calls, %llu checks, %llu mismatches\n", dir.c_str(), cases.size(),
                (unsigned long long)(chk.checked - n0), (unsigned long long)(chk.failed - before));
  }
  st.print("swing_physics");
  return chk.report();
}

// swing_motion: the port of HeroStateSwingLocal::UpdateMotion (0x133b2b0) on every recorded call, engine
// services answered from the recording, compared bit for bit with the recorded outputs: every driver word
// (pointer words excepted), the actor transform, the processor, the HeroStateSwingAction fields, the camera
// hint, the tracker flags, the steep-upswing byte, the pitch messages and the service call sequence.
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "port_motion_run.h"

using swingtest::Vec3;

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swing_motion"};
  ts::FieldStats st;
  std::map<std::string, uint64_t> cover;
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::motion_cases(rec);
    uint64_t before = chk.failed, n0 = chk.checked;
    uint32_t last_frame = 0;
    for (auto& c : cases) {
      {
        const auto& a = *reinterpret_cast<const msm2::SwingDriver*>(c.drv.data());
        const auto& b = *reinterpret_cast<const msm2::SwingDriver*>(c.drv_post.data());
        auto tr = [&](const char* n, int x, int y) {
          cover[std::string(n) + " " + std::to_string(x) + "->" + std::to_string(y)]++;
          if (x != y && std::getenv("COVER_FRAMES")) printf("  frame %u: %s %d->%d\n", c.frame, n, x, y);
        };
        if (std::getenv("COVER_FRAMES") && c.frame != last_frame + 1)
          printf("  frame %u: swing start, loop %d, vel.y %g\n", c.frame, a.loop, a.vel.y);
        last_frame = c.frame;
        tr("mode", a.mode, b.mode);
        tr("facing_mode", (int8_t)a.facing_mode.value, (int8_t)b.facing_mode.value);
        tr("anim_stage", (int8_t)a.anim_stage.value, (int8_t)b.anim_stage.value);
        tr("loop/loop_done", a.loop * 2 + a.loop_done, b.loop * 2 + b.loop_done);
        cover["entry_blend < 1"] += 1.0f > a.entry_blend;
        cover["f57c < 0"] += 0.0f > a.f57c;
        cover["steep upswing flag"] += c.f110_post != 0;
        cover["pitch_cat change"] += a.pitch_cat != 0xff && a.pitch_cat != b.pitch_cat;
        cover["impact sent"] += !a.impact_sent && b.impact_sent;
        cover["mover contact"] += reinterpret_cast<const msm2::MoverStandard*>(c.phys.mover.data())->contact != 0;
        cover["platforms"] += c.phys.plat != 0;
        cover["stick_turn"] += a.stick_turn != 0;
        cover["pull back (input < 0)"] += b.input < 0.0f;
        cover["far_below"] += b.far_below != 0;
        cover["collider stuck timer"] += b.collider.stuckTime != 0.0f;
        cover["collider line read"] += 0.0f > a.collider.lineFraction && !(0.0f > b.collider.lineFraction);
        cover["collider line blocked"] += b.collider.lineBlockedTime != 0.0f;
        const float sp2 = (b.vel.x * b.vel.x + b.vel.y * b.vel.y) + b.vel.z * b.vel.z;
        cover["rest: |90 - arc| < 5"] += std::fabs(90.0f - b.arc) < 5.0f;
        cover["rest: speed < 3"] += sp2 < 9.0f;
        cover["rest: both"] += std::fabs(90.0f - b.arc) < 5.0f && sp2 < 9.0f;
        if (sp2 < 9.0f) {
          char h[64];
          std::snprintf(h, sizeof h, "rest: slow, arc %03d mode %d", (int)(b.arc / 10) * 10, b.mode);
          cover[h]++;
        }
        if (a.anim_hash != b.anim_hash) {
          char h[48];
          std::snprintf(h, sizeof h, "anim_hash -> 0x%08x", b.anim_hash);
          cover[h]++;
        }
      }
      swingtest::run_port_case(c, chk, st);
    }
    std::printf("%s: %zu UpdateMotion calls, %llu checks, %llu mismatches\n", dir.c_str(), cases.size(),
                (unsigned long long)(chk.checked - n0), (unsigned long long)(chk.failed - before));
  }
  st.print("swing_motion");
  std::printf("coverage (calls):\n");
  for (auto& [what, n] : cover) std::printf("  %-36s %llu\n", what.c_str(), (unsigned long long)n);
  return chk.report();
}

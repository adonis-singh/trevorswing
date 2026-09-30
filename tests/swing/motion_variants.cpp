// swing_motion_variants: UpdateMotion branches the recordings do not reach. Each recorded case is run with
// mutated pre states (facing mode, swing animation stage, swing mode, loop-de-loop flags, stick turn, the
// HeroCharacter "hanging" bits) through the original 0x133b2b0 (oracle), and the port is compared bit for
// bit with the original's outputs. World queries are answered from the recorded queue in call order for both
// (a mutated path can ask more or fewer); a variant whose original run makes a different sequence of
// UpdateMotion's own stubbed calls is not compared and is counted as unusable.
#include <cstddef>
#include <cstdlib>
#include <cstdio>
#include <map>
#include <string>

#include "common.h"
#include "port_motion_run.h"

namespace {

msm2::SwingDriver& drv(ts::MotionCase& m) { return *reinterpret_cast<msm2::SwingDriver*>(m.drv.data()); }
void set_hanging(ts::MotionCase& m) { m.hc_a0[0] &= ~1; }  // HeroCharacter +0xa0 bit 0 clear

// Mover contact with the normal against the swing velocity: ContactDamp's impact message.
void wall_contact(ts::MotionCase& m) {
  auto& d = drv(m);
  auto& mv = *reinterpret_cast<msm2::MoverStandard*>(m.phys.mover.data());
  const msm2::Vec3 n = msm2::Norm(d.vel);
  mv.contact = 1;
  mv.contact_normal = {-n.x, -n.y, -n.z};
  d.impact_sent = 0;
}

// Hero at rest 20 m below both attach points, facing mode 0 for 10 s: the facing mode 2 transition.
void at_rest(ts::MotionCase& m) {
  auto& d = drv(m);
  const msm2::Vec3 P = {d.actor_xf.r[3].x, d.actor_xf.r[3].y, d.actor_xf.r[3].z};
  const msm2::Vec3 l = msm2::Swing_LocalAttach(d, {P.x, P.y + 20.0f, P.z});
  d.attach_a = d.attach_b = l;
  d.attach_b_prev = {P.x, P.y + 20.0f, P.z};
  reinterpret_cast<msm2::SwingProcessor*>(m.proc.data())->attach_local = l;
  d.vel = d.prev_vel = d.tan_vel = {0.0f, 0.0f, 0.0f};
  d.facing_mode.value = 0;
  d.facing_mode.time = (float)m.phys.now - 10.0f;
}

struct Variant {
  const char* name;
  void (*apply)(ts::MotionCase& m);
};

constexpr Variant kVariants[] = {
    {"hanging", [](ts::MotionCase& m) { set_hanging(m); }},
    {"facing 1", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 1; }},
    {"facing 1 hanging", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 1; set_hanging(m); }},
    {"facing 2", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 2; }},
    {"facing 2 hanging", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 2; set_hanging(m); }},
    {"facing 3", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 3; }},
    {"facing 4", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 4; }},
    {"facing 0 stage 0", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 0; d.anim_stage.value = 0; }},
    {"facing 0 stage 1", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 0; d.anim_stage.value = 1; }},
    {"facing 0 stage 2", [](ts::MotionCase& m) { auto& d = drv(m); d.facing_mode.value = 0; d.anim_stage.value = 2; }},
    {"mode 1", [](ts::MotionCase& m) { auto& d = drv(m); d.mode = 1; }},
    {"mode 2", [](ts::MotionCase& m) { auto& d = drv(m); d.mode = 2; }},
    {"mode 3", [](ts::MotionCase& m) { auto& d = drv(m); d.mode = 3; }},
    {"loop", [](ts::MotionCase& m) { auto& d = drv(m); d.loop = 1; d.loop_done = 0; }},
    {"loop done", [](ts::MotionCase& m) { auto& d = drv(m); d.loop = 1; d.loop_done = 1; }},
    {"wall contact", wall_contact},
    {"at rest", at_rest},
    {"stick turn", [](ts::MotionCase& m) { auto& d = drv(m); d.stick_turn = 1; }},
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swing_motion_variants"};
  ts::FieldStats st;
  std::map<std::string, std::pair<uint64_t, uint64_t>> used;  // variant -> (compared, unusable)
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::motion_cases(rec);
    uint64_t before = chk.failed, n0 = chk.checked;
    for (auto& c : cases) {
      for (auto& v : kVariants) {
        ts::MotionCase m = c;
        v.apply(m);
        auto r = ts::run_original_motion(m);
        const auto impacts = ts::original_impacts();
        auto& mr = ts::motion_replay();
        if (getenv("VARIANT_DEBUG") && std::string(v.name) == getenv("VARIANT_DEBUG"))
          std::printf("%s frame %llu: query errors %d, call errors %d, posted %d\n", v.name,
                      (unsigned long long)m.frame, r.query_errors, r.call_errors, mr.posted);
        if (r.call_errors || mr.posted != 1) {
          used[v.name].second++;
          continue;
        }
        used[v.name].first++;
        m.drv_post = r.drv;
        m.proc_post = r.proc;
        m.f110_post = r.f110;
        m.phys.camhint_post = r.camhint;
        m.phys.trk76c_post = r.trk76c;
        m.has_msg = true;
        m.msgf.assign(mr.msg + 0x10, mr.msg + 0x10 + m.msgf.size());
        chk.eq_bytes({r.xform.data(), 64}, m.phys.actorxf, "original actor xform", m.frame);
        swingtest::run_port_case(m, chk, st, &impacts, r.query_errors);
        if (!impacts.empty()) used[std::string(v.name) + " (impact)"].first++;
        if (drv(m).facing_mode.value != 2 && m.drv_post[offsetof(msm2::SwingDriver, facing_mode)] == 2)
          used[std::string(v.name) + " (facing -> 2)"].first++;
      }
    }
    std::printf("%s: %zu UpdateMotion calls, %llu checks, %llu mismatches\n", dir.c_str(), cases.size(),
                (unsigned long long)(chk.checked - n0), (unsigned long long)(chk.failed - before));
  }
  st.print("swing_motion_variants");
  std::printf("variants (compared, unusable):\n");
  for (auto& [n, u] : used)
    std::printf("  %-20s %8llu %8llu\n", n.c_str(), (unsigned long long)u.first, (unsigned long long)u.second);
  return chk.report();
}

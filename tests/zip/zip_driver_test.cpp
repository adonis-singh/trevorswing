// HeroStateWebZipLocal driver OnEnter (0x1394260): fields set from the transition data, direction to the
// target and the entry velocity, compared with the recorded post-state. CheckTransitions (0x1394750): the
// time gate and the exit jump air time, with the exit velocity outputs of the inner call.
#include "msm2/state.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker enter{"zip_d_enter"}, check{"zip_check"};
  uint64_t n = 0, nc = 0, nexit = 0, nclosed = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("zip_d_enter")) continue;
    for (auto& c : rec.calls("zip_d_enter")) {
      WebZipDrv d = zt::load<WebZipDrv>(c.pre_dump("drv"));
      auto td = c.pre_dump("td");
      Vec3 pos = zt::vec(c.pre_dump("xform"), 0x30);
      Vec3 mv = MoverVelocity(zt::mover_kin(c.pre_dump("mover")), true);
      DriverEnter(d, td.data(), pos, mv, ts::at<uint8_t>(c.pre_dump("m744"), 0));
      WebZipDrv w = zt::load<WebZipDrv>(c.post_dump("drv"));
      uint64_t f = c.frame;
      zt::eq_vec(enter, d.target, w.target, "target", f);
      zt::eq_vec(enter, d.dir, w.dir, "dir", f);
      zt::eq_vec(enter, d.dir0, w.dir0, "dir0", f);
      zt::eq_vec(enter, d.vin, w.vin, "vin", f);
      enter.eq_u32(d.rezip_count, w.rezip_count, "rezip_count", f);
      // f30c and f311 depend on cache components; u28c, u2e0, f313 and f314 are written by the entry
      // effects vf19 0x1394c10 (web line visuals). The rest of 0x140..0x318 is compared byte for byte.
      d.f30c = w.f30c;
      d.f311 = w.f311;
      d.u28c = w.u28c;
      d.u2e0 = w.u2e0;
      d.f313 = w.f313;
      d.f314 = w.f314;
      auto* g = (const uint8_t*)&d;
      auto* e = (const uint8_t*)&w;
      enter.eq_bytes({g + 0x140, 0x1bc - 0x140}, {e + 0x140, 0x1bc - 0x140}, "drv 0x140..0x1bc", f);
      enter.eq_bytes({g + 0x288, 0x318 - 0x288}, {e + 0x288, 0x318 - 0x288}, "drv 0x288..0x318", f);
      n++;
    }
    auto setups = rec.calls("zip_setup");
    auto exits = rec.calls("zip_exitvel");
    for (auto& c : rec.calls("zip_check")) {
      const ts::Call* setup = nullptr;
      for (auto& s : setups)
        if (zt::idx(rec, s.post) < zt::idx(rec, c.pre)) setup = &s;
      if (!setup) __builtin_trap();
      float T = ts::at<float>(setup->post_dump("proc"), 0x1a0);
      auto pre = c.pre_dump("drv");
      float tis = state::TimeInState(zt::load<state::ActorClock>(c.pre_dump("aclock")),
                                     ts::at<double>(c.pre_dump("gtime"), 0), ts::at<double>(pre, 0xe0));
      bool gate = ExitGate(tis, T);
      WebZipDrv w = zt::load<WebZipDrv>(c.post_dump("drv"));
      uint64_t f = c.frame;
      if (const ts::Call* x = zt::inner(rec, exits, c)) {
        check.eq_u32(gate, 1, "gate open on exit jump", f);
        float air = ExitAirTime(zt::vec(x->post_dump("vel")).y, ts::at<float>(x->post_dump("riseg"), 0),
                                ts::at<float>(x->post_dump("fallg"), 0));
        check.eq_f32(air, w.ratio, "air time +0x2f4", f);
        check.eq_u32(w.exited, 1, "exited +0x30e", f);
        nexit++;
      } else if (!gate) {
        check.eq_bytes({pre.data() + 0x2f4, 4}, {(const uint8_t*)&w.ratio, 4}, "+0x2f4 kept while closed", f);
        check.eq_u32(w.exited, pre[0x30e], "+0x30e kept while closed", f);
        nclosed++;
      }
      nc++;
    }
  }
  std::printf("zip driver enters: %llu; checks: %llu (%llu exit jumps, %llu gate closed)\n", (unsigned long long)n,
              (unsigned long long)nc, (unsigned long long)nexit, (unsigned long long)nclosed);
  return enter.report() | check.report();
}

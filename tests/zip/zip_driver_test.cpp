// HeroStateWebZipLocal driver OnEnter (0x1394260): fields set from the transition data, direction to the
// target and the entry velocity, compared with the recorded post-state. CheckTransitions (0x1394750): the
// time gate and the exit jump air time, with the exit velocity outputs of the inner call.
#include "msm2/camera.h"
#include "msm2/state.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

// vf19's camera reads and the modifier handles, from the calls it makes itself (return address inside it). The
// camera matrix (cam_matrix 0x1059030, the only one inside vf19) marks 0x105e270 as true; +0x310 comes from
// camera::WebZip_CameraReaim on it.
struct Effects : EffectsWorld {
  uint32_t d4;
  const ts::Call *mode = nullptr, *mod1 = nullptr, *mod2 = nullptr, *matrix = nullptr;
  bool mode_read = false;
  void CameraForcedMode() override {}
  void CameraHold() override { __builtin_trap(); }  // +0x304 is never set in the test set
  uint32_t CameraModeD4() override { return d4; }
  uint32_t CameraMode() override {
    if (!mode) __builtin_trap();
    mode_read = true;
    return (uint32_t)mode->post_regs().rax;
  }
  void CameraZipMode() override {}
  uint32_t EntityModifier(const WebZipDrv&) override {
    if (!mod1) __builtin_trap();
    return ts::at<uint32_t>(mod1->post_dump("h"), 0);
  }
  bool CameraActive() override { return matrix != nullptr; }
  Reaim CameraReaim(const WebZipDrv& d) override {
    if (d.f2fc || d.f2fd) __builtin_trap();  // the direction to the entity needs the actor position
    camera::WebZipReaimIn in{};
    in.dir = d.dir;
    in.camera = zt::load<Mat4>(matrix->post_dump("m"));
    Reaim r{camera::WebZip_CameraReaim(in).f310, mod2 != nullptr, 0};
    if (mod2) r.handle = ts::at<uint32_t>(mod2->post_dump("h"), 0);
    return r;
  }
};

const ts::Call* own(const ts::Recording& rec, const std::vector<ts::Call>& calls, const ts::Call& c) {
  const ts::Call* found = nullptr;
  for (auto* x : zt::inner_all(rec, calls, c)) {
    uint64_t r = zt::ret_rva(rec, *x);
    if (r < 0x1394c10 || r >= 0x1395318) continue;
    if (found) __builtin_trap();
    found = x;
  }
  return found;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker enter{"zip_d_enter"}, check{"zip_check"}, effects{"zip_effects"};
  uint64_t n = 0, nc = 0, nexit = 0, nclosed = 0, ne = 0, nmod = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, enter, check, effects);
    auto rec = ts::Recording::load(dir, {"cam_matrix", "zip_cam_mod1", "zip_cam_mod2", "zip_cam_mode", "zip_check",
                                         "zip_d_enter", "zip_effects", "zip_exitvel", "zip_setup"});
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
      // f30c and f311 depend on cache components; u28c, u2e0, f310, f313 and f314 are written by the entry
      // effects vf19 0x1394c10 inside OnEnter (checked below). The rest of 0x140..0x318 is compared byte for byte.
      d.f30c = w.f30c;
      d.f311 = w.f311;
      d.u28c = w.u28c;
      d.u2e0 = w.u2e0;
      d.f310 = w.f310;
      d.f313 = w.f313;
      d.f314 = w.f314;
      auto* g = (const uint8_t*)&d;
      auto* e = (const uint8_t*)&w;
      enter.eq_bytes({g + 0x140, 0x1bc - 0x140}, {e + 0x140, 0x1bc - 0x140}, "drv 0x140..0x1bc", f);
      enter.eq_bytes({g + 0x288, 0x318 - 0x288}, {e + 0x288, 0x318 - 0x288}, "drv 0x288..0x318", f);
      n++;
    }
    if (rec.hook_by_name("zip_effects")) {
      auto modes = rec.calls("zip_cam_mode");
      auto mod1 = rec.calls("zip_cam_mod1"), mod2 = rec.calls("zip_cam_mod2"), mats = rec.calls("cam_matrix");
      for (auto& c : rec.calls("zip_effects")) {
        WebZipDrv d = zt::load<WebZipDrv>(c.pre_dump("drv"));
        Effects w;
        w.d4 = ts::at<uint32_t>(c.pre_dump("cmode"), 0);
        w.mode = own(rec, modes, c);
        w.mod1 = own(rec, mod1, c);
        w.mod2 = own(rec, mod2, c);
        auto m = zt::inner_all(rec, mats, c);
        if (m.size() > 1) __builtin_trap();
        w.matrix = m.empty() ? nullptr : m[0];
        EntryEffects(d, w);
        effects.eq_u32(w.mode_read, w.mode != nullptr, "camera mode read", c.frame);
        effects.eq_bytes({(const uint8_t*)&d + 0x140, 0x318 - 0x140}, c.post_dump("drv").subspan(0x140), "driver",
                         c.frame);
        ne++;
        if (w.mod1 || w.mod2) nmod++;
      }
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
  std::printf("zip driver enters: %llu; checks: %llu (%llu exit jumps, %llu gate closed); entry effects: %llu (%llu "
              "camera modifiers)\n",
              (unsigned long long)n, (unsigned long long)nc, (unsigned long long)nexit, (unsigned long long)nclosed,
              (unsigned long long)ne, (unsigned long long)nmod);
  return enter.report() | check.report() | (ne ? effects.report() : 0);
}

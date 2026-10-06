// Writes the GTA host camera snapshot (msm2host::CameraTuning, gta/plugin/src/msm2host/camera_world.h) from
// recordings: each part from the first listed session that has it.
//   camera_tuning <out> <recordings dir> <session>...
//   data/gta/tuning/camera.tct5: camera_tuning data/gta/tuning/camera.tct5 data/recordings dev/camera-set7 dev/camera-set8
//     testset.1002-1507/web_wings testset.1002-1507/point_launch dev/camera-sling1 dev/gadgets-camcfg
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

#include "camera_world.h"
#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;
using msm2host::CameraTuning;

namespace {

constexpr uint64_t kDefaultRva = 0xb1f6c40;

struct CamObj {
  Mat4 m;
  uint8_t rest[0x40];
};

FollowController ctrl_of(const ts::Call& c) {
  auto k = camtest::load<FollowController>(c.pre_dump("ctrl"));
  uint64_t base = c.pre_regs().rcx;
  if (k.src) k.src -= base;
  if (k.module) k.module -= base;
  return k;
}

struct Builder {
  CameraTuning t{};
  std::set<std::string> done;
  std::map<uint64_t, FollowCameraUserConfig> assets;
  std::map<uint64_t, CameraStickConfig> sticks;
  std::map<uint64_t, CamBlockConfig> configs;
  uint64_t start_asset = 0, start_stick = 0;
  uint64_t asset_role[CameraTuning::kAssets] = {}, stick_role[CameraTuning::kSticks] = {};

  bool need(const char* part, const std::string& session) {
    if (!done.insert(part).second) return false;
    std::printf("  %-10s from %s\n", part, session.c_str());
    return true;
  }

  void session(const std::string& root, const std::string& name, const std::string& curves) {
    auto rec = ts::Recording::load(root + "/" + name);
    // The web strike camera's config (mode 0xb, HeroConfigManager holder +0xd40) as dev/gadgets-camcfg's ms_b2 dumps
    // it (claude-gadgets, data/scratch/claude-gadgets/take/camcfg.spec).
    if (auto strike = camtest::calls_if(rec, "ms_b2"); !strike.empty() && need("strike_cfg", name))
      configs.emplace(ts::at<uint64_t>(strike.front().pre_dump("h"), 0xd40 - 0xb00),
                      camtest::load<CamBlockConfig>(strike.front().pre_dump("d40")));
    camtest::CtrlInputs ci(rec);
    if (!ci.present || !rec.hook_by_name("mover_frame_a")) {
      std::printf("  %s: no camera update hooks, skipped\n", name.c_str());
      return;
    }
    camtest::MoverInputs in(rec, curves);
    camtest::Hook fov{rec, "fov_set"}, outh{rec, "fc_out"}, cu{rec, "cam_update"}, sel{rec, "cam_sel"},
        mvsel{rec, "mv_sel"}, step{rec, "mover_step"}, input{rec, "mover_input"}, mods{rec, "mod_follower"};
    auto upd = camtest::calls_if(rec, "fc_update"), fa = camtest::follow_mover_calls(rec, "mover_frame_a");
    for (auto& k : camtest::calls_if(rec, "cam_settings"))
      assets.emplace(k.pre_regs().rdx, camtest::load<FollowCameraUserConfig>(k.pre_dump("s")));
    for (auto& k : step.calls)
      sticks.emplace(camtest::load<FollowCameraMover>(k.pre_dump("mv")).src_cfg, camtest::load<CameraStickConfig>(k.pre_dump("cfg")));

    if (need("start", name)) {
      t.ctrl = ctrl_of(upd.front());
      // The swing module as MSM2 leaves it when it first goes inactive: at the start it has never run (its timers
      // and swing vectors are NaN), and the host camera starts on a hero that has played.
      const ts::Call* off = nullptr;
      for (auto& c : upd)
        if (ctrl_of(c).swingcam.was_active && !camtest::load<FollowController>(c.post_dump("ctrl")).swingcam.was_active) {
          off = &c;
          break;
        }
      if (!off) throw std::runtime_error(name + ": the swing camera module never goes inactive");
      t.ctrl.swingcam = camtest::load<FollowController>(off->post_dump("ctrl")).swingcam;
      t.mv = camtest::load<FollowCameraMover>(fa.front().pre_dump("mv"));
      t.matrix = camtest::load<CamObj>(fa.front().pre_dump("cam")).m;
      t.lens = ts::at<float>(fov.need(rec, outh.need(rec, upd.front())).pre_dump("lens"), 0x74);
      t.coll = camtest::load<CameraCollision>(in.coll.calls.front().pre_dump("comp"));
      // The camera's blender: the one whose owner matrix is the camera matrix of the next mover pass.
      for (auto& c : camtest::calls_if(rec, "ctb_update")) {
        const ts::Call* next = nullptr;
        for (auto& f : fa)
          if (camtest::pre_index(rec, f) > camtest::pre_index(rec, c)) {
            next = &f;
            break;
          }
        if (next && !std::memcmp(c.pre_dump("am").data(), next->pre_dump("cam").data(), sizeof(Mat4))) {
          t.blender = camtest::load<CameraTargetBlender>(c.pre_dump("b"));
          break;
        }
      }
      auto cm = cu.calls.front().pre_dump("cm");
      std::memcpy(&t.target, cm.data() + 0x80, sizeof t.target);
      std::memcpy(&t.target_yaw, cm.data() + 0x2f0, sizeof t.target_yaw);
      std::memcpy(&t.target_mat, cm.data() + 0x1c0, sizeof t.target_mat);
      start_asset = ts::at<uint64_t>(cm, 0x398);
      start_stick = t.mv.src_cfg;
    }
    if (!sel.calls.empty() && need("assets", name)) {
      const ts::Call& s = sel.calls.front();
      const ts::Regs& r = s.pre_regs();
      auto refs = s.pre_dump("refs");
      auto ref = [&](size_t off) { return ts::at<uint64_t>(refs, off - 0x140); };
      const uint64_t a[CameraTuning::kAssets] = {ref(0x140), ref(0x160), ref(0x260), r.r15, r.r12, r.r14, r.r13, r.rbx};
      std::memcpy(asset_role, a, sizeof a);
    }
    if (!mvsel.calls.empty() && need("sticks", name)) {
      auto refs = mvsel.calls.front().pre_dump("refs");
      auto addr = [&](size_t off) { return ts::at<uint64_t>(refs, off - 0x280); };
      const uint64_t a[CameraTuning::kSticks] = {addr(0x280), addr(0x2a0), addr(0x2e0), addr(0x320),
                                                 addr(0x340), addr(0x360), addr(0x380)};
      std::memcpy(stick_role, a, sizeof a);
    }
    if (!step.calls.empty() && need("steps", name)) {
      const ts::Call& c = step.calls.front();
      FollowCameraMover mv = camtest::load<FollowCameraMover>(in.cfgh.in(rec, c)->post_dump("mv"));
      camtest::curve_str(mv, t.curve_str);
      t.camobj = c.pre_regs().rdx;
    }
    auto sling = camtest::calls_if(rec, "cam_aimblock");
    if (!sling.empty() && need("sling", name)) t.sling_cfg = camtest::load<CamBlockConfig>(sling.front().pre_dump("cfg"));
    if (need("stick_snap", name)) t.stick_snap = ts::at<uint8_t>(input.calls.front().pre_dump("g"), 1);
    if (!in.cql.calls.empty() && need("line", name)) {
      auto ext = in.cq.calls.front().pre_dump("ext");
      t.line = {ts::at<uint8_t>(ext, 0) != 0, ts::at<float>(ext, 0x3c), ts::at<float>(ext, 0x40)};
    }
    auto fx_roll = camtest::calls_if(rec, "fx_roll"), fx_pitch = camtest::calls_if(rec, "fx_pitch");
    if (!fx_roll.empty() && !fx_pitch.empty() && need("effects", name)) {
      t.roll_fx = camtest::load<CameraRollEffect>(fx_roll.front().pre_dump("c"));
      t.pitch_fx = camtest::load<CameraPitchEffect>(fx_pitch.front().pre_dump("c"));
    }
    if (!mods.calls.empty() && need("follower", name)) t.follower = camtest::load<FollowModFollower>(mods.calls.front().pre_dump("mod"));
    if (ci.ms.blend && need("blend", name)) {
      t.blend_gain = ci.ms.table.gain;
      t.blend_damp = ci.ms.table.damp;
      t.blend_speed = ci.ms.table.speed;
      if (ci.ms.table.e.size() > CameraTuning::kBlends) throw std::runtime_error("blend table too long");
      t.n_blends = ci.ms.table.e.size();
      std::memcpy(t.blends, ci.ms.table.e.data(), t.n_blends * sizeof(ModeBlend));
    }

    // Per-update values: the controller inputs as the update reads them.
    for (auto& c : upd) {
      if (!ci.build(c, ctrl_of(c)).empty()) continue;
      const FollowControllerGame& g = ci.g;
      if (need("modesel", name)) {
        std::memcpy(t.holder, g.sel.holder, sizeof t.holder);
        if (g.sel.default_cfg - rec.image_base != kDefaultRva) throw std::runtime_error("default config moved");
        t.default_rva = kDefaultRva;
        t.anim = g.sel.anim;
      }
      if (g.m1_cfg && need("mode1", name)) {
        t.m1_cfg = *g.m1_cfg;
        t.m1_h = g.m1_h;
      }
      if (g.m2.cfg_a && need("mode2", name)) {
        if (!g.m2.cfg_b) throw std::runtime_error("mode 2 without its second config");
        t.m2_cfg[0] = *g.m2.cfg_a;
        t.m2_cfg[1] = *g.m2.cfg_b;
      }
      if (g.m6.cfg[1] && need("mode7", name)) t.m7_cfg = *g.m6.cfg[1];
      if (g.swing_cfg && g.swing_cfg->StandardFollowDistance != 0.0f && need("swing_cfg", name)) t.swing_cfg = *g.swing_cfg;
      if (g.swing_world.clock != 0.0 && need("clock_6f8", name)) t.clock_6f8 = g.swing_world.clock_6f8 - g.swing_world.clock;
      if (g.swing_world.actor_live && need("actor", name)) t.actor = g.swing_world.actor;
      if (g.swing_world.air_cfg[0].x != 0.0f && need("air_cfg", name))
        std::memcpy(t.air_cfg, g.swing_world.air_cfg, sizeof t.air_cfg);
    }
    for (auto& [a, k] : ci.cfgs.m) configs.emplace(a - rec.image_base == kDefaultRva ? CameraTuning::kDefaultConfig : a, k);
  }

  void finish(const std::string& curves_dir) {
    for (const char* p : {"start", "assets", "sticks", "steps", "stick_snap", "line", "follower", "blend", "modesel",
                          "mode1", "mode2", "mode7", "sling", "swing_cfg", "clock_6f8", "actor", "air_cfg", "effects"})
      if (!done.count(p)) throw std::runtime_error(std::string("no session has part ") + p);
    t.magic = CameraTuning::kMagic;
    for (int i = 0; i < CameraTuning::kAssets; i++) {
      t.asset_addr[i] = asset_role[i];
      auto it = assets.find(asset_role[i]);
      if (it != assets.end()) t.assets[i] = it->second, t.asset_has[i] = 1;
      if (asset_role[i] == start_asset) t.asset_start = i;
    }
    if (t.asset_addr[t.asset_start] != start_asset) throw std::runtime_error("start asset has no role");
    for (int i = 0; i < CameraTuning::kSticks; i++) {
      t.stick_addr[i] = stick_role[i];
      auto it = sticks.find(stick_role[i]);
      if (it != sticks.end()) t.sticks[i] = it->second, t.stick_has[i] = 1;
      if (stick_role[i] == start_stick) t.stick_start = i;
    }
    if (t.stick_addr[t.stick_start] != start_stick) throw std::runtime_error("start stick config has no role");
    camtest::CurveDb db(curves_dir);
    for (int i = 0; i < CameraTuning::kSticks; i++) {
      if (!t.stick_has[i]) continue;
      for (const uint8_t* ref : {t.sticks[i].HorizontalSpeedCurve, t.sticks[i].VerticalSpeedCurve, t.sticks[i].DiagonalSpeedCurve}) {
        uint64_t id;
        std::memcpy(&id, ref + 0xc, 8);
        const CameraCurve* c = db.find(ref);
        if (!c) continue;
        bool have = false;
        for (uint32_t k = 0; k < t.n_curves; k++) have |= t.curve_id[k] == id;
        if (have) continue;
        if (t.n_curves == CameraTuning::kCurves || c->n > CameraTuning::kCurvePoints) throw std::runtime_error("curve table full");
        t.curve_id[t.n_curves] = id;
        t.curve_n[t.n_curves] = c->n;
        std::memcpy(t.curve_pts[t.n_curves], c->pts, c->n * sizeof(CameraCurvePoint));
        t.n_curves++;
      }
    }
    if (configs.size() > CameraTuning::kConfigs) throw std::runtime_error("too many mode configs");
    for (auto& [a, k] : configs) {
      t.config_addr[t.n_configs] = a;
      t.configs[t.n_configs++] = k;
    }
    std::printf("  %zu assets (%d with images), %zu stick configs, %u curves, %u mode configs, %u blends\n",
                (size_t)CameraTuning::kAssets, [&] { int n = 0; for (auto h : t.asset_has) n += h; return n; }(),
                (size_t)CameraTuning::kSticks, t.n_curves, t.n_configs, t.n_blends);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: camera_tuning <out> <recordings dir> <session>...\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const std::string root = argv[2], curves = root + "/../msm2/configs/configs/followcamerastickconfig";
  static Builder b;
  for (int i = 3; i < argc; i++) b.session(root, argv[i], curves);
  b.finish(curves);
  msm2host::saveCameraTuning(b.t, argv[1]);
  std::printf("wrote %s (%zu bytes)\n", argv[1], sizeof(CameraTuning));
  return 0;
}

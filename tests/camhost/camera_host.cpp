// HostCamera (gta/plugin/src/msm2host/camera.cpp) over a recorded CameraWorld, closed loop: the controller,
// mover, camera matrix, lens FOV, collision component and Follower (in the host camera) and the other follow
// modifiers (in the world, by component address) are carried through every fc_update / mover_frame_a /
// mover_frame_b call of the session in recording order, with the recorded HeroCameraManager API calls the host
// implements (swing_camturn 0x1060cd0) applied in between; engine reads are replayed (tests/camera/inputs.h).
// Before each call, words where the carried state differs from the recorded pre-state are counted per field and
// copied in: that list is what the host does not write yet (docs/re/swing-camera.md "Host camera"). After each
// call the state is compared with the recorded post-state. The camera matrix is carried without that copy:
// the camera effects perturb it after each pass, and the passes overwrite it without reading it. A call on an
// unported path restarts the carried state from the recording and counts as a mismatch.
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "camera.h"
#include "camera_world.h"
#include "inputs.h"
#include "msm2/abilities_web_wings.h"

using namespace msm2;
using namespace msm2::camera;
using msm2host::HostCamera;

namespace {

struct CamObj {
  Mat4 m;
  uint8_t rest[0x40];
};

using Where = std::map<size_t, uint64_t>;

// `free` / `place` runs: the GTA pass's host camera takes no state from the recording.
bool g_free = false;

// A placed state's words that point into the tuning session's HeroCameraManager (0x1430 bytes; it holds the
// controller at +0x3a8 and its module blocks) are moved into the recording's.
template <class T>
void rebase_cm(T& placed, uint64_t from, uint64_t to) {
  auto* p = reinterpret_cast<uint8_t*>(&placed);
  for (size_t o = 0; o + 8 <= sizeof(T); o += 8) {
    uint64_t v;
    std::memcpy(&v, p + o, 8);
    if (v >= from && v < from + 0x1430) v = to + (v - from), std::memcpy(p + o, &v, 8);
  }
}

// Words of `cur` that differ from the recorded pre-state are counted and taken from it.
void sync(void* cur, const void* rec_pre, size_t n, Where& where) {
  if (g_free) return;
  auto* c = static_cast<uint8_t*>(cur);
  auto* p = static_cast<const uint8_t*>(rec_pre);
  for (size_t o = 0; o + 4 <= n; o += 4)
    if (std::memcmp(c + o, p + o, 4)) std::memcpy(c + o, p + o, 4), where[o]++;
}
template <class T>
void sync(T& cur, const T& rec_pre, Where& where) {
  sync(&cur, &rec_pre, sizeof(T), where);
}

// Words where `got` differs from `want`, counted per offset.
template <class T>
void diff(const T& got, const T& want, Where& where) {
  auto* g = reinterpret_cast<const uint8_t*>(&got);
  auto* w = reinterpret_cast<const uint8_t*>(&want);
  for (size_t o = 0; o + 4 <= sizeof(T); o += 4)
    if (std::memcmp(g + o, w + o, 4)) where[o]++;
}

FollowController ctrl_of(const ts::Call& c, bool post) {
  auto k = camtest::load<FollowController>(post ? c.post_dump("ctrl") : c.pre_dump("ctrl"));
  uint64_t base = c.pre_regs().rcx;
  if (k.src) k.src -= base;
  if (k.module) k.module -= base;
  return k;
}

// The tuning keeps authored bytes; native heap addresses are recording-local. Match them through the
// recorded selector roles (cam_sel/mv_sel and ms_b's holder), never through numerical output or a heap delta.
std::unique_ptr<msm2host::CameraTuning> session_tuning(const msm2host::CameraTuning& source,
                                                     const ts::Recording& rec) {
  auto t = std::make_unique<msm2host::CameraTuning>(source);
  std::map<uint64_t, uint64_t> addresses;
  auto match = [&](uint64_t from, uint64_t to) {
    if (!from || !to) {
      if (from != to) throw std::runtime_error("camera tuning: selector role presence changed");
      return;
    }
    auto [it, inserted] = addresses.emplace(from, to);
    if (!inserted && it->second != to)
      throw std::runtime_error("camera tuning: selector role address changed within this session");
  };
  for (auto& c : camtest::calls_if(rec, "cam_sel")) {
    const auto& r = c.pre_regs();
    const auto refs = c.pre_dump("refs");
    auto ref = [&](size_t off) { return ts::at<uint64_t>(refs, off - 0x140); };
    const uint64_t roles[] = {ref(0x140), ref(0x160), ref(0x260), r.r15, r.r12, r.r14, r.r13, r.rbx};
    for (size_t i = 0; i < std::size(roles); ++i) match(source.asset_addr[i], roles[i]);
  }
  for (auto& c : camtest::calls_if(rec, "mv_sel")) {
    const auto refs = c.pre_dump("refs");
    constexpr size_t offsets[] = {0x280, 0x2a0, 0x2e0, 0x320, 0x340, 0x360, 0x380};
    for (size_t i = 0; i < std::size(offsets); ++i)
      match(source.stick_addr[i], ts::at<uint64_t>(refs, offsets[i] - 0x280));
  }
  for (auto& c : camtest::calls_if(rec, "ms_b")) {
    const auto holder = c.pre_dump("h");
    for (size_t i = 0; i < source.n_configs; ++i) {
      if (source.config_addr[i] == msm2host::CameraTuning::kDefaultConfig) continue;
      for (size_t o = 0; o < std::size(source.holder); ++o)
        if (source.holder[o] == source.config_addr[i])
          match(source.config_addr[i], ts::at<uint64_t>(holder, o * 8));
    }
  }
  auto move = [&](uint64_t& a) {
    if (auto it = addresses.find(a); it != addresses.end()) a = it->second;
  };
  for (auto& a : t->asset_addr) move(a);
  for (auto& a : t->stick_addr) move(a);
  for (auto& a : t->holder) move(a);
  for (uint32_t i = 0; i < t->n_configs; ++i) move(t->config_addr[i]);
  move(t->ctrl.cfg);
  move(t->mv.src_cfg);
  size_t moved = 0;
  for (auto [from, to] : addresses) moved += from != to;
  std::printf("  selector identities: %zu native addresses, %zu relocated; tuning bytes retained\n",
              addresses.size(), moved);
  return t;
}

// GTA pass: a recorded controller pre-state keeps the GTA world's engine handles, which its calls look up.
void keep_handles(FollowController& pre, const FollowController& host) {
  pre.m1_h = host.m1_h;
  pre.m2_probe = host.m2_probe;
  pre.swingcam.h_aim = host.swingcam.h_aim;
  pre.swingcam.h_120 = host.swingcam.h_120;
}

// GTA pass: the string storage of the stick config's curve refs (written by its refresh) is the GTA world's own
// engine allocation; a recorded mover is compared with the host's.
FollowCameraMover keep_curve_str(FollowCameraMover rec, const FollowCameraMover& host) {
  uint64_t s[3];
  camtest::curve_str(host, s);
  uint8_t* r[3] = {rec.stick_cfg.HorizontalSpeedCurve, rec.stick_cfg.VerticalSpeedCurve, rec.stick_cfg.DiagonalSpeedCurve};
  for (int i = 0; i < 3; i++) std::memcpy(r[i], &s[i], 8);
  return rec;
}

float lens_of(std::span<const uint8_t> d) { return ts::at<float>(d, 0x74); }

std::span<uint8_t> mod_bytes(FollowModifier* f) {
  if (auto* p = dynamic_cast<camtest::PortTF*>(f)) return {reinterpret_cast<uint8_t*>(&p->m), sizeof(p->m)};
  auto* s = static_cast<camtest::PortSettle*>(f);
  return {reinterpret_cast<uint8_t*>(&s->m), sizeof(s->m)};
}

struct RecordedWorld final : msm2host::CameraWorld {
  const ts::Recording& rec;
  camtest::CtrlInputs& ci;
  camtest::MoverInputs& in;
  camtest::Hook input{rec, "mover_input"}, pos{rec, "mover_pos"}, step{rec, "mover_step"}, q{rec, "upd_q"},
      gyro_in{rec, "mover_gyro_in"}, outh{rec, "fc_out"}, pm{rec, "fc_pivot_m"}, late{rec, "fc_late"},
      swingcam{rec, "swingcam"};
  camtest::Hook sel{rec, "cam_sel"}, mod_fol{rec, "mod_follower"}, pin{rec, "mover_pivot_in"}, mvsel{rec, "mv_sel"};
  HostCamera* host = nullptr;
  const ts::Call* call = nullptr;  // the recorded call being replayed
  size_t call_idx = 0;             // its record index
  const ts::Call* sel_call = nullptr;  // the cam_sel call of the settings choice the host makes next
  const ts::Call* mvsel_call = nullptr;  // the mv_sel call of the stick config choice the host makes next
  const ts::Call* step_call = nullptr;   // the mover_step call of the next step
  bool missing = false;            // its late update inputs are not recorded
  uint64_t follower_key = 0;       // component address of the host's Follower
  uint64_t follower_new = 0;       // Follower components seen (setFollower)
  uint64_t follower_ext = 0;       // of those, not created by the host's settings apply
  std::vector<FollowModifier*> list;
  std::map<uint64_t, std::vector<uint8_t>> mods;  // other follow modifiers by component address
  Where w_ctrl, w_coll, w_fol, w_mods;
  // FollowCameraUserConfig images by asset address (cam_settings dumps; zero when never applied).
  std::map<uint64_t, std::unique_ptr<FollowCameraUserConfig>> assets;
  // CameraStickConfig images by address (mover_step dumps of the mover's +0x50; zero when never stepped with).
  std::map<uint64_t, std::unique_ptr<CameraStickConfig>> sticks;
  CameraStickConfig over{};
  // GTA pass: assets and stick configs the tuning has are answered with its images, as GtaCameraWorld does.
  const msm2host::CameraTuning* tun = nullptr;

  RecordedWorld(const ts::Recording& r, camtest::CtrlInputs& c, camtest::MoverInputs& i) : rec(r), ci(c), in(i) {
    for (auto& k : camtest::calls_if(rec, "cam_settings"))
      *asset(k.pre_regs().rdx) = camtest::load<FollowCameraUserConfig>(k.pre_dump("s"));
    for (auto& k : step.calls)
      *stick(camtest::load<FollowCameraMover>(k.pre_dump("mv")).src_cfg) = camtest::load<CameraStickConfig>(k.pre_dump("cfg"));
  }

  CameraStickConfig* stick(uint64_t a) {
    auto& p = sticks[a];
    if (!p) p = std::make_unique<CameraStickConfig>();
    return p.get();
  }
  const CameraStickConfig* stick_of(uint64_t a) {
    if (tun)
      for (int i = 0; i < msm2host::CameraTuning::kSticks; i++)
        if (tun->stick_has[i] && tun->stick_addr[i] == a) return &tun->sticks[i];
    return stick(a);
  }
  uint64_t stick_address(const void* image) const {
    if (tun)
      for (int i = 0; i < msm2host::CameraTuning::kSticks; i++)
        if (image == &tun->sticks[i]) return tun->stick_addr[i];
    for (auto& [a, p] : sticks)
      if (p.get() == image) return a;
    return 0;
  }

  FollowCameraUserConfig* asset(uint64_t a) {
    if (!a) return nullptr;
    auto& p = assets[a];
    if (!p) p = std::make_unique<FollowCameraUserConfig>();
    return p.get();
  }
  const FollowCameraUserConfig* asset_of(uint64_t a) {
    if (tun && a)
      for (int i = 0; i < msm2host::CameraTuning::kAssets; i++)
        if (tun->asset_has[i] && tun->asset_addr[i] == a) return &tun->assets[i];
    return asset(a);
  }
  uint64_t address(const void* image) const {
    if (tun)
      for (int i = 0; i < msm2host::CameraTuning::kAssets; i++)
        if (image == &tun->assets[i]) return tun->asset_addr[i];
    for (auto& [a, p] : assets)
      if (p.get() == image) return a;
    return 0;
  }

  double time() override { return ts::at<double>(swingcam.need(rec, *call).pre_dump("time"), 0); }

  // SwingCam's calls answered from the recording; the host's Follower gets BaseOffset's 0x105f7f0, and the host's own
  // 0x105e120 is kept (HostCamera::followerReads) for the comparison with the recorded read. In the GTA pass outside
  // combat frames the wall-run aim is also created in and released from the host's slots, so that the host has it
  // when it hosts the following updates (SwingCam's handle is then the host's).
  struct Calls final : SwingCamCalls {
    SwingCamCalls* rec = nullptr;
    msm2host::HostCamera* host = nullptr;
    bool gta = false;
    bool aimLive(uint32_t h) override { return rec->aimLive(h); }
    void aimUpdate(uint32_t h, const Vec3& dir, float a, float b, float c) override { rec->aimUpdate(h, dir, a, b, c); }
    uint32_t aimCreate(const CameraSettleDesc& d) override {
      const uint32_t h = rec->aimCreate(d);
      return gta ? host->swingCalls().aimCreate(d) : h;
    }
    void aimRelease(uint32_t h) override {
      rec->aimRelease(h);
      if (gta) host->swingCalls().aimRelease(h);
    }
    void inputNow() override {
      rec->inputNow();
      host->swingInputNow();
    }
    bool followActive() override {
      host->followActive();
      return rec->followActive();
    }
    bool resolves(uint32_t h) override { return rec->resolves(h); }
  } calls;
  void controller(const FollowController&, bool, FollowControllerGame& g) override {
    g = ci.g;
    calls.rec = g.swing_world.calls;
    calls.host = host;
    g.swing_world.calls = &calls;
  }
  Mat4 pivotCamera() override { return camtest::load<Mat4>(pm.need(rec, outh.need(rec, *call)).pre_dump("m")); }

  // The hero flags the config choices read (msm2host::CameraHero settingsComp, stickF128, stickComp), from the
  // recorded choice calls. The stick choice's actor component is not recorded: it is read off the game's choice.
  bool settingsComp() const { return sel_call && ts::at<uint32_t>(sel_call->pre_dump("comp"), 0) != 0; }
  bool stickF128() const { return mvsel_call && ts::at<uint32_t>(mvsel_call->pre_dump("f128"), 0) != 0; }
  bool stickComp() const {
    return mvsel_call && mvsel_call->pre_regs().rbp == ts::at<uint64_t>(mvsel_call->pre_dump("refs"), 0x320 - 0x280);
  }
  // Without cam_sel (older recordings) every choice is the host's current asset.
  void settings(CameraSettingsSet& set, CameraSettingsState& st) override {
    if (!sel_call) {
      const FollowCameraUserConfig* cur = host->settings();
      set = {cur, cur, cur, cur, cur, cur, cur, cur};
      return;
    }
    const ts::Regs& r = sel_call->pre_regs();
    auto refs = sel_call->pre_dump("refs");
    auto ref = [&](size_t off) { return asset_of(ts::at<uint64_t>(refs, off - 0x140)); };
    set.ground = ref(0x140);
    set.ground_alt = ref(0x160);
    set.ground_flag = ref(0x260);
    set.swing = asset_of(r.r15);
    set.airborne = asset_of(r.r12);
    set.wingsuit = asset_of(r.r14);
    set.mode2 = asset_of(r.r13);
    set.comp = asset_of(r.rbx);
    const FollowCameraUserConfig* gnd = asset_of(ts::at<uint64_t>(sel_call->pre_dump("gnd"), 0));
    st.comp = settingsComp();
    st.wingsuit = (r.rax & 0xff) != 0;
    st.swing_state = (r.rcx & 0xff) != 0;
    st.ground_flag = set.ground_flag && gnd == set.ground_flag;
    st.ground_alt = !st.ground_flag && set.ground_alt && gnd == set.ground_alt;
  }
  // Without mv_sel (older recordings) every choice is the config of the next step.
  void moverConfig(MoverConfigSet& set, MoverConfigState& st) override {
    if (!mvsel_call) {
      const CameraStickConfig* cur = stick_of(camtest::load<FollowCameraMover>(step_call->pre_dump("mv")).src_cfg);
      set = {cur, cur, cur, cur, cur, cur, cur};
      return;
    }
    auto refs = mvsel_call->pre_dump("refs");
    auto addr = [&](size_t off) { return ts::at<uint64_t>(refs, off - 0x280); };
    set.base = stick_of(addr(0x280));
    set.f1303 = stick_of(addr(0x2a0));
    set.f128 = stick_of(addr(0x2e0));
    set.f128_comp = stick_of(addr(0x320));
    set.f128_flag = stick_of(addr(0x340));
    set.swing = stick_of(addr(0x360));
    set.alt = stick_of(addr(0x380));
    st.f128 = stickF128();
    st.f1303 = ts::at<uint8_t>(mvsel_call->pre_dump("f1303"), 0) != 0;
    st.alt = ts::at<uint8_t>(mvsel_call->pre_dump("f3a0"), 0) != 0;
    // The vf 0x60 flag is not recorded: with f128 it is read off the game's choice.
    st.flag = mvsel_call->pre_regs().rbp == addr(0x340);
    st.comp = stickComp();
  }
  // The config the step refreshed from (mover_cfg_src) when it is not the mover's +0x50. A recentering step makes
  // no refresh and reads none.
  const CameraStickConfig* stickOverride() override {
    const ts::Call* src = in.src.in(rec, *step_call);
    if (!src) return nullptr;
    CameraStickConfig used = camtest::load<CameraStickConfig>(src->pre_dump("cfg"));
    if (!std::memcmp(&used, step_call->pre_dump("cfg").data(), sizeof used)) return nullptr;
    over = used;
    return &over;
  }
  // The camera blender's update (call): State_Dt and the CameraTarget reads right after each call, on its thread.
  camtest::Nested ctb_dt, ctb_p, ctb_v, ctb_o, ctb_v2, ctb_vel;
  std::vector<std::vector<ts::Call>> ctb_calls;  // the calls those index
  const ts::Call* inner(const camtest::Nested& n) const {
    for (auto& [i, k] : n.all_inside(rec, *call))
      if (k->pre->tid == call->pre->tid) return k;
    return nullptr;
  }
  void target(CameraTargetGame& g) override {
    g.dt = inner(ctb_dt)->pre_regs().xmm_f(0);
    g.hold_req = (call->pre_regs().r9 & 0xff) != 0;
    // The target matrix as the next mover pass reads it (camera object vf 0x58), also when the blender does not.
    auto nx = std::upper_bound(pin.n.calls.begin(), pin.n.calls.end(), camtest::pre_index(rec, *call),
                               [](size_t v, auto& e) { return v < e.first; });
    g.mat = camtest::load<Mat4>(nx->second->pre_dump("m"));
    if (const ts::Call* k = inner(ctb_p)) g.pos = camtest::load<Vec3>(k->pre_dump("p"));
    if (const ts::Call* k = inner(ctb_v)) g.up = camtest::load<Vec3>(k->pre_dump("v"));
    if (const ts::Call* k = inner(ctb_o)) {
      g.offset = camtest::load<Vec3>(k->pre_dump("o"));
      g.up = camtest::load<Vec3>(inner(ctb_v2)->pre_dump("v"));
      g.vel = camtest::load<Vec3>(inner(ctb_vel)->pre_dump("v"));
    }
  }
  // The camera target update is not replayed (camera_target_oracle checks it): the test set has no hook on its reads.
  [[noreturn]] static void no_target() { throw std::runtime_error("camera target update reads are not recorded"); }
  void targetInputs(CameraTargetInputs&) override { no_target(); }
  Vec3 riderPoint(const Vec3&) override { no_target(); }
  Vec3 cameraSurfacePoint(const Vec3&) override { no_target(); }
  // The cut's activation (HostCamera::cutPush; camera_activate_oracle checks it) is not replayed: the test set has no
  // hook on its collision query.
  void activation(const FollowCameraMover&, MoverPosGame&) override {
    throw std::runtime_error("the camera activation's reads are not recorded");
  }
  // The next Follower component of the recording, as its first update finds it.
  FollowModFollower newFollower() override {
    for (auto& k : mod_fol.calls) {
      if (camtest::pre_index(rec, k) < call_idx) continue;
      follower_key = k.pre_regs().rcx;
      follower_new++;
      return camtest::load<FollowModFollower>(k.pre_dump("mod"));
    }
    std::fprintf(stderr, "frame %llu: the host creates a Follower the recording does not have\n", (unsigned long long)call->frame);
    std::abort();
  }
  void position(MoverPosGame& g) {
    const ts::Call& p = *pos.in(rec, *call);
    g = in.pos(p);
    missing = in.late_missing;
    if (g.hero) {
      FollowController pre = ctrl_of(late.need(rec, p), false);
      if (tun) keep_handles(pre, host->controller());
      sync(host->controller(), pre, w_ctrl);
    }
    if (g.coll) sync(host->collision(), *g.coll, w_coll);
  }

  void frameA(const FollowCameraMover&, MoverFrameAGame& g) override {
    const ts::Call& c = *call;
    g.clk = ts::at<uint32_t>(c.pre_dump("clk"), 0);
    g.clkb = ts::at<uint32_t>(c.pre_dump("clkb"), 0);
    if (const ts::Call* k = q.in(rec, c)) g.cam_q = camtest::load<Quat>(k->pre_dump("q"));
    g.input = in.stick(*input.in(rec, c));
    g.gyro_setting = gyro_in.in(rec, c) != nullptr;
    position(g.pos);
  }

  void frameB(const FollowCameraMover& mv, MoverFrameBGame& g) override {
    step_call = step.in(rec, *call);
    g.step = in.step(*step_call, mv);
    position(g.pos);
    list.assign(g.step.mod_list, g.step.mod_list + g.step.n_mods);
    for (size_t i = 0; i < list.size(); i++) {
      uint64_t key = in.mod_calls[i]->pre_regs().rcx;
      if (auto* f = dynamic_cast<camtest::PortFollower*>(list[i])) {
        if (key != follower_key || !host->follower())
          host->setFollower(f->m), follower_key = key, follower_new++, follower_ext++;
        msm2host::HostFollower& h = *host->follower();
        sync(h.m, f->m, w_fol);
        h.g = f->g;
        h.tg = f->tg;
        list[i] = &h;
        continue;
      }
      // A TargetSettle the host also has (an override slot of the same priority, GTA pass) is compared as the
      // host's, from the recorded pre-state.
      if (auto* p = dynamic_cast<camtest::PortSettle*>(list[i])) {
        msm2host::HostSettle* hs = nullptr;
        for (int k = 0; k < msm2host::HostCamera::kOverrideSlots; k++)
          if (msm2host::HostSettle* o = host->overrideSlot(k); o && o->m.tf.priority == p->m.tf.priority) {
            if (hs) throw std::runtime_error("two host override slots with the recorded TargetSettle's priority");
            hs = o;
          }
        if (hs) {
          sync(hs->m, p->m, w_mods);
          hs->g = p->g;
          list[i] = hs;
          continue;
        }
      }
      auto bytes = mod_bytes(list[i]);
      auto it = mods.find(key);
      if (it != mods.end()) {
        std::vector<uint8_t> pre(bytes.begin(), bytes.end());
        std::memcpy(bytes.data(), it->second.data(), bytes.size());
        sync(bytes.data(), pre.data(), bytes.size(), w_mods);
      }
    }
    g.step.mod_list = list.data();
  }

  void mods_done(ts::Checker& chk, uint64_t frame) {
    for (size_t i = 0; i < list.size(); i++) {
      auto post = in.mod_calls[i]->post_dump("mod");
      if (auto* h = dynamic_cast<msm2host::HostFollower*>(list[i])) {
        camtest::eq_words(chk, h->m, camtest::load<FollowModFollower>(post), "follower", frame);
        continue;
      }
      if (auto* h = dynamic_cast<msm2host::HostSettle*>(list[i])) {
        camtest::eq_words(chk, h->m, camtest::load<FollowModSettle>(post), "settle", frame);
        continue;
      }
      auto bytes = mod_bytes(list[i]);
      chk.checked++;
      if (std::memcmp(bytes.data(), post.data(), bytes.size())) {
        if (chk.failed < 20) {
          std::printf("  %s frame %llu: modifier %zu differs at", chk.name.c_str(), (unsigned long long)frame, i);
          int n = 0;
          for (size_t o = 0; o + 4 <= bytes.size() && n < 6; o += 4)
            if (std::memcmp(bytes.data() + o, post.data() + o, 4)) {
              std::printf(" +%#zx got %08x want %08x", o, ts::at<uint32_t>(bytes, o), ts::at<uint32_t>(post, o));
              n++;
            }
          std::printf("\n");
        }
        chk.failed++;
      }
      mods[in.mod_calls[i]->pre_regs().rcx].assign(bytes.begin(), bytes.end());
    }
  }
};

// The GTA pass's world queries: the recorded sphere sweeps, and for the up-check rays the hit the module read in the
// update being replayed (m2_hit), which lies on the x / z of the vertical segment the host chose.
struct GtaQueries final : msm2host::CameraQueries {
  const ts::Recording& rec;
  camtest::SweepReplay sweeps;
  camtest::Hook hit{rec, "m2_hit"};
  const ts::Call* call = nullptr;
  ts::Checker* chk = nullptr;
  explicit GtaQueries(const ts::Recording& r) : rec(r) {}
  bool sweep(const Vec3& from, const Vec3& to, float radius, SweepSet set, std::vector<CollisionHit>& hits) override {
    return sweeps.sweep(from, to, radius, set, hits);
  }
  bool ray(const Vec3& from, const Vec3&, Vec3& out) override {
    const ts::Call* h = hit.in(rec, *call);
    if (!h) return false;
    out = camtest::load<Vec3>(h->pre_dump("h"));
    camtest::eq_words(*chk, uint32_t(camtest::on_up_segment(out, from)), 1u, "up-check ray", call->frame);
    return true;
  }
};

void report_where(const char* what, const Where& w) {
  if (w.empty()) return;
  std::printf("  not written by the host: %s (offset: calls):", what);
  for (auto& [o, n] : w) std::printf(" %zx:%llu", o, (unsigned long long)n);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  // free FRAME: from the first hosted controller update at FRAME or later the GTA pass's host camera runs on its own;
  // place FRAME: it starts there from the hand-over placement (GtaCameraWorld::place on the recorded camera). Both
  // print the host camera's distance and angle from the recorded one per frame.
  const bool run_free = argc == 6 && (!std::strcmp(argv[4], "free") || !std::strcmp(argv[4], "place"));
  if (argc != 4 && !run_free) {
    std::fprintf(stderr, "usage: camera_host <recordings dir> <session list> <camera tuning .tct> [free|place FRAME]\n");
    return 2;
  }
  const bool run_place = run_free && !std::strcmp(argv[4], "place");
  const uint64_t free_from = run_free ? std::strtoull(argv[5], nullptr, 10) : UINT64_MAX;
  ts::set_game_mxcsr();
  std::string curves = std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig";
  const auto source_tun = std::make_unique<msm2host::CameraTuning>(msm2host::loadCameraTuning(argv[3]));
  const char* names[] = {"ctrl",  "out_fov", "a_mv",   "a_cam",  "a_fov",         "b_mv",  "b_cam", "b_fov",
                         "b_mods", "b_coll", "camq", "follow_active", "apply", "target", "stick", "fx", "upcheck", "pivot"};
  constexpr size_t N = std::size(names);
  std::vector<ts::Checker> total;
  for (const char* pfx : {"host_", "gta_"})
    for (auto* n : names) total.push_back(ts::Checker{std::string(pfx) + n});
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    camtest::CtrlInputs ci(rec);
    if (!ci.present || !rec.hook_by_name("mover_frame_a")) {
      std::printf("  no camera update hooks in this session\n");
      rc = 1;
      continue;
    }
    for (int pass = 0; pass < 2; pass++) {
    const bool gta = pass == 1;
    std::printf("  -- %s\n", gta ? "GTA world (states it does not host: recorded world, not counted)" : "recorded world");
    auto tun = gta ? session_tuning(*source_tun, rec) : std::make_unique<msm2host::CameraTuning>(*source_tun);
    camtest::MoverInputs in(rec, curves);
    RecordedWorld w(rec, ci, in);
    if (gta) w.tun = tun.get();
    camtest::Hook fov{rec, "fov_set"}, sc_pitch{rec, "swingcam_pitch"}, follow{rec, "cam_follow_active"},
        camq{rec, "swingcam_camq"}, cu{rec, "cam_update"}, ent{rec, "fn_105ea30"}, cs{rec, "cam_settings"};
    std::vector<ts::Checker> chk, off;
    for (auto* n : names) chk.push_back(ts::Checker{std::string(gta ? "gta_" : "host_") + n}), off.push_back(ts::Checker{n});
    camtest::Enclosing in_cu = camtest::enclosing(rec, cu.calls), in_ent = camtest::enclosing(rec, ent.calls);
    // The camera cut hook has no post record; its FollowController update is the one returning to 0x105c0ba.
    const bool has_cut = rec.hook_by_name("cam_cut") != nullptr;
    // Without the CameraTargetBlender hooks (older recordings) the mover's pivot inputs are replayed into the host's
    // blender position and target matrix.
    const bool has_ctb = rec.hook_by_name("ctb_update") != nullptr;

    std::vector<std::pair<size_t, const ts::Call*>> seq;
    auto upd = rec.calls("fc_update"), fa = camtest::follow_mover_calls(rec, "mover_frame_a"),
         fb = camtest::follow_mover_calls(rec, "mover_frame_b"), turn = rec.calls("swing_camturn");
    // HeroCameraManager API calls (cam_api_*, or the census hooks cmapi_* of dev sessions) made outside
    // FollowController::Update.
    camtest::Enclosing in_upd = camtest::enclosing(rec, upd);
    auto api = [&](const char* a, const char* b) {
      auto v = camtest::calls_if(rec, a);
      return v.empty() ? camtest::calls_if(rec, b) : v;
    };
    auto inow = api("cam_api_inputnow", "cmapi_105f7f0"), fen = api("cam_api_enable", "cmapi_1060870"),
         iclr = api("cam_api_inputclear", "cmapi_1061950");
    auto ctb = camtest::calls_if(rec, "ctb_update");
    // The hero states' pivot requests (fc_piv_*, post: FollowController +0xdfc..+0xe58).
    std::vector<ts::Call> piv;
    for (const char* h : {"fc_piv_de20", "fc_piv_dfa0", "fc_piv_e040", "fc_piv_e220", "fc_piv_e5f0"})
      for (auto& c : camtest::calls_if(rec, h)) piv.push_back(c);
    auto resets = camtest::calls_if(rec, "cam_api_reset"), enters = camtest::calls_if(rec, "fn_105ea30");
    // Camera effects (fx_* hooks): the host applies / removes them in the recorded order.
    auto fx_ra = camtest::calls_if(rec, "fx_roll"), fx_pa = camtest::calls_if(rec, "fx_pitch"),
         fx_rr = camtest::calls_if(rec, "fx_roll_rm"), fx_pr = camtest::calls_if(rec, "fx_pitch_rm");
    camtest::Hook fx_gate{rec, "fx_active"};
    // Override cameras 0x105fce0 (cm_ovr_ctx; the first stack word is the return address). The WebZip entry
    // re-aim's (0x1395284) is hosted: the GTA pass creates the host's slot from the recorded description. The glide's
    // deploy leveling (0x143fdcd) is hosted from the host camera's matrix (WingsLevelingSettle). SwingCam's
    // wall-run aim context is the host camera's own call; it is made at the aim_new hook (0xf78368), so its return
    // address is the hook's and it is found by the aim_new call before it (same frame, same description). The other
    // callers are not ported: the GTA pass does not host their frames, from the call to the end of the TargetSettle
    // run (mod_tsettle on consecutive frames) that follows it, and the write drops the host's slot. 0x105fce0 puts the
    // override on the main camera cm+0x1a8 only while it is the active camera, else on cm+0x1ac (slots cm+0x238): a
    // wall-run aim made in a combat frame is the combat camera's, and the GTA pass does not host the frames while
    // SwingCam holds it (m.h_120); the host, without a combat camera, makes its own on the main camera.
    // Frames with a combat camera (a CombatCameraMover runs mover_step): the GTA host has none, the GTA pass does
    // not host them.
    std::set<uint64_t> combat_frames;
    for (auto& c : rec.calls("mover_step"))
      if (ts::at<uint64_t>(c.pre_dump("mv"), 0) - rec.image_base == 0x5380020) combat_frames.insert(c.frame);
    auto ovr_ctx = camtest::calls_if(rec, "cm_ovr_ctx");
    auto ovr_from = [&](const ts::Call& c) { return ts::at<uint64_t>(c.pre_dump("stk"), 0) - rec.image_base; };
    auto zip_reaim = [&](const ts::Call& c) { return ovr_from(c) == 0x1395284; };
    auto wings_leveling = [&](const ts::Call& c) { return ovr_from(c) == 0x143fdcd; };
    auto aim_new = camtest::calls_if(rec, "aim_new");
    auto wallrun_aim = [&](const ts::Call& c) {
      auto it = std::lower_bound(aim_new.begin(), aim_new.end(), c.seq,
                                 [](const ts::Call& a, uint64_t seq) { return a.seq < seq; });
      if (it == aim_new.begin()) return false;
      const ts::Call& a = *std::prev(it);
      auto p = a.pre_dump("p"), d = c.pre_dump("desc");
      return a.frame == c.frame && std::equal(p.begin(), p.end(), d.begin());
    };
    std::vector<std::pair<uint64_t, uint64_t>> ovr_off;
    {
      std::set<uint64_t> settle_frames;
      for (auto& c : camtest::calls_if(rec, "mod_tsettle")) settle_frames.insert(c.frame);
      for (auto& c : ovr_ctx)
        if (!zip_reaim(c) && !wings_leveling(c) && !wallrun_aim(c)) {
          uint64_t e = c.frame;
          while (settle_frames.count(e + 1)) e++;
          ovr_off.push_back({c.frame, e});
        }
    }
    auto in_ovr_off = [&](uint64_t f) {
      for (auto& [a, b] : ovr_off)
        if (f >= a && f <= b) return true;
      return false;
    };
    const bool has_mvsel = rec.hook_by_name("mv_sel") != nullptr;
    w.ctb_calls.reserve(6);
    for (auto [n, name] : {std::pair{&w.ctb_dt, "ctb_dt"}, {&w.ctb_p, "ctb_p"}, {&w.ctb_v, "ctb_v"}, {&w.ctb_o, "ctb_o"},
                           {&w.ctb_v2, "ctb_v2"}, {&w.ctb_vel, "ctb_vel"}})
      if (has_ctb) *n = camtest::nested(rec, w.ctb_calls.emplace_back(rec.calls(name)));
    // The camera's blender: its owner transform is the camera matrix the next mover pass starts from.
    std::map<uint64_t, uint64_t> owner_is_cam;
    {
      std::vector<size_t> fa_idx;
      for (auto& c : fa) fa_idx.push_back(camtest::pre_index(rec, c));
      for (auto& c : ctb) {
        auto nx = std::upper_bound(fa_idx.begin(), fa_idx.end(), camtest::pre_index(rec, c));
        if (nx == fa_idx.end()) continue;
        if (!std::memcmp(c.pre_dump("am").data(), fa[nx - fa_idx.begin()].pre_dump("cam").data(), sizeof(Mat4)))
          owner_is_cam[c.pre_regs().rcx]++;
      }
    }
    uint64_t cam_blender = 0;
    for (auto [a, n] : owner_is_cam)
      if (!cam_blender || n > owner_is_cam[cam_blender]) cam_blender = a;
    std::vector<ts::Call> ctb_cam;
    for (auto& c : ctb)
      if (c.pre_regs().rcx == cam_blender) ctb_cam.push_back(c);
    // Frames whose camera target has an offset (CameraTarget vf 0x98): the hero's CameraTarget (0x2983fe0) returns
    // zero, so the camera tracks another object (abilities_ground 6954..8379); the GTA pass does not host them.
    std::set<uint64_t> other_target_frames;
    {
      camtest::Hook off{rec, "ctb_o"};
      for (auto& c : ctb_cam)
        if (const ts::Call* k = off.in(rec, c)) {
          const Vec3 o = camtest::load<Vec3>(k->pre_dump("o"));
          if (o.x != 0 || o.y != 0 || o.z != 0) other_target_frames.insert(c.frame);
        }
      // The platform query's start (CameraCollision_Query) lies the target offset behind the first one's.
      camtest::Hook line{rec, "cq_line"};
      for (auto& c : camtest::calls_if(rec, "coll_query")) {
        auto ls = line.n.all_inside(rec, c);
        if (ls.size() == 2 && std::memcmp(ls[0].second->pre_dump("from").data(), ls[1].second->pre_dump("from").data(),
                                          sizeof(Vec3)))
          other_target_frames.insert(c.frame);
      }
    }
    for (const char* h : {"ctb_s_e10", "ctb_s_e30", "ctb_s_d50", "ctb_s_e60", "ctb_s_e90", "ctb_s_eb0", "ctb_s_f10",
                          "ctb_s_f70", "ctb_s_fc0", "ctb_s_fd0", "ctb_s_fe0", "ctb_s_000"})
      for (auto& c : camtest::calls_if(rec, h))
        if (c.pre_regs().rcx == cam_blender) ctb_cam.push_back(c);
    for (auto* v : {&upd, &fa, &fb, &turn, &ctb_cam, &cu.calls, &enters, &resets, &fx_ra, &fx_pa, &fx_rr, &fx_pr, &ovr_ctx})
      for (auto& c : *v) seq.push_back({camtest::pre_index(rec, c), &c});
    for (auto* v : {&inow, &fen, &iclr, &piv})
      for (auto& c : *v)
        if (!in_upd.of(rec, c)) seq.push_back({camtest::pre_index(rec, c), &c});
    std::sort(seq.begin(), seq.end());
    std::vector<size_t> upd_idx, step_idx, fa_order;
    for (auto& c : upd) upd_idx.push_back(camtest::pre_index(rec, c));
    for (auto& c : fa) fa_order.push_back(camtest::pre_index(rec, c));
    for (auto& c : w.step.calls) step_idx.push_back(camtest::pre_index(rec, c));
    // The next mover step after record index i.
    auto next_step = [&](size_t i) { return &w.step.calls[std::upper_bound(step_idx.begin(), step_idx.end(), i) - step_idx.begin()]; };
    // The next mover config choice after record index i.
    auto next_mvsel = [&](size_t i) -> const ts::Call* {
      auto nx = std::upper_bound(w.mvsel.n.calls.begin(), w.mvsel.n.calls.end(), i, [](size_t v, auto& e) { return v < e.first; });
      return nx == w.mvsel.n.calls.end() ? nullptr : nx->second;
    };
    // Camera resets 0x105f0e0 made while another camera was active: their FollowController update returns to
    // 0x105f219. cam_api_reset has no post record, so each such update belongs to the last reset before it; the host
    // runs that reset (resetInactive) at the update.
    auto inactive_ret = [&](const ts::Call& c) { return ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base == 0x105f219; };
    std::set<size_t> inactive_resets;
    for (auto& c : upd)
      if (inactive_ret(c)) {
        size_t u = camtest::pre_index(rec, c), r = 0;
        for (auto& k : resets)
          if (camtest::pre_index(rec, k) < u) r = std::max(r, camtest::pre_index(rec, k));
        inactive_resets.insert(r);
      }

    // Starting state: the first recorded pre-states.
    HostCamera host(ctrl_of(upd.front(), false), camtest::load<FollowCameraMover>(fa.front().pre_dump("mv")),
                    camtest::load<CamObj>(fa.front().pre_dump("cam")).m,
                    lens_of(fov.need(rec, w.outh.need(rec, upd.front())).pre_dump("lens")), CameraCollision{},
                    w.asset_of(ts::at<uint64_t>(cu.calls.front().pre_dump("cm"), 0x398)),
                    ctb_cam.empty() ? CameraTargetBlender{} : camtest::load<CameraTargetBlender>(ctb_cam.front().pre_dump("b")),
                    w.stick_of(camtest::load<FollowCameraMover>(fa.front().pre_dump("mv")).src_cfg), CameraRollEffect{},
                    CameraPitchEffect{}, camtest::load<HeroCameraTarget>(cu.calls.front().pre_dump("cm").subspan(0x80, sizeof(HeroCameraTarget))),
                    camtest::load<HeroCameraTargetYaw>(cu.calls.front().pre_dump("cm").subspan(0x2f0, sizeof(HeroCameraTargetYaw))),
                    camtest::load<Mat4>(cu.calls.front().pre_dump("cm").subspan(0x1c0, sizeof(Mat4))));
    // The effect components start from their first recorded apply.
    bool roll_synced = false, pitch_synced = false;
    uint64_t fx_moved = 0;  // effect calls whose transform was changed outside the camera (not hooked) first
    // The camera cut's push runs the mover's activation vf12 0x3344360 (HostCamera::cutPush, not replayed), which sets
    // the camera matrix before the next FollowController update. That update gets the matrix of the next mover pass.
    bool cut_pending = false;
    uint64_t cut_moved = 0;
    w.host = &host;

    // GTA pass: the GTA host's world answers the calls made while the hero is in a state the host runs, from the
    // hero values the recorded reads hold (CameraHero), the tuning and the recorded world queries. Other calls run
    // on the recorded world and their checks go to `off`.
    GtaQueries queries(rec);
    camtest::SweepReplay& sweeps = queries.sweeps;
    camtest::SweepReplay::Hooks sweep_hooks(rec);
    sweeps.chk = &chk[9];
    queries.chk = &chk[16];
    camtest::Hook sw_drv{rec, "swingcam_swing"}, cq_line{rec, "cq_line"}, coll_query{rec, "coll_query"}, pv_comp{rec, "pv_comp"}, sw_glide{rec, "swx_glide"};
    msm2host::GtaCameraWorld gw(*tun, rec.image_base, queries);
    msm2host::CameraHero hero{};
    std::vector<uint8_t> trk(0x800), glide(0x838);
    SwingDriver drv{};
    bool hosted = false, last_swing = false;
    g_free = false;
    bool free_done = false;
    uint32_t gap_macro = 0;
    uint64_t free_hit_sweeps = 0, gap_frame = 0;
    float gap_max_d = 0, gap_max_a = 0;
    std::set<uint32_t> combat_aims;  // SwingCam's recorded aim handles (m.h_120) taken in combat frames
    // Hosted controller updates in the wall-run states (macro 4) and in camera mode 2 (wall crawl).
    uint64_t n_hosted = 0, n_off = 0, n_wall = 0, n_crawl = 0;
    Where d_ctrl, d_mv, d_coll, d_fol;  // GTA pass: words the hosted calls get wrong
    auto C = [&](size_t i) -> ts::Checker& { return gta && !hosted ? off[i] : chk[i]; };
    auto world = [&]() -> msm2host::CameraWorld& {
      if (gta && hosted) return gw;
      return w;
    };
    // The hero values of a FollowController update, from its recorded reads.
    auto hero_update = [&](const ts::Call& c) {
      const FollowControllerGame& g = ci.g;
      hero.time = w.time();
      hero.dt = g.clock_dt;
      hero.timeScale = g.time_scale;
      host.target().mat = w.pivotCamera();
      hero.actor = g.swing.actor_mat;
      hero.vel = g.swing.vel;
      hero.macro = g.sel.macro;
      std::fill(trk.begin(), trk.end(), 0);
      const float one = 1.0f;
      if (g.sel.trk_3ec) std::memcpy(&trk[0x3ec], &one, 4);
      if (g.sel.trk_3f0) std::memcpy(&trk[0x3f0], &one, 4);
      trk[0x770] = g.sel.trk_770;
      if (g.m1_target != 0.0f) trk[0x76e] = 1, std::memcpy(&trk[0x2fc], &g.m1_target, 4);
      std::memcpy(&trk[0x104], &g.swing_world.air_104, 12);
      std::memcpy(&trk[0x110], &g.swing_world.air_110, 12);
      std::memcpy(&trk[0x11c], &g.swing_world.air_11c, 12);
      hero.tracker = trk.data();
      hero.landing = g.sel.state_8;
      hero.swingState = g.swing.swing;
      hero.jumpState = g.swing.jump;
      hero.fallDive = g.swing.fall_dive;
      hero.wallRunIdle = g.swing.wallrun_idle;
      hero.corner = g.swing.corner;
      // The wall probe as 0xf77ad0 read it (aim_comp, aim_f50; swingcam_aim's h_aim when it ran).
      hero.probe = g.swing_world.aim_h != 0;
      hero.probe88 = g.swing_world.aim_88;
      hero.wallTop = g.swing_world.aim_f50;
      if (g.m2.calls && !ci.sin.st.in(rec, c)) {  // SwingCam is off: mode 2's is the update's only actor read
        hero.actor.r[3].x = g.m2.a_actor.x;
        hero.actor.r[3].y = g.m2.a_actor.y;
        hero.actor.r[3].z = g.m2.a_actor.z;
      }
      if (g.m2.calls) hero.crawlNormal = g.m2.b_comp;
      hero.pivotUp = g.pivot.target;
      for (auto& v : hero.move) v = {};
      if (const ts::Call* k = pv_comp.in(rec, c)) {
        hero.move[0] = camtest::load<Vec3>(k->pre_dump("p"));
        hero.move[1] = camtest::load<Vec3>(k->pre_dump("a"));
        hero.move[2] = camtest::load<Vec3>(k->pre_dump("b"));
      }
      // The glide component as SwingCam reads it: swx_glide in the X offset (wingsuit, not swinging) and, in the
      // glide state, +0x5e8 (the module's copy after the update).
      hero.glideState = g.swing.wsglide;
      hero.glide = nullptr;
      const ts::Call* gl = sw_glide.in(rec, c);
      if (gl) {
        std::memcpy(&glide[0x530], gl->pre_dump("v").data(), 12);
        std::memcpy(&glide[0x560], gl->pre_dump("t").data(), 4);
        glide[0x770] = ts::at<uint8_t>(gl->pre_dump("s"), 0);
        std::memcpy(&glide[0x774], gl->pre_dump("s").data() + 4, 4);
      }
      if (hero.glideState) std::memcpy(&glide[0x5e8], &g.swing.ws_29c, 4);
      if (gl || hero.glideState) hero.glide = glide.data();
      hero.swing = nullptr;
      if (const ts::Call* k = sw_drv.in(rec, c)) {
        drv = camtest::load<SwingDriver>(k->pre_dump("swing"));
        hero.swing = &drv;
      }
    };
    auto pin_m = [&](const ts::Call& c) { return camtest::load<Mat4>(w.pin.need(rec, c).pre_dump("m")); };
    Where w_mv, w_lens, w_blend;
    uint64_t cam_moved = 0, cam_moved_ctb = 0, restarts = 0;
    uint32_t applies_mark = 0;  // host applies at the start of the HeroCameraManager::Update / CameraEnter being replayed
    Mat4 cam_rec = host.matrix();
    std::map<std::string, uint64_t> unported;

    auto sync_lens = [&](float pre) {
      if (std::memcmp(&pre, &host.lensState(), 4)) host.lensState() = pre, w_lens[0]++;
    };
    auto sync_mover = [&](const ts::Call& c, float lens_pre) {
      sync(host.mover(), camtest::load<FollowCameraMover>(c.pre_dump("mv")), w_mv);
      CamObj cam = camtest::load<CamObj>(c.pre_dump("cam"));
      if (std::memcmp(&cam.m, &cam_rec, sizeof(Mat4))) cam_moved++;
      sync_lens(lens_pre);
    };
    auto restart = [&](const ts::Call& c, const char* why) {
      unported[why]++;
      restarts++;
      host.mover() = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      host.matrixState() = cam_rec = camtest::load<CamObj>(c.post_dump("cam")).m;
      auto fs = fov.n.all_inside(rec, c);
      if (!fs.empty()) host.lensState() = lens_of(fs.back().second->post_dump("lens"));
      const ts::Call* p = w.pos.in(rec, c);
      if (const ts::Call* b = in.blend.in(rec, *p)) host.controller() = ctrl_of(*b, true);
    };

    for (auto& [idx, cp] : seq) {
      const ts::Call& c = *cp;
      w.call = &c;
      const std::string& hn = c.hook->name;
      if (gta && hn != "fc_update") (hosted ? n_hosted : n_off)++;
      if (hn == "swing_camturn") {
        host.followerRoll(c.pre_regs().xmm_f(1), c.pre_regs().xmm_f(2));
        continue;
      }
      if (hn == "cam_api_inputclear" || hn == "cmapi_1061950") {
        host.followerInputClear();
        continue;
      }
      if (hn == "cam_api_inputnow" || hn == "cmapi_105f7f0" || hn == "cam_api_enable" || hn == "cmapi_1060870") {
        // Game time of the frame, from the next FollowController update.
        auto nx = std::upper_bound(upd_idx.begin(), upd_idx.end(), idx);
        if (nx == upd_idx.end()) continue;
        w.call = &upd[nx - upd_idx.begin()];
        double t = w.time();
        const ts::Regs& r = c.pre_regs();
        if (hn == "cam_api_inputnow" || hn == "cmapi_105f7f0")
          host.followerInputNow(t);
        else
          host.followerEnable((r.rdx & 0xff) != 0, (r.r8 & 0xff) != 0, uint32_t(r.r9), t);
        continue;
      }
      if (hn.starts_with("fc_piv_")) {
        // The requests' vector arguments are not recorded: 0xf7de20's Norm(up) and 0xf7e5f0's point are taken from
        // the post-state. They write +0xdfc..+0xe3b.
        struct Pivot {
          uint8_t b[0x40];
        };
        uint8_t* kp = reinterpret_cast<uint8_t*>(&host.controller()) + 0xdfc;
        Pivot want;
        std::memcpy(want.b, c.post_dump("p").data(), sizeof want);
        FollowController post;
        std::memcpy(reinterpret_cast<uint8_t*>(&post) + 0xdfc, want.b, sizeof want);
        const ts::Regs& r = c.pre_regs();
        if (hn == "fc_piv_de20") {
          host.pivotUp(post.pivot_vec, (r.r8 & 0xff) != 0);
          host.controller().pivot_vec = post.pivot_vec;
        } else if (hn == "fc_piv_e5f0") {
          host.pivotPoint(post.pivot_e18);
        } else if (hn == "fc_piv_e040") {
          host.pivotRelease();
        } else if (hn == "fc_piv_dfa0") {
          host.pivotRelease(r.xmm_f(1), r.xmm_f(2), r.xmm_f(3));
        } else {
          host.pivotFromWorld((r.rdx & 0xff) != 0);
        }
        Pivot got;
        std::memcpy(got.b, kp, sizeof got);
        camtest::eq_words(C(17), got, want, hn.c_str(), c.frame);
        std::memcpy(kp, want.b, sizeof want);
        continue;
      }
      if (hn == "cm_ovr_ctx") {
        if (!gta || wallrun_aim(c)) continue;
        if (!zip_reaim(c) && !wings_leveling(c)) {
          host.foreignOverride(int(c.pre_regs().r8));
          continue;
        }
        auto nx = std::upper_bound(upd_idx.begin(), upd_idx.end(), idx);
        if (nx == upd_idx.end()) continue;
        w.call = &upd[nx - upd_idx.begin()];
        CameraSettleDesc d;
        if (wings_leveling(c))
          d = msm2::abilities::WingsLevelingSettle(host.matrix());
        else
          std::memcpy(&d, c.pre_dump("desc").data(), sizeof d);
        host.settleSlot(int(c.pre_regs().r8), d, w.time());
        continue;
      }
      if (hn.starts_with("fx_")) {
        const bool apply = hn == "fx_roll" || hn == "fx_pitch", roll = hn.starts_with("fx_roll");
        if (!(roll ? roll_synced : pitch_synced) && !apply) continue;
        const Mat4 pre = camtest::load<Mat4>(c.pre_dump("m"));
        if (std::memcmp(&pre, &host.matrix(), sizeof(Mat4))) host.matrixState() = pre, fx_moved++;
        if (apply) {
          bool& synced = roll ? roll_synced : pitch_synced;
          if (!synced) {
            if (roll) host.rollEffect() = camtest::load<CameraRollEffect>(c.pre_dump("c"));
            else host.pitchEffect() = camtest::load<CameraPitchEffect>(c.pre_dump("c"));
            synced = true;
          }
          const bool live = camtest::fx_gate(rec, fx_gate, c, C(15));
          const float dt = c.pre_regs().xmm_f(2);
          if (roll) {
            host.applyRoll(dt, live);
            const auto want = camtest::load<CameraRollEffect>(c.post_dump("c"));
            const auto& e = host.rollEffect();
            camtest::eq_words(C(15), e.roll, want.roll, "roll effect roll", c.frame);
            camtest::eq_words(C(15), e.roll2, want.roll2, "roll effect roll2", c.frame);
            camtest::eq_words(C(15), e.q, want.q, "roll effect q", c.frame);
          } else {
            host.applyPitch(dt, live);
            const auto want = camtest::load<CameraPitchEffect>(c.post_dump("c"));
            const auto& e = host.pitchEffect();
            camtest::eq_words(C(15), e.pitch, want.pitch, "pitch effect pitch", c.frame);
            camtest::eq_words(C(15), e.q, want.q, "pitch effect q", c.frame);
          }
        } else if (roll) {
          host.removeRoll();
        } else {
          host.removePitch();
        }
        camtest::eq_words(C(15), host.matrix(), camtest::load<Mat4>(c.post_dump("m")), "fx transform", c.frame);
        cam_rec = host.matrix();
        continue;
      }
      if (hn == "cam_update" || hn == "fn_105ea30") {
        applies_mark = host.applies();
        continue;
      }
      if (hn == "cam_api_reset") {
        if (inactive_resets.count(idx)) continue;
        w.mvsel_call = next_mvsel(idx);
        w.step_call = next_step(idx);
        if (gta && hosted) gw.frame(hero, host);
        host.reset(world());
        continue;
      }
      if (hn.starts_with("ctb_s_")) {
        const ts::Regs& r = c.pre_regs();
        CameraTargetBlender& b = host.blender();
        const float x1 = r.xmm_f(1), x2 = r.xmm_f(2);
        const bool dl = (r.rdx & 0xff) != 0;
        if (hn == "ctb_s_e10") CameraTargetBlender_SetUp(b, x1, x2, (r.r9 & 0xff) != 0);
        else if (hn == "ctb_s_e30") CameraTargetBlender_ResetUp(b, dl);
        else if (hn == "ctb_s_d50") CameraTargetBlender_ResetForward(b, dl);
        else if (hn == "ctb_s_e60") CameraTargetBlender_SetOverrides(b, x1, x2);
        else if (hn == "ctb_s_e90") CameraTargetBlender_SetLeftOverride(b, x1, x2);
        else if (hn == "ctb_s_eb0") CameraTargetBlender_Lead(b, 12.0f, x1);
        else if (hn == "ctb_s_f10") CameraTargetBlender_Lead(b, x1, x2);
        else if (hn == "ctb_s_f70") CameraTargetBlender_ResetOnCross(b);
        else if (hn == "ctb_s_fc0") CameraTargetBlender_SetPos(b, camtest::load<Vec3>(c.pre_dump("p")));
        else if (hn == "ctb_s_fd0") CameraTargetBlender_SetSignedAxes(b, dl);
        else if (hn == "ctb_s_fe0") CameraTargetBlender_Catchup(b, x1, x2);
        else CameraTargetBlender_Snap(b, dl);
        continue;
      }
      if (hn == "ctb_update") {
        // The session ends before the mover pass that reads the target matrix.
        if (idx > w.pin.n.calls.back().first) continue;
        sync(host.blender(), camtest::load<CameraTargetBlender>(c.pre_dump("b")), w_blend);
        Mat4 am = camtest::load<Mat4>(c.pre_dump("am"));
        if (std::memcmp(&am, &host.matrix(), sizeof(Mat4))) cam_moved_ctb++;
        host.matrixState() = am;
        // The target component as the blender read it (the GTA pass: its matrix and the hero velocity).
        CameraTargetGame rg{};
        w.target(rg);
        CameraTargetManual& tc = host.target();
        tc.mat = rg.mat;
        if (gta && hosted) {
          hero.stateDt = rg.dt;
          if (w.inner(w.ctb_vel)) hero.vel = rg.vel;
          tc.up = {rg.mat.r[1].x, rg.mat.r[1].y, rg.mat.r[1].z};
          tc.vel = hero.vel;
          tc.surface_vel = {};
          gw.frame(hero, host);
        } else {
          if (w.inner(w.ctb_p)) tc.mat.r[3] = {rg.pos.x, rg.pos.y, rg.pos.z, 1.0f};
          tc.up = rg.up;
          tc.vel = rg.vel;
          tc.surface_vel = rg.offset;
        }
        host.targetUpdate(world());
        camtest::eq_words(C(13), host.blender(), camtest::load<CameraTargetBlender>(c.post_dump("b")), "blender", c.frame);
        continue;
      }
      if (hn == "fc_update") {
        w.calls.gta = gta && !combat_frames.count(c.frame);
        FollowController pre = ctrl_of(c, false);
        const uint32_t aim_pre = pre.swingcam.h_120;
        if (gta) keep_handles(pre, host.controller());
        sync(host.controller(), pre, w.w_ctrl);
        FollowController want = ctrl_of(c, true);
        const ts::Call* en = in_ent.of(rec, c);
        const bool cut = !en && has_cut && ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base == 0x105c0ba;
        const bool inactive = !en && inactive_ret(c);
        if (cut_pending && !cut) {
          cut_pending = false;
          const Mat4 m = camtest::load<CamObj>(
              fa[std::upper_bound(fa_order.begin(), fa_order.end(), idx) - fa_order.begin()].pre_dump("cam")).m;
          if (std::memcmp(&m, &host.matrix(), sizeof(Mat4))) host.matrixState() = m, cut_moved++;
        }
        cut_pending |= cut;
        const ts::Call* outer = en ? en : cut || inactive ? &c : in_cu.of(rec, c);
        if (!outer) {
          unported["fc_update outside HeroCameraManager::Update, CameraEnter, the camera cut and the reset"]++;
          restarts++;
          host.controller() = want;
          continue;
        }
        std::string no = ci.build(c, host.controller());
        if (!no.empty()) {
          unported["update: " + no]++;
          restarts++;
          host.controller() = want;
          continue;
        }
        w.sel_call = w.sel.in(rec, *outer);
        w.mvsel_call = nullptr;
        for (auto& [i, k] : w.mvsel.n.all_inside(rec, *outer))
          if (i < idx) w.mvsel_call = k;
        if (inactive) w.mvsel_call = next_mvsel(idx);
        if (gta) {
          const bool combat = combat_frames.count(c.frame);
          if (combat && want.swingcam.h_120 && want.swingcam.h_120 != aim_pre) combat_aims.insert(want.swingcam.h_120);
          const bool combat_aim = combat_aims.count(aim_pre) || combat_aims.count(want.swingcam.h_120);
          const uint32_t m = ci.g.sel.macro;
          // GtaCameraWorld has no module inputs for modes 6 / 7 and 0xf; the camera can hold such a mode into
          // hosted macro states (abilities_ground: mode 6 after a beam, macro 0x20).
          auto world_mode = [](int32_t mode) { return mode != 6 && mode != 7 && mode != 0xf; };
          // The GTA world has no updrafts (0x1442db0 is true only with one).
          hosted = (m == 0 || m == 4 || m == 0x20 || m == 0x40 || m == 0x1000 || m == 0x2000 || m == 0x2020 ||
                    m == 0x4000 || m == 0x10000000) &&
                   !ci.g.swing.ws_flag && world_mode(host.controller().mode) && world_mode(want.mode) && !in_ovr_off(c.frame) &&
                   !combat && !combat_aim && !other_target_frames.count(c.frame);
          (hosted ? n_hosted : n_off)++;
          n_wall += hosted && m == 4;
          n_crawl += hosted && want.mode == 2;
          if (g_free && !hosted) {
            g_free = false;
            free_done = true;
            std::printf("  free run ends at frame %llu: macro %#x not hosted\n", (unsigned long long)c.frame, m);
          }
          queries.call = &c;
          if (hosted) {
            hero_update(c);
            hero.settingsSwing = en ? last_swing : hero.swingState;
            hero.settingsComp = w.settingsComp();
            hero.stickF128 = w.stickF128();
            hero.stickComp = w.stickComp();
            if (!g_free && !free_done && c.frame >= free_from) {
              g_free = true;
              if (run_place) {
                // The camera target is the recording's here, so the hero is its matrix.
                const uint64_t rec_cm = host.controller().cm;
                const float input_time = host.follower() ? host.follower()->m.input_time : 0.0f;
                host = msm2host::GtaCameraWorld::place(*tun, cam_rec, host.lensFov() * 57.2957795f, host.target().mat,
                                                       input_time);
                rebase_cm(host.controller(), tun->ctrl.cm, rec_cm);
                rebase_cm(host.mover(), tun->ctrl.cm, rec_cm);
                rebase_cm(host.blender(), tun->ctrl.cm, rec_cm);
                rebase_cm(host.collision(), tun->ctrl.cm, rec_cm);
              }
              std::printf("  %s at frame %llu (macro %#x)\n", run_place ? "placed" : "free", (unsigned long long)c.frame, m);
            }
            gw.frame(hero, host);
          }
          if (!en) last_swing = ci.g.swing.swing;
        }
        const ts::Call& fs = fov.need(rec, w.outh.need(rec, c));
        sync_lens(lens_of(fs.pre_dump("lens")));
        w.call_idx = idx;
        w.step_call = next_step(idx);
        if (cut || inactive) applies_mark = host.applies();
        if (en)
          host.enter(world());
        else if (cut)
          host.cut(world());
        else if (inactive)
          host.resetInactive((c.pre_regs().r8 & 0xff) != 0, world());
        else
          host.update((c.pre_regs().r8 & 0xff) != 0, world());
        if (!(gta && hosted) && ci.m2calls.call == &c && ci.m2calls.issued) ci.m2calls.check(C(16));
        // The Follower reads of SwingCam against the recorded results. The recorded 0x105e120 result is also the
        // world part the host ANDs with its Follower test.
        const ts::Call& sc = w.swingcam.need(rec, c);
        if (host.follower() && (sc.pre_regs().r8 & 0xff)) {
          const HostCamera::FollowerReads& fr = host.followerReads();
          if (const ts::Call* fa2 = follow.in(rec, sc_pitch.need(rec, sc)))
            camtest::eq_words(C(11), uint32_t(fr.follow_active), uint32_t(fa2->post_regs().rax & 0xff), "follow_active", c.frame);
          SwingCam p = camtest::load<SwingCam>(sc.post_dump("m"));
          camtest::eq_words(C(10), !p.dive_prev && p.dive ? fr.cam_q_dive : fr.cam_q, camq.need(rec, sc).pre_regs().xmm_f(0),
                            "cam_q", c.frame);
        }
        if (w.sel_call) {
          std::vector<uint64_t> rec_applied;
          for (auto& [i, k] : cs.n.all_inside(rec, *outer)) rec_applied.push_back(k->pre_regs().rdx);
          C(12).checked++;
          uint32_t n = host.applies() - applies_mark;
          if (n != rec_applied.size() || (n && w.address(host.lastApplied()) != rec_applied.back())) {
            if (C(12).failed < 20)
              std::printf("  %s frame %llu: host applied %u assets (last %llx), the game %zu (last %llx)\n", C(12).name.c_str(),
                          (unsigned long long)c.frame, n, n ? (unsigned long long)w.address(host.lastApplied()) : 0ull,
                          rec_applied.size(), rec_applied.empty() ? 0ull : (unsigned long long)rec_applied.back());
            C(12).failed++;
          }
        }
        FollowController got = host.controller();
        // Engine handles: the GTA world numbers its own (only whether one is set is compared).
        if (gta) {
          got.m1_h = want.m1_h;
          if (!got.m2_probe == !want.m2_probe) got.m2_probe = want.m2_probe;
          if (!got.swingcam.h_aim == !want.swingcam.h_aim) got.swingcam.h_aim = want.swingcam.h_aim;
          if (!got.swingcam.h_120 == !want.swingcam.h_120) got.swingcam.h_120 = want.swingcam.h_120;
        }
        if (gta && hosted) diff(got, want, d_ctrl);
        camtest::eq_words(C(0), got, want, "ctrl", c.frame);
        camtest::eq_words(C(1), host.lensFov(), lens_of(fs.post_dump("lens")), "fov", c.frame);
        continue;
      }
      bool a = hn == "mover_frame_a";
      if (!has_ctb) {
        const ts::Call& p = w.pin.need(rec, c);
        host.blender().pos = camtest::load<Vec3>(p.pre_dump("tp"));
        host.target().mat = camtest::load<Mat4>(p.pre_dump("m"));
      }
      auto fs = fov.n.all_inside(rec, c);
      if (a) {
        sync_mover(c, lens_of(fs.front().second->pre_dump("lens")));
        if (gta && hosted) {
          MoverFrameAGame rg{};
          w.frameA(host.mover(), rg);
          hero.frame = rg.clk;
          hero.frameGap = rg.clkb - rg.clk;
          hero.stickX = rg.input.act_x;
          hero.stickY = rg.input.act_y;
          host.target().turn = rg.cam_q;
          host.target().mat = pin_m(c);
          gw.frame(hero, host);
        }
        host.frameA(world());
      } else {
        const ts::Call& sc = w.step.need(rec, c);
        sync_mover(c, sc.pre_regs().xmm_f(3));
        if (has_mvsel)
          camtest::eq_words(C(14), w.stick_address(host.stickConfig()),
                            camtest::load<FollowCameraMover>(sc.pre_dump("mv")).src_cfg, "stick", c.frame);
        const ts::Call* query = nullptr;
        if (gta && hosted) {
          MoverFrameBGame rg{};
          w.frameB(host.mover(), rg);
          hero.frameGap = rg.step.mods.frame - hero.frame;
          if (const msm2host::HostFollower* f = host.follower()) hero.time = f->g.time;
          if (in.obj_vel) hero.vel = *in.obj_vel;
          if (rg.pos.coll) hero.dt = rg.pos.cg.gdt;
          host.target().mat = pin_m(c);
          sweeps.rec.clear();
          sweeps.next = 0;
          hero.platform = false;
          if ((query = coll_query.in(rec, c))) {
            sweeps.load_query(rec, sweep_hooks, cq_line.n, *query);
            if (g_free)
              for (auto& s : sweeps.rec) free_hit_sweeps += !s.hits.empty();
            auto lines = cq_line.n.all_inside(rec, *query);
            hero.collision = lines.at(0).second->pre_dump("ext")[0] != 0;
            hero.platform = lines.size() == 2;
          }
          gw.frame(hero, host);
        }
        host.frameB(c.pre_regs().xmm_f(1), (c.pre_regs().r8 & 0xff) != 0, world());
        if (query) sweeps.done();
      }
      if (w.missing) {
        restart(c, "late update inputs not recorded");
        continue;
      }
      cam_rec = camtest::load<CamObj>(c.post_dump("cam")).m;
      size_t k = a ? 2 : 5;
      FollowCameraMover mv_rec = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      if (gta && hosted) {
        mv_rec = keep_curve_str(mv_rec, host.mover());
        diff(host.mover(), mv_rec, d_mv);
      }
      camtest::eq_words(C(k), host.mover(), mv_rec, "mv", c.frame);
      camtest::eq_words(C(k + 1), host.matrix(), cam_rec, "cam", c.frame);
      if (gta && g_free && !a) {
        const Mat4& hm = host.matrix();
        const Vec3 dp{hm.r[3].x - cam_rec.r[3].x, hm.r[3].y - cam_rec.r[3].y, hm.r[3].z - cam_rec.r[3].z};
        const float d = std::sqrt(dp.x * dp.x + dp.y * dp.y + dp.z * dp.z);
        const float dot = hm.r[2].x * cam_rec.r[2].x + hm.r[2].y * cam_rec.r[2].y + hm.r[2].z * cam_rec.r[2].z;
        const float ang = std::acos(std::fmin(1.0f, std::fmax(-1.0f, dot))) * 57.2957795f;
        if (d > gap_max_d) gap_max_d = d;
        if (ang > gap_max_a) gap_max_a = ang;
        if (d > 0.01f || ang > 0.1f) gap_frame = c.frame;
        if (c.frame % 10 == 0 || ci.g.sel.macro != gap_macro)
          std::printf("  gap frame %llu: %.3f m, %.2f deg (macro %#x)\n", (unsigned long long)c.frame, d, ang, ci.g.sel.macro);
        gap_macro = ci.g.sel.macro;
      }
      if (!fs.empty()) camtest::eq_words(C(k + 2), host.lensFov(), lens_of(fs.back().second->post_dump("lens")), "fov", c.frame);
      if (!a) {
        w.mods_done(C(8), c.frame);
        if (gta && hosted && host.follower())
          for (size_t i = 0; i < w.list.size(); i++)
            if (w.list[i] == host.follower())
              diff(host.follower()->m, camtest::load<FollowModFollower>(in.mod_calls[i]->post_dump("mod")), d_fol);
        const ts::Call* cc = in.coll.in(rec, *w.pos.in(rec, c));
        if (cc && gta && hosted) diff(host.collision(), camtest::load<CameraCollision>(cc->post_dump("comp")), d_coll);
        if (cc)
          camtest::eq_words(C(9), host.collision(), camtest::load<CameraCollision>(cc->post_dump("comp")), "coll", c.frame);
      }
    }
    for (auto& [why, n] : unported) {
      std::printf("  %llu calls not ported (%s), counted as mismatches; state restarted from the recording\n",
                  (unsigned long long)n, why.c_str());
      chk[0].checked += n;
      chk[0].failed += n;
    }
    std::printf("  %zu calls, %llu restarts, %llu Follower components (%llu not created by the host's settings apply)\n",
                seq.size(), (unsigned long long)restarts, (unsigned long long)w.follower_new,
                (unsigned long long)w.follower_ext);
    report_where("controller", w.w_ctrl);
    report_where("mover", w_mv);
    report_where("collision", w.w_coll);
    report_where("Follower", w.w_fol);
    report_where("other modifiers", w.w_mods);
    report_where("lens FOV", w_lens);
    report_where("camera blender", w_blend);
    std::printf("  camera matrix changed outside the camera before %llu passes (not read by them)\n",
                (unsigned long long)cam_moved);
    if (has_ctb)
      std::printf("  camera matrix changed outside the camera before %llu camera blender updates\n",
                  (unsigned long long)cam_moved_ctb);
    if (roll_synced || pitch_synced)
      std::printf("  camera matrix changed outside the camera before %llu effect calls (synced to the recording)\n",
                  (unsigned long long)fx_moved);
    if (cut_moved)
      std::printf("  camera matrix set by the cut's activation (mover vf12, not replayed) before %llu updates (synced)\n",
                  (unsigned long long)cut_moved);
    if (gta && (g_free || free_done))
      std::printf("  gap: max %.3f m, %.2f deg; over 1 cm or 0.1 deg until frame %llu; recorded sweeps with hits %llu\n",
                  gap_max_d, gap_max_a, (unsigned long long)gap_frame, (unsigned long long)free_hit_sweeps);
    if (gta) {
      std::printf("  GTA world: %llu calls hosted (controller updates: %llu in the wall-run states, %llu in camera mode 2), "
                  "%llu on states it does not host\n",
                  (unsigned long long)n_hosted, (unsigned long long)n_wall, (unsigned long long)n_crawl,
                  (unsigned long long)n_off);
      for (auto [what, d] : {std::pair{"controller", &d_ctrl}, {"mover", &d_mv}, {"collision", &d_coll}, {"Follower", &d_fol}}) {
        if (d->empty()) continue;
        std::printf("  GTA world gets wrong: %s (offset: calls):", what);
        for (auto& [o, n] : *d) std::printf(" %zx:%llu", o, (unsigned long long)n);
        std::printf("\n");
      }
    }
    for (size_t i = 0; i < chk.size(); i++) {
      if (!chk[i].checked) continue;
      chk[i].report();
      total[pass * N + i].checked += chk[i].checked;
      total[pass * N + i].failed += chk[i].failed;
      if (chk[i].failed) rc = 1;
    }
    }
  }
  std::printf("== total\n");
  for (auto& t : total)
    if (t.checked) t.report();
  return rc;
}

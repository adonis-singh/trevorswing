// Differential test of the web wings flight steps (port/abilities/web_wings.cpp): every recorded call of a
// ported step is replayed from its pre-state (driver `this`, 0x838 bytes) with the configs, perk components
// and time in state of the enclosing update 0x143fbe0, and the driver must end bit-identical.
#include <bit>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>

#include "kids.h"
#include "msm2/abilities_web_wings.h"
#include "msm2/state.h"

using namespace msm2;
using namespace msm2::abilities;

namespace {

struct Frame {
  const st::Node* up = nullptr;  // ww_update
  HeroWingsuitConfig H;
  WingsuitSetupConfig S;
};

std::map<std::string, int> g_owned;

struct Env final : WingsEnv {
  const st::Node& up;
  const st::Node& call;
  uint64_t img;
  const WingsuitGlideLocal& pre;
  WingsPerkData pd{};
  Env(const st::Node& up, const st::Node& call, uint64_t img, const WingsuitGlideLocal& pre)
      : up(up), call(call), img(img), pre(pre) {}
  bool HasPerk(uint32_t perk) override {
    if (st::load<uint16_t>(up.pre_dump("ncomp")) == 0) __builtin_trap();  // lookup through [actor+0x58]
    const char* w = perk == kPerkWingsDiveBoost ? "pdive"
                    : perk == kPerkWingsDrag    ? "pdrag"
                    : perk == kPerkWingsLift    ? "plift"
                                                : "psteer";
    const bool own = ab::component_in_window(up.pre_dump(w), img + perk);
    if (own) g_owned[w]++;
    return own;
  }
  const WingsPerkData& PerkData(uint32_t) override {
    for (auto* k : call.kids)
      if (k->name() == "ww_perkdata" || k->name() == "ww_perkdata2") {
        pd = st::load<WingsPerkData>(k->post_dump("pd"));
        return pd;
      }
    std::fprintf(stderr, "perk owned but no perk data call recorded (frame %llu)\n", (unsigned long long)call.frame);
    std::abort();
  }
  bool UpdraftHandleLive(uint32_t handle) override {
    if (handle >> 20) __builtin_trap();  // volume calls are not replayed
    return false;
  }
  bool UpdraftVolumeAt(const Vec3&) override { return false; }
  void ClearTrackerUpdraftBit() override {}
  Vec3 CameraForward() override {
    for (auto* k : call.kids)
      if (k->name() == "cam_matrix") return st::load<Vec3>(k->post_dump("m"), 0x20);
    std::fprintf(stderr, "steering read the camera but no cam_matrix call recorded (frame %llu)\n",
                 (unsigned long long)call.frame);
    std::abort();
  }
  float TimeInState() override {
    auto clk = st::load<state::ActorClock>(up.pre_dump("actor"), 0x90);
    return state::TimeInState(clk, st::load<double>(up.pre_dump("clock")), pre.get<double>(0xe0));
  }
};

// Compares the driver word by word; prints the first differing offsets of the first few failing calls.
int g_prints = 0;
void compare(ts::Checker& chk, const char* step, const WingsuitGlideLocal& got, std::span<const uint8_t> want,
             uint64_t frame) {
  if (chk.eq_bytes({got.b, sizeof got.b}, want.subspan(0, sizeof got.b), step, frame)) return;
  if (g_prints++ >= 12) return;
  int n = 0;
  for (uint32_t o = 0; o < sizeof got.b && n < 8; o += 4) {
    uint32_t a, b;
    std::memcpy(&a, got.b + o, 4);
    std::memcpy(&b, want.data() + o, 4);
    if (a == b) continue;
    float fa, fb;
    std::memcpy(&fa, &a, 4);
    std::memcpy(&fb, &b, 4);
    std::printf("    %s frame %llu +0x%03x got %08x (%g) want %08x (%g)\n", step, (unsigned long long)frame, o, a, fa,
                b, fb);
    n++;
  }
}

// Mover contact flag +0x1a8 and normal +0x16c from the mover dump at update entry (the update never moves it).
bool mover_contact(const st::Node& up, Vec3* n) {
  auto m = up.pre_dump("mover");
  *n = st::load<Vec3>(m, 0x16c);
  return st::load<uint8_t>(m, 0x1a8) != 0;
}

// Whole-frame replay of 0x143fbe0: the ported glue and sub-steps run on the driver; every step that is not
// ported is checked against its recorded input and then replaced by its recorded output. Engine calls of the
// ported steps are answered from the callee hooks recorded under that step's call, in order.
struct FrameEnv final : WingsFrameEnv {
  const st::Node& up;
  uint64_t img;
  const WingsuitGlideLocal& pre;
  std::span<const uint8_t> want;
  ts::Checker& chk;
  size_t cursor = 0;
  WingsPerkData pd{};
  std::map<std::string, size_t> taken;
  FrameEnv(const st::Node& up, uint64_t img, const WingsuitGlideLocal& pre, std::span<const uint8_t> want,
           ts::Checker& chk)
      : up(up), img(img), pre(pre), want(want), chk(chk) {}
  const st::Node* find(const char* name) const {
    for (auto* k : up.kids)
      for (auto* kk : k->kids)
        if (kk->name() == name) return kk;
    return nullptr;
  }
  const st::Node& step(const char* name) const {
    for (auto* k : up.kids)
      if (k->name() == name) return *k;
    std::fprintf(stderr, "frame %llu: no recorded %s\n", (unsigned long long)up.frame, name);
    std::abort();
  }
  // The next not yet used call of hook `name` under the step `parent`; nullptr when there is none.
  const st::Node* next_opt(const char* parent, const char* name) {
    size_t& i = taken[std::string(parent) + "/" + name];
    size_t seen = 0;
    for (auto* k : step(parent).kids)
      if (k->name() == name && seen++ == i) {
        i++;
        return k;
      }
    return nullptr;
  }
  const st::Node& next(const char* parent, const char* name) {
    if (auto* k = next_opt(parent, name)) return *k;
    std::fprintf(stderr, "frame %llu: no recorded %s under %s\n", (unsigned long long)up.frame, name, parent);
    std::abort();
  }
  static bool ret_bool(const st::Node& k) { return (k.post_regs().rax & 0xff) != 0; }
  void same_vec(const char* what, const Vec3& got, std::span<const uint8_t> rec) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, rec.subspan(0, sizeof got), what, up.frame);
  }

  bool HasPerk(uint32_t perk) override {
    const char* w = perk == kPerkWingsDiveBoost ? "pdive"
                    : perk == kPerkWingsDrag    ? "pdrag"
                    : perk == kPerkWingsLift    ? "plift"
                                                : "psteer";
    return ab::component_in_window(up.pre_dump(w), img + perk);
  }
  const WingsPerkData& PerkData(uint32_t perk) override {
    const st::Node* k = find(perk == kPerkWingsSteer ? "ww_perkdata2" : "ww_perkdata");
    if (!k) std::abort();
    pd = st::load<WingsPerkData>(k->post_dump("pd"));
    return pd;
  }
  float TimeInState() override {
    auto clk = st::load<state::ActorClock>(up.pre_dump("actor"), 0x90);
    return state::TimeInState(clk, st::load<double>(up.pre_dump("clock")), pre.get<double>(0xe0));
  }
  bool UpdraftHandleLive(uint32_t handle) override {
    if (handle >> 20) __builtin_trap();
    return false;
  }
  bool UpdraftVolumeAt(const Vec3&) override { return false; }
  void ClearTrackerUpdraftBit() override {}
  Vec3 CameraForward() override {
    const st::Node* k = find("cam_matrix");
    if (!k) std::abort();
    return st::load<Vec3>(k->post_dump("m"), 0x20);
  }
  void DeployLeveling() override {}
  void CameraEffectTimerDone(float) override {}
  bool HighAltitude() override { return st::load<float>(want, 0x584) != 0.0f; }
  void TransitionTimerDone() override {}
  uint32_t CreateGlideShake() override { return st::load<uint32_t>(want, 0x818); }
  void GlideShake(uint32_t, float) override {}
  void AudioParams(float, float) override {}
  void CameraHeading(const Vec3&) override {}
  bool MoverContact(Vec3* n) override { return mover_contact(up, n); }

  float Axis(uint32_t action, float) override {
    const st::Node& k = next("ww_input", "ww_axis");
    if (uint32_t(k.pre_regs().rdx) != action) std::abort();
    return k.post_regs().xmm_f(0);
  }
  bool InputRampIn() override { return st::load<uint8_t>(up.pre_dump("g50cf8")) != 0; }
  Vec3 TmStickDir() override { return st::load<Vec3>(step("ww_input").pre_dump("tm"), 0); }
  float TmStickIdle() override { return st::load<float>(step("ww_input").pre_dump("tm"), 0x7d4 - 0x760); }
  bool TmBit802_5() override { return st::load<uint8_t>(step("ww_input").pre_dump("tm"), 0x802 - 0x760) & 0x20; }
  Mat4 ActorMatrix() override {
    return st::load<Mat4>((up.name() == "ww_enter" ? up : step("ww_input")).pre_dump("xform"));
  }
  float TimeInPhase() override { return frame_next("ww_phase").post_regs().xmm_f(0); }
  bool PitchInputNormal() override { return ret_bool(next("ww_input", "ww_invy")); }
  bool YawInputInverted() override { return ret_bool(next("ww_input", "ww_invx")); }
  bool FloorPoint(const Vec3&, Vec3* hit) override {
    const st::Node& k = next("ww_input", "ww_floor");
    *hit = st::load<Vec3>(k.post_dump("hit"));
    return ret_bool(k);
  }
  bool DiveLocked() override {
    const st::Node* k = next_opt("ww_input", "ww_rolllock");
    return k && ret_bool(*k);
  }
  bool DivePressed() override { return ret_bool(next("ww_input", "ww_rollin")); }
  WingsSwingMomentumConfig smc{};
  WingsRewardConfig rwc{};
  void same_f(const char* what, float got, float rec) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 4}, {reinterpret_cast<const uint8_t*>(&rec), 4}, what,
                 up.frame);
  }
  const WingsSwingMomentumConfig& SwingMomentumConfig() override {
    auto sc = next("ww_swexit", "ww_swingcfg").post_dump("sc");
    std::memcpy(smc.b, sc.data(), 0x54);
    return smc;
  }
  void FallMomentum(float a, float b, float c) override {
    const st::Node& k = next("ww_swexit", "ww_fallmom");
    same_f("fall_momentum_a", a, k.pre_regs().xmm_f(1));
    same_f("fall_momentum_b", b, k.pre_regs().xmm_f(2));
    same_f("fall_momentum_c", c, k.pre_regs().xmm_f(3));
  }
  void FallMomentumBoost(float a, float b, float c) override {
    const st::Node& k = next("ww_swexit", "ww_mom2");
    same_f("fall_boost_a", a, k.pre_regs().xmm_f(1));
    same_f("fall_boost_b", b, k.pre_regs().xmm_f(2));
    same_f("fall_boost_c", c, k.pre_regs().xmm_f(3));
  }
  const WingsRewardConfig& RewardConfig() override {
    rwc = st::load<WingsRewardConfig>(next("ww_1440a10", "ww_travcfg").post_dump("wr"));
    return rwc;
  }
  // The call is skipped in the game when the component is missing; a recorded call must match.
  void GlideReward(float amount) override {
    if (auto* k = next_opt("ww_1440a10", "ww_reward1")) same_f("glide_reward", amount, k->pre_regs().xmm_f(1));
  }
  void GlideMeter(float amount) override {
    if (auto* k = next_opt("ww_1440a10", "ww_reward2")) same_f("glide_meter", amount, k->pre_regs().xmm_f(1));
  }
  bool WindActive() override {
    const st::Node& k = next("ww_wind", "ww_windsrc");
    return k.post_regs().rax != 0 && st::load<uint8_t>(k.post_dump("w"), 1) != 0;
  }
  bool ViewVolume() override { return frame_next("ww_viewvol").post_regs().rax != 0; }
  bool PushVolume() override { return next("ww_updpush", "ww_pushvol").post_regs().rax != 0; }
  // Calls of hook `name` under the frame's steps, in call order. A direct step replay starts at its step.
  const st::Node* first = nullptr;
  std::map<std::string, size_t> fcur;
  void start_at(const st::Node& c) { first = &c; }
  const st::Node* frame_next_opt(const char* name) {
    auto it = fcur.find(name);
    if (it == fcur.end()) {
      size_t n = 0;
      for (auto* k : up.kids) {
        if (!first || k == first) break;
        n += k->name() == name;
        for (auto* g : k->kids) n += g->name() == name;
      }
      it = fcur.emplace(name, n).first;
    }
    size_t seen = 0;
    for (auto* k : up.kids) {
      if (k->name() == name && seen++ == it->second) {
        it->second++;
        return k;
      }
      for (auto* g : k->kids)
        if (g->name() == name && seen++ == it->second) {
          it->second++;
          return g;
        }
    }
    return nullptr;
  }
  const st::Node& frame_next(const char* name) {
    if (auto* k = frame_next_opt(name)) return *k;
    std::fprintf(stderr, "frame %llu: no recorded %s (replay from %s)\n", (unsigned long long)up.frame, name,
                 first ? first->name().c_str() : "frame start");
    for (auto* k : up.kids) {
      size_t n = 0;
      for (auto* g : k->kids) n += g->name() == name;
      std::fprintf(stderr, "  %s: %zu\n", k->name().c_str(), n);
    }
    std::abort();
  }
  AnimClip clip{};
  const AnimClip* AnimRequest(uint32_t hash, float) override {
    const st::Node& k = frame_next("ww_animreq");
    if (uint32_t(k.pre_regs().rdx) != hash) {
      std::fprintf(stderr, "frame %llu: anim %08x, recorded %08x\n", (unsigned long long)up.frame, hash,
                   uint32_t(k.pre_regs().rdx));
      std::abort();
    }
    if (k.post_regs().rax == 0) return nullptr;
    auto t = k.post_dump("this");
    const uint32_t v = st::load<uint32_t>(t, 0x714);
    clip = {1.0f, st::load<float>(t, 0x7f8), st::load<float>(t, 0x710), st::load<float>(t, 0x820), v != 0xbf800000u,
            v, st::load<float>(t, 0x718)};
    return &clip;
  }
  float ClipRange(uint32_t hash) override {
    const st::Node& k = frame_next("ww_range");
    if (uint32_t(k.pre_regs().r8) != hash) std::abort();
    return k.post_regs().xmm_f(0);
  }
  bool GraphPending() override { return st::load<uint8_t>(step("ww_anim").pre_dump("graph"), 0) & 1; }
  bool GraphBlending() override { return st::load<uint8_t>(step("ww_anim").pre_dump("graph"), 8) & 1; }
  bool GraphNearEnd(float) override { return ret_bool(frame_next("ww_graph2")); }
  void SetGraphSpeed(float s) override { same_f("graph_speed", s, frame_next("ww_graph3").pre_regs().xmm_f(1)); }
  bool AnimRateLocked() override { return st::load<uint8_t>(step("ww_anim").pre_dump("g2600c4")) != 0; }
  float StateClockNow() override { return st::load<float>(frame_next("ww_stclock").post_dump("clk"), 4); }
  bool TmCanDodge() override { return ret_bool(frame_next("ww_tm1139290")); }
  bool ButtonPressed(uint32_t action, float) override {
    const st::Node& k = frame_next("ww_button");
    if (uint32_t(k.pre_regs().rdx) != action) std::abort();
    return ret_bool(k);
  }
  bool DodgeManagerFree() override { return ret_bool(frame_next("ww_1438780")); }
  void DodgeStart(const Vec3& dir) override { same_vec("dodge_dir", dir, frame_next("ww_dodgestart").pre_dump("dir")); }
  void DodgeContinue() override { frame_next("ww_dodge"); }
  void PostEvent(uint32_t hash) override {
    const uint32_t rec = uint32_t(frame_next("ww_event").pre_regs().rdx);
    if (rec != hash) {
      std::fprintf(stderr, "frame %llu: event %08x, recorded %08x\n", (unsigned long long)up.frame, hash, rec);
      std::abort();
    }
  }
  void IntensityParams(float, float, float, float) override {}
  float AnimGraphPhase() override { return frame_next("ww_graphq").post_regs().xmm_f(0); }
  // The last param call is a tail jump (return address outside the caller range), so it is not recorded.
  void SetAnimParam(uint32_t hash, float value) override {
    const st::Node* k = next_opt("ww_pose", "ww_graphset");
    if (!k) return;
    if (uint32_t(k->pre_regs().rdx) != hash) {
      std::fprintf(stderr, "frame %llu: anim param %08x, recorded %08x\n", (unsigned long long)up.frame, hash,
                   uint32_t(k->pre_regs().rdx));
      std::abort();
    }
    same_f("anim_param", value, k->pre_regs().xmm_f(2));
  }
  Vec3 Slipstream(const Vec3& v) override {
    const st::Node& k = next("ww_slip", "ww_slipsample");
    same_vec("slipstream_in", v, k.pre_dump("v"));
    return st::load<Vec3>(k.post_dump("out"));
  }
  bool MoverDescends() override { return st::load<uint8_t>(up.pre_dump("mover"), 0x716) != 0; }
  Vec3 MoverVelocity() override {
    return state::MoverVelocity(st::load<state::MoverStandard>(up.pre_dump("mover")), true);
  }
  void Move(const Vec3& disp, const Vec3& facing) override {
    const st::Node& k = next("ww_slip", "ww_move");
    same_vec("move_disp", disp, k.pre_dump("disp"));
    same_vec("move_facing", facing, k.pre_dump("facing"));
  }

  bool ProbeResult(int slot, uint32_t handle, Vec3* hit, Vec3* normal) override {
    const st::Node& k = frame_next("ww_getres");
    if (st::load<uint32_t>(k.pre_dump("h")) != handle) {
      std::fprintf(stderr, "frame %llu: probe %d handle %08x, recorded %08x\n", (unsigned long long)up.frame, slot,
                   handle, st::load<uint32_t>(k.pre_dump("h")));
      std::abort();
    }
    if (k.post_regs().rax == 0) return false;
    // The collider writes the result's hit position and second vector into the probe slots.
    auto c = step("ww_coll").post_dump("coll");
    const uint32_t s = slot < 21 ? 0 : (slot - 21) / 4, i = slot < 21 ? slot : (slot - 21) % 4;
    const uint32_t pos = slot < 21 ? 0xd4 + i * 12 : 0x2ec + s * 0x30 + i * 12;
    const uint32_t nrm = slot < 21 ? 0x1d0 + i * 12 : 0x34c + s * 0x30 + i * 12;
    *hit = st::load<Vec3>(c, pos);
    *normal = st::load<Vec3>(c, nrm);
    return true;
  }

};

struct ProbeEnv final : WingsProbeEnv {
  const st::Node& call;
  ts::Checker& chk;
  size_t next = 0;
  ProbeEnv(const st::Node& c, ts::Checker& k) : call(c), chk(k) {}
  Vec3 ActorPosition() override { return st::load<Vec3>(call.pre_dump("xform"), 0x30); }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    size_t seen = 0;
    for (auto* k : call.kids)
      if (k->name() == "ww_sweep" && seen++ == next) {
        next++;
        auto eq = [&](const char* what, const void* got, std::span<const uint8_t> rec, size_t n) {
          chk.eq_bytes({static_cast<const uint8_t*>(got), n}, rec.subspan(0, n), what, call.frame);
        };
        eq("sweep_from", &from, k->pre_dump("from"), 12);
        eq("sweep_to", &to, k->pre_dump("to"), 12);
        eq("sweep_radius", &radius, k->pre_dump("rad"), 4);
        return st::load<uint32_t>(k->post_dump("h"));
      }
    std::fprintf(stderr, "frame %llu: no recorded sweep %zu\n", (unsigned long long)call.frame, next);
    std::abort();
  }
};

// OnEnter replay: engine calls are the hooks recorded directly under the ww_enter call, in order.
struct EnterEnv final : WingsEnterEnv {
  const st::Node& c;
  FrameEnv& fe;
  ts::Checker& chk;
  EnterEnv(const st::Node& c, FrameEnv& fe, ts::Checker& chk) : c(c), fe(fe), chk(chk) {}
  void need(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "frame %llu: enter %s differs from the recording\n", (unsigned long long)c.frame, what);
    std::abort();
  }
  void BaseEnterNotify() override {}
  float GameSetting(uint32_t id) override {
    const st::Node& k = fe.frame_next("GetGameSetting");
    need(st::load<uint32_t>(k.pre_dump("key")) == id, "game setting key");
    return k.post_regs().xmm_f(0);
  }
  bool GraphInGlide() override {
    const st::Node& k = fe.frame_next("anim_instance");
    auto inst = k.dump(1, "inst");
    return inst && st::load<uint32_t>(*inst) == 0x8cf29450u;
  }
  bool ForceEnterAnim() override { return c.pre_dump("g838c")[0] != 0; }
  void GraphReset() override { fe.frame_next("anim_restart"); }
  void AnimRequestBool(uint32_t var, bool v) override {
    const st::Node& k = fe.frame_next("anim_iflag2");
    need(uint32_t(k.pre_regs().rdx) == var && ((k.pre_regs().r8 & 0xff) != 0) == v, "anim request flag");
  }
  float AnimParam(uint32_t hash) override {
    const st::Node& k = fe.frame_next("anim_getvar");
    need(uint32_t(k.pre_regs().r8) == hash, "anim param hash");
    return st::load<float>(k.post_dump("val"));
  }
  uint32_t SwingMode() override { return uint32_t(fe.frame_next("fn_f2fcd0").post_regs().rax); }
  void SwingEnd() override {}
  void SwingCarry(float* a, float* b, float* rate) override {
    const st::Node& k = fe.frame_next("ww_swcarry");
    *a = st::load<float>(k.post_dump("a"));
    *b = st::load<float>(k.post_dump("b"));
    *rate = st::load<float>(k.post_dump("c"));
  }
  void DeployCameraShake() override { fe.frame_next("ww_shake"); }
  void FastEntryEffect(float v) override {
    if (const st::Node* k = fe.frame_next_opt("ww_fastfx")) fe.same_f("fast_entry_effect", v, k->pre_regs().xmm_f(1));
  }
  void EnterNotify(bool fast) override {
    need(c.post_dump("tcdf")[0] == uint8_t(fast), "traversal fast flag");
    need(st::load<uint64_t>(c.post_dump("tc")) == 0x0000000200000001ull, "traversal mode");
  }
};

// Glide entry (0x1120960 / 0x1138ee0). root is ww_transition or a ww_intest call; the input test's callees
// are its kids.
struct TransitionEnv final : WingsTransitionEnv {
  const st::Node& root;
  FrameEnv& fe;
  ts::Checker& chk;
  std::vector<uint8_t> comp;
  TransitionEnv(const st::Node& root, FrameEnv& fe, ts::Checker& chk) : root(root), fe(fe), chk(chk) {}
  void need(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "frame %llu: glide entry %s differs from the recording\n", (unsigned long long)root.frame,
                 what);
    std::abort();
  }
  const st::Node& intest() { return root.name() == "ww_intest" ? root : fe.step("ww_intest"); }
  const st::Node& request() { return fe.step("ww_ssmreq"); }
  int GameSetting(uint32_t id) override {
    const st::Node& k = fe.frame_next("ww_setting");
    chk.eq_u32(id, st::load<uint32_t>(k.pre_dump("id")), "glide setting id", root.frame);
    return int(k.post_regs().rax & 0xff);
  }
  int InputMode() override { return st::load<int32_t>(intest().pre_dump("gmode")); }
  bool ButtonTap(uint32_t action, float window) override {
    const st::Node& k = fe.frame_next("ww_btntap");
    chk.eq_u32(action, uint32_t(k.pre_regs().rdx), "glide tap action", root.frame);
    fe.same_f("glide_tap_window", window, k.pre_regs().xmm_f(2));
    return FrameEnv::ret_bool(k);
  }
  bool ButtonPressed(uint32_t action, float window) override {
    const st::Node& k = fe.frame_next("ww_button");
    chk.eq_u32(action, uint32_t(k.pre_regs().rdx), "glide press action", root.frame);
    fe.same_f("glide_press_window", window, k.pre_regs().xmm_f(2));
    return FrameEnv::ret_bool(k);
  }
  bool ButtonHeld(uint32_t action) override {
    const st::Node& k = fe.frame_next("ww_btnheld");
    chk.eq_u32(action, uint32_t(k.pre_regs().rdx), "glide held action", root.frame);
    return FrameEnv::ret_bool(k);
  }
  void ConsumeButton(uint32_t action) override {
    const st::Node& k = fe.frame_next("fd_1056b90");
    chk.eq_u32(action, uint32_t(k.pre_regs().rdx), "glide consume action", root.frame);
  }
  int AirState() override {
    const st::Node* k = fe.frame_next_opt("ww_findcomp");
    if (!k) k = &fe.frame_next("ww_findcomp2");
    if (k->post_regs().rax == 0) return 0;
    auto c = k->post_dump("comp");
    comp.assign(c.begin(), c.end());
    const uint64_t vt = st::load<uint64_t>(c) - fe.img;
    if (vt == 0x5452698) return 1;              // HeroStateAirDodge
    if (vt == 0x5454c48 || vt == 0x5446ac8) return 2;  // HeroStateFall, HeroStateJump
    std::fprintf(stderr, "frame %llu: air state vtable %llx not known\n", (unsigned long long)root.frame,
                 (unsigned long long)vt);
    std::abort();
  }
  float AirStateTime() override { return fe.frame_next("ww_timein").post_regs().xmm_f(0); }
  float AirStateAirTime() override {
    const float a = st::load<float>(comp, 0x3a8), b = st::load<float>(comp, 0x3a4);
    return a > 0.0f ? fmin_sse(a, b) : b;
  }
  bool NearGround(float a, float b) override {
    const st::Node& k = fe.frame_next("ww_nearground");
    fe.same_f("glide_near_a", a, k.pre_regs().xmm_f(0));
    fe.same_f("glide_near_b", b, k.pre_regs().xmm_f(1));
    return FrameEnv::ret_bool(k);
  }
  bool PushVolume() override { return fe.frame_next("ww_pushvol").post_regs().rax != 0; }
  bool UpdraftVolume() override { return fe.frame_next("ww_updvol").post_regs().rax != 0; }
  const uint8_t* Mover() override { return root.pre_dump("mover").data(); }
  const uint8_t* Abilities() override { return intest().pre_dump("abil").data(); }
  float SwingTracker3f8() override { return st::load<float>(root.pre_dump("trk")); }
  Vec3 MoverVelocity() override { return st::load<Vec3>(request().pre_dump("data"), 0x28); }
  bool RequestGlide(const WingsEnterData& a) override {
    const st::Node& k = fe.frame_next("ww_ssmreq");
    need(k.pre_regs().rdx == fe.img + 0xb25ffc0, "state class");
    auto m = k.pre_dump("data");
    chk.eq_u32(a.u8(4), m[4], "glide data size", root.frame);
    chk.eq_bytes({a.b + 0x21, 0x44 - 0x21}, m.subspan(0x21, 0x44 - 0x21), "glide data", root.frame);
    return FrameEnv::ret_bool(k);
  }
};

struct ExitEnv final : WingsExitEnv {
  const st::Node& c;
  FrameEnv& fe;
  ExitEnv(const st::Node& c, FrameEnv& fe) : c(c), fe(fe) {}
  void BaseExit() override {}
  void StopGlideShake(uint32_t shake, float fade) override {
    const st::Node& k = fe.frame_next("cmapi_1062330");
    if (uint32_t(k.pre_regs().rdx) != shake) std::abort();
    fe.same_f("shake_fade", fade, k.pre_regs().xmm_f(2));
  }
  void ExitNotify() override {}
  void SwingHandoff(float carry, bool) override {
    fe.same_f("swing_carry", carry, fe.frame_next("ww_swhand").pre_regs().xmm_f(1));
  }
  void ConsumeButton(uint32_t action) override {
    if (uint32_t(fe.frame_next("fd_1056b90").pre_regs().rdx) != action) std::abort();
  }
};

struct CheckEnv final : WingsCheckEnv {
  const st::Node& c;
  FrameEnv& fe;
  ts::Checker& chk;
  CheckEnv(const st::Node& c, FrameEnv& fe, ts::Checker& chk) : c(c), fe(fe), chk(chk) {}
  void need(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "frame %llu: check %s differs from the recording\n", (unsigned long long)c.frame, what);
    std::abort();
  }
  bool slot(const char* name) { return FrameEnv::ret_bool(fe.frame_next(name)); }
  const st::Node& at(const char* name) { return fe.frame_next(name); }
  double FrameDt() override { return st::load<double>(c.pre_dump("clock"), 0x20); }
  bool TmF7c4Bit30() override { return (st::load<uint32_t>(c.pre_dump("tm"), 4) >> 30) & 1; }
  bool AssistMode() override { return slot("ww_assist"); }
  float StateClockSince() override { return at("ww_stsince").post_regs().xmm_f(0); }
  float HeroGravity() override { return at("fn_f2fcf0").post_regs().xmm_f(0); }
  float MoverF6dc() override { return st::load<float>(c.pre_dump("mover"), 0x6dc); }
  float MoverF6e0() override { return st::load<float>(c.pre_dump("mover"), 0x6e0); }
  bool LandingEnabled() override { return slot("fn_f30f70"); }
  bool LandingIdle(float t, float x) override {
    const st::Node& k = at("fn_f37b80");
    fe.same_f("landing_idle_t", t, k.pre_regs().xmm_f(1));
    fe.same_f("landing_idle_x", x, k.pre_regs().xmm_f(2));
    return FrameEnv::ret_bool(k);
  }
  void LandingPredict(float t, float x) override {
    const st::Node& k = at("fn_f2f010");
    fe.same_f("landing_predict_t", t, k.pre_regs().xmm_f(1));
    fe.same_f("landing_predict_x", x, k.pre_regs().xmm_f(2));
  }
  uint8_t Tm1138820() override { return st::load<uint8_t>(c.pre_dump("tm"), 0x40) & 1; }
  const st::Node& request(uint32_t cls) {
    const st::Node& k = at("hero_request_transition");
    need(k.pre_regs().rdx == fe.img + cls, "landing state");
    return k;
  }
  bool RequestLandIdle(const WingsLandIdle& r) override {
    const st::Node& k = request(0xb250bc0);
    auto m = k.pre_dump("data");
    fe.same_f("land_idle_40", r.f40, st::load<float>(m, 0x40));
    fe.same_f("land_idle_44", r.f44, st::load<float>(m, 0x44));
    need(st::load<uint32_t>(m, 0x48) == r.hash48 && m[0x33] == r.f33, "land idle hash/+0x33");
    if (r.settled)
      need(st::load<uint32_t>(m, 0x4c) == 0x101000cu && st::load<uint16_t>(m, 0x50) == 0x100, "land idle settled");
    else
      need(m[0x4c] == 0xb && m[0x4f] == 1, "land idle moving");
    return FrameEnv::ret_bool(k);
  }
  bool RequestLand(const WingsLand& r) override {
    const st::Node& k = request(0xb246af0);
    auto m = k.pre_dump("data");
    fe.same_f("land_4c", r.f4c, st::load<float>(m, 0x4c));
    fe.same_f("land_50", r.f50, st::load<float>(m, 0x50));
    fe.same_f("land_54", r.f54, st::load<float>(m, 0x54));
    fe.same_f("land_3f", r.f3f, st::load<float>(m, 0x3f));
    need(m[0x58] == r.f58 && m[0x45] == r.f45 && st::load<uint32_t>(m, 0x48) == r.hash48, "land bytes");
    return FrameEnv::ret_bool(k);
  }
  bool Tm7a0() override { return slot("ww_tm7a0"); }
  bool Swing() override { return slot("TM_TransitionSwing"); }
  bool WingsuitStop() override { return slot("ww_tmstop"); }
  bool WebZipEarly(uint32_t a) override {
    const st::Node& k = at("zip_tm_webzip");
    need(uint32_t(k.pre_regs().rdx) == a, "web zip arg");
    return FrameEnv::ret_bool(k);
  }
  void Tm113a610() override {}
  bool WebLineFire() override { return slot("fn_110c8a0"); }
  bool SwingCorner(uint32_t b) override {
    const st::Node& k = at("TM_TransitionSwingCorner");
    need(uint32_t(k.pre_regs().rdx) == 2 && uint32_t(k.pre_regs().r8) == b, "swing corner args");
    return FrameEnv::ret_bool(k);
  }
  bool AirTrick(float gravity) override {
    const st::Node& k = at("ww_airtrick");
    fe.same_f("air_trick_gravity", gravity, st::load<float>(k.pre_dump("data"), 0x18));
    return FrameEnv::ret_bool(k);
  }
  bool Jump() override {
    const st::Node& k = at("TM_TransitionJump");
    fe.same_f("jump_xmm1", std::bit_cast<float>(0x3e4ccccdu), k.pre_regs().xmm_f(1));
    fe.same_f("jump_38", -1.0f, st::load<float>(k.pre_dump("stk"), 0x40));
    return FrameEnv::ret_bool(k);
  }
  bool Drag() override { return slot("fn_11210b0"); }
  bool LedgeGrab() override {
    const st::Node& k = at("fn_1110150");
    need(uint32_t(k.pre_regs().rdx) == 0x14, "ledge grab arg");
    return FrameEnv::ret_bool(k);
  }
  bool WallRun(uint32_t flags, float f) override {
    const st::Node& k = at("TM_TransitionWallRun");
    need(uint32_t(k.pre_regs().rdx) == flags, "wall run flags");
    fe.same_f("wall_run_f", f, st::load<float>(k.pre_dump("stk"), 0x28));
    return FrameEnv::ret_bool(k);
  }
  bool Swim() override { return slot("fn_112ede0"); }
  bool Pickup() override { return slot("fn_1130c50"); }
  bool WebYank() override { return slot("fn_110dd50"); }
  bool Tm668() override {
    const st::Node& k = at("ww_tm668");
    fe.same_f("tm668_xmm1", -1.0f, k.pre_regs().xmm_f(1));
    fe.same_f("tm668_xmm3", std::bit_cast<float>(0xbf666666u), k.pre_regs().xmm_f(3));
    return FrameEnv::ret_bool(k);
  }
  bool PowerJump() override { return slot("fn_1107910"); }
  bool VenomDash() override { return slot("fn_11076e0"); }
  bool Fall(const Vec3& vel, uint32_t hash, uint32_t hashC, bool flag) override {
    const st::Node& k = at("TM_TransitionFall");
    fe.same_vec("fall_vel", vel, k.pre_dump("vel"));
    auto m = k.pre_dump("data");
    need(st::load<uint32_t>(m, 0) == hash && st::load<uint32_t>(m, 0xc) == hashC, "fall hashes");
    need(bool(m[0x98] & 0x10) == flag && bool(m[0x99] & 1) == flag, "fall flags");
    return FrameEnv::ret_bool(k);
  }
  void Tm113a520() override {}
};

// Updraft calls with a live volume handle, a volume found by the lookup, or a nonzero updraft state.
bool in_volume(const st::Node& c, const WingsuitGlideLocal& pre) {
  if (pre.get<uint32_t>(0x5d0) >> 20 || pre.get<uint32_t>(0x5d8) != 0) return true;
  for (auto* k : c.kids)
    if (k->name() == "ww_updvol" && k->post_regs().rax != 0) return true;
  return false;
}

using Step = std::function<void(WingsuitGlideLocal&, const Frame&, float, Env&)>;

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_web_wings"};
  const std::map<std::string, Step> steps = {
      {"ww_boost", [](WingsuitGlideLocal& d, const Frame& f, float h, Env& e) { WingsDiveBoost(d, f.S, h, e); }},
      {"ww_ddrag", [](WingsuitGlideLocal& d, const Frame& f, float h, Env&) { WingsDeployDrag(d, f.H, h); }},
      {"ww_aero", [](WingsuitGlideLocal& d, const Frame& f, float h, Env& e) { WingsAero(d, f.S, f.H, h, e); }},
      {"ww_updraft", [](WingsuitGlideLocal& d, const Frame&, float, Env& e) { WingsUpdraft(d, e); }},
      {"ww_steer", [](WingsuitGlideLocal& d, const Frame& f, float h, Env& e) { WingsSteer(d, f.S, h, e); }},
      {"ww_pitch", [](WingsuitGlideLocal& d, const Frame& f, float h, Env&) { WingsPitch(d, f.S, h); }},
      {"ww_strafe", [](WingsuitGlideLocal& d, const Frame& f, float dt, Env&) { WingsStrafe(d, f.S, dt); }},
      {"ww_look", [](WingsuitGlideLocal& d, const Frame&, float dt, Env& e) { WingsLook(d, dt, e); }},
      {"ww_divemom", [](WingsuitGlideLocal& d, const Frame& f, float dt, Env&) { WingsDiveMomentum(d, f.S, dt); }},
      {"ww_impact",
       [](WingsuitGlideLocal& d, const Frame& f, float dt, Env&) {
         Vec3 n;
         const bool c = mover_contact(*f.up, &n);
         WingsImpact(d, f.H, dt, c, n);
       }},
  };
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("ww_update")) {
      std::printf("%s: no web wings hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec, {"ww_update",  "ww_cfg",       "ww_boost",  "ww_ddrag",   "ww_aero",    "ww_updraft",
                        "ww_steer",   "ww_pitch",     "ww_coll",   "ww_input",   "ww_updpush", "ww_impact",
                        "ww_view",    "ww_look",      "ww_pose",   "ww_strafe",  "ww_anim",    "ww_wind",
                        "ww_slip",    "ww_swexit",    "ww_1440a10", "ww_intens", "ww_divemom", "ww_perkdata",
                        "ww_perkdata2", "ww_updvol",  "cam_matrix", "ww_axis",    "ww_floor",   "ww_rolllock",
                        "ww_rollin",  "ww_invy",      "ww_invx",   "ww_phase",   "ww_viewvol", "ww_pushvol",
                        "ww_slipsample", "ww_move",   "ww_event",  "ww_animreq", "ww_dodge",   "ww_dodgestart",
                        "ww_button",  "ww_range",     "ww_stclock", "ww_graphq", "ww_graph2",  "ww_graph3",
                        "ww_tm1139290", "ww_travcfg", "ww_reward1",
                        "ww_reward2", "ww_swingcfg", "ww_fallmom", "ww_mom2", "ww_windsrc", "ww_graphset", "ww_1438780",
                        "ww_issue", "ww_sweep", "ww_getres", "ww_enter", "GetGameSetting", "fn_f2fcd0",
                        "anim_instance", "anim_restart", "anim_iflag2", "anim_getvar", "ww_swcarry", "ww_shake",
                        "ww_fastfx", "ww_exit", "cmapi_1062330", "fd_1056b90", "ww_swhand", "ww_check",
                        "ww_assist", "ww_stsince", "fn_f2fcf0", "ww_tm7a0", "TM_TransitionSwing", "ww_tmstop",
                        "zip_tm_webzip", "fn_110c8a0", "TM_TransitionSwingCorner", "ww_airtrick",
                        "TM_TransitionJump", "fn_11210b0", "fn_1110150", "TM_TransitionWallRun", "fn_112ede0",
                        "fn_1130c50", "fn_110dd50", "ww_tm668", "fn_1107910", "fn_11076e0", "TM_TransitionFall",
                        "fn_f30f70", "fn_f37b80", "fn_f2f010", "hero_request_transition", "ww_intest",
                        "ww_transition", "ww_setting", "ww_btntap", "ww_btnheld", "ww_findcomp", "ww_findcomp2",
                        "ww_timein", "ww_nearground", "ww_ssmreq"});
    const bool calls = rec.hook_by_name("ww_axis") != nullptr;
    const bool probes = rec.hook_by_name("ww_getres") != nullptr;
    if (!calls) std::printf("%s: no step callee hooks in spec, whole frames and engine-facing steps skipped\n", dir.c_str());
    if (!probes) std::printf("%s: no probe hooks in spec, whole frames, collider and probe issue skipped\n", dir.c_str());
    ts::Checker chk{"abilities_web_wings " + st::session_name(dir)};
    std::map<std::string, int> count, changed;
    g_owned.clear();
    int updates = 0, cfgs = 0, volume_calls = 0, pitch_cov[3] = {}, frames = 0, frames_vol = 0;
    for (auto* up : tree.calls("ww_update")) {
      Frame f;
      f.up = up;
      f.H = st::load<HeroWingsuitConfig>(up->post_dump("H"));
      f.S = st::load<WingsuitSetupConfig>(up->post_dump("S"));
      updates++;
      {
        bool vol = false;
        for (auto* c : up->kids)
          if (c->name() == "ww_updraft" && in_volume(*c, st::load<WingsuitGlideLocal>(c->pre_dump("this")))) vol = true;
        if (vol) {
          frames_vol++;
        } else if (calls && probes) {
          auto d = st::load<WingsuitGlideLocal>(up->pre_dump("this"));
          const auto pre = d;
          auto want = up->post_dump("this");
          d.set(0x508, st::load<uint64_t>(want, 0x508));
          d.set(0x510, st::load<uint64_t>(want, 0x510));
          FrameEnv env(*up, rec.image_base, pre, want, chk);
          WingsUpdate(d, f.H, f.S, st::load<float>(up->pre_dump("aero")), up->pre_regs().xmm_f(1), env);
          compare(chk, "ww_frame", d, want, up->frame);
          frames++;
        }
      }
      for (auto* c : up->kids) {
        if (probes && c->name() == "ww_coll") {
          auto d = st::load<WingsuitGlideLocal>(up->pre_dump("this"));
          auto in = c->pre_dump("coll"), out = c->post_dump("coll");
          const size_t n = in.size();
          std::memcpy(d.b + 0x140, in.data(), n);
          auto want = d;
          std::memcpy(want.b + 0x140, out.data(), n);
          FrameEnv env(*up, rec.image_base, st::load<WingsuitGlideLocal>(up->pre_dump("this")), up->post_dump("this"),
                       chk);
          env.start_at(*c);
          WingsCollide(d, env);
          compare(chk, "ww_coll", d, {want.b, sizeof want.b}, c->frame);
          count["ww_coll"]++;
          continue;
        }
        if (calls && (c->name() == "ww_input" || c->name() == "ww_updpush" || c->name() == "ww_view" ||
                      c->name() == "ww_slip" || c->name() == "ww_wind" || c->name() == "ww_intens" ||
                      c->name() == "ww_swexit" || c->name() == "ww_1440a10" || c->name() == "ww_pose" ||
                      c->name() == "ww_anim")) {
          auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
          const auto pre = d;
          const auto upPre = st::load<WingsuitGlideLocal>(up->pre_dump("this"));
          FrameEnv env(*up, rec.image_base, upPre, up->post_dump("this"), chk);
          env.start_at(*c);
          const float dt = c->pre_regs().xmm_f(1);
          if (c->name() == "ww_input") WingsInput(d, f.S, dt, env);
          else if (c->name() == "ww_updpush") WingsUpdraftPush(d, dt, env);
          else if (c->name() == "ww_view") WingsViewBasis(d, env);
          else if (c->name() == "ww_wind") WingsWind(d, env);
          else if (c->name() == "ww_intens") WingsIntensity(d, dt, env);
          else if (c->name() == "ww_pose") WingsPose(d, dt, env);
          else if (c->name() == "ww_anim") WingsAnim(d, f.H, f.S, dt, env);
          else if (c->name() == "ww_swexit") WingsSwingExit(d, dt, env);
          else if (c->name() == "ww_1440a10") WingsRewards(d, dt, env);
          else WingsMove(d, dt, env);
          compare(chk, c->name().c_str(), d, c->post_dump("this"), c->frame);
          count[c->name()]++;
          if (std::memcmp(pre.b, d.b, sizeof d.b) != 0) changed[c->name()]++;
          continue;
        }
        if (c->name() == "ww_cfg") {
          auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
          const auto pre = d;
          Env env(*up, *c, rec.image_base, pre);
          WingsAeroDragScale(d, f.S, st::load<float>(up->pre_dump("aero")), env);
          // The reload writes the config pointers; the port gets the configs as arguments.
          auto want = c->post_dump("this");
          d.set(0x508, st::load<uint64_t>(want, 0x508));
          d.set(0x510, st::load<uint64_t>(want, 0x510));
          compare(chk, "ww_cfg", d, want, c->frame);
          cfgs++;
          continue;
        }
        auto it = steps.find(c->name());
        if (it == steps.end()) continue;
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        if (c->name() == "ww_updraft" && in_volume(*c, pre)) {
          volume_calls++;
          continue;
        }
        Env env(*up, *c, rec.image_base, pre);
        it->second(d, f, c->pre_regs().xmm_f(1), env);
        compare(chk, c->name().c_str(), d, c->post_dump("this"), c->frame);
        count[c->name()]++;
        if (std::memcmp(pre.b, d.b, sizeof d.b) != 0) changed[c->name()]++;
        if (c->name() == "ww_pitch") {
          const float y = pre.f(0x7e0), dz = f.S.f(0x158);
          pitch_cov[y > dz ? 0 : y < -dz ? 1 : 2]++;
        }
      }
    }
    int enters = 0;
    if (rec.hook_by_name("ww_swcarry"))
      for (auto* c : tree.calls("ww_enter")) {
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        auto want = c->post_dump("this");
        for (uint32_t o : {0x508u, 0x510u, 0x140u + 0x78u}) d.set(o, st::load<uint64_t>(want, o));
        WingsEnterData a;
        std::memcpy(a.b, c->pre_dump("td").data(), sizeof a.b);
        const auto S = st::load<WingsuitSetupConfig>(c->post_dump("S"));
        FrameEnv fe(*c, rec.image_base, pre, want, chk);
        EnterEnv ee(*c, fe, chk);
        WingsEnter(d, a, S, st::load<float>(c->pre_dump("aero")), fe, ee);
        compare(chk, "ww_enter", d, want, c->frame);
        enters++;
      }
    std::printf("%s: %d enters\n", st::session_name(dir).c_str(), enters);
    int checks = 0, taken = 0;
    if (rec.hook_by_name("ww_tm7a0"))
      for (auto* c : tree.calls("ww_check")) {
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        auto want = c->post_dump("this");
        FrameEnv fe(*c, rec.image_base, pre, want, chk);
        CheckEnv ce(*c, fe, chk);
        const bool r = WingsCheckTransitions(d, fe, ce);
        compare(chk, "ww_check", d, want, c->frame);
        chk.eq_u32(uint32_t(r), uint32_t(c->post_regs().rax & 0xff), "ww_check result", c->frame);
        checks++;
        taken += r;
      }
    std::printf("%s: %d transition checks (%d taken)\n", st::session_name(dir).c_str(), checks, taken);
    int exits = 0;
    if (rec.hook_by_name("ww_swhand"))
      for (auto* c : tree.calls("ww_exit")) {
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        auto want = c->post_dump("this");
        FrameEnv fe(*c, rec.image_base, pre, want, chk);
        ExitEnv ee(*c, fe);
        WingsExit(d, fe, ee);
        compare(chk, "ww_exit", d, want, c->frame);
        exits++;
      }
    std::printf("%s: %d exits\n", st::session_name(dir).c_str(), exits);
    int intests = 0, intest_true = 0, transitions = 0, glides = 0;
    if (rec.hook_by_name("ww_ssmreq")) {
      const WingsuitGlideLocal none{};
      for (auto* c : tree.calls("ww_intest")) {
        const auto tm = st::load<state::TransitionManager>(c->pre_dump("tm"));
        FrameEnv fe(*c, rec.image_base, none, {}, chk);
        TransitionEnv te(*c, fe, chk);
        const bool r = WingsInputTest(tm, (c->pre_regs().rdx & 0xff) != 0, te);
        chk.eq_u32(uint32_t(r), uint32_t(c->post_regs().rax & 0xff), "ww_intest result", c->frame);
        intests++;
        intest_true += r;
      }
      for (auto* c : tree.calls("ww_transition")) {
        auto tm = st::load<state::TransitionManager>(c->pre_dump("tm"));
        const auto& R = c->pre_regs();
        const Vec3 vel = R.r8 ? st::load<Vec3>(c->pre_dump("vel")) : Vec3{};
        const float arg = R.r9 ? st::load<float>(c->pre_dump("arg")) : 0.0f;
        FrameEnv fe(*c, rec.image_base, none, {}, chk);
        TransitionEnv te(*c, fe, chk);
        const bool r = WingsTransition(tm, uint32_t(R.rdx), R.r8 ? &vel : nullptr, R.r9 ? &arg : nullptr,
                                       st::load<uint32_t>(c->pre_dump("stk"), 0x28), te);
        chk.eq_bytes({reinterpret_cast<const uint8_t*>(&tm), sizeof tm}, c->post_dump("tm").subspan(0, sizeof tm),
                     "ww_transition tm", c->frame);
        chk.eq_u32(uint32_t(r), uint32_t(c->post_regs().rax & 0xff), "ww_transition result", c->frame);
        transitions++;
        glides += r;
      }
    }
    std::printf("%s: %d glide input tests (%d true), %d glide transitions (%d entered)\n",
                st::session_name(dir).c_str(), intests, intest_true, transitions, glides);
    int issues = 0;
    if (probes)
      for (auto* c : tree.calls("ww_issue")) {
        WingsuitGlideLocal d{};
        auto in = c->pre_dump("coll"), drv = c->pre_dump("drv");
        std::memcpy(d.b + 0x140, in.data(), in.size());
        std::memcpy(d.b + 0x518, drv.data(), drv.size());
        auto want = d;
        auto out = c->post_dump("coll");
        std::memcpy(want.b + 0x140, out.data(), out.size());
        ProbeEnv env(*c, chk);
        WingsIssueLookAhead(d, env);
        compare(chk, "ww_issue", d, {want.b, sizeof want.b}, c->frame);
        issues++;
      }
    std::printf("%s: %d probe issues\n", st::session_name(dir).c_str(), issues);
    std::printf("%s: %d frames replayed whole (%d with updraft volumes skipped)\n", st::session_name(dir).c_str(),
                frames, frames_vol);
    std::printf("%s: %d updates, %d config reloads", st::session_name(dir).c_str(), updates, cfgs);
    for (auto& [n, k] : count) std::printf(", %d %s (%d changed the driver)", k, n.c_str(), changed[n]);
    std::printf("; pitch stick forward %d back %d neutral %d", pitch_cov[0], pitch_cov[1], pitch_cov[2]);
    std::printf("; %d updraft calls inside or leaving a volume (not ported); perk owned:", volume_calls);
    for (auto& [n, k] : g_owned) std::printf(" %s %d", n.c_str(), k);
    std::printf("\n");
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

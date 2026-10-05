// The aim mode replayed on the test set (harness/hook/specs/testset/aim_mode.spec, idle.spec):
//   aimm_upd    HeroAimManagerLocal's update 0x104c100 (port/aimmode/manager.cpp) from the manager words before the
//               call, its globals and components, every callee answering from the calls recorded inside it (in
//               order, per callee); the words after the call, the outputs (lock 0x2d, events, cut, the lock-on tick,
//               the toggle consume) and the use of every recorded inner call must match.
//   aimm_tm298  TM +0x298 0x110f3c0 from the TM bits, the aim type and the current state's class: refused calls must
//               be refused natively; a request's own answer is the recorded result.
//   aimm_dvf21  HeroStateAimModeIdleLocal vf21 0x1357640 with its inner calls (0x115e000, TM +0x70 / +0x68,
//               State_TimeInState, 0x28cd810) answering from the recording; result and the requests' arguments.
//   idle_dground_override  vf20 0x1357600: its Idle vf20 0x1363bf0 (idle_dground, tail-jumped, so recorded inside it)
//               runs iff 0x115e000 answered true (aimm_weapon when recorded); the result is that call's.
// Sessions without a hook give 0 checks for it.
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/aim_manager.h"
#include "msm2/state_aim_mode_idle.h"

namespace {

using namespace msm2;
namespace aim = msm2::aim;
namespace st = msm2::state;

std::optional<std::span<const uint8_t>> dumpOpt(const ts::Call& c, int phase, const char* label) {
  const ts::CallRecord* r = phase ? c.post : c.pre;
  if (!r) return std::nullopt;
  for (const auto& def : c.hook->dumps) {
    if (def.phase != phase || def.label != label) continue;
    for (const auto& d : r->dumps)
      if (d.id == def.id) return d.ok ? std::optional(d.data) : std::nullopt;
  }
  return std::nullopt;
}
uint8_t al(const ts::Call& c) { return uint8_t(c.post_regs().rax); }

// The calls of the inner hooks recorded between an outer call's entry and return records on its thread, per hook, in
// order.
struct Inner {
  std::map<std::string, std::vector<const ts::Call*>> by;
  std::map<std::string, size_t> next;
  uint64_t unexpected = 0;  // a port query with no recorded call left
  const ts::Call* pop(const std::string& name) {
    auto& v = by[name];
    size_t& i = next[name];
    if (i < v.size()) return v[i++];
    ++unexpected;
    return nullptr;
  }
  uint64_t left() const {
    uint64_t n = 0;
    for (const auto& [name, v] : by) {
      auto it = next.find(name);
      n += v.size() - (it == next.end() ? 0 : it->second);
    }
    return n;
  }
};

struct Session {
  std::map<std::string, std::vector<ts::Call>> calls;
  Inner inner(const ts::Call& outer, const std::vector<std::string>& names) const {
    Inner in;
    if (!outer.post) return in;
    for (const auto& n : names) {
      auto it = calls.find(n);
      if (it == calls.end()) continue;
      for (const auto& c : it->second)
        // Records are in file (call) order; seq counts per hook.
        if (c.pre && c.pre->tid == outer.pre->tid && c.pre > outer.pre && c.pre < outer.post)
          in.by[n].push_back(&c);
    }
    return in;
  }
};

const std::vector<std::string> kUpdInner = {"aimm_setting", "aimm_selector", "aimm_held", "aimm_free", "aimm_camactive",
                                            "aimm_camidle", "aimm_binding", "aimm_above", "aimm_pressed", "aimm_band",
                                            "aimm_53", "aimm_action", "aimm_button", "aimm_consume", "aimm_resolve",
                                            "aimm_event", "aimm_scale", "aimm_cut", "aimm_target", "al_locked",
                                            "al_add", "al_release"};

struct UpdEnv final : aim::AimManagerEnv {
  Inner& in;
  const ts::Call& c;
  uint64_t mgr;  // the manager's address
  aim::AimModeConfig cfg{};
  bool hasCfg = false;
  uint32_t macro = 0;
  uint64_t bad = 0;  // inner calls whose arguments differ
  const ts::Call* action = nullptr;
  UpdEnv(Inner& i, const ts::Call& call) : in(i), c(call), mgr(call.pre_regs().rcx) {
    if (auto d = dumpOpt(c, 0, "cfg")) {
      std::memcpy(&cfg, d->data(), d->size());
      hasCfg = true;
    }
    if (auto d = dumpOpt(c, 0, "macro")) macro = ts::at<uint32_t>(*d, 0);
  }
  void need(bool ok) { bad += !ok; }
  bool HasLock() override { return true; }
  bool LockHas(uint32_t bit) override {
    const ts::Call* x = in.pop("al_locked");
    if (!x) return false;
    need(uint32_t(x->pre_regs().rdx) == bit);
    return al(*x);
  }
  void LockAdd(uint32_t bit, uint32_t set) override {
    const ts::Call* x = in.pop("al_add");
    if (x) need(uint32_t(x->pre_regs().rdx) == bit && uint32_t(x->pre_regs().r8) == set && x->pre_regs().xmm_u(3) == 0);
  }
  void LockRelease(uint32_t bit, uint32_t set) override {
    const ts::Call* x = in.pop("al_release");
    if (x) need(uint32_t(x->pre_regs().rdx) == bit && uint32_t(x->pre_regs().r8) == set);
  }
  uint32_t GameSetting(uint32_t id) override {
    const ts::Call* x = in.pop("aimm_setting");
    if (!x) return 0;
    need(ts::at<uint32_t>(x->pre_dump("id"), 0) == id);
    return uint32_t(x->post_regs().rax);
  }
  bool HasSelector() override { return true; }
  int32_t SelectorMode() override {
    const ts::Call* x = in.pop("aimm_selector");
    return x ? int32_t(x->post_regs().rax) : 0;
  }
  uint32_t ActorHandle() override { return 0; }
  bool ActorHeld(uint32_t) override {
    const ts::Call* x = in.pop("aimm_held");
    return x && al(*x);
  }
  bool ActorFree(uint32_t) override {
    const ts::Call* x = in.pop("aimm_free");
    return x && al(*x);
  }
  bool HasMacro() override { return true; }
  bool MacroHas(uint32_t bits) override { return (macro & bits) != 0; }
  bool HasCombat() override { return true; }
  bool CombatAction() override {
    action = in.pop("aimm_action");
    return action && action->post_regs().rax != 0;
  }
  uint32_t ActionFlags() override { ++bad; return 0; }  // only with selector modes 4 / 6
  void ActionPoll() override {}
  uint8_t ActionF624() override {
    auto d = action ? dumpOpt(*action, 1, "f624") : std::nullopt;
    return d ? (*d)[0] : 0;
  }
  bool HasCamera() override { return true; }
  bool CameraActive() override {
    const ts::Call* x = in.pop("aimm_camactive");
    return x && al(*x);
  }
  bool CameraIdle() override {
    const ts::Call* x = in.pop("aimm_camidle");
    return x && al(*x);
  }
  const aim::AimModeConfig* Config() override { return hasCfg ? &cfg : nullptr; }
  bool HasInputMap() override { return true; }
  int32_t bound(uint32_t action) {
    const ts::Call* x = in.pop("aimm_binding");
    if (!x) return -1;
    need(ts::at<uint32_t>(x->pre_dump("action"), 0) == action);
    return x->post_regs().rax ? 0 : -1;
  }
  int32_t InputAbove(uint32_t action, const float* thr) override {
    if (bound(action) < 0) return -1;
    const ts::Call* x = in.pop("aimm_above");
    if (!x) return -1;
    auto t = dumpOpt(*x, 0, "thr");
    need(thr ? t && ts::at<float>(*t, 0) == thr[0] : x->pre_regs().r8 == 0);
    return al(*x);
  }
  int32_t InputPressed(uint32_t action) override {
    if (bound(action) < 0) return -1;
    const ts::Call* x = in.pop("aimm_pressed");
    return x ? al(*x) : -1;
  }
  int32_t InputHeld(uint32_t action) override {
    if (bound(action) < 0) return -1;
    const ts::Call* x = in.pop("aimm_band");
    return x ? al(*x) : -1;
  }
  bool Setting53() override {
    const ts::Call* x = in.pop("aimm_53");
    return x && al(*x);
  }
  float TriggerB8() override {
    auto d = dumpOpt(c, 0, "b8");
    return d ? ts::at<float>(*d, 0) : 0.0f;
  }
  void TargetTick() override {
    const ts::Call* x = in.pop("aimm_target");
    if (x) need(x->pre_regs().xmm_u(1) == 0);
  }
  bool HasInputObject() override {
    const ts::Call* x = in.pop("aimm_resolve");
    if (!x) return false;
    need(x->pre_regs().rcx == mgr + 0xba78);
    return x->post_regs().rax != 0;
  }
  void InputObjectUpdate() override {}
  int32_t QuietF48() override {
    const ts::Call* x = in.pop("aimm_resolve");
    if (!x) return -1;
    need(x->pre_regs().rcx == mgr + 0xba7c);
    if (!x->post_regs().rax) return -1;
    auto d = dumpOpt(*x, 1, "quiet");
    return d ? (*d)[0] : -1;
  }
  bool ButtonPressed(uint32_t action) override {
    const ts::Call* x = in.pop("aimm_button");
    if (!x) return false;
    need(uint32_t(x->pre_regs().rdx) == action);
    return al(*x);
  }
  void ButtonConsume(uint32_t action) override {
    const ts::Call* x = in.pop("aimm_consume");
    if (x) need(uint32_t(x->pre_regs().rdx) == action && uint32_t(x->pre_regs().r9) == action);
  }
  float thr[2] = {};
  const float* AnalogThresholds() override {
    auto d = dumpOpt(c, 0, "thr");
    if (d) std::memcpy(thr, d->data(), 8);
    return thr;
  }
  void Event(uint32_t hash, uint32_t) override {
    const ts::Call* x = in.pop("aimm_event");
    if (x) need(uint32_t(x->pre_regs().rdx) == hash);
  }
  void SyncDirty() override {}
  bool LookMoverGyro(uint8_t) override { return true; }
  void CameraCut(float time) override {
    const ts::Call* x = in.pop("aimm_cut");
    if (x) need(x->pre_regs().xmm_f(1) == time);
  }
  bool PerchTargetF9c() override {
    auto d = dumpOpt(c, 0, "perch");
    return d && (*d)[0] != 0;
  }
  void TimeScale(float scale) override {
    const ts::Call* x = in.pop("aimm_scale");
    if (x) need(x->pre_regs().xmm_f(2) == scale);
  }
  bool HasEffects() override { ++bad; return false; }
  void EffectsClear(uint32_t) override {}
  int32_t EffectsCurrent() override { return 0; }
  void EffectsStop() override {}
  void ReleaseHandle() override {}
  void EndId(uint32_t) override {}
};

void replayUpdate(const Session& s, ts::Checker& k, uint64_t* n) {
  auto it = s.calls.find("aimm_upd");
  if (it == s.calls.end()) return;
  for (const auto& c : it->second) {
    if (!c.post) continue;
    Inner in = s.inner(c, kUpdInner);
    aim::AimManager m{};
    auto* b = reinterpret_cast<uint8_t*>(&m);
    const auto put = [&](const char* label, size_t off) {
      const auto d = c.pre_dump(label);
      std::memcpy(b + off, d.data(), d.size());
    };
    put("type", 0x68), put("cut", 0xb9e0), put("handles", 0xba74), put("words", 0xc988), put("s54", 0xca5c);
    put("lockon", 0xca74);
    const aim::AimGlobals g{ts::at<double>(c.pre_dump("dt"), 0), ts::at<int32_t>(c.pre_dump("control"), 0),
                            c.pre_dump("g50cf8")[0]};
    UpdEnv env(in, c);
    aim::AimManagerUpdate(m, c.pre_regs().xmm_f(1), g, env);
    k.eq_bytes({b + 0x68, 4}, c.post_dump("type"), "0x104c100 type", c.frame);
    k.eq_bytes({b + 0xba74, 12}, c.post_dump("handles"), "0x104c100 handles", c.frame);
    k.eq_bytes({b + 0xc988, 0x64}, c.post_dump("words"), "0x104c100 words", c.frame);
    k.eq_bytes({b + 0xca5c, 1}, c.post_dump("s54"), "0x104c100 setting", c.frame);
    k.eq_u32(uint32_t(env.bad + in.unexpected), 0, "0x104c100 inner calls", c.frame);
    k.eq_u32(uint32_t(in.left()), 0, "0x104c100 unused inner calls", c.frame);
    ++n[0];
  }
}

struct TmEnv final : st::TmAimIdleEnv {
  Inner& in;
  bool inAim;
  bool unknown = false;  // a combat action answered: its vf+0x3d8 is not recorded
  TmEnv(Inner& i, bool a) : in(i), inAim(a) {}
  bool CombatBlocks() override {
    const ts::Call* x = in.pop("aimm_action");
    if (x && x->post_regs().rax) unknown = true;
    return false;
  }
  bool InAimModeIdle() override { return inAim; }
  bool Request(const st::IdleData&) override { return true; }
};

void replayTm298(const Session& s, ts::Checker& k, uint64_t image, uint64_t* n) {
  auto it = s.calls.find("aimm_tm298");
  if (it == s.calls.end()) return;
  for (const auto& c : it->second) {
    if (!c.post) continue;
    Inner in = s.inner(c, {"aimm_action"});
    st::TransitionManager tm{};
    tm.f84 = c.pre_dump("tm84")[0];
    tm.f7c4 = ts::at<uint32_t>(c.pre_dump("tm7c4"), 0);
    tm.f7d4 = ts::at<float>(c.pre_dump("tm7d4"), 0);
    tm.f800 = c.pre_dump("tm800")[0];
    tm.f801 = c.pre_dump("tm800")[1];
    const auto vt = dumpOpt(c, 0, "statevt");
    const bool inAim = ts::at<uint64_t>(c.pre_dump("state"), 0) && vt && ts::at<uint64_t>(*vt, 0) == image + 0x545dcd0;
    TmEnv env(in, inAim);
    const auto& r = c.pre_regs();
    const bool got = st::TransitionAimModeIdle(tm, ts::at<int32_t>(c.pre_dump("aim"), 0), uint32_t(r.rdx),
                                              uint8_t(r.r8) != 0, FloatFromBits(0x3ca3d70a),
                                              ts::at<uint32_t>(c.pre_dump("typeid"), 0), env);
    if (env.unknown) {
      ++n[2];
      continue;
    }
    if (!got) k.eq_u32(al(c), 0, "0x110f3c0 refused", c.frame);
    ++n[1];
  }
}

struct DrvEnv final : st::AimModeIdleDriverEnv {
  Inner& in;
  const ts::Call& c;
  uint64_t bad = 0;
  DrvEnv(Inner& i, const ts::Call& call) : in(i), c(call) {}
  void IdleOnEnter(const st::IdleData&) override { ++bad; }
  uint32_t CombatHandle() override { ++bad; return 0; }
  void TargetTick() override { ++bad; }
  void IdleMotion(float) override { ++bad; }
  bool CombatResolve(uint32_t) override { ++bad; return false; }
  bool CombatAction() override { ++bad; return false; }
  bool ActionAims() override { ++bad; return false; }
  Vec3 Vf24() override { ++bad; return {}; }
  void MessageSet(uint32_t, const void*, uint32_t) override { ++bad; }
  bool WeaponReady() override {
    const ts::Call* x = in.pop("aimm_weapon");
    return x && al(*x);
  }
  bool IdleTransitions() override {
    const ts::Call* x = in.pop("idle_dground");
    return x && al(*x);
  }
  bool TmRun() override {
    const ts::Call* x = in.pop("aimm_drun");
    if (!x) return false;
    const auto a = x->pre_dump("args");
    bad += !(uint32_t(x->pre_regs().rdx) == 2 && uint8_t(x->pre_regs().r8) == 0 && uint8_t(x->pre_regs().r9) == 0 &&
             ts::at<uint32_t>(a, 0x8) == 0xccf0abb4 && ts::at<uint32_t>(a, 0x10) == 0xbc424c14 &&
             ts::at<uint32_t>(a, 0x18) == 0x6c5e4010);
    return al(*x);
  }
  int32_t AimType() override { return ts::at<int32_t>(c.pre_dump("aim"), 0); }
  float TimeInState() override {
    const ts::Call* x = in.pop("aimm_dtime");
    return x ? x->post_regs().xmm_f(0) : 0.0f;
  }
  int32_t CombatStance() override { return ts::at<int32_t>(c.pre_dump("stance"), 0); }
  bool GraphHas(uint32_t anim) override {
    const ts::Call* x = in.pop("aimm_dhas");
    if (!x) return false;
    bad += uint32_t(x->pre_regs().rdx) != anim;
    return al(*x);
  }
  bool TmIdle(uint32_t anim) override {
    const ts::Call* x = in.pop("aimm_didle");
    if (!x) return false;
    const auto a = x->pre_dump("args");
    bad += !(uint8_t(x->pre_regs().rdx) == 1 && a[0] == uint8_t(anim != 0) && ts::at<uint32_t>(a, 0x8) == anim);
    return al(*x);
  }
};

void replayDriver(const Session& s, ts::Checker& k, uint64_t* n) {
  if (auto it = s.calls.find("aimm_dvf21"); it != s.calls.end()) {
    for (const auto& c : it->second) {
      if (!c.post) continue;
      Inner in = s.inner(c, {"aimm_weapon", "aimm_drun", "aimm_dtime", "aimm_dhas", "aimm_didle"});
      DrvEnv env(in, c);
      k.eq_u32(st::AimModeIdleDriverExit(env), al(c), "0x1357640 result", c.frame);
      k.eq_u32(uint32_t(env.bad + in.unexpected + in.left()), 0, "0x1357640 inner calls", c.frame);
      ++n[3];
    }
  }
  if (auto it = s.calls.find("idle_dground_override"); it != s.calls.end()) {
    const bool weapon = s.calls.count("aimm_weapon") != 0;
    for (const auto& c : it->second) {
      if (!c.post) continue;
      Inner in = s.inner(c, {"aimm_weapon", "idle_dground"});
      if (!weapon) {
        // 0x115e000 not recorded: the Idle vf20 inside ran iff it answered true.
        if (in.by["idle_dground"].size() > 1) {
          k.eq_u32(uint32_t(in.by["idle_dground"].size()), 1, "0x1357600 inner Idle vf20 calls", c.frame);
          continue;
        }
        const bool ran = in.by["idle_dground"].size() == 1;
        const bool got = ran && al(*in.by["idle_dground"][0]);
        k.eq_u32(got, al(c), "0x1357600 result", c.frame);
      } else {
        DrvEnv env(in, c);
        k.eq_u32(st::AimModeIdleDriverTransitions(env), al(c), "0x1357600 result", c.frame);
        k.eq_u32(uint32_t(env.bad + in.unexpected + in.left()), 0, "0x1357600 inner calls", c.frame);
      }
      ++n[4];
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: aim_mode_replay <recordings dir> <test set file>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  ts::Checker k{"aim_mode_replay"};
  const std::set<std::string> hooks = {"aimm_upd", "aimm_setting", "aimm_selector", "aimm_held", "aimm_free",
                                       "aimm_camactive", "aimm_camidle", "aimm_binding", "aimm_above",
                                       "aimm_pressed", "aimm_band", "aimm_53", "aimm_action", "aimm_button",
                                       "aimm_consume", "aimm_resolve", "aimm_event", "aimm_scale", "aimm_cut",
                                       "aimm_target", "aimm_tm298", "aimm_dvf21", "aimm_weapon", "aimm_drun",
                                       "aimm_didle", "aimm_dtime", "aimm_dhas", "al_locked", "al_add", "al_release",
                                       "idle_dground_override", "idle_dground"};
  uint64_t n[5] = {};
  for (const auto& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording rec = ts::Recording::load(dir, hooks);
    Session s;
    for (const auto& h : hooks)
      if (rec.hook_by_name(h)) s.calls[h] = rec.calls(h);
    replayUpdate(s, k, n);
    replayTm298(s, k, rec.image_base, n);
    replayDriver(s, k, n);
  }
  std::fprintf(stderr, "0x104c100 %llu calls; 0x110f3c0 %llu calls (%llu with a combat action, unchecked); 0x1357640 %llu; "
               "0x1357600 %llu\n", (unsigned long long)n[0], (unsigned long long)n[1], (unsigned long long)n[2],
               (unsigned long long)n[3], (unsigned long long)n[4]);
  return k.report();
}

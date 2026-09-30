// Differential test of the slingshot driver: charge 0x13129f0, CheckTransitions 0x1311540 and launch 0x1311f20.
// Each recorded call is replayed from its pre-state; hooked callees answer from the recording and must be called
// in the recorded order with the recorded arguments; the driver must end bit-identical.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "kids.h"
#include "msm2/abilities_slingshot.h"

using namespace msm2;
using namespace msm2::abilities;
using ab::Kids;

namespace {

// Actor_FindComponent 0x29bd860 on the dumped table: linear probing from (ClassInfo >> 4) & (n - 1).
bool has_component(std::span<const uint8_t> comps, uint16_t n, uint64_t classinfo) {
  if (n == 0) __builtin_trap();  // the original then searches [actor+0x58] (0x29bea20)
  const uint32_t mask = n - 1u;
  uint32_t i = (uint32_t)(classinfo >> 4) & mask;
  for (;;) {
    uint64_t key = st::load<uint64_t>(comps, i * 16u);
    if (key == classinfo) return st::load<uint64_t>(comps, i * 16u + 8) != 0;
    uint32_t next = (i + 1) & mask;
    if (key == 0 || next == i) return false;
    i = next;
  }
}

// 0x1056910(input, action, pressedOnly) on the dumped input object: blocked actions at +0x27ec (count +0x27fc),
// then the action's slot (< 64) flags at +0xa40 + slot*0x78. The action -> slot hash map at +0x48 lives on the
// heap; each slot record holds its action hash at +0x30, which stands in for the map lookup.
bool action_down(std::span<const uint8_t> in, uint32_t action, bool pressedOnly) {
  if (!action) return false;
  const uint32_t nBlocked = st::load<uint32_t>(in, 0x27fc);
  for (uint32_t i = 0; i < nBlocked; i++)
    if (st::load<uint32_t>(in, 0x27ec + 4 * i) == action) return false;
  if (st::load<uint32_t>(in, 0x58) == 0) return false;
  for (uint32_t s = 0; s < 64; s++)
    if (st::load<uint32_t>(in, 0xa40 + s * 0x78 + 0x30) == action)
      return st::load<uint32_t>(in, 0xa40 + s * 0x78) & (pressedOnly ? 2u : 6u);
  return false;
}

struct ChargeEnv final : SlingshotChargeEnv {
  Kids& k;
  std::span<const uint8_t> input;
  bool probe;  // dev recordings hook 0x1056910 itself (in_down): check the input model against it
  PerkModifier perk{};
  ChargeEnv(Kids& k, std::span<const uint8_t> input, bool probe) : k(k), input(input), probe(probe) {}
  bool ActionDown(uint32_t action) override {
    const bool down = action_down(input, action, false);
    if (probe)
      if (auto* c = k.take("in_down")) {
        k.u32(c, (uint32_t)c->pre_regs().rdx, action, "action");
        k.u32(c, (uint32_t)c->pre_regs().r8 & 0xff, 0, "pressed-only flag");
        k.u32(c, down, c->post_regs().rax & 0xff, "input model");
      }
    return down;
  }
  const PerkModifier* FastChargePerk() override {
    if (k.cur >= k.list.size() || k.list[k.cur]->name() != "perk_mod") return nullptr;
    auto* c = k.take("perk_mod");
    perk = st::load<PerkModifier>(c->pre_dump("data"));
    k.f32(c, 1.0f, c->pre_regs().xmm_f(0), "base");
    k.f32(c, PerkModify(1.0f, perk), c->post_regs().xmm_f(0), "result");
    return &perk;
  }
};

const std::set<std::string> kLaunchKids = {"zip_launchvel",         "zip_trk_329f0", "zip_momentum",
                                           "zip_lockout",           "TM_TransitionSwingJump",
                                           "zip_airtime",           "trk_momentum_reward", "trk_aero_momentum"};

// Launch callees replayed from one sl_launch call.
struct LaunchReplay {
  Kids k;
  uint64_t img;
  const SlingshotLocal& pre;
  const st::Node* solver = nullptr;
  LaunchReplay(const st::Node& c, ts::Checker& chk, uint64_t img, const SlingshotLocal& pre)
      : k(c, kLaunchKids, chk), img(img), pre(pre) {}
  bool ChargeBoostPerk() {
    solver = k.take("zip_launchvel");
    if (!solver) return false;
    auto args = solver->pre_dump("args");
    const float c = pre.charge;
    k.f32(solver, std::sqrt(c) * c, st::load<float>(args, 0x18), "charge weight");
    k.u32(solver, st::load<uint8_t>(args, 0x20), pre.super, "super");
    k.v3(solver, pre.aimDir, solver->pre_dump("dir"), "direction");
    return has_component(solver->pre_dump("comps"), st::load<uint16_t>(solver->pre_dump("ncomp")),
                         img + 0xb6b8510);
  }
  void TrackerReset() {
    if (auto* c = k.take("zip_trk_329f0"))
      k.u32(c, (uint32_t)(c->pre_regs().rdx | c->pre_regs().r8 | c->pre_regs().r9), 0, "arguments");
  }
  void TrackerLaunch(const Vec3& vel) {
    if (auto* c = k.take("zip_momentum")) {
      k.v3(c, vel, c->pre_dump("vin"), "vin");
      k.v3(c, vel, c->pre_dump("vel"), "vel");
    }
  }
  void Lockout(float t) {
    if (auto* c = k.take("zip_lockout")) {
      k.f32(c, t, c->pre_regs().xmm_f(1), "time");
      k.u32(c, (uint32_t)c->pre_regs().r8 & 0xff, 0, "flag");
    }
  }
  bool RequestSwingJump(const Vec3& vel, const state::SwingJumpData& d) {
    auto* c = k.take("TM_TransitionSwingJump");
    if (!c) return false;
    k.v3(c, vel, c->pre_dump("vel"), "vel");
    auto want = st::load<state::SwingJumpData>(c->pre_dump("data"));
    auto got = d;
    got.pad3f = want.pad3f;
    k.chk.eq_bytes({(const uint8_t*)&got, sizeof got}, {(const uint8_t*)&want, sizeof want},
                   "TM_TransitionSwingJump data", k.frame);
    k.u32(c, (uint32_t)c->pre_regs().r9 & 0xff, 0x12, "jump id");
    return c->post_regs().rax & 0xff;
  }
  void TrackerF33110(float t) {
    if (auto* c = k.take("zip_airtime")) k.f32(c, t, c->pre_regs().xmm_f(1), "time");
  }
  void MomentumReward(float boost, float cap, float decay, float retrigger) {
    if (auto* c = k.take("trk_momentum_reward")) {
      k.f32(c, boost, c->pre_regs().xmm_f(1), "boost");
      k.f32(c, cap, c->pre_regs().xmm_f(2), "cap");
      k.f32(c, decay, c->pre_regs().xmm_f(3), "decay delay");
      k.f32(c, retrigger, st::load<float>(c->pre_dump("stk")), "retrigger delay");
    }
  }
  void AeroReward(float a, float max, float delay) {
    if (auto* c = k.take("trk_aero_momentum")) {
      k.f32(c, a, c->pre_regs().xmm_f(1), "scale");
      k.f32(c, max, c->pre_regs().xmm_f(2), "max");
      k.f32(c, delay, c->pre_regs().xmm_f(3), "delay");
    }
  }
};

const st::Node* kid(const st::Node& c, const char* name) {
  for (auto* k : c.kids)
    if (k->name() == name) return k;
  return nullptr;
}

// HeroSlingshotConfig of a launch: the getter call inside the solver.
SlingshotConfig launch_cfg(const st::Node& launch) {
  const st::Node* s = kid(launch, "zip_launchvel");
  const st::Node* g = s ? kid(*s, "zip_slingcfg") : nullptr;
  if (!g) __builtin_trap();
  return st::load<SlingshotConfig>(g->post_dump("cfg"));
}

struct LaunchEnv final : SlingshotLaunchEnv {
  LaunchReplay& r;
  LaunchEnv(LaunchReplay& r) : r(r) {}
  bool ChargeBoostPerk() override { return r.ChargeBoostPerk(); }
  void TrackerReset() override { r.TrackerReset(); }
  void TrackerLaunch(const Vec3& v) override { r.TrackerLaunch(v); }
  void Lockout(float t) override { r.Lockout(t); }
  bool RequestSwingJump(const Vec3& v, const state::SwingJumpData& d) override { return r.RequestSwingJump(v, d); }
  void LaunchSound() override {}
  void TrackerF33110(float t) override { r.TrackerF33110(t); }
  void MomentumReward(float a, float b, float c, float d) override { r.MomentumReward(a, b, c, d); }
  void AeroReward(float a, float b, float c) override { r.AeroReward(a, b, c); }
};

struct CheckEnv final : SlingshotCheckEnv {
  Kids& k;
  uint64_t img;
  const SlingshotLocal& pre;
  std::unique_ptr<LaunchReplay> launch;
  bool launched = false;
  CheckEnv(Kids& k, uint64_t img, const SlingshotLocal& pre) : k(k), img(img), pre(pre) {}
  bool Ready() override { return k.al("sl_ready"); }
  bool TransitionBeamIdle(float param) override {
    auto* c = k.take("sl_tm_beamidle");
    if (!c) return false;
    k.f32(c, param, c->pre_regs().xmm_f(2), "param");
    k.u32(c, (uint32_t)c->pre_regs().r9, 0x5908cfae, "hash");
    return c->post_regs().rax & 0xff;
  }
  bool TransitionIdle() override {
    auto* c = k.take("cj_tm_idle");
    if (!c) return false;
    k.u32(c, (uint32_t)c->pre_regs().rdx & 0xff, 1, "arg 1");
    return c->post_regs().rax & 0xff;
  }
  LaunchReplay& L() {
    if (!launch) {
      auto* c = k.take("sl_launch");
      if (!c) __builtin_trap();
      launch = std::make_unique<LaunchReplay>(*c, k.chk, img, pre);
      launched = true;
    }
    return *launch;
  }
  bool ChargeBoostPerk() override { return L().ChargeBoostPerk(); }
  void TrackerReset() override { L().TrackerReset(); }
  void TrackerLaunch(const Vec3& v) override { L().TrackerLaunch(v); }
  void Lockout(float t) override { L().Lockout(t); }
  bool RequestSwingJump(const Vec3& v, const state::SwingJumpData& d) override { return L().RequestSwingJump(v, d); }
  void LaunchSound() override {}
  void TrackerF33110(float t) override { L().TrackerF33110(t); }
  void MomentumReward(float a, float b, float c, float d) override { L().MomentumReward(a, b, c, d); }
  void AeroReward(float a, float b, float c) override { L().AeroReward(a, b, c); }
};

const std::set<std::string> kChargeKids = {"in_down", "perk_mod"};
const std::set<std::string> kCheckKids = {"sl_ready", "sl_tm_beamidle", "cj_tm_idle", "sl_launch"};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_slingshot"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("sl_charge")) {
      std::printf("%s: no slingshot hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec);
    ts::Checker chk{"abilities_slingshot " + st::session_name(dir)};
    int nCharge = 0, nPerk = 0, nCheck = 0, nLaunch = 0, nLaunched = 0;
    const bool probe = rec.hook_by_name("in_down") != nullptr;

    for (auto* c : tree.calls("sl_charge")) {
      auto d = st::load<SlingshotLocal>(c->pre_dump("drv"));
      const auto want = st::load<SlingshotLocal>(c->post_dump("drv"));
      const st::Node* cfgCall = kid(*c, "zip_slingcfg");
      if (!cfgCall) __builtin_trap();
      auto cfg = st::load<SlingshotConfig>(cfgCall->post_dump("cfg"));
      Kids k(*c, kChargeKids, chk);
      ChargeEnv env(k, c->pre_dump("input"), probe);
      SlingshotCharge(d, cfg, c->pre_regs().xmm_f(1), env);
      k.done();
      chk.eq_bytes({(const uint8_t*)&d, sizeof d}, {(const uint8_t*)&want, sizeof want}, "driver after charge", c->frame);
      nCharge++;
      nPerk += env.perk.op != 0 || env.perk.value != 0.0f;
    }

    for (auto* c : tree.calls("sl_launch")) {
      auto d = st::load<SlingshotLocal>(c->pre_dump("drv"));
      const auto pre = d;
      const auto want = st::load<SlingshotLocal>(c->post_dump("drv"));
      LaunchReplay r(*c, chk, rec.image_base, pre);
      LaunchEnv env(r);
      const bool ok = SlingshotLaunch(d, launch_cfg(*c), env);
      r.k.done();
      chk.eq_u32(ok, c->post_regs().rax & 0xff, "launch result", c->frame);
      chk.eq_bytes({(const uint8_t*)&d, sizeof d}, {(const uint8_t*)&want, sizeof want}, "driver after launch", c->frame);
      nLaunch++;
    }

    for (auto* c : tree.calls("sl_check")) {
      auto d = st::load<SlingshotLocal>(c->pre_dump("drv"));
      const auto pre = d;
      Kids k(*c, kCheckKids, chk);
      CheckEnv env(k, rec.image_base, pre);
      const st::Node* l = kid(*c, "sl_launch");
      const bool r = SlingshotCheckTransitions(d, l ? launch_cfg(*l) : SlingshotConfig{}, env);
      k.done();
      if (env.launch) env.launch->k.done();
      chk.eq_u32(r, c->post_regs().rax & 0xff, "CheckTransitions result", c->frame);
      nCheck++;
      nLaunched += env.launched;
    }
    std::printf("%s: %d charge frames (%d with the fast charge perk), %d launches, %d CheckTransitions (%d launching)\n",
                st::session_name(dir).c_str(), nCharge, nPerk, nLaunch, nCheck, nLaunched);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

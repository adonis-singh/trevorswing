// Replay of HeroStateMeleeAirLocal's CheckTransitions 0x1244950, vf26 / vf28 / vf29 and the TM melee transitions
// +0x168 0x1108c30, +0x170 0x1108b50, +0x148 0x11083e0 (port/state/melee_air_check.cpp, port/state/melee_transition.cpp)
// on sessions recorded with re/specs/abilities/melee_air_check.spec: every callee answer comes from the recorded direct
// callee calls in their order (a call the port makes that MSM2 did not, or one MSM2 made that the port did not, is a
// mismatch); results, the driver, call arguments, request data and TM words are compared. The HeroStateType hash is
// the recorded object's vf+0x8 run from Spider-Man2.exe (needs the game files).
// Usage: state_melee_air_check_replay <recordings> <sessions file>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <stdexcept>
#include <set>
#include <string>
#include <vector>

#include "msm2/melee_transition.h"
#include "msm2/state_melee_air_check.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct Node {
  const ts::Call* c;
  std::string name;
  size_t lo, hi;
  uint32_t tid;
};

const char* kHooks[] = {"mc_check", "mc_tip", "mc_ended", "mc_paused", "mc_actor", "mc_proc", "mc_flags",
                        "mc_pressed", "mc_held", "mc_n178a", "mc_n178b", "mc_n178c", "mc_comp", "mc_comp2",
                        "mc_tm148", "mc_animtr", "mc_airtr", "mc_gjump", "mc_swim", "mc_vf26", "mc_synced",
                        "mc_vf27", "mc_vf28", "mc_idle", "mc_landing", "mc_vf29", "mc_value", "mc_fall",
                        "mt_melee", "mt_move", "mt_busy", "mt_actor", "mt_comp", "mt_comp2", "mt_flag", "mt_sub",
                        "mt_interest", "mt_onground", "mt_stance", "mt_cfg", "mt_held", "mt_handle", "mt_req",
                        "mt_vf48", "mt_vf49", "mt_vf50", "mt_vf51", "mt_vf53", "mt_vf54", "mt_attack", "mt_query",
                        "mt_lock", "mt_gtime", "mt_tm140"};

// The recorded calls of one session, nested by record order and thread.
struct Tree {
  const ts::Recording& rec;
  std::vector<std::vector<ts::Call>> calls;
  std::vector<Node> nodes;  // by pre record index
  Tree(const ts::Recording& r, const std::vector<std::string>& hooks) : rec(r) {
    for (const std::string& h : hooks) {
      calls.push_back(r.calls(h));
      for (auto& c : calls.back()) {
        const ts::CallRecord* first = c.pre ? c.pre : c.post;
        const size_t lo = size_t(first - r.records.data());
        const size_t hi = c.post ? size_t(c.post - r.records.data()) : lo;
        nodes.push_back({&c, h, lo, hi, first->tid});
      }
    }
    std::sort(nodes.begin(), nodes.end(), [](const Node& a, const Node& b) { return a.lo < b.lo; });
  }
  std::vector<const Node*> of(const std::string& name) const {
    std::vector<const Node*> out;
    for (auto& n : nodes)
      if (n.name == name) out.push_back(&n);
    return out;
  }
  // The calls directly inside p (not inside another recorded call inside p), by hook name, in order.
  std::map<std::string, std::deque<const ts::Call*>> children(const Node& p) const {
    std::map<std::string, std::deque<const ts::Call*>> out;
    auto it = std::upper_bound(nodes.begin(), nodes.end(), p.lo, [](size_t v, const Node& n) { return v < n.lo; });
    size_t end = 0;
    for (; it != nodes.end() && it->lo < p.hi; ++it) {
      if (it->tid != p.tid || it->lo < end) continue;
      out[it->name].push_back(it->c);
      end = std::max(end, it->hi);
    }
    return out;
  }
};

// The HeroStateType's vf+0x8 from the image: its vtable rebased from the session's image base.
uint32_t HstHash(const ts::Recording& rec, uint8_t* hst) {
  uint64_t vt;
  std::memcpy(&vt, hst, 8);
  vt -= rec.image_base;
  ts::Oracle& o = ts::Oracle::get();
  const uint64_t fn = *reinterpret_cast<const uint64_t*>(o.exe.base + vt + 8);
  return reinterpret_cast<__attribute__((ms_abi)) uint32_t (*)(void*)>(fn)(hst);
}

// Answers from the recorded direct callees.
struct Answers {
  std::map<std::string, std::deque<const ts::Call*>> q;
  ts::Checker* k;
  uint64_t frame;
  const Tree* tree = nullptr;
  int extra = 0;
  const ts::Call* pop(const std::string& name) {
    auto& d = q[name];
    if (d.empty()) {
      extra++;
      k->eq_u32(1, 0, ("call MSM2 did not make: " + name).c_str(), frame);
      return nullptr;
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return c;
  }
  bool rax(const std::string& name) {
    const ts::Call* c = pop(name);
    return c && (c->post_regs().rax & 0xff) != 0;
  }
  bool ptr(const std::string& name, const ts::Call** out = nullptr) {
    const ts::Call* c = pop(name);
    if (out) *out = c;
    return c && c->post_regs().rax != 0;
  }
  void finish() {
    for (auto& [name, d] : q)
      if (!d.empty()) k->eq_u32(0, uint32_t(d.size()), ("calls the port did not make: " + name).c_str(), frame);
  }
};

void maskReq(uint8_t* b) {
  std::memset(b + 0x10, 0, 4);
  b[0x25] &= 1;
}

struct CheckEnv final : MeleeAirCheckEnv {
  Answers& a;
  float f6dc;
  MeleeAirProc proc{};
  explicit CheckEnv(Answers& an, float f) : a(an), f6dc(f) {}
  float TimeInPhase() override {
    const ts::Call* c = a.pop("mc_tip");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  bool LayerEnded() override { return a.rax("mc_ended"); }
  bool Paused() override { return a.rax("mc_paused"); }
  bool TargetActor(uint32_t t) override {
    const ts::Call* c;
    const bool r = a.ptr("mc_actor", &c);
    if (c) a.k->eq_u32(t, ts::at<uint32_t>(c->pre_dump("h"), 0), "0x28a8970 handle", a.frame);
    return r;
  }
  const MeleeAirProc* Processor() override {
    const ts::Call* c;
    if (!a.ptr("mc_proc", &c)) return nullptr;
    std::memcpy(&proc, c->post_dump("proc").data(), sizeof proc);
    return &proc;
  }
  // [0xb220430] == 3 is not recorded: the mode under which 0x14568e0 gave the recorded flags (its arguments checked).
  const uint8_t* drv;
  uint8_t* drvMut;
  bool ModeB() override {
    const ts::Call* c = a.pop("mc_flags");
    if (!c) return false;
    const ts::Regs& p = c->pre_regs();
    TransitionWindow w;
    std::memcpy(&w, drv + 0x3e0, sizeof w);
    const uint32_t want = uint32_t(c->post_regs().rax);
    const bool all = (p.r8 & 0xff) != 0;
    if (TransitionWindowFlags(w, p.xmm_f(1), all, false) == want) return false;
    a.k->eq_u32(TransitionWindowFlags(w, p.xmm_f(1), all, true), want, "0x14568e0 flags", a.frame);
    return true;
  }
  bool JumpPressed() override { return a.rax("mc_pressed"); }
  bool JumpHeld() override { return a.rax("mc_held"); }
  void Notify178A() override { a.pop("mc_n178a"); }
  void Notify178B() override { a.pop("mc_n178b"); }
  bool Impact(MeleeImpact* out) override {
    const ts::Call* c = nullptr;
    bool r = a.q["mc_comp"].empty() ? a.ptr("mc_comp2", &c) : a.ptr("mc_comp", &c);
    if (!r) return false;
    auto d = c->post_dump("imp");
    out->f1078 = ts::at<float>(d, 0);
    out->f1150 = ts::at<uint32_t>(d, 0x1150 - 0x1078);
    out->f1164 = ts::at<int32_t>(d, 0x1164 - 0x1078);
    out->f1178 = ts::at<float>(d, 0x1178 - 0x1078);
    return true;
  }
  bool Tm148(bool target, const TransitionWindow& w, float time, bool impact, uint8_t* out) override {
    const ts::Call* c = a.pop("mc_tm148");
    if (!c) return false;
    const ts::Regs& p = c->pre_regs();
    a.k->eq_u32(target, p.rdx != 0, "TM +0x148 target", a.frame);
    a.k->eq_bytes({(const uint8_t*)&w, sizeof w}, c->pre_dump("w"), "TM +0x148 window", a.frame);
    a.k->eq_f32(time, p.xmm_f(3), "TM +0x148 time", a.frame);
    a.k->eq_u32(impact, ts::at<uint8_t>(c->pre_dump("args"), 0), "TM +0x148 impact", a.frame);
    *out = c->post_dump("out")[0];
    return (c->post_regs().rax & 0xff) != 0;
  }
  float MoverF6dc() override { return f6dc; }
  bool window(const char* name, const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) {
    const ts::Call* c = a.pop(name);
    if (!c) return false;
    a.k->eq_bytes({(const uint8_t*)&w, sizeof w}, c->pre_dump("w"), "window", a.frame);
    a.k->eq_u32(mask, uint32_t(c->pre_regs().r8), "window mask", a.frame);
    uint8_t got[0x26], want[0x26];
    std::memcpy(got, &q, sizeof got);
    std::memcpy(want, c->pre_dump("q").data(), sizeof want);
    maskReq(got), maskReq(want);
    a.k->eq_bytes({got, sizeof got}, {want, sizeof want}, "window request", a.frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  bool AnimTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) override {
    return window("mc_animtr", w, mask, q);
  }
  bool AirTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) override {
    return window("mc_airtr", w, mask, q);
  }
  bool GroundJump() override { return a.rax("mc_gjump"); }
  bool Vf26() override { return a.rax("mc_vf26"); }
  bool Vf28() override { return a.rax("mc_vf28"); }
  bool Swim() override { return a.rax("mc_swim"); }
  bool Notify178C() override { return a.rax("mc_n178c"); }
  bool Vf27() override { return a.rax("mc_vf27"); }
  bool Vf29() override;
};

struct Vf26Env final : MeleeAirVf26Env {
  Answers& a;
  float f6dc;
  MeleeAirProc proc{};
  Vf26Env(Answers& an, float f) : a(an), f6dc(f) {}
  const MeleeAirProc* Processor() override {
    const ts::Call* c;
    if (!a.ptr("mc_proc", &c)) return nullptr;
    std::memcpy(&proc, c->post_dump("proc").data(), sizeof proc);
    return &proc;
  }
  // 0x29bd7b0 is not recorded: a zero handle resolves to nothing; a set one is taken as resolved.
  bool TargetResolve(uint32_t t) override { return t != 0; }
  bool TargetSynced() override { return a.rax("mc_synced"); }
  float MoverF6dc() override { return f6dc; }
};

struct Vf28Env final : MeleeAirVf28Env {
  Answers& a;
  explicit Vf28Env(Answers& an) : a(an) {}
  float TimeInPhase() override {
    const ts::Call* c = a.pop("mc_tip");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  bool Idle() override { return a.rax("mc_idle"); }
  bool JumpLanding() override { return a.rax("mc_landing"); }
};

struct Vf29Env final : MeleeAirVf29Env {
  Answers& a;
  explicit Vf29Env(Answers& an) : a(an) {}
  float ActorValue(uint32_t h) override {
    const ts::Call* c = a.pop("mc_value");
    if (!c) return 0.0f;
    a.k->eq_u32(h, uint32_t(c->pre_regs().rdx), "0x3256ed0 hash", a.frame);
    return c->post_regs().xmm_f(0);
  }
  bool JumpFall() override { return a.rax("mc_fall"); }
};

// The check's vf29 runs the port on the driver with its own recorded callees (it writes +0x250 / +0x36b).
bool CheckEnv::Vf29() {
  const ts::Call* c = a.pop("mc_vf29");
  if (!c) return false;
  const Node* n = nullptr;
  for (auto& x : a.tree->nodes)
    if (x.c == c) n = &x;
  Answers sub{a.tree->children(*n), a.k, a.frame, a.tree};
  Vf29Env env(sub);
  const bool r = MeleeAirVf29(*reinterpret_cast<JumpLocal*>(drvMut), env);
  sub.finish();
  a.k->eq_u32(r, (c->post_regs().rax & 0xff) != 0, "0x1245d90 result (in the check)", a.frame);
  return r;
}

// The TM +0x168 answers.
struct MeleeEnv final : MeleeTransitionEnv {
  Answers& a;
  const ts::Recording& rec;
  float f6dc;
  AirMotionMover mover{};
  WamMove move{};
  alignas(16) uint8_t hst[0x70]{};
  uint8_t act[4]{};
  uint32_t f128 = 0;
  bool hasMove = false, hasThrow = false;
  std::map<uint32_t, int>& requests;
  MeleeEnv(Answers& an, const ts::Recording& r, float f, std::map<uint32_t, int>& req)
      : a(an), rec(r), f6dc(f), requests(req) {}
  WamMove* Move(const WamAttack& q) override {
    const ts::Call* c;
    if (!a.ptr("mt_move", &c)) return nullptr;
    std::memcpy(&move, c->post_dump("move").data(), sizeof move);
    std::memcpy(hst, c->post_dump("hst").data(), sizeof hst);
    std::memcpy(act, c->post_dump("act").data(), sizeof act);
    hasMove = true;
    return &move;
  }
  bool Busy() override { return a.ptr("mt_busy"); }
  float MoverF6dc() override { return f6dc; }
  void SetUserF128(uint32_t v) override { f128 = v; }
  bool TargetActor(uint32_t t) override {
    const ts::Call* c;
    const bool r = a.ptr("mt_actor", &c);
    if (c) a.k->eq_u32(t, ts::at<uint32_t>(c->pre_dump("h"), 0), "0x28a8970 handle", a.frame);
    return r;
  }
  bool WamTarget(uint32_t) override {
    return a.q["mt_comp"].empty() ? a.ptr("mt_comp2") : a.ptr("mt_comp");
  }
  bool WamTargetFlag(uint32_t) override { return a.rax("mt_flag"); }
  bool WamTargetSub(uint32_t, uint32_t move, uint32_t* sub) override {
    const ts::Call* c;
    if (!a.ptr("mt_sub", &c)) return false;
    a.k->eq_u32(move, uint32_t(c->pre_regs().r8), "0xfddcd0 move", a.frame);
    *sub = ts::at<uint32_t>(c->post_dump("sub"), 0);
    return true;
  }
  uint32_t StateTypeHash(const WamMove&) override { return HstHash(rec, hst); }
  const MeleeAirStateType* AirStateType(const WamMove&) override {
    return reinterpret_cast<const MeleeAirStateType*>(hst);
  }
  bool ActionF1f2(const WamMove&) override { return act[2] != 0; }
  bool TargetInterest(uint32_t) override { return a.rax("mt_interest"); }
  uint8_t TargetOnGround(uint32_t) override {
    const ts::Call* c = a.pop("mt_onground");
    return c ? uint8_t(c->post_regs().rax) : 0;
  }
  uint32_t Stance() override {
    const ts::Call* c = a.pop("mt_stance");
    return c ? uint32_t(c->post_regs().rax) : 0;
  }
  const AirMotionMover& Mover() override { return mover; }
  float cfg[3]{};
  const float* KeepConfig() override {
    const ts::Call* c = a.pop("mt_cfg");
    if (c) std::memcpy(cfg, c->post_dump("cfg").data(), sizeof cfg);
    return cfg;
  }
  bool HasThrow() override { return hasThrow; }
  bool HeldBot(uint64_t* h) override {
    if (!a.ptr("mt_held")) return false;
    const ts::Call* c = a.pop("mt_handle");
    if (c) *h = ts::at<uint64_t>(c->post_dump("h"), 0);
    return true;
  }
  bool req(uint32_t cls, const void* d, size_t n) {
    requests[cls]++;
    const ts::Call* c = a.pop("mt_req");
    if (!c) return false;
    a.k->eq_u32(cls, uint32_t(c->pre_regs().rdx - rec.image_base), "request class", a.frame);
    std::vector<uint8_t> got(static_cast<const uint8_t*>(d), static_cast<const uint8_t*>(d) + n);
    std::vector<uint8_t> want(c->pre_dump("data").begin(), c->pre_dump("data").begin() + n);
    for (size_t i = 0; i < 4; i++) got[i] = want[i] = 0;  // the type ids (.data, filled at registration)
    for (size_t i = 0x1d; i < 0x21; i++) got[i] = want[i] = 0;
    if (cls == 0xb23ada0) {
      got[0x23] = want[0x23] = got[0x93] = want[0x93] = got[0x9b] = want[0x9b] = 0;
      got[0x9a] &= 3, want[0x9a] &= 3;
    }
    a.k->eq_bytes(got, want, "request data", a.frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  bool RequestThrowHeldBot(const ThrowHeldBotData& d) override { return req(0xb23ea10, &d, sizeof d); }
  bool RequestGroundPound(const GroundPoundData& d) override { return req(0xb23a450, &d, sizeof d); }
  bool RequestGroundPoundLand(const GroundPoundLandData& d) override { return req(0xb23a570, &d, sizeof d); }
  bool RequestSyncedToPerch(const MeleeData& d) override { return req(0xb23c1c0, &d, sizeof d); }
  bool RequestSynced(const MeleeData& d) override { return req(0xb23bfc0, &d, sizeof d); }
  bool RequestTweakSync(const MeleeData& d) override { return req(0xb23c3e0, &d, sizeof d); }
  bool RequestIronWhiplash(const MeleeData& d) override { return req(0xb23b4d0, &d, sizeof d); }
  bool RequestUnsynced(const MeleeData& d) override { return req(0xb23c5d0, &d, sizeof d); }
  bool RequestIntoCollision(const MeleeIntoCollisionData& d) override { return req(0xb23b2c0, &d, sizeof d); }
  bool RequestMeleeAir(const MeleeAirData& d) override { return req(0xb23ada0, &d, 0xbb); }
  bool VaultIntro(const WamAttack&) override { return a.rax("mt_vf48"); }
  bool Pivot(const WamAttack&) override { return a.rax("mt_vf49"); }
  bool WebLineFire(const WamAttack&) override { return a.rax("mt_vf50"); }
  bool WebStrikeIntro(const WamAttack&) override { return a.rax("mt_vf51"); }
  bool SymbioteStrike(const WamAttack&) override { return a.rax("mt_vf53"); }
  bool JumpMelee(const WamAttack&) override { return a.rax("mt_vf54"); }
};

struct AttackEnv final : MeleeAttackEnv {
  Answers& a;
  bool picker;
  explicit AttackEnv(Answers& an, bool p) : a(an), picker(p) {}
  bool Busy() override { return a.ptr("mt_busy"); }
  bool Query(WamAttack& q) override {
    if (!picker) return false;
    const ts::Call* c = a.pop("mt_query");
    if (!c) return false;
    std::memcpy(&q, c->post_dump("buf").data(), sizeof q);
    return (c->post_regs().rax & 0xff) != 0;
  }
  bool Move(const WamAttack&) override { return a.ptr("mt_move"); }
  bool Melee(const WamAttack& q) override {
    const ts::Call* c = a.pop("mt_melee");
    if (!c) return false;
    a.k->eq_bytes({(const uint8_t*)&q, sizeof q}, c->pre_dump("buf"), "TM +0x168 query", a.frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
};

struct TargetEnv final : MeleeTargetEnv {
  Answers& a;
  explicit TargetEnv(Answers& an) : a(an) {}
  bool LockOn(float* f08) override {
    const ts::Call* c;
    if (!a.ptr("mt_lock", &c)) return false;
    *f08 = ts::at<float>(c->post_dump("lock"), 0);
    return true;
  }
  float GraphTime() override {
    const ts::Call* c = a.pop("mt_gtime");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  bool Attack() override { return a.rax("mt_tm140"); }
};

// Sessions recorded with the claude-airmelee spec (ma_tm168 / ma_move / ma_enter): the HeroStateMeleeAir requests
// 0x1108c30 made. The TM gates, the busy object and the target calls are not recorded (the accepted calls passed
// them, no target); the stance, the mover and 0x107ddc0's gravities come from the entered state's data and mover.
struct AirEnv final : MeleeTransitionEnv {
  const ts::Recording& rec;
  WamMove move{};
  alignas(16) uint8_t hst[0x70]{};
  AirMotionMover mover{};
  float f6dc = 0, cfg[3]{};
  uint32_t stance = 0;
  bool requested = false;
  MeleeAirData data{};
  explicit AirEnv(const ts::Recording& r) : rec(r) {}
  [[noreturn]] static void No(const char* w) { throw std::logic_error(std::string("not recorded: ") + w); }
  WamMove* Move(const WamAttack&) override { return &move; }
  bool Busy() override { return false; }
  float MoverF6dc() override { return f6dc; }
  void SetUserF128(uint32_t) override {}
  bool TargetActor(uint32_t) override { No("target"); }
  bool WamTarget(uint32_t) override { No("target"); }
  bool WamTargetFlag(uint32_t) override { No("target"); }
  bool WamTargetSub(uint32_t, uint32_t, uint32_t*) override { No("target"); }
  uint32_t StateTypeHash(const WamMove&) override { return HstHash(rec, hst); }
  const MeleeAirStateType* AirStateType(const WamMove&) override {
    return reinterpret_cast<const MeleeAirStateType*>(hst);
  }
  bool ActionF1f2(const WamMove&) override { No("target"); }
  bool TargetInterest(uint32_t) override { No("target"); }
  uint8_t TargetOnGround(uint32_t) override { No("target"); }
  uint32_t Stance() override { return stance; }
  const AirMotionMover& Mover() override { return mover; }
  const float* KeepConfig() override { return cfg; }
  bool HasThrow() override { No("throw"); }
  bool HeldBot(uint64_t*) override { No("throw"); }
  bool RequestThrowHeldBot(const ThrowHeldBotData&) override { No("request"); }
  bool RequestGroundPound(const GroundPoundData&) override { No("request"); }
  bool RequestGroundPoundLand(const GroundPoundLandData&) override { No("request"); }
  bool RequestSyncedToPerch(const MeleeData&) override { No("request"); }
  bool RequestSynced(const MeleeData&) override { No("request"); }
  bool RequestTweakSync(const MeleeData&) override { No("request"); }
  bool RequestIronWhiplash(const MeleeData&) override { No("request"); }
  bool RequestUnsynced(const MeleeData&) override { No("request"); }
  bool RequestIntoCollision(const MeleeIntoCollisionData&) override { No("request"); }
  bool RequestMeleeAir(const MeleeAirData& d) override {
    requested = true;
    data = d;
    return true;
  }
  bool VaultIntro(const WamAttack&) override { No("request"); }
  bool Pivot(const WamAttack&) override { No("request"); }
  bool WebLineFire(const WamAttack&) override { No("request"); }
  bool WebStrikeIntro(const WamAttack&) override { No("request"); }
  bool SymbioteStrike(const WamAttack&) override { No("request"); }
  bool JumpMelee(const WamAttack&) override { No("request"); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) return 2;
  ts::Checker k{"state_melee_air_check_replay"};
  int nAirOld = 0, nCheck = 0, nCheckTrue = 0, n26 = 0, n28 = 0, n29 = 0, nMelee = 0, nMeleeTrue = 0, nAttack = 0, nTarget = 0;
  std::map<uint32_t, int> requests, hashes;
  for (const std::string& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording probe = ts::Recording::load(dir, {"mc_check"});
    if (!probe.hook_by_name("mt_melee")) {
      const ts::Recording rec = ts::Recording::load(dir, {"ma_tm168", "ma_move", "ma_enter"});
      const Tree tree(rec, {"ma_tm168", "ma_move", "ma_enter"});
      const std::vector<const Node*> enters = tree.of("ma_enter");
      for (const Node* n : tree.of("ma_tm168")) {
        if (!(n->c->post_regs().rax & 0xff)) continue;  // declined: its gates are not recorded
        auto ch = tree.children(*n);
        const ts::Call* mv = ch["ma_move"].front();
        AirEnv env(rec);
        std::memcpy(&env.move, mv->post_dump("move").data(), sizeof env.move);
        std::memcpy(env.hst, mv->post_dump("hst").data(), sizeof env.hst);
        const uint32_t hash = HstHash(rec, env.hst);
        hashes[hash]++;
        if (hash != kWamStateAir) continue;
        auto e = std::find_if(enters.begin(), enters.end(), [&](const Node* x) { return x->lo > n->hi; });
        if (e == enters.end()) continue;
        auto data = (*e)->c->pre_dump("data");
        auto mover = (*e)->c->pre_dump("mover");
        std::memcpy(&env.mover, mover.data(), sizeof env.mover);
        env.f6dc = ts::at<float>(mover, 0x6dc);
        env.stance = ts::at<uint32_t>(data, 0xb7);
        env.cfg[0] = ts::at<float>(data, 0x60), env.cfg[1] = ts::at<float>(data, 0x64);
        env.cfg[2] = 1.0f;  // 0x107ddc0 +0x788 (the fall speed cap), as dev/wammelee-2's mt_cfg recorded it
        WamAttack q;
        std::memcpy(&q, n->c->pre_dump("buf").data(), sizeof q);
        const MeleeTm tm{0, 0, 0, ts::at<Vec3>(n->c->pre_dump("tm700"), 0), ts::at<Vec3>(n->c->pre_dump("tm760"), 0),
                         ts::at<float>(n->c->pre_dump("tm7d4"), 0), {}};
        uint32_t b60 = 0;
        MeleeTransitionGlobals g{};
        g.meleeAir = ts::at<uint32_t>(data, 0);
        k.eq_u32(TransitionMelee(&q, tm, 0, b60, g, env), 1, "0x1108c30 result (ma_tm168)", n->c->frame);
        k.eq_u32(env.requested, 1, "0x1108c30 MeleeAir request (ma_tm168)", n->c->frame);
        std::vector<uint8_t> got((const uint8_t*)&env.data, (const uint8_t*)&env.data + 0xbb);
        std::vector<uint8_t> want(data.begin(), data.begin() + 0xbb);
        for (size_t i : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b}) got[i] = want[i] = 0;
        // +0x05..+0x22 (TransitionData_InitBase's part but the size): the state machine's request 0x3676d30 fills it.
        for (size_t i = 5; i < 0x23; i++) got[i] = want[i] = 0;
        got[0x9a] &= 3, want[0x9a] &= 3;
        if (getenv("DBG"))
          for (size_t i = 0; i < got.size(); i++)
            if (got[i] != want[i]) std::fprintf(stderr, "  +0x%zx got %02x want %02x\n", i, got[i], want[i]);
        k.eq_bytes(got, want, "0x1108c30 MeleeAir data vs OnEnter's (ma_tm168)", n->c->frame);
        nAirOld++;
      }
      continue;
    }
    const ts::Recording rec = ts::Recording::load(dir, std::set<std::string>(std::begin(kHooks), std::end(kHooks)));
    const Tree tree(rec, std::vector<std::string>(std::begin(kHooks), std::end(kHooks)));
    for (const Node* n : tree.of("mc_check")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      uint8_t drv[0x488];
      std::memcpy(drv, n->c->pre_dump("drv").data(), sizeof drv);
      CheckEnv env(a, ts::at<float>(n->c->pre_dump("f6dc"), 0));
      env.drv = drv;
      env.drvMut = drv;
      const bool got = MeleeAirCheckTransitions(*reinterpret_cast<JumpLocal*>(drv),
                                                *reinterpret_cast<MeleeAirTail*>(drv + 0x3a0), env);
      a.finish();
      const bool want = (n->c->post_regs().rax & 0xff) != 0;
      k.eq_u32(got, want, "0x1244950 result", n->c->frame);
      k.eq_bytes({drv, sizeof drv}, n->c->post_dump("drv"), "0x1244950 driver", n->c->frame);
      nCheck++, nCheckTrue += want;
    }
    for (const Node* n : tree.of("mc_vf26")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      Vf26Env env(a, ts::at<float>(n->c->pre_dump("f6dc"), 0));
      k.eq_u32(MeleeAirVf26(env), (n->c->post_regs().rax & 0xff) != 0, "0x1245de0 result", n->c->frame);
      a.finish();
      n26++;
    }
    for (const Node* n : tree.of("mc_vf28")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      uint8_t drv[0x3a0];
      std::memcpy(drv, n->c->pre_dump("drv").data(), sizeof drv);
      Vf28Env env(a);
      k.eq_u32(MeleeAirVf28(*reinterpret_cast<JumpLocal*>(drv), env), (n->c->post_regs().rax & 0xff) != 0,
               "0x1245e80 result", n->c->frame);
      a.finish();
      n28++;
    }
    for (const Node* n : tree.of("mc_vf29")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      uint8_t drv[0x3a0];
      std::memcpy(drv, n->c->pre_dump("drv").data(), sizeof drv);
      Vf29Env env(a);
      k.eq_u32(MeleeAirVf29(*reinterpret_cast<JumpLocal*>(drv), env), (n->c->post_regs().rax & 0xff) != 0,
               "0x1245d90 result", n->c->frame);
      k.eq_bytes({drv, sizeof drv}, n->c->post_dump("drv"), "0x1245d90 driver", n->c->frame);
      a.finish();
      n29++;
    }
    for (const Node* n : tree.of("mt_melee")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      auto tmd = n->c->pre_dump("tm");
      MeleeTm tm{ts::at<uint32_t>(tmd, 0xc0), ts::at<uint32_t>(tmd, 0xc4), ts::at<uint32_t>(tmd, 0xc8),
                 ts::at<Vec3>(tmd, 0), ts::at<Vec3>(tmd, 0x60), ts::at<float>(tmd, 0xd4), {}};
      std::memcpy(tm.f784, tmd.data() + 0x84, 12);
      WamAttack q;
      std::memcpy(&q, n->c->pre_dump("buf").data(), sizeof q);
      auto mv = n->c->pre_dump("mover");
      MeleeEnv env(a, rec, ts::at<float>(mv, 0x6dc), requests);
      std::memcpy(&env.mover, mv.data(), std::min(sizeof env.mover, mv.size()));
      env.hasThrow = ts::at<uint64_t>(n->c->pre_dump("throw"), 0) != 0;
      env.f128 = ts::at<uint32_t>(n->c->pre_dump("f128"), 0);
      uint32_t b60 = ts::at<uint32_t>(n->c->pre_dump("b60"), 0);
      const uint32_t frame = ts::at<uint32_t>(n->c->pre_dump("frame"), 0);
      MeleeTransitionGlobals g{0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff,
                               0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff};
      const bool got = TransitionMelee(n->c->pre_regs().rdx ? &q : nullptr, tm, frame, b60, g, env);
      a.finish();
      const bool want = (n->c->post_regs().rax & 0xff) != 0;
      k.eq_u32(got, want, "0x1108c30 result", n->c->frame);
      k.eq_u32(b60, ts::at<uint32_t>(n->c->post_dump("b60"), 0), "0x1108c30 TM +0xb60", n->c->frame);
      k.eq_u32(env.f128, ts::at<uint32_t>(n->c->post_dump("f128"), 0), "0x1108c30 [cache+0x1f0] +0x128",
               n->c->frame);
      nMelee++, nMeleeTrue += want;
      if (env.hasMove) hashes[env.StateTypeHash(env.move)]++;
    }
    for (const Node* n : tree.of("mt_attack")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      auto pre = n->c->pre_dump("b60");
      uint32_t b60 = ts::at<uint32_t>(pre, 0), b74 = ts::at<uint32_t>(pre, 0x14);
      AttackEnv env(a, ts::at<uint64_t>(n->c->pre_dump("picker"), 0) != 0);
      const bool got = TmMeleeAttack(ts::at<uint32_t>(n->c->pre_dump("tm7c0"), 0),
                                     ts::at<uint32_t>(n->c->pre_dump("frame"), 0), b60, b74, env);
      a.finish();
      k.eq_u32(got, (n->c->post_regs().rax & 0xff) != 0, "0x1108b50 result", n->c->frame);
      auto post = n->c->post_dump("b60");
      k.eq_u32(b60, ts::at<uint32_t>(post, 0), "0x1108b50 TM +0xb60", n->c->frame);
      k.eq_u32(b74, ts::at<uint32_t>(post, 0x14), "0x1108b50 TM +0xb74", n->c->frame);
      nAttack++;
    }
    for (const Node* n : tree.of("mc_tm148")) {
      Answers a{tree.children(*n), &k, n->c->frame, &tree};
      TransitionWindow w;
      std::memcpy(&w, n->c->pre_dump("w").data(), sizeof w);
      const ts::Regs& p = n->c->pre_regs();
      uint8_t out = 0x55;
      TargetEnv env(a);
      const bool got = TmMeleeTarget(p.rdx != 0, w, p.xmm_f(3), ts::at<uint8_t>(n->c->pre_dump("args"), 0) != 0,
                                     &out, env);
      a.finish();
      k.eq_u32(got, (n->c->post_regs().rax & 0xff) != 0, "0x11083e0 result", n->c->frame);
      k.eq_u32(out, n->c->post_dump("out")[0], "0x11083e0 out", n->c->frame);
      nTarget++;
    }
  }
  std::fprintf(stderr,
               "0x1244950 %d calls (%d true), vf26 %d, vf28 %d, vf29 %d; 0x1108c30 %d calls (%d true), 0x1108b50 %d, "
               "0x11083e0 %d\n",
               nCheck, nCheckTrue, n26, n28, n29, nMelee, nMeleeTrue, nAttack, nTarget);
  std::fprintf(stderr, "MeleeAir requests of sessions without mt_melee (ma_tm168): %d\n", nAirOld);
  for (auto [h, c] : hashes) std::fprintf(stderr, "  HeroStateType %08x: %d moves\n", h, c);
  for (auto [cls, c] : requests) std::fprintf(stderr, "  request 0x%x: %d\n", cls, c);
  return k.report();
}

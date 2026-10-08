// Replay of HeroStateMeleeTweakSync (port/abilities/swing_kick.cpp) on recordings made with
// re/specs/abilities/swing_kick.spec: every recorded begin vf27 (tws_update), step vf30 (tws_motion) and exit vf13
// (tws_exit) runs through the port with an Engine that answers from the callee records inside that call, one
// queue per call kind (hero matrix, mover, rate lock and damp globals from the call's own dumps). Compared: the
// whole 0x5c8-byte state after the call, the step's displacement, direction and flag, the mover's flags and
// vertical speed limit, the arguments of every engine call the original made (anim rates, root samples, sweeps,
// turn requests, trajectory probes, clip requests, hunter aims, exit channels), and that the port makes exactly
// the calls the original made. The melee base begin / exit and vf36 are applied as the bytes of the state they
// changed. Not compared: writes to the root component (no dump), the root handle release
// and the phase sets that end the warp and windup setups (tail calls, invisible to the caller filter; the phase
// set is applied from the clock dump and checked through the state).
#include <cstring>
#include <map>
#include <stdexcept>

#include "../zip/zip_common.h"
#include "msm2/abilities_swing_kick.h"

using namespace msm2;
using namespace msm2::swingkick;

namespace {

constexpr uint64_t kRateWindow = 0xad68900, kCushioner = 0xae90720, kTargetSpace = 0xae97840;

const char* kInner[] = {
    "tws_anim_time", "tws_anim_root", "tws_anim_rate", "warp_init",    "warp_ctx",       "sk_rootpose",
    "sk_heropos",    "sk_objpos",     "sk_entpos",     "sk_traj",      "sk_locator",     "sk_hastarget",
    "sk_turn",       "sk_elapsed",    "sk_root",       "sk_animrate",  "sk_vert",        "sk_cushion",
    "sk_findcomp",   "sk_findcomp2",  "sk_sweephit",   "sk_hitpos",    "sk_sweep",       "sk_bands",
    "sk_move",       "sk_tag",        "sk_kickvalid",  "sk_kickloc",   "sk_tsentry",     "sk_tsquery",
    "sk_damage",     "sk_hunttarget", "sk_huntpoint",  "sk_meleeend",  "sk_meleeflag",   "sk_vrelease",
    "sk_animreq",    "sk_movervel",   "sk_mgrvel",     "sk_stateexit", "sk_basebegin",   "sk_baseexit",
    "sk_cushrel",    "sk_channel",    "sk_attackend",  "sk_huntreset", "sk_vreset",     "sk_animrestart"};
// Reads the port answers without a call of its own (hero matrix) or that only the original makes (0x378800 for
// the probe origin is the hero position; the phase set is applied from the clock).
const char* kUnmatched[] = {"sk_heropos", "sk_entpos"};

struct RecEngine : Engine {
  const ts::Recording& rec;
  ts::Checker& chk;
  uint64_t frame;
  std::map<std::string, std::vector<const ts::Call*>> q;
  std::map<std::string, size_t> at;
  std::span<const uint8_t> xf, mv, glob, damp, clock, post;
  RateBand bands[8];
  TweakSync* cur = nullptr;
  uint32_t moverFlags = 0;
  float moverVy = 0.0f;
  bool vySet = false;

  RecEngine(const ts::Recording& r, ts::Checker& c, const ts::Call& outer,
            const std::map<std::string, std::vector<ts::Call>>& all)
      : rec(r), chk(c), frame(outer.frame) {
    for (const char* n : kInner) q[n] = zt::inner_all(rec, all.at(n), outer);
    auto opt = [&](const char* label) -> std::span<const uint8_t> {
      const ts::Dump* d = zt::raw(rec, outer.pre, label);
      return d ? std::span<const uint8_t>(d->data) : std::span<const uint8_t>();
    };
    xf = opt("xf");
    mv = opt("mv");
    glob = opt("glob");
    damp = opt("damp");
    clock = opt("clock");
    if (const ts::Dump* d = zt::raw(rec, outer.post, "this")) post = d->data;
    if (!mv.empty()) moverFlags = ts::at<uint32_t>(mv, 0x77c);
  }
  // The bytes of the state an engine call outside the port changed (melee base begin / exit, vf36).
  void apply(const ts::Call* c) {
    if (!c) return;
    const auto a = c->pre_dump("this"), b = c->post_dump("this");
    uint8_t* s = (uint8_t*)cur;
    for (size_t i = 0; i < sizeof(TweakSync); ++i)
      if (a[i] != b[i]) s[i] = b[i];
  }

  const ts::Call* pop(const char* name) {
    auto& v = q.at(name);
    size_t& i = at[name];
    if (i >= v.size()) {
      chk.eq_u32(1, 0, (std::string("port call without a recorded ") + name).c_str(), frame);
      return nullptr;
    }
    return v[i++];
  }
  // Leftover records: calls the original made and the port did not.
  void finish() {
    for (auto& [name, v] : q) {
      bool skip = false;
      for (const char* u : kUnmatched) skip |= name == u;
      if (!skip) chk.eq_u32(uint32_t(at[name]), uint32_t(v.size()), (name + " calls").c_str(), frame);
    }
    for (auto* c : q.at("sk_heropos")) zt::eq_vec(chk, zt::vec(c->post_dump("p")), zt::vec(xf, 0x30), "hero position", frame);
  }
  const ts::Call* comp(uint64_t info) {
    const ts::Call* c = pop("sk_findcomp");
    if (!c) return nullptr;
    chk.eq_u32(uint32_t(c->pre_regs().rdx - rec.image_base), uint32_t(info), "component class", frame);
    return c;
  }
  void eq_vec(const Vec3& got, std::span<const uint8_t> d, const char* what) { zt::eq_vec(chk, got, zt::vec(d), what, frame); }

  float AnimTime() override {
    auto* c = pop("tws_anim_time");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  void SetAnimRate(float rate) override {
    if (auto* c = pop("tws_anim_rate")) chk.eq_f32(rate, c->pre_regs().xmm_f(1), "anim rate", frame);
  }
  float PhaseElapsed() override {
    auto* c = pop("sk_elapsed");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  void RootMotion(Vec3* disp, Vec3* dir) override {
    if (auto* c = pop("sk_root")) {
      *disp = zt::vec(c->post_dump("d"));
      *dir = zt::vec(c->post_dump("r"));
    }
  }
  Vec3 HeroPos() override { return zt::vec(xf, 0x30); }
  bool WarpSample(const launch::MotionWarp& w, launch::WarpSample* s, float t) override {
    auto* c = pop("warp_ctx");
    if (!c) return false;
    chk.eq_f32(t, c->pre_regs().xmm_f(2), "warp sample time", frame);
    chk.eq_bytes({(const uint8_t*)&w, sizeof w}, c->pre_dump("warp").first(sizeof w), "warp sample warp", frame);
    const bool ok = uint8_t(c->post_regs().rax);
    if (ok) *s = zt::load<launch::WarpSample>(c->post_dump("ctx"));
    return ok;
  }
  MoverMotion Mover() override {
    return {zt::vec(mv, 0x2bc), ts::at<float>(mv, 0x450), zt::vec(mv, 0x2ec), ts::at<float>(mv, 0x6dc)};
  }
  bool SweepHit(uint32_t h, Vec3* pos) override {
    auto* c = pop("sk_sweephit");
    if (!c) return false;
    chk.eq_u32(h, ts::at<uint32_t>(c->pre_dump("h"), 0), "sweep handle", frame);
    if (!c->post_regs().rax) return false;
    if (auto* p = pop("sk_hitpos")) *pos = zt::vec(p->post_dump("p"));
    return true;
  }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    auto* c = pop("sk_sweep");
    if (!c) return 0;
    eq_vec(from, c->pre_dump("from"), "sweep from");
    eq_vec(to, c->pre_dump("to"), "sweep to");
    chk.eq_f32(radius, ts::at<float>(c->pre_dump("stk"), 0x30), "sweep radius", frame);
    chk.eq_u32(2, ts::at<uint8_t>(c->pre_dump("stk"), 0x38), "sweep type", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  Vec3 AnimRootDelta(float t0, float t1) override {
    auto* c = pop("tws_anim_root");
    if (!c) return {};
    chk.eq_f32(t0, c->pre_regs().xmm_f(2), "root delta t0", frame);
    chk.eq_f32(t1, c->pre_regs().xmm_f(3), "root delta t1", frame);
    return zt::vec(c->post_dump("out"), 0x14);
  }
  Vec3 RootPoseT() override {
    auto* c = pop("sk_rootpose");
    return c ? zt::vec(c->post_dump("out"), 0x14) : Vec3{};
  }
  Mat4 RootLocator() override {
    auto* c = pop("sk_locator");
    return c ? zt::load<Mat4>(c->post_dump("m")) : Mat4{};
  }
  void Trajectory(TweakSync& s, const Vec3& from, const Vec3& vel) override {
    auto* c = pop("sk_traj");
    if (!c) return;
    eq_vec(from, c->pre_dump("from"), "trajectory from");
    eq_vec(vel, c->pre_dump("vel"), "trajectory velocity");
    const auto p = c->post_dump("probe");
    s.probePos = zt::vec(p, 0);
    s.probeHit = ts::at<uint8_t>(p, 0x42c - 0x3d4);
  }
  bool MoverTarget(Vec3* p) override {
    if (!ts::at<uint8_t>(mv, 0x24c)) return false;
    *p = zt::vec(mv, 0x1b4);
    return true;
  }
  // The melee base begin's 0x28a8970 (0x1247e4c) is not hooked (sk_hastarget's caller filter): it gets the answer of
  // the next hooked 0x28a8970 of the same call (the same handle +0x13c in the same frame).
  bool baseActor = false;
  bool HasTargetObject() override {
    if (baseActor) {
      baseActor = false;
      if (cur->object == 0) return false;
      auto& v = q.at("sk_hastarget");
      if (at["sk_hastarget"] >= v.size())
        throw std::logic_error("swingkick_replay: melee base begin target without a later recorded 0x28a8970");
      return v[at["sk_hastarget"]]->post_regs().rax != 0;
    }
    auto* c = pop("sk_hastarget");
    return c && c->post_regs().rax;
  }
  Vec3 HeroForward() override { return zt::vec(xf, 0x20); }
  bool AnimTurn(const TurnRequest& r, Vec3* dir) override {
    auto* c = pop("sk_turn");
    if (!c) return false;
    const auto d = c->pre_dump("q");
    eq_vec(r.dir, d, "turn direction");
    chk.eq_f32(r.f0c, ts::at<float>(d, 0x0c), "turn +0x0c", frame);
    chk.eq_f32(r.f10, ts::at<float>(d, 0x10), "turn +0x10", frame);
    chk.eq_f32(r.time, ts::at<float>(d, 0x14), "turn time", frame);
    chk.eq_u32(r.ahead | r.f19 << 8 | r.f1a << 16, ts::at<uint32_t>(d, 0x18) & 0xffffff, "turn flags", frame);
    *dir = zt::vec(c->post_dump("d"));
    return uint8_t(c->post_regs().rax);
  }
  float AnimRate() override {
    auto* c = pop("sk_animrate");
    return c ? c->post_regs().xmm_f(0) : 1.0f;
  }
  Vec3 TargetObjectPos() override {
    auto* c = pop("sk_objpos");
    return c ? zt::vec(c->post_dump("p")) : Vec3{};
  }
  bool RateWindowHeld() override {
    auto* c = comp(kRateWindow);
    if (!c || !c->post_regs().rax) return false;
    return ts::at<uint8_t>(c->post_dump("rw"), 0) != 0;
  }
  void HoldRateWindow() override { comp(kRateWindow); }
  bool VerticalOffset(float* dy) override {
    *dy = 0.0f;
    auto* c = pop("sk_vert");
    if (!c || !uint8_t(c->post_regs().rax)) return false;
    *dy = ts::at<float>(c->post_dump("dy"), 0);
    return true;
  }
  bool CeilingCushion(float dt, const Vec3& disp, Vec3* out) override {
    auto* k = comp(kCushioner);
    if (!k || !k->post_regs().rax) return false;
    auto* c = pop("sk_cushion");
    if (!c) return false;
    chk.eq_f32(dt, c->pre_regs().xmm_f(2), "cushion dt", frame);
    eq_vec(disp, c->pre_dump("disp"), "cushion displacement");
    *out = zt::vec(c->post_dump("out"));
    return true;
  }
  bool KickLocator(Vec3* pos) override {
    auto* c = pop("sk_kickvalid");
    if (!c || !uint8_t(c->post_regs().rax)) return false;
    if (auto* m = pop("sk_kickloc")) *pos = zt::vec(m->post_dump("m"), 0x30);
    return true;
  }
  bool TargetSpaceEntry() override {
    auto* k = comp(kTargetSpace);
    if (!k || !k->post_regs().rax) return false;
    auto* c = pop("sk_tsentry");
    return c && c->post_regs().rax;
  }
  bool TargetSpace(float reach, float minDot, Vec3* dir) override {
    auto* c = pop("sk_tsquery");
    if (!c) return false;
    chk.eq_f32(reach, c->pre_regs().xmm_f(3), "target space reach", frame);
    chk.eq_f32(minDot, ts::at<float>(c->pre_dump("stk"), 0x28), "target space min dot", frame);
    *dir = zt::vec(c->post_dump("d"));
    return uint8_t(c->post_regs().rax);
  }
  void SetRootFrame(const Mat4&) override {}
  void InitWarp(launch::MotionWarp& w) override {
    if (auto* c = pop("warp_init")) w = zt::load<launch::MotionWarp>(c->post_dump("warp"));
  }
  bool MoveFlag11() override {
    auto* c = pop("sk_move");
    return c && (ts::at<uint32_t>(c->post_dump("m"), 0) >> 11 & 1);
  }
  const RateBand* RateBands(uint32_t* count) override {
    auto* c = pop("sk_bands");
    *count = 0;
    if (!c) return bands;
    *count = ts::at<uint32_t>(c->pre_dump("cnt"), 0);
    if (*count > 4) {
      std::fprintf(stderr, "frame %llu: %u rate bands, the dump holds 4\n", (unsigned long long)frame, *count);
      std::abort();
    }
    std::memcpy(bands, c->post_dump("b").data(), sizeof(RateBand) * 4);
    return bands;
  }
  bool RateLocked() override { return ts::at<uint8_t>(glob, 0) != 0; }
  Vec3 MoverVelocity() override {
    auto* c = pop("sk_movervel");
    return c ? zt::vec(c->post_dump("v")) : Vec3{};
  }
  void ReleaseRateWindow() override { comp(kRateWindow); }
  void DeliverDamage() override { pop("sk_damage"); }
  // StateValue::Set 0x3676910: the game clock with state flags +0x562 bits 1-3 clear; with bit 3 the clock of the
  // actor of handle +0x568 (0x28a8970, 0x28a5340), which is not recorded: its value is the recorded +0x564 after the
  // call.
  void SetPhase(TweakSync& s, uint8_t v) override {
    uint8_t* sv = (uint8_t*)&s + 0x560;
    if (sv[2] & 0x06) {
      std::fprintf(stderr, "frame %llu: phase clock flags %02x\n", (unsigned long long)frame, sv[2]);
      std::abort();
    }
    if (sv[0] != v) sv[1] = sv[0];
    sv[2] |= 1;
    const float t = sv[2] & 8 ? ts::at<float>(post, 0x564) : float(ts::at<double>(clock, 0));
    std::memcpy(sv + 4, &t, 4);
    sv[0] = v;
  }
  // HeroStateMeleeBase vf27 0x1247e20 is hooked as a whole (sk_basebegin): its state writes are applied at the melee
  // start; its callees are not recorded (the dodge start throws, the WAM user's target distance is not compared).
  bool MeleeStart(uint32_t, uint32_t) override {
    apply(pop("sk_basebegin"));
    return true;
  }
  void DodgeStart(uint32_t, const Vec3&) override {
    throw std::logic_error("swingkick_replay: dodge start (+0x454 bit 2) not recorded");
  }
  Vec3 LocationPos(const TargetLocation&) override { return {}; }
  void SetTargetDistance(float) override {}
  void CombatTarget() override {}
  uint32_t AnimTag(uint32_t) override {
    auto* c = pop("sk_tag");
    return c ? uint32_t(c->post_regs().rax) : 0;
  }
  float WindupDamp() override { return ts::at<float>(damp, 0); }
  // Both follow Actor_FindComponent(actor, 0xb1f40b0).
  void HuntTarget(uint32_t handle) override {
    comp(0xb1f40b0);
    if (auto* c = pop("sk_hunttarget")) chk.eq_u32(handle, uint32_t(c->pre_regs().rdx), "hunt target", frame);
  }
  void HuntPoint(const Vec3& p) override {
    comp(0xb1f40b0);
    if (auto* c = pop("sk_huntpoint")) eq_vec(p, c->pre_dump("p"), "hunt point");
  }
  void MeleeEnd() override { pop("sk_meleeend"); }
  void MeleeFlagEnd() override { pop("sk_meleeflag"); }
  void StateExit() override { apply(pop("sk_stateexit")); }
  Vec3 MeleeVelocity(float t) override {
    auto* c = pop("sk_mgrvel");
    if (!c) return {};
    chk.eq_f32(t, c->pre_regs().xmm_f(2), "melee velocity window", frame);
    return zt::vec(c->post_dump("v"));
  }
  void ClearMoverFlags(uint32_t keep) override { moverFlags &= keep; }
  void SetMoverVyLimit(float vy) override {
    moverVy = vy;
    vySet = true;
  }
  void ResetRootState(bool) override {}
  void VerticalRelease() override { pop("sk_vrelease"); }
  void AirClip() override {
    if (auto* c = pop("sk_animreq")) chk.eq_u32(0x17ea5606, uint32_t(c->pre_regs().rdx), "air clip", frame);
  }
  void LandClip() override {
    if (auto* c = pop("sk_animreq")) chk.eq_u32(0x28320e0e, uint32_t(c->pre_regs().rdx), "land clip", frame);
  }
  void BaseExit() override { apply(pop("sk_baseexit")); }
  // 0x28ce590(graph, 1.0, 0), then the layer restart 0x28cb150(graph, 0).
  void ExitAnim() override {
    SetAnimRate(1.0f);
    pop("sk_animrestart");
  }
  void ReleaseCushion() override { pop("sk_cushrel"); }
  void ExitChannel(uint32_t a, uint32_t b) override {
    if (auto* c = pop("sk_channel")) {
      chk.eq_u32(a, uint32_t(c->pre_regs().rdx), "exit channel", frame);
      chk.eq_u32(b, uint32_t(c->pre_regs().r8), "exit channel value", frame);
    }
  }
  void AttackEnd() override { pop("sk_attackend"); }
  // Actor_FindComponent(actor, 0xb1f40b0), then 0xf3d7a0 on the component when there is one.
  void HuntReset() override {
    const ts::Call* c = comp(0xb1f40b0);
    if (c && c->post_regs().rax) pop("sk_huntreset");
  }
  void ExitNotify(uint32_t) override {}
  bool WebLineManager() override { std::abort(); }
  void WebLineSetPoint(const Vec3&, int32_t) override { std::abort(); }
  Mat4 RootJoint() override { std::abort(); }
  bool HuntResult(Vec3*) override { std::abort(); }
  void ClearTargetingFlag() override {}
  void VerticalReset() override { pop("sk_vreset"); }
  void ReleaseRootComp(uint32_t) override {}
};

void eq_state(ts::Checker& chk, const TweakSync& got, std::span<const uint8_t> want, uint64_t frame) {
  for (size_t o = 0; o < sizeof got; o += 4) {
    char what[32];
    std::snprintf(what, sizeof what, "state +0x%03zx", o);
    chk.eq_u32(ts::at<uint32_t>({(const uint8_t*)&got, sizeof got}, o), ts::at<uint32_t>(want, o), what, frame);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swingkick_replay"};
  std::set<std::string> keep{"tws_update", "tws_motion", "tws_exit"};
  for (const char* n : kInner) keep.insert(n);
  uint64_t total[3] = {}, phases[5] = {};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, keep);
    if (!rec.hook_by_name("sk_animrestart")) {
      std::printf("%s: skipped, recorded without the swing kick replay hooks\n", dir.c_str());
      continue;
    }
    std::map<std::string, std::vector<ts::Call>> all;
    for (const char* n : kInner) all[n] = rec.calls(n);
    uint64_t n[3] = {};
    for (auto& c : rec.calls("tws_update")) {
      RecEngine e(rec, chk, c, all);
      TweakSync s = zt::load<TweakSync>(c.pre_dump("this"));
      e.cur = &s;
      e.baseActor = true;
      Begin(s, e);
      e.finish();
      eq_state(chk, s, c.post_dump("this"), c.frame);
      n[0]++;
    }
    for (auto& c : rec.calls("tws_motion")) {
      RecEngine e(rec, chk, c, all);
      TweakSync s = zt::load<TweakSync>(c.pre_dump("this"));
      const int8_t ph = int8_t(s.phase);
      if (ph >= 0 && ph <= 4) phases[ph]++;
      Vec3 disp = zt::vec(c.pre_dump("disp")), d = zt::vec(c.pre_dump("dir"));
      bool flag = ts::at<uint8_t>(c.pre_dump("flag"), 0) != 0;
      e.cur = &s;
      Step(s, &disp, &d, &flag, ts::at<float>(c.pre_dump("stk"), 0x28), e);
      e.finish();
      eq_state(chk, s, c.post_dump("this"), c.frame);
      zt::eq_vec(chk, disp, zt::vec(c.post_dump("disp")), "displacement", c.frame);
      zt::eq_vec(chk, d, zt::vec(c.post_dump("dir")), "direction", c.frame);
      chk.eq_u32(flag, ts::at<uint8_t>(c.post_dump("flag"), 0) != 0, "flag", c.frame);
      const auto mv = c.post_dump("mv");
      chk.eq_u32(e.moverFlags, ts::at<uint32_t>(mv, 0x77c), "mover flags", c.frame);
      if (e.vySet) chk.eq_f32(e.moverVy, ts::at<float>(mv, 0x718), "mover vertical limit", c.frame);
      n[1]++;
    }
    for (auto& c : rec.calls("tws_exit")) {
      RecEngine e(rec, chk, c, all);
      TweakSync s = zt::load<TweakSync>(c.pre_dump("this"));
      e.cur = &s;
      Exit(s, e);
      e.finish();
      // The anim layer handles +0x28..+0x37 belong to the graph's listeners: the layer restart and the root
      // handle release (a tail call the replay cannot see) rewrite them; the port never touches them.
      std::memcpy(reinterpret_cast<uint8_t*>(&s) + 0x28, c.post_dump("this").data() + 0x28, 0x10);
      eq_state(chk, s, c.post_dump("this"), c.frame);
      n[2]++;
    }
    std::printf("%s: %llu begins, %llu steps, %llu exits\n", dir.c_str(), (unsigned long long)n[0],
                (unsigned long long)n[1], (unsigned long long)n[2]);
    for (int i = 0; i < 3; ++i) total[i] += n[i];
  }
  std::printf("swingkick_replay: %llu begins, %llu steps (phases 0-4: %llu %llu %llu %llu %llu), %llu exits\n",
              (unsigned long long)total[0], (unsigned long long)total[1], (unsigned long long)phases[0],
              (unsigned long long)phases[1], (unsigned long long)phases[2], (unsigned long long)phases[3],
              (unsigned long long)phases[4], (unsigned long long)total[2]);
  return chk.report();
}

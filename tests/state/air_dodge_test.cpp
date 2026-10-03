// Differential test of the HeroStateAirDodge overrides (port/state/air_dodge.cpp) on recordings made with
// harness/hook/specs/testset/air_dodge.spec: the driver's vf25 0x12bfa90 (AirDodgeVf25) and vf39 0x12bf1a0
// (AirDodgeVf39), the processor's vf30 0x12be6f0 (AirDodgeProcRate). Each recorded call runs from its pre dump; the
// displacement vf56 up to its vf60 call, and the exit gates vf27/vf33. The port's calls answer from the recorded
// callees (ad_*, AirDodge code callers only), which must come in the recorded
// order with the recorded arguments. vf25 and vf30 read the HeroDodgeAir entry, so they run only where the
// recording has it (dump "entry"); vf39's HeroStateJumpLocal_LoadEntityConfig is not recorded and is not run, so it
// compares the driver's tail and +0x278 only.
// Usage: state_air_dodge <recordings> <test set>
#include <bit>
#include <cstdio>
#include <cstring>
#include <set>

#include "msm2/state_air_dodge.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct Replay {
  const st::Node& on;
  ts::Checker& chk;
  size_t next = 0;
  bool desync = false;

  Replay(const st::Node& n, ts::Checker& c) : on(n), chk(c) {}
  bool done() {
    if (desync) return false;
    if (next != on.kids.size()) {
      std::fprintf(stderr, "frame %llu: %s has further calls: %s\n", (unsigned long long)on.frame, on.name().c_str(),
                   on.kids[next]->name().c_str());
      chk.eq_u32(0, 1, "call order", on.frame);
      return false;
    }
    return true;
  }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    if (next >= on.kids.size() || on.kids[next]->name() != name) {
      std::fprintf(stderr, "frame %llu: %s expected %s, recording has %s\n", (unsigned long long)on.frame,
                   on.name().c_str(), name, next < on.kids.size() ? on.kids[next]->name().c_str() : "no further call");
      chk.eq_u32(0, 1, "call order", on.frame);
      desync = true;
      return nullptr;
    }
    return on.kids[next++];
  }
  void arg(uint64_t got, uint64_t want, const char* what) { chk.eq_u32(uint32_t(got), uint32_t(want), what, on.frame); }
  float layer0(const char* name) {
    const st::Node* k = kid(name);
    if (!k) return 0.0f;
    arg(k->pre_regs().rdx, 0, "layer");
    return k->post_regs().xmm_f(0);
  }
  float stateTime(const char* name) {
    const st::Node* k = kid(name);
    if (!k) return 0.0f;
    arg(k->pre_regs().rcx, on.pre_regs().rcx, "state time driver");
    return k->post_regs().xmm_f(0);
  }
};

struct Early final : Replay, AirDodgeEarlyCalls {
  using Replay::Replay;
  float TimeInState() override { return stateTime("ad_tis"); }
  float AnimDuration() override { return layer0("ad_ldur"); }
  float AnimTime() override { return layer0("ad_ltime"); }
};

struct Config final : Replay, AirDodgeVf39Calls {
  using Replay::Replay;
  void LoadEntityConfig() override {}
  float ActorValue(uint32_t hash) override {
    const st::Node* k = kid("ad_actval");
    if (!k) return 0.0f;
    arg(k->pre_regs().rdx, hash, "actor value hash");
    arg(k->pre_regs().r8, 0, "actor value default");
    return k->post_regs().xmm_f(0);
  }
};

struct Rate final : Replay, AirDodgeRateCalls {
  using Replay::Replay;
  float AnimTime() override { return layer0("ad_ltime"); }
  float AnimDuration() override { return layer0("ad_ldur"); }
  void SetGraphSpeed(float s) override {
    const st::Node* k = kid("ad_rate");
    if (!k) return;
    chk.eq_u32(std::bit_cast<uint32_t>(s), std::bit_cast<uint32_t>(k->pre_regs().xmm_f(1)), "graph speed", on.frame);
    arg(k->pre_regs().r8, 0, "graph speed layer");
  }
};

struct ExitGate final : Replay, AirDodgeVf33Calls {
  using Replay::Replay;
  float TimeInState() override { return stateTime("ad_tis"); }
  float AnimTime() override { return layer0("ad_ltime"); }
  bool CacheB8Vf678() override {
    const st::Node* k = kid("ad_b8");
    return k && uint8_t(k->post_regs().rax) != 0;
  }
};

// Sessions recorded before the spec's entry dumps lack the label altogether.
bool hasDump(const st::Node& n, int phase, const char* label) {
  for (const auto& d : n.hook->dumps)
    if (d.phase == phase && d.label == label) return true;
  return false;
}
bool hasEntry(const st::Node& n) { return hasDump(n, 0, "entry"); }

void bytes(ts::Checker& chk, const void* got, std::span<const uint8_t> want, size_t off, size_t n, const char* what,
           uint64_t frame) {
  chk.eq_bytes({static_cast<const uint8_t*>(got) + off, n}, want.subspan(off, n), what, frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_air_dodge"};
  const std::set<std::string> keep = {"AirDodgeLocal_vf25", "AirDodgeLocal_vf27", "AirDodgeLocal_vf33",
                                      "AirDodgeLocal_vf39", "AirDodgeLocal_vf56", "AirDodgeLocal_vf60",
                                      "AirDodge_vf30", "ad_ltime", "ad_ldur", "ad_rate", "ad_tis",
                                      "ad_actval", "ad_tip", "ad_b8"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_air_dodge"};
    st::Tree tree(rec, keep);
    int n25 = 0, n27 = 0, n33 = 0, n39 = 0, n56 = 0, n30 = 0, noEntry = 0, noInputs = 0;
    alignas(16) DodgeAirEntry entry;

    for (const st::Node* on : tree.calls("AirDodgeLocal_vf25")) {
      if (!hasEntry(*on)) {
        noEntry++;
        continue;
      }
      std::memcpy(&entry, on->pre_dump("entry").data(), sizeof entry);
      alignas(16) uint8_t drv[0x3d8];
      std::memcpy(drv, on->pre_dump("drv").data(), sizeof drv);
      AirDodgeTail& t = *reinterpret_cast<AirDodgeTail*>(drv + 0x3a0);
      t.data = &entry;
      Early env(*on, chk);
      const bool got = AirDodgeVf25(t, st::load<float>(on->pre_dump("drv"), 0x270), env);
      if (!env.done()) continue;
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "vf25 result", on->frame);
      bytes(chk, drv, on->post_dump("drv"), 0x3a0, 8, "vf25 target", on->frame);
      bytes(chk, drv, on->post_dump("drv"), 0x3b0, 0x3d8 - 0x3b0, "vf25 tail", on->frame);
      n25++;
    }

    for (const st::Node* on : tree.calls("AirDodgeLocal_vf27")) {
      if (!hasEntry(*on) || !hasDump(*on, 0, "mover6dc") || !hasDump(*on, 0, "graphflags") ||
          !hasDump(*on, 1, "regs")) {
        noInputs++;
        continue;
      }
      std::memcpy(&entry, on->pre_dump("entry").data(), sizeof entry);
      AirDodgeTail t = st::load<AirDodgeTail>(on->pre_dump("drv"), 0x3a0);
      t.data = &entry;
      HeroObj50 graph{};
      graph.fa0 = st::load<uint8_t>(on->pre_dump("graphflags"));
      graph.fa8 = st::load<uint8_t>(on->pre_dump("graphflags"), 8);
      const bool got = AirDodgeVf27(t, st::load<float>(on->pre_dump("mover6dc")), graph);
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "vf27 result", on->frame);
      n27++;
    }

    for (const st::Node* on : tree.calls("AirDodgeLocal_vf33")) {
      if (!hasDump(*on, 1, "regs")) {
        noInputs++;
        continue;
      }
      const AirDodgeTail t = st::load<AirDodgeTail>(on->pre_dump("drv"), 0x3a0);
      ExitGate env(*on, chk);
      const bool got = AirDodgeVf33(t, env);
      if (!env.done()) continue;
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "vf33 result", on->frame);
      n33++;
    }

    for (const st::Node* on : tree.calls("AirDodgeLocal_vf39")) {
      alignas(16) uint8_t drv[0x3d8];
      std::memcpy(drv, on->pre_dump("drv").data(), sizeof drv);
      AirDodgeTail& t = *reinterpret_cast<AirDodgeTail*>(drv + 0x3a0);
      float f278 = st::load<float>(on->pre_dump("drv"), 0x278);
      Config env(*on, chk);
      AirDodgeVf39(t, drv[0x360], f278, env);
      if (!env.done()) continue;
      std::memcpy(drv + 0x278, &f278, sizeof f278);
      bytes(chk, drv, on->post_dump("drv"), 0x278, 4, "vf39 +0x278", on->frame);
      bytes(chk, drv, on->post_dump("drv"), 0x3a0, 0x3d8 - 0x3a0, "vf39 tail", on->frame);
      n39++;
    }

    for (const st::Node* on : tree.calls("AirDodgeLocal_vf56")) {
      if (!hasEntry(*on) || !hasDump(*on, 0, "dir") || !hasDump(*on, 0, "stk")) {
        noInputs++;
        continue;
      }
      std::memcpy(&entry, on->pre_dump("entry").data(), sizeof entry);
      alignas(16) uint8_t drv[0x3d8];
      std::memcpy(drv, on->pre_dump("drv").data(), sizeof drv);
      AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(drv);
      AirDodgeTail& t = *reinterpret_cast<AirDodgeTail*>(drv + 0x3a0);
      t.data = &entry;
      Replay env(*on, chk);
      const st::Node* phase = env.kid("ad_tip");
      if (!phase) continue;
      env.arg(phase->pre_regs().rcx, on->pre_regs().rcx, "phase time driver");
      env.arg(phase->pre_regs().rdx, 0, "phase time phase");
      // 0x12bf7ee reads original rsp+0x40; vf60 sees the displacement and driver after this computation.
      const Vec3 got = AirDodgeDisplacement(d, t, st::load<Vec3>(on->pre_dump("dir")),
                                            st::load<float>(on->pre_dump("stk"), 0x40), phase->post_regs().xmm_f(0));
      const st::Node* gravity = env.kid("AirDodgeLocal_vf60");
      if (!gravity || !env.done()) continue;
      env.arg(gravity->pre_regs().rcx, on->pre_regs().rcx, "vf60 driver");
      t.data = st::load<const DodgeAirEntry*>(on->pre_dump("drv"), 0x3a8);
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, gravity->pre_dump("fin"),
                   "vf56 displacement before gravity", on->frame);
      chk.eq_bytes({drv, sizeof drv}, gravity->pre_dump("drv"), "vf56 driver before gravity", on->frame);
      n56++;
    }

    for (const st::Node* on : tree.calls("AirDodge_vf30")) {
      if (!hasEntry(*on)) {
        noEntry++;
        continue;
      }
      std::memcpy(&entry, on->pre_dump("entry").data(), sizeof entry);
      AirDodgeProc p = st::load<AirDodgeProc>(on->pre_dump("proc"));
      p.data = &entry;
      Rate env(*on, chk);
      AirDodgeProcRate(p, env);
      if (!env.done()) continue;
      p.data = st::load<const DodgeAirEntry*>(on->pre_dump("proc"), 0x498);
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p}, on->post_dump("proc"), "vf30 processor", on->frame);
      n30++;
    }

    std::fprintf(stderr, "%s: vf25 %d, vf27 %d, vf33 %d, vf39 %d, vf56 %d, vf30 %d calls; "
                         "%d without entry, %d without added inputs\n",
                 st::session_name(dir).c_str(), n25, n27, n33, n39, n56, n30, noEntry, noInputs);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

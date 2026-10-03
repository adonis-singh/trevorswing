// Recorded IdleLocal vf12/vf20/vf21/vf22/vf23 against the port: nested calls are answered in recorded order,
// TM arguments, clip-clock reads, return and all 0x180 driver bytes checked. idle.spec + ground_move.spec.
// Usage: state_idle_driver <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <set>

#include "msm2/state_idle.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct Replay final : IdleDriverEnv {
  const st::Node& on;
  ts::Checker& chk;
  IdleDriver& driver;
  uint64_t vtable;
  size_t next = 0;
  bool desync = false;
  bool haveProcessor = false;

  Replay(const st::Node& n, ts::Checker& c, IdleDriver& d, uint64_t imageBase)
      : on(n), chk(c), driver(d), vtable(st::load<uint64_t>({d.base, sizeof d.base}) - imageBase) {}
  void fail(const char* what) {
    if (desync) return;
    chk.eq_u32(0, 1, what, on.frame);
    desync = true;
  }
  std::optional<std::span<const uint8_t>> input(const char* label) {
    for (const auto& def : on.hook->dumps)
      if (def.phase == 0 && def.label == label) {
        const auto d = on.dump(0, label);
        if (d) return d;
        break;
      }
    if (!desync && chk.failed < 20)
      std::fprintf(stderr, "%s frame %llu: no readable %s dump\n", on.name().c_str(),
                   (unsigned long long)on.frame, label);
    fail("missing input dump");
    return std::nullopt;
  }
  void skipProc() {
    while (next < on.kids.size() && on.kids[next]->name() == "idle_proc") ++next;
  }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    skipProc();
    if (next == on.kids.size() || on.kids[next]->name() != name) {
      if (chk.failed < 20)
        std::fprintf(stderr, "%s frame %llu: expected %s, recorded %s\n", on.name().c_str(),
                     (unsigned long long)on.frame, name,
                     next < on.kids.size() ? on.kids[next]->name().c_str() : "no further call");
      fail("callee order");
      return nullptr;
    }
    return on.kids[next++];
  }
  bool done() {
    skipProc();
    if (!desync && next != on.kids.size()) fail("further recorded callees");
    return !desync;
  }
  IdleProc processor(bool required) {
    for (const st::Node* n : on.kids)
      if (n->name() == "idle_proc") {
        haveProcessor = true;
        return st::load<IdleProc>(n->post_dump("proc"));
      }
    if (required) fail("processor dump");
    return {};
  }
  static bool al(const st::Node* n) { return n && uint8_t(n->post_regs().rax); }
  void arg(uint64_t got, uint64_t want, const char* what) { chk.eq_u32(uint32_t(got), uint32_t(want), what, on.frame); }
  void byte(uint64_t got, uint8_t want, const char* what) { arg(uint8_t(got), want, what); }
  void farg(float got, float want, const char* what) { chk.eq_f32(got, want, what, on.frame); }
  template <class T>
  void value(const T& got, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, want.first(sizeof got), what, on.frame);
  }

  bool Tm(uint32_t vf) override {
    char name[32];
    std::snprintf(name, sizeof name, "idle_tm%x", vf);
    const st::Node* n = kid(name);
    if (!n) return false;
    const ts::Regs& r = n->pre_regs();
    switch (vf) {
      case 0xb0:
        value(Vec3{0, 0, 0}, n->pre_dump("v"), "fall velocity");
        arg(r.r8, 0, "fall force"), arg(r.r9, 0, "fall request");
        break;
      case 0x3b0:
        arg(r.rdx, 0, "swing arg 2"), arg(r.r8, 0xffffffff, "swing anim");
        farg(r.xmm_f(3), 1.0f, "swing scale");
        break;
      case 0x490: {
        byte(r.rdx, 1, "wings arg 2"), arg(r.r8, 0, "wings arg 3"), arg(r.r9, 0, "wings arg 4");
        const auto a = n->pre_dump("args");
        byte(st::load<uint64_t>(a), 1, "wings arg 5");
        byte(st::load<uint64_t>(a, 8), 0, "wings arg 6");
        byte(st::load<uint64_t>(a, 16), 0, "wings arg 7");
        break;
      }
      case 0xf8: case 0x6b8: arg(r.rdx, 0, "tm arg 2"); break;
      case 0x688:
        arg(r.rdx, 0, "tm arg 2"), arg(r.r8, 0, "tm arg 3"), arg(r.r9, 0, "tm arg 4");
        break;
      case 0x3e0:
        arg(r.rdx, 2, "zip mode"), arg(r.r8, 0, "zip arg 3"), arg(r.r9, 0, "zip arg 4");
        break;
      case 0x170: farg(r.xmm_f(1), 0.2f, "melee window"); break;
      case 0x260: arg(r.rdx, 0, "tm arg 2"), arg(r.r8, 1, "tm arg 3"); break;
      case 0x2a8:
        byte(r.rdx, 3, "jump type"), arg(r.r8, 0x22, "jump flags"), arg(r.r9, 0, "jump direction");
        arg(st::load<uint64_t>(n->pre_dump("args")), 0, "jump data");
        farg(st::load<float>(n->pre_dump("args"), 8), 0.2f, "jump window");
        break;
      case 0xc8:
        farg(r.xmm_f(1), 0.2f, "roll window"), arg(r.r8, 0, "roll arg 3"), arg(r.r9, 0, "roll flags");
        break;
      case 0x2a0: arg(r.rdx, 0x1622dd14, "aim anim"); break;
      case 0x298: arg(r.rdx, 0x1622dd14, "aim anim"), arg(r.r8, 0, "aim arg 3"); break;
    }
    return al(n);
  }
  bool Tm113b030() override { return al(kid("idle_tmb030")); }
  bool Tm113b8b0() override {
    const st::Node* n = kid("idle_tmb8b0");
    if (n) arg(n->pre_regs().rdx, 0, "b8b0 arg");
    return al(n);
  }
  bool Tm113b4e0() override {
    const st::Node* n = kid("idle_tmb4e0");
    if (n) arg(n->pre_regs().rdx, 0, "b4e0 arg");
    return al(n);
  }
  bool TmRun(uint32_t mode) override {
    const st::Node* n = kid("idle_tm70");
    if (n) {
      const auto& r = n->pre_regs();
      arg(r.rdx, mode, "run mode"), arg(r.r8, 0, "run force"), arg(r.r9, 0, "run arg 4");
      const auto a = n->pre_dump("args");
      byte(st::load<uint64_t>(a), 0, "run arg 5");
      arg(st::load<uint32_t>(a, 8), 0xccf0abb4, "run start anim");
      arg(st::load<uint32_t>(a, 16), 0xbc424c14, "run clip2a8");
      arg(st::load<uint32_t>(a, 24), 0x6c5e4010, "run turn anim");
      farg(st::load<float>(a, 32), 0.0f, "run timer");
      byte(st::load<uint64_t>(a, 40), 0, "run arg 10");
      arg(st::load<uint32_t>(a, 48), 0, "run gait");
      // The present spec ends at arg 11; arg 12 is covered by the exe oracle.
    }
    return al(n);
  }
  bool TmRunFacing(const Vec3* facing) override {
    const st::Node* n = kid("idle_tm88");
    if (n) {
      arg(n->pre_regs().rdx, 0, "blocked-stop arg");
      arg(bool(n->pre_regs().r8), bool(facing), "blocked-stop facing present");
      if (facing) value(*facing, n->pre_dump("f"), "blocked-stop facing");
    }
    return al(n);
  }
  bool TmIdle(uint32_t anim) override {
    const st::Node* n = kid("idle_tm68");
    if (n) {
      const auto& r = n->pre_regs();
      byte(r.rdx, 1, "idle force"), arg(r.r8, 0, "idle arg 3"), arg(r.r9, 0, "idle arg 4");
      const auto a = n->pre_dump("args");
      byte(st::load<uint64_t>(a), 1, "idle anim flag");
      arg(st::load<uint32_t>(a, 8), anim, "idle anim");
      arg(st::load<uint64_t>(a, 16), 0, "idle direction");
      farg(st::load<float>(a, 24), 1.0f, "idle speed scale");
      byte(st::load<uint64_t>(a, 32), 0, "idle arg 9");
      byte(st::load<uint64_t>(a, 40), 1, "idle arg 10");
      byte(st::load<uint64_t>(a, 48), 0, "idle arg 11");
      byte(st::load<uint64_t>(a, 56), 0, "idle arg 12");
      farg(st::load<float>(a, 64), 0.0f, "idle ease");
    }
    return al(n);
  }
  bool TmStrafeStand(bool alerted) override {
    const st::Node* n = kid("idle_tm6f0");
    if (n) {
      const auto q = n->pre_dump("q");
      arg(q[0], 1, "strafe mode"), arg(q[0x10], alerted, "strafe alert");
      for (size_t i : {1u, 4u, 5u, 6u, 7u, 8u, 9u, 12u, 13u, 14u, 15u, 17u, 18u, 19u, 20u, 21u})
        arg(q[i], 0, "strafe data");
    }
    return al(n);
  }
  bool Alerted() override {
    const auto a = input("alert");
    return a && st::load<int32_t>(*a) != 0;
  }
  int32_t CombatStance() override {
    const auto a = input("stance");
    return a ? st::load<int32_t>(*a) : 0;
  }
  bool HoldButton() override {
    const auto a = input("hold");
    return a && (st::load<uint32_t>(*a) >> 1 & 1);
  }
  uint32_t GraphTag(uint32_t hash) override {
    if (on.name() == "idle_didle" && !haveProcessor) fail("processor dump");
    const st::Node* n = kid("idle_gtag");
    if (n) arg(n->pre_regs().rdx, hash, "graph tag");
    return n ? uint32_t(n->post_regs().rax) : 0;
  }
  float ProcTimeInPhase() override {
    const st::Node* n = kid("gm_timephase");
    if (n) arg(n->pre_regs().rdx, 0, "clip layer");
    return n ? n->post_regs().xmm_f(0) : 0.0f;
  }
  bool virtualCall(const char* name) {
    const st::Node* n = kid(name);
    if (n) {
      arg(n->pre_regs().rcx, on.pre_regs().rcx, "virtual receiver");
      for (const auto& def : n->hook->dumps)
        if (def.phase == 1 && (def.label == "drv" || def.label == "obj")) {
          const auto bytes = n->post_dump(def.label);
          std::memcpy(&driver, bytes.data(), sizeof driver);
          break;
        }
    }
    return al(n);
  }
  // The recorded object's vtable selects overrides (RVA/slot pairs from the exe's .rdata).
  bool Vf20() override { return virtualCall(vtable == 0x545ddf8 ? "idle_dground_override" : "idle_dground"); }
  bool Vf21() override { return virtualCall(vtable == 0x545ddf8 ? "idle_dmove_override" : "idle_dmove"); }
  bool Vf22() override { return virtualCall(vtable == 0x545f1c8 ? "idle_didle_override" : "idle_didle"); }
  bool Vf23() override { return virtualCall(vtable == 0x544a588 ? "jli_dvf23" : "idle_dstrafe"); }

  // These functions are not reached by the five recorded transition overrides.
#define UNUSED_VOID(name, args) void name args override { fail(#name); }
#define UNUSED_VALUE(type, name, args, zero) type name args override { fail(#name); return zero; }
  UNUSED_VOID(InitDriver, ())
  UNUSED_VALUE(uint64_t, MessageType, (uint32_t), 0)
  UNUSED_VOID(Subscribe, (uint32_t, uint32_t))
  UNUSED_VOID(BaseOnEnter, ())
  UNUSED_VOID(BaseOnExit, ())
  UNUSED_VOID(Combat870, (int32_t))
  UNUSED_VOID(GraphHold, (bool))
  UNUSED_VALUE(uint8_t*, LookFlags, (), nullptr)
  UNUSED_VOID(LookRefreshTarget, ())
  UNUSED_VALUE(uint32_t, GlobalTag, (int32_t), 0)
  UNUSED_VOID(Component54Release, ())
  UNUSED_VALUE(Vec3, GraphRoot, (), Vec3{})
  UNUSED_VALUE(Vec3, ActorScale, (), Vec3{})
  UNUSED_VALUE(Vec3, MoverVelocity, (), Vec3{})
  UNUSED_VALUE(bool, DropEdge, (), false)
  UNUSED_VALUE(bool, GraphFacing, (const Vec3&, Vec3*), false)
  UNUSED_VOID(MessageSet, (uint32_t, const void*, uint32_t))
  UNUSED_VOID(MessageBegin, (uint64_t))
  UNUSED_VOID(SendMessageA, ())
  UNUSED_VOID(Vf19, (float))
  UNUSED_VALUE(bool, Has1a0, (), false)
  UNUSED_VALUE(bool, TmCharging, (), false)
  UNUSED_VOID(Toggle1a0, (bool))
  UNUSED_VALUE(bool, HasTracker, (), false)
  UNUSED_VALUE(float, TrackerCharge, (), 0.0f)
  UNUSED_VALUE(float, CameraStickX, (), 0.0f)
  UNUSED_VALUE(float, CameraStickY, (), 0.0f)
  UNUSED_VOID(LookUpdate, ())
  UNUSED_VALUE(float, LookYaw, (), 0.0f)
  UNUSED_VALUE(float, LookPitch, (), 0.0f)
  UNUSED_VALUE(float, TimeInState, (), 0.0f)
  UNUSED_VOID(GraphUpdate, ())
  UNUSED_VALUE(Quat, MoverTurn, (), Quat{})
  UNUSED_VALUE(float, TimeSinceMessage, (), 0.0f)
  UNUSED_VALUE(Vec3, MoverFacing, (), Vec3{})
  UNUSED_VALUE(const Mat4*, ActorMatrix, (), nullptr)
  UNUSED_VOID(UpdateDirection, (const Vec3&))
  UNUSED_VOID(UpdateTime, ())
  UNUSED_VOID(SendUpdate, ())
#undef UNUSED_VALUE
#undef UNUSED_VOID
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_idle_driver"};
  const std::set<std::string> names = {"idle_dcheck", "idle_dground", "idle_dmove", "idle_didle", "idle_dstrafe"};
  std::set<std::string> keep = names;
  for (const char* name : {"idle_proc", "idle_tmb030", "idle_tmb8b0", "idle_tmb4e0", "idle_gtag", "gm_timephase",
                          "jli_dvf23", "idle_dground_override", "idle_dmove_override", "idle_didle_override"})
    keep.insert(name);
  for (uint32_t vf : {0xb0, 0x3b0, 0x490, 0x728, 0x78, 0x1c0, 0xf8, 0x1f8, 0x688, 0x98, 0x270,
                     0x3e0, 0x6b0, 0x740, 0x170, 0x260, 0x4b0, 0x2a8, 0xc8, 0x720, 0x2a0, 0x298,
                     0x250, 0x6b8, 0x640, 0x68, 0x70, 0x88, 0x6f0}) {
    char name[32];
    std::snprintf(name, sizeof name, "idle_tm%x", vf);
    keep.insert(name);
  }
  for (const auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, keep);
    st::Tree tree(rec);
    ts::Checker chk{"state_idle_driver"};
    for (const auto& name : names) {
      const auto& calls = tree.calls(name);
      for (const st::Node* n : calls) {
        IdleDriver d{};
        if (name != "idle_dstrafe") d = st::load<IdleDriver>(n->pre_dump("drv"));
        Replay env(*n, chk, d, rec.image_base);
        bool got;
        if (name == "idle_dcheck") got = IdleDriverCheck(env);
        else if (name == "idle_dground") got = IdleDriverTransitions(env);
        else if (name == "idle_dmove") got = IdleDriverRunExit(d, env.processor(true), env);
        else if (name == "idle_didle") got = IdleDriverStance(d, env.processor(false), env);
        else got = IdleDriverStrafeStand(env);
        if (!env.done()) continue;
        chk.eq_u32(got, uint8_t(n->post_regs().rax), "result", n->frame);
        if (name != "idle_dstrafe")
          chk.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, n->post_dump("drv"), "driver", n->frame);
      }
      std::fprintf(stderr, "%s: %s %zu calls\n", st::session_name(dir).c_str(), name.c_str(), calls.size());
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

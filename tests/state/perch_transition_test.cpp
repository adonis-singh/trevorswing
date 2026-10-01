// Differential test of HTM vf218 0x112e110, the air states' perch enter (perch.spec pc_tm6d0). Every recorded call
// is replayed from its TM fields; the hooked callees (the selected record 0x11486e0, the button, the LedgePath
// component lookups, 0xba4520 and the state request) answer from the recording and must be called in the same order
// with the same arguments. The decision and the request data must match. Also TransitionBeamIdle 0x112e540
// (pc_tm6d8), the BeamIdle request of PerchEnter and the moves, and PerchEnterLocal::CheckTransitions 0x134e2e0
// (pc_pel_check) with its jump 0x134e780.
#include <cstdio>
#include <cstring>

#include "msm2/state_beam.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr uint32_t kLedgePathComp = 0xae9d900, kPerchComp = 0xb1f8b70;

struct RecordedEnv final : TransitionPerchEnv {
  const st::Node& c;
  ts::Checker& chk;
  uint64_t img;
  size_t cur = 0;
  bool desync = false;
  launch::PerchRecord rec{};
  int nRecord = 0, nRequest = 0;

  RecordedEnv(const st::Node& c, ts::Checker& chk, uint64_t img) : c(c), chk(chk), img(img) {}

  bool done() const { return !desync && cur == c.kids.size(); }
  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* peek() const { return desync || cur >= c.kids.size() ? nullptr : c.kids[cur]; }
  const st::Node* take(const std::string& name) {
    if (desync) return nullptr;
    if (cur >= c.kids.size()) {
      fail("port calls " + name + ", recording has no more calls");
      return nullptr;
    }
    const st::Node* k = c.kids[cur];
    if (k->name() != name) {
      fail("port calls " + name + ", recording calls " + k->name());
      return nullptr;
    }
    cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32(uint32_t(got ^ want) | uint32_t((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  void argf(const st::Node* k, int xmm, float want, const char* what) {
    chk.eq_u32(k->pre_regs().xmm_u(xmm), U(want), (k->name() + " " + what).c_str(), c.frame);
  }
  uint64_t resolve(uint64_t handle) {
    const st::Node* k = take("pc_resolve");
    if (!k) return 0;
    arg(k, st::load<uint64_t>(k->pre_dump("h")), handle, "handle");
    return k->post_regs().rax;
  }
  uint64_t component(uint64_t e) {
    const st::Node* k = peek();
    if (k && k->name() == "pc_comp2") {
      take("pc_comp2");
      arg(k, k->pre_regs().rcx, e + 0x58, "entity");
    } else if ((k = take("pc_comp"))) {
      arg(k, k->pre_regs().rcx, e + 0x80, "entity");
    }
    if (!k) return 0;
    arg(k, k->pre_regs().rdx, img + kLedgePathComp, "class");
    return k->post_regs().rax;
  }

  const launch::PerchRecord* Selected() override {
    const st::Node* k = take("pc_gather");
    if (!k) return nullptr;
    arg(k, k->pre_regs().rdx, 0, "count out");
    if (!k->post_regs().rax) return nullptr;
    const auto d = k->post_dump("rec");
    rec = {};
    std::memcpy(&rec, d.data(), 0xc0);
    nRecord++;
    return &rec;
  }
  bool Pressed() override {
    const st::Node* k = take("pc_button");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xffffffff, 0x10e38fe, "action");
    argf(k, 2, 0.2f, "window");
    arg(k, k->pre_regs().r9 & 0xff, 0, "r9");
    return (k->post_regs().rax & 0xff) != 0;
  }
  bool HasPathComponent(uint64_t handle) override { return component(resolve(handle)) != 0; }
  bool PathT(uint64_t handle, float t, float* out) override {
    const uint64_t e = resolve(handle);
    const uint64_t comp = e ? component(e) : 0;
    if (!comp) return false;
    const st::Node* k = take("pc_remap");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, comp, "component");
    argf(k, 1, t, "t");
    *out = k->post_regs().xmm_f(0);
    return true;
  }
  bool Request(uint32_t classInfo, const LedgeRequestHead& d) override {
    const st::Node* k = take("pc_req");
    if (!k) return false;
    arg(k, k->pre_regs().rdx, img + classInfo, "class");
    // TransitionData_InitBase leaves +0x1d..+0x20 unwritten; so do the ctors past their last field.
    const uint8_t* want = k->pre_dump("data").data();
    const size_t end = d.size == 0x50 ? 0x4e : d.size == 0x54 ? 0x51 : d.size;
    const uint8_t* got = (const uint8_t*)&d;
    chk.eq_bytes({got, 0x1d}, {want, 0x1d}, "request data +0x00", c.frame);
    chk.eq_bytes({got + 0x21, end - 0x21}, {want + 0x21, end - 0x21}, "request data +0x21", c.frame);
    nRequest++;
    return (k->post_regs().rax & 0xff) != 0;
  }
};

// TransitionBeamIdle 0x112e540 (pc_tm6d8): the perch component, the entity handle, the graph float, the request.
struct RecordedBeamIdleEnv final : TransitionBeamIdleEnv {
  RecordedEnv& r;
  explicit RecordedBeamIdleEnv(RecordedEnv& r) : r(r) {}
  bool PerchMode(uint64_t entity, uint8_t* mode) override {
    const st::Node* k = r.peek();
    if (k && k->name() == "pc_comp2") {
      r.take("pc_comp2");
      r.arg(k, k->pre_regs().rcx, entity + 0x58, "entity");
    } else if ((k = r.take("pc_comp"))) {
      r.arg(k, k->pre_regs().rcx, entity + 0x80, "entity");
    }
    if (!k) return false;
    r.arg(k, k->pre_regs().rdx, r.img + kPerchComp, "class");
    if (!k->post_regs().rax) return false;
    *mode = k->post_dump("comp")[0x87];
    return true;
  }
  uint64_t EntityHandle(uint64_t entity) override {
    const st::Node* k = r.take("pc_handle");
    if (!k) return 0;
    r.arg(k, k->pre_regs().rdx, entity, "entity");
    return st::load<uint64_t>(k->post_dump("out"));
  }
  float GraphFloat() override {
    const st::Node* k = r.take("pc_getvar");
    if (!k) return 0.0f;
    r.arg(k, k->pre_regs().r8 & 0xffffffff, 0x67421fec, "key");
    r.arg(k, k->pre_regs().r9 & 0xff, 1, "r9");
    return st::load<float>(k->post_dump("v"));
  }
  bool Request(uint32_t classInfo, const LedgeRequestHead& d) override { return r.Request(classInfo, d); }
};

// PerchEnterLocal::CheckTransitions 0x134e2e0 (pc_pel_check) and its jump 0x134e780.
struct RecordedPerchEnterEnv final : PerchEnterCheckEnv {
  RecordedEnv& r;
  uint64_t locAddr, tmAddr, refAddr;
  int nJump = 0, nBeamIdle = 0;
  RecordedPerchEnterEnv(RecordedEnv& r, const PerchEnterLocal& L) : r(r), locAddr(r.c.dump_addr(0, "loc")) {
    tmAddr = st::load<uint64_t>(r.c.pre_dump("loc"), 0x110);
    refAddr = L.b.ref;
  }
  const st::Node* call(const char* name, uint64_t self) {
    const st::Node* k = r.take(name);
    if (k) r.arg(k, k->pre_regs().rcx, self, "this");
    return k;
  }
  static bool al(const st::Node* k) { return k && (k->post_regs().rax & 0xff) != 0; }
  uint64_t Processor() override {
    const st::Node* k = call("pc_proc", locAddr);
    return k ? k->post_regs().rax : 0;
  }
  bool PhaseDone() override {
    const st::Node* k = call("pc_phase", locAddr);
    if (k) r.arg(k, k->pre_regs().rdx & 0xffffffff, 0, "phase");
    return al(k);
  }
  bool AtTarget(uint64_t proc) override { return al(call("pc_attarget", proc)); }
  float TimeInPhase() override {
    const st::Node* k = call("pc_tip", locAddr);
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  bool Tm4c0() override {
    const st::Node* k = call("pc_tm4c0", tmAddr);
    if (k) r.arg(k, k->pre_regs().rdx, refAddr, "ref"), r.arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
    return al(k);
  }
  bool Tm3e0() override {
    const st::Node* k = call("pc_tm3e0", tmAddr);
    if (k) {
      r.arg(k, k->pre_regs().rdx & 0xffffffff, 8, "flags");
      r.arg(k, k->pre_regs().r8 & 0xff, 0, "r8");
      r.arg(k, k->pre_regs().r9 & 0xff, 0, "r9");
    }
    return al(k);
  }
  bool Tm2f0() override { return al(call("pc_tm2f0", tmAddr)); }
  float TimeInState() override {
    const st::Node* k = call("pc_tis", locAddr);
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  Vec3 StickDir() override {
    const st::Node* k = call("pc_stick", tmAddr);
    return k ? st::load<Vec3>(k->post_dump("out")) : Vec3{};
  }
  bool JumpGate(float hold) override {
    const st::Node* p = r.peek();
    if (!p || p->name() != "pc_bind") return false;
    const st::Node* b = r.take("pc_bind");
    r.arg(b, st::load<uint32_t>(b->pre_dump("key"), 0x14), 0xd69724b0, "action");
    if (!b->post_regs().rax) return false;
    const st::Node* g = r.take("pc_gate");
    if (!g) return false;
    r.arg(g, g->pre_regs().rdx, b->post_regs().rax, "binding");
    const float gate[5] = {0.0f, hold, 0.0f, 0.2f, 0.2f};
    r.chk.eq_bytes({(const uint8_t*)gate, sizeof gate}, g->pre_dump("gate"), "pc_gate gate", r.c.frame);
    return al(g);
  }
  bool GroundJump(uint8_t type, uint32_t flags, const SwingJumpData* d, float window) override {
    const st::Node* k = call("pc_tm2a8", tmAddr);
    if (!k) return false;
    const ts::Regs& g = k->pre_regs();
    r.arg(k, g.rdx & 0xff, type, "type");
    r.arg(k, g.r8 & 0xffffffff, flags, "flags");
    r.arg(k, g.r9, 0, "dir");
    const auto stk = k->pre_dump("stk");
    r.arg(k, st::load<uint64_t>(stk, 0x28) != 0, d != nullptr, "data present");
    if (d && st::load<uint64_t>(stk, 0x28))
      r.chk.eq_bytes({(const uint8_t*)d, sizeof *d}, k->pre_dump("jd"), "pc_tm2a8 SwingJumpData", r.c.frame);
    r.chk.eq_u32(st::load<uint32_t>(stk, 0x30), U(window), "pc_tm2a8 window", r.c.frame);
    nJump++;
    return al(k);
  }
  bool Jump(float window) override {
    const st::Node* k = call("pc_tm0e0", tmAddr);
    if (k) {
      r.arg(k, k->pre_regs().r8 & 0xff, 0, "r8");
      r.arg(k, k->pre_regs().r9 & 0xff, 1, "r9");
      r.argf(k, 1, window, "window");
    }
    return al(k);
  }
  bool Tm1c0() override { return al(call("pc_tm1c0", tmAddr)); }
  bool Tm1f8() override { return al(call("pc_tm1f8", tmAddr)); }
  bool Tm170(float window) override {
    const st::Node* k = call("pc_tm170", tmAddr);
    if (k) r.argf(k, 1, window, "window");
    return al(k);
  }
  bool Tm260() override {
    const st::Node* k = call("pc_tm260", tmAddr);
    if (k) r.arg(k, k->pre_regs().rdx & 0xff, 0, "rdx"), r.arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
    return al(k);
  }
  uint64_t Resolve(uint64_t handle) override { return r.resolve(handle); }
  bool BeamIdle(uint64_t entity, float t, uint32_t flags, float f40) override {
    const st::Node* k = call("pc_tm6d8", tmAddr);
    if (!k) return false;
    const auto stk = k->pre_dump("stk");
    r.arg(k, k->pre_regs().rdx, entity, "entity");
    r.argf(k, 2, t, "t");
    r.arg(k, k->pre_regs().r9 & 0xffffffff, 0, "anim");
    r.arg(k, st::load<uint32_t>(stk, 0x28), flags, "flags");
    r.chk.eq_u32(st::load<uint32_t>(stk, 0x30), U(f40), "pc_tm6d8 f40", r.c.frame);
    nBeamIdle++;
    return al(k);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_perch_transition"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_perch_transition"};
    std::set<std::string> keep;
    for (auto& [id, h] : rec.hooks)
      if (h.name.rfind("pc_", 0) == 0) keep.insert(h.name);
    st::Tree tree(rec, keep);
    int n = 0, nTrue = 0, nRecord = 0, nRequest = 0;
    for (const st::Node* on : tree.calls("pc_tm6d0")) {
      const auto tmDump = on->pre_dump("tm");
      PerchTmInput tm{st::load<Vec3>(tmDump, 0x10), st::load<Vec3>(tmDump, 0xb4), st::load<uint32_t>(tmDump, 0xc4),
                      st::load<float>(tmDump, 0xd4)};
      const PerchTypeIds ids{st::load<uint32_t>(on->pre_dump("idmove")), st::load<uint32_t>(on->pre_dump("ididle")),
                             st::load<uint32_t>(on->pre_dump("identer"))};
      RecordedEnv env(*on, chk, rec.image_base);
      const bool got = TransitionPerch((on->pre_regs().rdx & 0xff) != 0, tm, ids, env);
      if (!env.desync && !env.done()) env.fail("recording has more calls than the port made");
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "result", on->frame);
      n++;
      nTrue += got;
      nRecord += env.nRecord, nRequest += env.nRequest;
    }
    int nBeam = 0, nBeamTrue = 0;
    for (const st::Node* on : tree.calls("pc_tm6d8")) {
      const ts::Regs& g = on->pre_regs();
      const auto stk = on->pre_dump("stk");
      RecordedEnv env(*on, chk, rec.image_base);
      RecordedBeamIdleEnv benv(env);
      const bool got = TransitionBeamIdle(g.rdx, g.xmm_f(2), uint32_t(g.r9), st::load<uint32_t>(stk, 0x28),
                                          st::load<float>(stk, 0x30), st::load<uint32_t>(on->pre_dump("ididle")), benv);
      if (!env.desync && !env.done()) env.fail("recording has more calls than the port made");
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "0x112e540 result", on->frame);
      nBeam++;
      nBeamTrue += got;
      nRequest += env.nRequest;
    }
    int nEnter = 0, nEnterTrue = 0, nEnterJump = 0, nEnterIdle = 0;
    for (const st::Node* on : tree.calls("pc_pel_check")) {
      const PerchEnterLocal L = st::load<PerchEnterLocal>(on->pre_dump("loc"));
      const ledge::Entry ref = st::load<ledge::Entry>(on->pre_dump("ref"));
      RecordedEnv env(*on, chk, rec.image_base);
      RecordedPerchEnterEnv penv(env, L);
      const bool got = PerchEnterCheckTransitions(L, ref, penv);
      if (!env.desync && !env.done()) env.fail("recording has more calls than the port made");
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "0x134e2e0 result", on->frame);
      chk.eq_bytes({(const uint8_t*)&L, sizeof L}, on->post_dump("loc"), "0x134e2e0 Local out", on->frame);
      nEnter++;
      nEnterTrue += got;
      nEnterJump += penv.nJump, nEnterIdle += penv.nBeamIdle;
    }
    std::fprintf(stderr,
                 "%s: %d calls of vf218 (%d true), %d perch records, %d calls of 0x112e540 (%d true), %d requests, "
                 "%d PerchEnter checks (%d true, %d jump calls, %d BeamIdle hand-offs)\n",
                 st::session_name(dir).c_str(), n, nTrue, nRecord, nBeam, nBeamTrue, nRequest, nEnter, nEnterTrue,
                 nEnterJump, nEnterIdle);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

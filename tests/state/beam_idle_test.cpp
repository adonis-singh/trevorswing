// Differential test of HeroStateBeamIdleLocal::CheckTransitions 0x120a530 (perch.spec pc_bil_check). Every recorded
// call is replayed from its Local and LedgeRef; the hooked callees answer from the recording and must be called in
// the same order with the same arguments. Component lookups whose result 0x120a530 ignores (actor component
// 0xb237840) are dropped. The Local's vf+0xa0 is not hooked: as the last step its result is the recorded one.
// Decision and the Local after the call must match.
#include <cstdio>
#include <cstring>

#include "msm2/state_beam.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr uint32_t kLedgePathComp = 0xae9d900, kPerchComp = 0xb1f12f0, kSideComp = 0xb1f8b70, kIgnoredComp = 0xb237840;

struct RecordedEnv final : BeamIdleCheckEnv {
  const st::Node& c;
  ts::Checker& chk;
  BeamIdleLocal& L;
  const ledge::Entry& ref;
  uint64_t img, locAddr, actorAddr, tmAddr, refAddr, procAddr = 0;
  std::vector<const st::Node*> kids;
  size_t cur = 0;
  bool desync = false;
  BeamIdleProc proc{};
  uint64_t entity = 0;  // the last resolve of the perched handle
  int nJump = 0, nMove = 0, nDir = 0;

  RecordedEnv(const st::Node& c, ts::Checker& chk, BeamIdleLocal& L, const ledge::Entry& ref, uint64_t img)
      : c(c), chk(chk), L(L), ref(ref), img(img) {
    locAddr = c.dump_addr(0, "loc");
    actorAddr = st::load<uint64_t>(c.pre_dump("loc"), 0x10);
    tmAddr = st::load<uint64_t>(c.pre_dump("loc"), 0x110);
    refAddr = L.b.ref;
    for (const st::Node* k : c.kids)
      if (!((k->name() == "pc_comp" || k->name() == "pc_comp2") && k->pre_regs().rdx == img + kIgnoredComp))
        kids.push_back(k);
  }

  bool done() const { return !desync && cur == kids.size(); }
  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* peek() const { return desync || cur >= kids.size() ? nullptr : kids[cur]; }
  const st::Node* take(const std::string& name) {
    if (desync) return nullptr;
    if (cur >= kids.size()) {
      fail("port calls " + name + ", recording has no more calls");
      return nullptr;
    }
    const st::Node* k = kids[cur];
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
  static bool al(const st::Node* k) { return (k->post_regs().rax & 0xff) != 0; }
  // A call on `self` (rcx) with up to three integer arguments under mask (~0: not checked).
  bool call(const char* name, uint64_t self, uint64_t rdx = ~0ull, uint64_t r8 = ~0ull, uint64_t r9 = ~0ull,
            uint64_t mask = 0xff) {
    const st::Node* k = take(name);
    if (!k) return false;
    if (self != ~0ull) arg(k, k->pre_regs().rcx, self, "this");
    if (rdx != ~0ull) arg(k, k->pre_regs().rdx & mask, rdx, "rdx");
    if (r8 != ~0ull) arg(k, k->pre_regs().r8 & mask, r8, "r8");
    if (r9 != ~0ull) arg(k, k->pre_regs().r9 & mask, r9, "r9");
    return al(k);
  }
  bool tm(const char* name, uint64_t rdx = ~0ull, uint64_t r8 = ~0ull, uint64_t r9 = ~0ull, uint64_t mask = 0xff) {
    return call(name, tmAddr, rdx, r8, r9, mask);
  }
  // 0x34d2d20 on a copy of `handle`: the resolved entity, 0 for none.
  uint64_t resolve(uint64_t handle) {
    const st::Node* k = take("pc_resolve");
    if (!k) return 0;
    arg(k, st::load<uint64_t>(k->pre_dump("h")), handle, "handle");
    return k->post_regs().rax;
  }
  // Actor_FindComponent(e+0x80) or 0x29bea20(e+0x58) for class cls: the component, null for none.
  const st::Node* component(uint64_t e, uint32_t cls, uint64_t* addr) {
    const st::Node* k = peek();
    if (k && k->name() == "pc_comp2") {
      take("pc_comp2");
      arg(k, k->pre_regs().rcx, e + 0x58, "entity");
    } else if ((k = take("pc_comp"))) {
      arg(k, k->pre_regs().rcx, e + 0x80, "entity");
    }
    if (!k) return nullptr;
    arg(k, k->pre_regs().rdx, img + cls, "class");
    *addr = k->post_regs().rax;
    return *addr ? k : nullptr;
  }

  bool Ready() override { return call("pc_e000", ~0ull); }
  void Inputs(uint8_t block[0x40], Vec3* stickDir, float* stickMag) override {
    call("pc_bl_v98", locAddr);
    const st::Node* k = peek();
    if (!k || k->name() != "pc_cfg") return fail("0x1203c30 after vf+0x98");
    const auto after = st::load<BeamIdleLocal>(k->pre_dump("loc"));
    std::memcpy(block, after.b.actorBlock, 0x40);
    *stickDir = after.b.stickDir, *stickMag = after.b.stickMag;
  }
  void RefreshSides() override {
    const st::Node* k = take("pc_cfg");
    if (!k) return;
    chk.eq_bytes({(const uint8_t*)&L, sizeof L}, k->pre_dump("loc"), "0x1203c30 Local in", c.frame);
    std::memcpy(&L, k->post_dump("loc").data(), sizeof L);
  }
  bool HasCombat() override { return call("pc_c720", ~0ull); }
  bool CombatMode12() override { return call("pc_c690", ~0ull); }
  float TimeInState() override {
    auto actor = c.pre_dump("actor");
    return msm2::state::TimeInState(st::load<ActorClock>(actor, 0x90), st::load<double>(c.pre_dump("clock")),
                                    st::load<double>(c.pre_dump("loc"), 0xe0));
  }
  bool Tm113b0d0() override { return call("pc_b0d0", tmAddr); }
  bool Tm688() override { return tm("pc_tm688", 0, 0, 0); }
  bool Q115dd50() override { return call("pc_dd50", ~0ull); }
  bool Tm1c0() override { return tm("pc_tm1c0"); }
  bool Tm1f8() override { return tm("pc_tm1f8"); }
  bool Tm4c0() override { return tm("pc_tm4c0", refAddr, 0, ~0ull, ~0ull); }
  bool Tm170(float window) override {
    const st::Node* k = peek();
    bool r = tm("pc_tm170");
    if (k && !desync) argf(k, 1, window, "window");
    return r;
  }
  bool Tm260() override { return tm("pc_tm260", 0, 1); }
  bool Tm278() override {
    const st::Node* k = peek();
    bool r = tm("pc_tm278", ~0ull, 1);
    if (k && !desync) arg(k, k->pre_regs().rdx, refAddr, "ref");
    return r;
  }
  uint8_t ActorF2f7e0() override {
    const st::Node* k = take("pc_f7e0");
    return k ? uint8_t(k->post_regs().rax) : 0;
  }
  const BeamIdleProc& Processor() override {
    const st::Node* k = take("pc_proc");
    if (!k) return proc;
    arg(k, k->pre_regs().rcx, locAddr, "this");
    procAddr = k->post_regs().rax;
    proc = st::load<BeamIdleProc>(k->post_dump("proc"));
    return proc;
  }
  bool Proc1209050() override { return call("pc_9050", procAddr); }
  bool Tm3e0(uint32_t flags) override { return tm("pc_tm3e0", flags, 0, 0, 0xffffffff); }
  bool NextBeam(ledge::Entry* out, float dist, bool along) override {
    const st::Node* k = take("pc_next");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, locAddr, "this");
    argf(k, 2, dist, "dist");
    arg(k, k->pre_regs().r9 & 0xff, along, "along");
    *out = st::load<ledge::Entry>(k->post_dump("out"));
    return al(k);
  }
  bool JumpDir(Vec3* out) override {
    const st::Node* k = take("pc_dir");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, locAddr, "this");
    *out = st::load<Vec3>(k->post_dump("out"));
    Vec3 mine{};
    const bool got = BeamJumpDir(L.b, ref, &mine);
    chk.eq_u32(got, al(k), "0x1203da0 result", c.frame);
    if (al(k) || got) chk.eq_bytes({(const uint8_t*)&mine, 12}, k->post_dump("out"), "0x1203da0 direction", c.frame);
    nDir++;
    return al(k);
  }
  bool PlatformChanged() override {
    if (!c.pre_dump("m744")[0]) return false;
    uint64_t e = resolve(ref.handle);
    const st::Node* a = take("pc_owner");
    if (!a) return false;
    arg(a, a->pre_regs().rcx, e, "entity");
    const st::Node* m = take("pc_entity");
    const st::Node* b = take("pc_owner");
    if (!m || !b) return false;
    arg(b, b->pre_regs().rcx, m->post_regs().rax, "mover entity");
    return a->post_regs().rax != b->post_regs().rax;
  }
  bool PathJumpScale(float t, float* out) override {
    uint64_t e = resolve(ref.handle), comp;
    if (!e || !component(e, kLedgePathComp, &comp)) return false;
    const st::Node* k = take("pc_4780");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, comp, "component");
    argf(k, 1, t, "t");
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
    *out = k->post_regs().xmm_f(0);
    return true;
  }
  bool GroundJump(uint8_t type, uint32_t flags, const Vec3* dir, const SwingJumpData& d, float window) override {
    const st::Node* k = take("pc_tm2a8");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rcx, tmAddr, "tm");
    arg(k, r.rdx & 0xff, type, "type");
    arg(k, r.r8 & 0xffffffff, flags, "flags");
    arg(k, r.r9 != 0, dir != nullptr, "dir present");
    if (dir && r.r9) chk.eq_bytes({(const uint8_t*)dir, 12}, k->pre_dump("dir"), "pc_tm2a8 dir", c.frame);
    chk.eq_bytes({(const uint8_t*)&d, sizeof d}, k->pre_dump("jd"), "pc_tm2a8 SwingJumpData", c.frame);
    chk.eq_u32(st::load<uint32_t>(k->pre_dump("stk"), 0x30), U(window), "pc_tm2a8 window", c.frame);
    nJump++;
    return al(k);
  }
  bool Jump(float window) override {
    const st::Node* k = peek();
    bool r = tm("pc_tm0e0", ~0ull, 0, 1);
    if (k && !desync) argf(k, 1, window, "window");
    return r;
  }
  bool Tm728() override { return tm("pc_tm728"); }
  bool Tm113b9a0(uint32_t clip, bool chargeType) override { return tm("pc_b9a0", clip, chargeType, refAddr, ~0ull); }
  bool Tm650() override { return tm("pc_tm650"); }
  bool PerchTarget() override {
    uint64_t comp = 0;
    component(actorAddr, kPerchComp, &comp);
    return call("pc_1750", comp);
  }
  bool Pressed(uint32_t action, float window) override {
    const st::Node* k = peek();
    bool r = call("pc_button", ~0ull, action, ~0ull, 0, 0xffffffff);
    if (k && !desync) argf(k, 2, window, "window");
    return r;
  }
  bool Tm528() override { return tm("pc_tm528"); }
  bool Q1219210() override { return call("pc_9210", locAddr); }
  bool DropEligible() override {
    uint64_t e = resolve(ref.handle), comp;
    if (!e) return false;
    const st::Node* k = peek();
    if (!k || k->name() != "pc_curvelen") return false;
    take("pc_curvelen");
    if (!(k->post_regs().xmm_f(0) > 1.01f)) return false;
    return component(e, kLedgePathComp, &comp) != nullptr;
  }
  bool Fall() override {
    const st::Node* k = take("pc_tm0b0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, tmAddr, "tm");
    Vec3 v = st::load<Vec3>(k->pre_dump("v"));
    chk.eq_u32(U(v.x) | U(v.y) | U(v.z), 0, "pc_tm0b0 velocity", c.frame);
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
    arg(k, k->pre_regs().r9, 0, "r9");
    return al(k);
  }
  void LockActions() override {}
  BeamWalkConfig Config() override {
    BeamWalkConfig cfg{};
    for (int i = 0; i < 3; i++) {
      const st::Node* k = take("pc_travcfg");
      if (!k) return cfg;
      BeamWalkConfig got = st::load<BeamWalkConfig>(k->post_dump("cfg"), 8);
      if (i) chk.eq_bytes({(const uint8_t*)&cfg, sizeof cfg}, {(const uint8_t*)&got, sizeof got}, "config", c.frame);
      cfg = got;
    }
    return cfg;
  }
  bool F93d70() override {
    const st::Node* k = take("pc_3d70");
    if (!k) return false;
    argf(k, 1, 1.25f, "radius");
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
    return k->post_regs().rax != 0;
  }
  uint64_t perchComp = 0;
  bool HasActorPerch() override { return component(actorAddr, kPerchComp, &perchComp) != nullptr; }
  bool SideInput(const Vec3& stick, float angle) override {
    const st::Node* k = take("pc_16a0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, perchComp, "component");
    arg(k, k->pre_regs().rdx, locAddr + 0x18c, "stick");
    chk.eq_bytes({(const uint8_t*)&stick, 12}, k->pre_dump("in"), "pc_16a0 stick", c.frame);
    argf(k, 2, angle, "angle");
    return al(k);
  }
  bool Move(float angle, uint32_t mode, const ledge::Entry* target, uint32_t hash) override {
    const st::Node* k = take("pc_move");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rcx, locAddr, "this");
    argf(k, 1, angle, "angle");
    arg(k, r.r8 & 0xffffffff, mode, "mode");
    arg(k, r.r9 != 0, target != nullptr, "ref present");
    if (target == &proc.other) arg(k, r.r9, procAddr + 0x118, "ref");
    if (target && r.r9)
      chk.eq_bytes({(const uint8_t*)target, sizeof *target}, k->pre_dump("ref"), "pc_move ref", c.frame);
    chk.eq_u32(st::load<uint32_t>(k->pre_dump("stk"), 0x28), hash, "pc_move hash", c.frame);
    nMove++;
    return al(k);
  }
  bool OtherResolves() override { return resolve(proc.other.handle) != 0; }
  double Dt() override { return st::load<double>(c.pre_dump("clock"), 0x20); }
  bool NoSideExit() override {
    entity = resolve(ref.handle);
    uint64_t comp;
    const st::Node* k = entity ? component(entity, kSideComp, &comp) : nullptr;
    return k && ((st::load<uint32_t>(k->post_dump("comp"), 0x78) >> 8) & 1);
  }
  bool Walkoff(const Vec3& stick, uint32_t type) override {
    const st::Node* k = take("pc_exit");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, locAddr, "this");
    arg(k, k->pre_regs().rdx, locAddr + 0x18c, "stick");
    chk.eq_bytes({(const uint8_t*)&stick, 12}, k->pre_dump("side"), "pc_exit stick", c.frame);
    arg(k, k->pre_regs().r8 & 0xffffffff, type, "type");
    return al(k);
  }
  bool Q12045f0() override { return call("pc_45f0", locAddr, 0, 0, 0); }
  bool Tm340() override { return tm("pc_tm340", entity, ~0ull, ~0ull, ~0ull); }
  bool Tm318() override { return tm("pc_tm318"); }
  bool Q1204be0() override { return call("pc_4be0", locAddr); }
  bool LocalVfa0() override {
    if (cur != kids.size()) fail("vf+0xa0 before the recorded " + kids[cur]->name());
    return (c.post_regs().rax & 0xff) != 0;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_beam_idle"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_beam_idle"};
    std::set<std::string> keep;
    for (auto& [id, h] : rec.hooks)
      if (h.name.rfind("pc_", 0) == 0) keep.insert(h.name);
    st::Tree tree(rec, keep);
    int n = 0, nTrue = 0, nJump = 0, nMove = 0, nDir = 0;
    for (const st::Node* on : tree.calls("pc_bil_check")) {
      BeamIdleLocal L = st::load<BeamIdleLocal>(on->pre_dump("loc"));
      const ledge::Entry ref = st::load<ledge::Entry>(on->pre_dump("ref"));
      RecordedEnv env(*on, chk, L, ref, rec.image_base);
      const bool got = BeamIdleCheckTransitions(L, ref, env);
      if (!env.desync && !env.done()) env.fail("recording has more calls than the port made");
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "result", on->frame);
      chk.eq_bytes({(const uint8_t*)&L, sizeof L}, on->post_dump("loc"), "Local out", on->frame);
      n++;
      nTrue += got;
      nJump += env.nJump, nMove += env.nMove, nDir += env.nDir;
    }
    std::fprintf(stderr, "%s: %d checks of BeamIdle (%d true), %d ground-jump calls, %d jump directions, %d moves\n",
                 st::session_name(dir).c_str(), n, nTrue, nJump, nDir, nMove);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

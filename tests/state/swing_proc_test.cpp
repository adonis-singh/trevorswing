// Differential test of the HeroStateSwing processor's OnEnter 0x1328600 and OnExit 0x1328fd0: every recorded
// call is replayed from the processor pre-state and the mover and globals it writes. Hooked callees answer from
// the recording in call order; callees that write the processor (0x132c020, 0x132c290, 0x132b040) are checked
// against the port's processor before their post-state is applied. The processor (0x2f0 bytes), the mover
// (0x780) and the swing counters 0xb24b63c..0xb24b667 after the call must match.
#include "msm2/state_swing_proc.h"
#include "tree.h"

#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;

namespace {

struct Rec {
  const st::Node& c;
  ts::Checker& chk;
  uint64_t img, procAddr;
  std::span<const uint8_t> cache, actor;
  size_t cur = 0;
  bool desync = false;

  Rec(const st::Node& c, ts::Checker& chk, uint64_t img) : c(c), chk(chk), img(img) {
    procAddr = c.pre_regs().rcx;
    cache = c.pre_dump("cache");
    actor = c.pre_dump("actor");
  }
  uint64_t ptr(size_t off) const { return st::load<uint64_t>(cache, off); }
  uint64_t actorAddr() const { return st::load<uint64_t>(c.pre_dump("proc"), 0x10); }
  uint32_t actorHandle() const {
    return ((st::load<uint16_t>(actor, 8) & 0x7ffu) << 20) | (st::load<uint32_t>(actor, 0xc) & 0xfffffu);
  }
  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  bool peek(const char* name) const { return cur < c.kids.size() && c.kids[cur]->name() == name; }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
    if (!k || k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing"));
      return nullptr;
    }
    cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  void argf(const st::Node* k, int xmm, float want, const char* what) {
    chk.eq_f32(k->pre_regs().xmm_f(xmm), want, (k->name() + " " + what).c_str(), c.frame);
  }
  void finish() {
    if (!desync && cur != c.kids.size()) fail("recording has further calls from " + c.kids[cur]->name());
  }
};

struct EnterEnv final : SwingProcEnterEnv, Rec {
  SwingAnimProc& p;
  const SwingEnterData& d;
  uint64_t dataAddr;
  EnterEnv(const st::Node& c, ts::Checker& chk, uint64_t img, SwingAnimProc& p, const SwingEnterData& d)
      : Rec(c, chk, img), p(p), d(d), dataAddr(c.pre_regs().rdx) {}

  void checkProc(const st::Node* k) {
    chk.eq_bytes({(const uint8_t*)&p, sizeof p}, k->pre_dump("proc"), (k->name() + " processor pre-state").c_str(),
                 c.frame);
  }
  uint32_t AttachHandle(const uint8_t*) override {
    auto k = take("fn_34d2e50");
    if (!k) return 0;
    arg(k, k->pre_regs().rcx, dataAddr + 0x24, "rcx");
    return st::load<uint32_t>(k->post_dump("h"));
  }
  void AttachTransform() override {
    auto k = take("fn_132c020");
    if (!k) return;
    arg(k, k->pre_regs().rcx, procAddr, "rcx");
    checkProc(k);
    std::memcpy(&p.attachXf, k->post_dump("m").data(), 0x40);
  }
  Vec3 MoverVelocity() override {
    auto m = c.pre_dump("mover");
    return state::MoverVelocity(st::load<MoverStandard>(m), true);
  }
  float ArcAngles(const Vec3& a, const Vec3& b, const Vec3& v, float* tilt) override {
    auto k = take("Swing_ArcAngles");
    *tilt = 0.0f;
    if (!k) return 0.0f;
    chk.eq_bytes({(const uint8_t*)&a, 12}, k->pre_dump("a"), "arc input web point", c.frame);
    chk.eq_bytes({(const uint8_t*)&b, 12}, k->pre_dump("b"), "arc input hero position", c.frame);
    chk.eq_bytes({(const uint8_t*)&v, 12}, k->pre_dump("c"), "arc input velocity", c.frame);
    *tilt = st::load<float>(k->post_dump("a5"));
    return st::load<float>(k->post_dump("arc"));
  }
  uint32_t MacroSet(uint32_t bits) override {
    auto k = take("macro_set");
    if (!k) return 0;
    arg(k, k->pre_regs().rcx, ptr(0xa8), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, bits, "edx");
    return st::load<uint32_t>(k->post_dump("f4c"));
  }
  void AnimRestart(uint32_t layer) override {
    auto k = take("anim_restart");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x50), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, layer, "edx");
  }
  void TrackerSwingAnim(int8_t a, int8_t b, bool cc) override {
    auto k = take("zip_trk_329f0");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x250), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, (uint32_t)(int32_t)a, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, (uint32_t)(int32_t)b, "r8d");
    arg(k, k->pre_regs().r9 & 0xff, cc, "r9b");
  }
  void AnimSetVar(uint32_t hash, uint32_t value) override {
    auto k = take("anim_setvari");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x50), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, hash, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, value, "r8d");
  }
  void AnimSwingVars() override {
    auto k = take("anim_swing_vars");
    if (!k) return;
    arg(k, k->pre_regs().rcx, procAddr, "rcx");
    argf(k, 1, 0.0f, "xmm1");
    arg(k, k->pre_regs().r8, ptr(0x50), "r8");
    checkProc(k);
    std::memcpy(&p, k->post_dump("proc").data(), sizeof p);
  }
  void ProcInit() override {
    auto k = take("fn_132b040");
    if (!k) return;
    arg(k, k->pre_regs().rcx, procAddr, "rcx");
    checkProc(k);
    std::memcpy(&p, k->post_dump("proc").data(), sizeof p);
  }
  void ActorF35206b0() override {
    auto k = take("fn_35206b0");
    if (!k) return;
    arg(k, k->pre_regs().rcx, actorAddr(), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, 1, "edx");
  }
  bool AttachComponent() override { return peek("fn_3534390"); }
  void PlatformAttach() override {
    auto k = take("fn_3534390");
    if (!k) return;
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8b");
    arg(k, k->pre_regs().r9 & 0xffffffff, 0, "r9d");
  }
  void PlatformDetach() override {
    auto a = take("fn_3533c80");
    auto b = take("fn_3533cd0");
    if (a && b) arg(b, b->pre_regs().rcx, a->pre_regs().rcx, "rcx");
  }
  void Obj2b0() override {
    auto k = take("fn_418b20");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x2b0), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, 0x98, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0, "r8d");
  }
  void EnterEvent(uint32_t hash) override {
    auto k = take("fn_2a3eea0");
    if (!k) return;
    arg(k, k->pre_regs().rcx, img + 0xbb51c20, "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, hash, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, actorHandle(), "r8d");
  }
  bool AttachEntity() override { return peek("fn_29ba890"); }
  void AttachEvent() override {
    auto k = take("fn_29ba890");
    if (!k) return;
    arg(k, k->pre_regs().rcx, procAddr, "rcx");
    arg(k, k->pre_regs().r8 & 0xffffffff, p.attach, "r8d");
  }
};

struct ExitEnv final : SwingProcExitEnv, Rec {
  SwingAnimProc& p;
  uint64_t next, comp = 0;
  std::span<const uint8_t> ndata;
  ExitEnv(const st::Node& c, ts::Checker& chk, uint64_t img, SwingAnimProc& p)
      : Rec(c, chk, img), p(p), next(c.pre_regs().rdx) {
    if (c.pre_regs().r8) ndata = c.pre_dump("ndata");
  }

  // Actor_FindComponent 0x29bd860 on [actor+0x80] ({key, value} slots, u16 count at +0x88): linear probe from
  // the home slot, stopping at an empty key. The spec dumps the home slot and the next three.
  bool findComponent() {
    uint16_t n = st::load<uint16_t>(actor, 0x88);
    uint64_t key = img + 0xb262790;
    if (n == 0 || ((uint32_t)(key >> 4) & (n - 1u)) * 16 != 0x2790) {
      std::fprintf(stderr, "component 0xb262790 home slot is not +0x2790 (table size %u) at frame %llu\n", n,
                   (unsigned long long)c.frame);
      std::abort();
    }
    auto slots = c.pre_dump("cslot");
    for (uint32_t i = 0; i < 4; i++) {
      uint64_t k = st::load<uint64_t>(slots, i * 16);
      if (k == key) {
        comp = st::load<uint64_t>(slots, i * 16 + 8);
        return true;
      }
      if (k == 0) return false;
    }
    std::fprintf(stderr, "component probe beyond the dumped slots at frame %llu\n", (unsigned long long)c.frame);
    std::abort();
  }
  void ChestOff() override {
    auto k = take("anim_chestoff");
    if (!k) return;
    static constexpr float kIdent[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    arg(k, k->pre_regs().rcx, comp, "rcx");
    arg(k, k->pre_regs().rdx, img + 0xa019980, "rdx");
    chk.eq_bytes({(const uint8_t*)kIdent, 64}, k->pre_dump("m"), "anim_chestoff matrix", c.frame);
    argf(k, 2, 5.0f, "xmm2");
    arg(k, k->pre_regs().r9 & 0xff, 1, "r9b");
  }
  void ChestReset() override {
    if (auto k = take("fn_1461890")) arg(k, k->pre_regs().rcx, comp, "rcx");
  }
  // 0x29ba530: next == target, or target among the next ClassInfo's parents (+0x80, count byte +0xe6).
  bool NextIsJump() override {
    if (!next) return false;
    const uint64_t target = img + 0xb245e90;
    if (next == target) return true;
    auto n = c.pre_dump("next");
    for (uint32_t i = 0; i < st::load<uint8_t>(n, 0xe6); i++)
      if (st::load<uint64_t>(n, 0x80 + 8 * i) == target) return true;
    return false;
  }
  bool NextIsForceReturn() override { return next == img + 0xb257120; }
  uint32_t AnimClip() override {
    auto k = take("fn_28ce180");
    if (!k) return 0;
    arg(k, k->pre_regs().rcx, ptr(0x50), "rcx");
    arg(k, k->pre_regs().r8 & 0xffffffff, st::load<uint32_t>(ndata, 0x2c), "r8d");
    arg(k, k->pre_regs().r9 & 0xffffffff, 0, "r9d");
    return st::load<uint32_t>(k->post_dump("out"));
  }
  bool ClipBlend(uint32_t, float* blend) override {
    if (!peek("fn_3257000")) return false;
    auto k = take("fn_3257000");
    arg(k, k->pre_regs().rcx, actorAddr(), "rcx");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0x430d2232, "r8d");
    *blend = k->post_regs().xmm_f(0);
    return true;
  }
  void AnimClipRelease(uint32_t clip) override {
    auto k = take("fn_28cc150");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x50), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, clip, "edx");
  }
  void ActorF351fc80() override {
    auto k = take("fn_351fc80");
    if (!k) return;
    arg(k, k->pre_regs().rcx, actorAddr(), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, 1, "edx");
  }
  void PlatformF3533ce0() override {
    if (auto k = take("fn_3533ce0")) arg(k, k->pre_regs().rdx & 0xff, 1, "dl");
  }
  void webs(const st::Node* k) { arg(k, k->pre_regs().rcx, ptr(0x2e8), "rcx"); }
  void WebSlot(uint32_t id) override {
    auto k = take("fn_ab5170");
    if (!k) return;
    webs(k);
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0, "r8d");
  }
  void WebSingleHand(uint32_t id) override {
    auto k = take("fn_10ebd00");
    if (!k) return;
    webs(k);
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "edx");
  }
  void WebReleaseAfter(uint32_t* id, float t) override {
    auto k = take("fn_ab2710");
    if (!k) return;
    webs(k);
    arg(k, k->pre_regs().rdx, procAddr + 0x10c, "rdx");
    argf(k, 2, t, "xmm2");
    *id = st::load<uint32_t>(k->post_dump("id"));
  }
  void WebDelayRelease(uint32_t id) override {
    auto k = take("fn_10ebbc0");
    if (!k) return;
    webs(k);
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0, "r8d");
    argf(k, 3, 0.5f, "xmm3");
  }
  void WebRelease(uint32_t* id) override {
    auto k = take("fn_ab25e0");
    if (!k) return;
    webs(k);
    arg(k, k->pre_regs().rdx, procAddr + 0x10c, "rdx");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0, "r8d");
    arg(k, k->pre_regs().r9 & 0xffffffff, 0, "r9d");
    *id = st::load<uint32_t>(k->post_dump("id"));
  }
  void AnimRelease(uint32_t h) override {
    auto k = take("fn_28cae60");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x50), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, h, "edx");
  }
  void MacroClear(uint32_t bits) override {
    auto k = take("macro_clear");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0xa8), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, bits, "edx");
  }
  bool AttachEntity() override { return peek("fn_29ba890"); }
  void AttachEvent() override {
    auto k = take("fn_29ba890");
    if (!k) return;
    arg(k, k->pre_regs().rcx, procAddr, "rcx");
    arg(k, k->pre_regs().r8 & 0xffffffff, p.attach, "r8d");
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_proc"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_proc"};
    st::Tree tree(rec, {"HeroStateSwing_OnEnter", "HeroStateSwing_OnExit", "state_enter", "fn_34d2e50",
                        "fn_132c020", "Swing_ArcAngles", "macro_set", "anim_restart", "zip_trk_329f0",
                        "anim_setvari", "anim_swing_vars", "fn_132b040", "fn_35206b0", "fn_3534390", "fn_3533c80",
                        "fn_3533cd0", "fn_418b20", "fn_2a3eea0", "fn_29ba890", "anim_chestoff", "fn_1461890",
                        "fn_28ce180", "fn_3257000", "fn_28cc150", "fn_351fc80", "fn_3533ce0", "fn_ab5170",
                        "fn_10ebd00", "fn_ab2710", "fn_10ebbc0", "fn_ab25e0", "fn_28cae60", "macro_clear"});
    for (const st::Node* c : tree.calls("HeroStateSwing_OnEnter")) {
      SwingAnimProc p = st::load<SwingAnimProc>(c->pre_dump("proc"));
      const SwingEnterData d = st::load<SwingEnterData>(c->pre_dump("data"));
      std::vector<uint8_t> mover(c->pre_dump("mover").begin(), c->pre_dump("mover").end());
      auto gc = c->pre_dump("gcnt");
      uint32_t counters[11];
      std::memcpy(counters, gc.data(), sizeof counters);
      auto g632 = c->pre_dump("g632");
      std::vector<uint32_t> vars(0x40);
      std::memcpy(vars.data(), c->pre_dump("vtbl").data(), 0x100);
      Mat4 xf;
      auto xd = c->dump(0, "xform");
      if (xd) std::memcpy(&xf, xd->data(), 64);
      SwingProcEnterObjects o{};
      o.actorXf = xd ? &xf : nullptr;
      o.mover = mover.data();
      o.trk730 = st::load<float>(c->pre_dump("trk730"));
      o.g632 = g632[0];
      o.g633 = g632[1];
      o.counters = counters;
      o.animVars = vars.data();
      o.obj2b0 = st::load<uint64_t>(c->pre_dump("cache"), 0x2b0) != 0;
      EnterEnv env(*c, chk, rec.image_base, p, d);
      if (!c->kids.empty() && c->kids[0]->name() == "state_enter") env.cur++;
      SwingProcOnEnter(p, d, o, env);
      env.finish();
      if (env.desync) continue;
      chk.eq_bytes({(const uint8_t*)&p, sizeof p}, c->post_dump("proc"), "OnEnter processor post-state", c->frame);
      chk.eq_bytes(mover, c->post_dump("mover"), "OnEnter mover post-state", c->frame);
      chk.eq_bytes({(const uint8_t*)counters, sizeof counters}, c->post_dump("gcnt"), "OnEnter swing counters",
                   c->frame);
    }
    for (const st::Node* c : tree.calls("HeroStateSwing_OnExit")) {
      SwingAnimProc p = st::load<SwingAnimProc>(c->pre_dump("proc"));
      auto cache = c->pre_dump("cache");
      auto md = c->dump(0, "mover");
      std::vector<uint8_t> mover;
      if (md) mover.assign(md->begin(), md->end());
      ExitEnv env(*c, chk, rec.image_base, p);
      SwingProcExitObjects o{};
      o.mover = mover.empty() ? nullptr : mover.data();
      o.component = env.findComponent();
      o.webs = st::load<uint64_t>(cache, 0x2e8) != 0;
      o.anim = st::load<uint64_t>(cache, 0x50) != 0;
      o.macro = st::load<uint64_t>(cache, 0xa8) != 0;
      const uint8_t n94 = env.ndata.empty() ? 0 : st::load<uint8_t>(env.ndata, 0x94);
      SwingProcOnExit(p, n94, o, env);
      env.finish();
      if (env.desync) continue;
      chk.eq_bytes({(const uint8_t*)&p, sizeof p}, c->post_dump("proc"), "OnExit processor post-state", c->frame);
      if (md) chk.eq_bytes(mover, c->post_dump("mover"), "OnExit mover post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

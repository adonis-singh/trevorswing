// Differential test of the HTM input update 0x113d250 (port/state/tm_input.cpp): every recorded call is replayed
// from the TM before it (0xbc0 bytes), with its callees answered in recorded order (arguments checked, writes
// through TM pointers applied from their post dumps), and the TM must end bit-identical.
#include "kids.h"
#include "msm2/tm_input.h"

using namespace msm2;
using namespace msm2::state;

namespace {

const std::set<std::string> kCallees = {"ti_iq",   "ti_swd",     "ti_track", "ti_lock",   "ti_cam",
                                        "ww_btnheld", "ww_setting", "ww_button", "ti_gate", "ww_intest",
                                        "ti_busy", "ti_mode",    "ti_f27cc0", "ti_enable", "fd_1056b90"};

struct Env final : TmInputEnv {
  const st::Node& c;
  uint64_t img;
  ab::Kids k;
  int locks = 0;
  Env(const st::Node& c, uint64_t img, ts::Checker& chk) : c(c), img(img), k(c, kCallees, chk) {}

  const st::Node* take(const char* name) {
    auto* n = k.take(name);
    if (!n) throw 0;
    return n;
  }
  float StickMagnitude() override {
    auto* n = take("ti_iq");
    k.u32(n, 0x4453c00, (uint32_t)n->pre_regs().r8, "hash x");
    k.u32(n, 0x73420c96, (uint32_t)n->pre_regs().r9, "hash y");
    return n->post_regs().xmm_f(0);
  }
  Vec3 Up() override { return st::load<Vec3>(c.pre_dump("up")); }
  Vec3 StickWorldDir(const Vec3& up, float* mag, float* ang) override {
    auto* n = take("ti_swd");
    auto stk = n->pre_dump("stk");
    k.u32(n, 1, st::load<uint8_t>(stk, 0x28), "realign");
    k.f32(n, 0.02f, st::load<float>(stk, 0x30), "window");
    k.f32(n, 0.12f, st::load<float>(stk, 0x38), "deadzone");
    k.v3(n, up, n->pre_dump("up"), "up");
    k.u32(n, 0x4453c00, st::load<uint32_t>(stk, 0x48), "hash x");
    k.u32(n, 0x73420c96, st::load<uint32_t>(stk, 0x50), "hash y");
    k.u32(n, 0, st::load<uint8_t>(stk, 0x58), "noOverride");
    k.u32(n, 1, st::load<uint8_t>(stk, 0x60), "snap");
    k.u32(n, 0, st::load<uint32_t>(stk, 0x68), "halve");
    k.u32(n, mag != nullptr, n->pre_regs().r8 != 0, "mag pointer");
    k.u32(n, ang != nullptr, n->pre_regs().r9 != 0, "ang pointer");
    if (mag) *mag = st::load<float>(n->post_dump("mag"));
    if (ang) *ang = st::load<float>(n->post_dump("ang"));
    return st::load<Vec3>(n->post_dump("out"));
  }
  bool InputEnabled() override { return st::load<uint8_t>(c.pre_dump("inen")) != 0; }
  void Track(const Vec3& pos, Vec3* dir, float* mag, const Vec3& up, float* f7e0) override {
    auto* n = take("ti_track");
    auto stk = n->pre_dump("stk");
    auto tm = c.pre_dump("tm");
    k.v3(n, pos, tm.subspan(0x710), "pos");
    k.v3(n, *dir, n->pre_dump("dir"), "dir in");
    k.f32(n, *mag, st::load<float>(n->pre_dump("mag")), "mag in");
    k.f32(n, *f7e0, st::load<float>(n->pre_dump("f7e0")), "f7e0 in");
    k.u32(n, 0, st::load<uint8_t>(stk, 0x28), "a5");
    k.f32(n, 0.7f, st::load<float>(stk, 0x30), "a6");
    (void)up;
    *dir = st::load<Vec3>(n->post_dump("dir"));
    *mag = st::load<float>(n->post_dump("mag"));
    *f7e0 = st::load<float>(n->post_dump("f7e0"));
  }
  uint32_t MacroFlags() override { return st::load<uint32_t>(c.pre_dump("macro"), 0x4c); }
  bool MacroF82() override { return st::load<uint8_t>(c.pre_dump("macro"), 0x82) != 0; }
  void LockMask(uint32_t out[4]) override {
    auto* n = take("ti_lock");
    k.u32(n, 4, (uint32_t)n->pre_regs().r8, "count");
    std::memcpy(out, n->post_dump("flags").data(), 16);
  }
  float CameraStick() override {
    auto* n = take("ti_cam");
    k.f32(n, 0.0f, n->pre_regs().xmm_f(1), "arg");
    return n->post_regs().xmm_f(0);
  }
  bool Down(uint32_t hash, bool b) override {
    auto* n = take("ww_btnheld");
    k.u32(n, hash, (uint32_t)n->pre_regs().rdx, "hash");
    k.u32(n, b, n->pre_regs().r8 & 0xff, "arg");
    return n->post_regs().rax & 0xff;
  }
  uint8_t GameSetting(uint32_t id) override {
    auto* n = take("ww_setting");
    k.u32(n, id, st::load<uint32_t>(n->pre_dump("id")), "id");
    return n->post_regs().rax & 0xff;
  }
  bool Pressed(uint32_t hash, float window, bool a4) override {
    auto* n = take("ww_button");
    k.u32(n, hash, (uint32_t)n->pre_regs().rdx, "hash");
    k.f32(n, window, n->pre_regs().xmm_f(2), "window");
    k.u32(n, a4, n->pre_regs().r9 & 0xff, "a4");
    return n->post_regs().rax & 0xff;
  }
  void Consume(uint32_t hash) override {
    auto* n = take("fd_1056b90");
    k.u32(n, hash, (uint32_t)n->pre_regs().rdx, "hash");
  }
  bool LocalF134Clear() override {
    if (st::load<uint64_t>(c.pre_dump("cache"), 0xa0) == 0) return false;
    return st::load<uint8_t>(c.pre_dump("local"), 4) == 0;
  }
  bool Gate() override {
    auto* n = take("ti_gate");
    k.u32(n, 0, n->pre_regs().rdx & 0xff, "arg");
    return n->post_regs().rax & 0xff;
  }
  bool WingsuitInputTest() override { return take("ww_intest")->post_regs().rax & 0xff; }
  bool AbilityBusy(uint32_t kind) override {
    auto* n = take("ti_busy");
    k.u32(n, kind, (uint32_t)n->pre_regs().rdx, "kind");
    k.u32(n, 0x1e, (uint32_t)n->pre_regs().r8, "a");
    k.u32(n, 0x25, (uint32_t)n->pre_regs().r9, "b");
    return n->post_regs().rax & 0xff;
  }
  void AddLock(uint32_t index, uint32_t set, float time) override {
    k.chk.eq_u32(index, 0x3e, "lock index", k.frame);
    k.chk.eq_u32(set, 2, "lock set", k.frame);
    k.chk.eq_f32(time, 0.4f, "lock time", k.frame);
    locks++;
  }
  int32_t MoverMode() override { return (int32_t)take("ti_mode")->post_regs().rax; }
  void F27cc0() override { take("ti_f27cc0"); }
  bool CacheF1c0() override { return st::load<uint64_t>(c.pre_dump("cache"), 0x1c0) != 0; }
  void Block(uint32_t hash, bool on) override {
    auto* n = take("ti_enable");
    k.u32(n, hash, (uint32_t)n->pre_regs().rdx, "hash");
    k.u32(n, on, n->pre_regs().r8 & 0xff, "on");
  }
  bool InAirTrick() override { return st::load<uint64_t>(c.pre_dump("smcls")) == img + 0xb242f10; }
  bool RollHoldAlways() override { return st::load<uint8_t>(c.pre_dump("g99e7a"), 4) != 0; }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_tm_input"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("ti_update")) {
      std::printf("%s: no HTM input update hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    std::vector<std::string> keep(kCallees.begin(), kCallees.end());
    keep.push_back("ti_update");
    st::Tree tree(rec, {keep.begin(), keep.end()});
    ts::Checker chk{"abilities_tm_input " + st::session_name(dir)};
    int calls = 0, prints = 0, desync = 0, locks = 0;
    std::map<std::string, int> covered;
    for (auto* c : tree.calls("ti_update")) {
      auto g1 = c->pre_dump("g99c1");
      chk.eq_f32(st::load<float>(g1, 4), 0.04f, "global 0x99c181c", c->frame);
      chk.eq_f32(st::load<float>(g1, 8), 0.02f, "global 0x99c1820", c->frame);
      chk.eq_f32(st::load<float>(g1, 0xc), 0.12f, "global 0x99c1824", c->frame);
      chk.eq_f32(st::load<float>(c->pre_dump("g99e7b")), 0.95f, "global 0x99e7ab8", c->frame);
      auto pre = c->pre_dump("tm");
      auto want = c->post_dump("tm");
      TransitionManager tm;
      std::memcpy(&tm, pre.data(), sizeof tm);
      auto clockDump = c->pre_dump("clock");
      const auto clk = st::load<FrameClock>(clockDump);
      Env env(*c, rec.image_base, chk);
      try {
        TmUpdateInput(tm, clk, st::load<double>(clockDump, 0x18), env);
      } catch (int) {
        desync++;
        continue;
      }
      env.k.done();
      calls++;
      locks += env.locks;
      for (auto* n : env.k.list) covered[n->name()]++;
      const auto* got = reinterpret_cast<const uint8_t*>(&tm);
      if (!chk.eq_bytes({got, sizeof tm}, want.subspan(0, sizeof tm), "tm", c->frame) && prints++ < 8)
        for (size_t o = 0; o < sizeof tm; o++)
          if (got[o] != want[o])
            std::printf("  frame %llu +0x%zx got %02x want %02x (pre %02x)\n", (unsigned long long)c->frame, o,
                        got[o], want[o], pre[o]);
    }
    std::printf("%s: %d calls (%d desynced), %d timed locks added; callees:", st::session_name(dir).c_str(), calls,
                desync, locks);
    for (auto& [n, v] : covered) std::printf(" %s %d", n.c_str(), v);
    std::printf("\n");
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

// Differential test of HeroStateSwingLocal::CheckTransitions 0x1330070. Every recorded call is replayed
// from its pre-state. The hooked callees are answered from their recorded results; the port must make
// the same hooked calls in the same order with the same arguments, return the same decision and leave the
// driver object bit-identical.
#include <memory>

#include "release_inputs.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct RecordedEnv final : SwingExitEnv {
  const st::Node& c;
  ts::Checker& chk;
  SwingLocal& s;
  uint64_t drvAddr, img;
  size_t cur = 0;
  bool desync = false;
  ActorClock clk;
  double gtime;
  MoverStandard mover;
  Vec3 pos;
  uint32_t rng[4];
  float trigger, lead;
  uint8_t proc[0x2f0];
  alignas(16) uint8_t ab[0x28];
  uint32_t overrideKey;
  std::unique_ptr<st::ReleaseInputs> rel;

  RecordedEnv(const st::Node& c, ts::Checker& chk, SwingLocal& s, const ts::Recording& rec)
      : c(c), chk(chk), s(s), img(rec.image_base) {
    drvAddr = c.pre_regs().rcx;
    trigger = -1.0f;
    for (auto& p : rec.pads)
      if (p.frame == c.frame) trigger = p.rt / 255.0f;
    if (trigger < 0.0f) {
      std::fprintf(stderr, "no pad record for frame %llu\n", (unsigned long long)c.frame);
      std::abort();
    }
    lead = st::load<float>(c.pre_dump("lead"));
    // HeroPointerCache hash table slot 0x374 must hold ClassInfo HeroStateSwing (no probing).
    if (st::load<uint64_t>(c.pre_dump("pslot")) != img + 0xb24b740) {
      std::fprintf(stderr, "HeroStateSwing not in its home hash slot at frame %llu\n", (unsigned long long)c.frame);
      std::abort();
    }
    auto pd = c.pre_dump("proc");
    std::memcpy(proc, pd.data(), sizeof proc);
    auto abd = c.pre_dump("ab");
    std::memcpy(ab, abd.data(), sizeof ab);
    clk = st::load<ActorClock>(c.pre_dump("actor"), 0x90);
    gtime = st::load<double>(c.pre_dump("clock"));
    mover = st::load<MoverStandard>(c.pre_dump("mover"));
    Mat4 xf = st::load<Mat4>(c.pre_dump("xform"));
    pos = {xf.r[3].x, xf.r[3].y, xf.r[3].z};
    auto r = c.pre_dump("rng");
    std::memcpy(rng, r.data(), 16);
  }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  // The next recorded direct callee, which must be `name`.
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    if (cur >= c.kids.size()) {
      fail(std::string("port calls ") + name + ", recording has no more calls");
      return nullptr;
    }
    const st::Node* k = c.kids[cur];
    if (k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + k->name());
      return nullptr;
    }
    cur++;
    return k;
  }
  bool next_is(const char* name) const { return cur < c.kids.size() && c.kids[cur]->name() == name; }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  static bool al(const st::Node* k) { return (k->post_regs().rax & 0xff) != 0; }
  uint64_t ptr(const void* p) const { return drvAddr + ((const uint8_t*)p - (const uint8_t*)&s); }
  // A transition slot called with integer arguments (rdx, r8, r9; ~0 = not checked).
  bool tm(const char* name, uint64_t rdx = ~0ull, uint64_t r8 = ~0ull, uint64_t r9 = ~0ull, uint64_t mask = 0xff) {
    const st::Node* k = take(name);
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    if (rdx != ~0ull) arg(k, r.rdx & mask, rdx, "rdx");
    if (r8 != ~0ull) arg(k, r.r8 & mask, r8, "r8");
    if (r9 != ~0ull) arg(k, r.r9 & mask, r9, "r9");
    return al(k);
  }

  bool SwingTrigger(float* v) override {
    *v = trigger;
    return true;
  }
  bool AssistMode() override { auto k = take("fn_1138d30"); return k && al(k); }
  bool HandleAlive(uint32_t) override { return true; }
  // The SwingCollider (driver+0x140) is updated by the collider queries.
  void collider(const st::Node* k) {
    auto d = k->post_dump("col");
    std::memcpy((uint8_t*)&s + 0x140, d.data(), d.size());
    auto w = k->post_dump("wp");
    std::memcpy((uint8_t*)&s + 0x390, w.data(), w.size());
  }
  bool ColliderLine() override {
    auto k = take("fn_1468470");
    if (!k) return false;
    collider(k);
    return al(k);
  }
  const msm2::SwingAutoBreakParams& AutoBreak() override {
    return *reinterpret_cast<const msm2::SwingAutoBreakParams*>(ab);
  }
  float VolumeHeight() override {
    auto k = take("zip_volh");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, s.f3c8, "rcx");
    return k->post_regs().xmm_f(0);
  }
  bool WallHit(uint8_t hit[0x40]) override {
    auto k = take("fn_1466b70");
    if (!k) return false;
    collider(k);
    auto h = k->post_dump("hit");
    std::memcpy(hit, h.data(), 0x40);
    return al(k);
  }
  // 0x1048510 / 0x28a8970 / 0x1056910 are not recorded: a target with the button pressed is implied by the
  // recorded +0x120 call.
  uint64_t DashTarget() override { return next_is("fn_11074a0") ? 1 : 0; }
  bool DashButton() override { return true; }
  bool LandingEnabled() override { auto k = take("fn_f30f70"); return k && al(k); }
  float LandingLead() override { return lead; }
  void LandingPredict(float t, float vy) override {
    auto k = take("fn_f2f010");
    if (!k) return;
    chk.eq_f32(t, k->pre_regs().xmm_f(1), "fn_f2f010 xmm1", c.frame);
    chk.eq_f32(vy, k->pre_regs().xmm_f(2), "fn_f2f010 xmm2", c.frame);
  }
  bool LandingIdle(float t, float vy) override {
    auto k = take("fn_f37b80");
    if (!k) return false;
    chk.eq_f32(t, k->pre_regs().xmm_f(1), "fn_f37b80 xmm1", c.frame);
    chk.eq_f32(vy, k->pre_regs().xmm_f(2), "fn_f37b80 xmm2", c.frame);
    return al(k);
  }
  const st::Node* request(uint32_t cls) {
    auto k = take("hero_request_transition");
    if (k) arg(k, k->pre_regs().rdx, img + cls, "class");
    return k;
  }
  bool RequestLandIdle(const LandIdleData& d) override {
    auto k = request((uint32_t)LandState::JumpLandIdle);
    if (!k) return false;
    auto m = k->pre_dump("data");
    chk.eq_f32(d.vy, st::load<float>(m, 0x40), "land idle +0x40", c.frame);
    chk.eq_f32(d.f44, st::load<float>(m, 0x44), "land idle +0x44", c.frame);
    chk.eq_u32(d.hash, st::load<uint32_t>(m, 0x48), "land idle +0x48", c.frame);
    chk.eq_u32(d.flags, st::load<uint32_t>(m, 0x4c), "land idle +0x4c", c.frame);
    chk.eq_u32(d.f50, st::load<uint16_t>(m, 0x50), "land idle +0x50", c.frame);
    chk.eq_u32(d.f33, st::load<uint8_t>(m, 0x33), "land idle +0x33", c.frame);
    return al(k);
  }
  bool RequestLand(const LandData& d) override {
    auto k = request((uint32_t)LandState::JumpLand);
    if (!k) return false;
    auto m = k->pre_dump("data");
    chk.eq_f32(d.f4c, st::load<float>(m, 0x4c), "land +0x4c", c.frame);
    chk.eq_f32(d.f50, st::load<float>(m, 0x50), "land +0x50", c.frame);
    chk.eq_f32(d.f54, st::load<float>(m, 0x54), "land +0x54", c.frame);
    chk.eq_u32(d.f58, st::load<uint8_t>(m, 0x58), "land +0x58", c.frame);
    chk.eq_u32(d.f45, st::load<uint8_t>(m, 0x45), "land +0x45", c.frame);
    return al(k);
  }
  void ProcessorFlags(uint8_t* f2e1, uint8_t* f2e2) override {
    *f2e1 = proc[0x2e1];
    *f2e2 = proc[0x2e2];
  }
  ReleaseWorld ReleaseInputs() override {
    auto k = take("Swing_ComputeRelease");
    if (!k) {
      static const ReleaseWorld none{};
      return none;
    }
    rel = std::make_unique<st::ReleaseInputs>(*k);
    return rel->w;
  }
  const HeroSwingConfig& SwingConfig() override { return rel->tun; }
  const SwingReleaseParameters& ReleaseParams() override { return rel->trk; }
  void ReleaseEvent(uint32_t hash, uint8_t, uint32_t) override {
    auto k = take("fn_2a3eea0");
    if (!k) return;
    auto a = c.pre_dump("actor");
    uint32_t handle = ((st::load<uint16_t>(a, 8) & 0x7ffu) << 20) | (st::load<uint32_t>(a, 0xc) & 0xfffffu);
    arg(k, k->pre_regs().rcx, img + 0xbb51c20, "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, hash, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, handle, "r8d");
  }
  void DefaultReleaseEvent() override {
    auto k = take("fn_13311d0");
    if (!k) return;
    arg(k, k->pre_regs().rcx, drvAddr, "rcx");
    chk.eq_f32(k->pre_regs().xmm_f(1), 0.0f, "fn_13311d0 xmm1", c.frame);
    chk.eq_f32(k->pre_regs().xmm_f(2), 0.0f, "fn_13311d0 xmm2", c.frame);
  }
  float ProcessorF2dc() override { return st::load<float>({proc, sizeof proc}, 0x2dc); }
  const uint32_t* AnimOverrideKey() override {
    auto k = take("anim_instance");
    if (!k) return nullptr;
    arg(k, k->pre_regs().rcx, img + 0xba9da60, "rcx");
    if (!k->post_regs().rax) return nullptr;
    overrideKey = st::load<uint32_t>(k->post_dump("inst"));
    return &overrideKey;
  }
  uint32_t Random() override { return Xorshift128(rng); }
  float HeroGravity() override {
    auto k = take("fn_f2fcf0");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  float ProcessorF210() override { return st::load<float>({proc, sizeof proc}, 0x210); }
  float TimeInState() override { return msm2::state::TimeInState(clk, gtime, s.enterTime); }
  Vec3 Position() override { return pos; }
  const MoverStandard& Mover() override { return mover; }

  bool WallRun() override { return tm("TM_TransitionWallRun", 0x100, 0, 0, 0xffffffff); }
  bool WallVault() override { return tm("fn_1121400", 1, 1, 0); }
  bool LedgeCrest(bool a) override { return tm("fn_111d9d0", a); }
  bool WallGrasp(const Vec3* vel, const uint8_t*) override {
    return tm("fn_112c7e0", ptr(vel), ~0ull, ~0ull, ~0ull);
  }
  bool AirDash(uint64_t) override { return tm("fn_11074a0"); }
  bool Pickup() override { return tm("fn_1130c50", 1); }
  bool ZipToGround() override { return tm("fn_1120100", 0); }
  bool Tm438() override { return tm("fn_111f540", 0); }
  bool Tm448() override { return tm("fn_111f910", 0); }
  bool WebZip() override { return tm("fn_111b2c0", 0); }
  bool WebZipEarly() override { return tm("zip_tm_webzip", 0, 0, 0); }
  bool Swim() override { return tm("fn_112ede0", 0x7855324c, 0, 0, 0xffffffff); }
  bool SwingJump(const Vec3* vel, const SwingJumpData& d, uint32_t flags) override {
    auto k = take("TM_TransitionSwingJump");
    if (!k) return false;
    arg(k, k->pre_regs().rdx, ptr(vel), "vel");
    arg(k, k->pre_regs().r9 & 0xff, 0xff, "r9");
    arg(k, st::load<uint32_t>(k->pre_dump("stk"), 0x28), flags, "flags");
    auto v = k->pre_dump("vel");
    chk.eq_bytes({(const uint8_t*)vel, 12}, v, "swing jump vel", c.frame);
    auto m = k->pre_dump("data");
    chk.eq_bytes({(const uint8_t*)&d, 0x3f}, m.subspan(0, 0x3f), "swing jump data +0x00..+0x3f", c.frame);
    chk.eq_bytes({(const uint8_t*)&d.f40, 0x18}, m.subspan(0x40, 0x18), "swing jump data +0x40..+0x58", c.frame);
    return al(k);
  }
  bool ChaseZip(const Vec3* vel, float g) override {
    auto k = take("fn_110c510");
    if (!k) return false;
    arg(k, k->pre_regs().rdx, ptr(vel), "vel");
    chk.eq_f32(g, k->pre_regs().xmm_f(2), "fn_110c510 gravity", c.frame);
    return al(k);
  }
  bool WebYank() override { return tm("fn_110dd50"); }
  bool WebLineFire() override { return tm("fn_110c8a0", 0, 1); }
  bool WingsuitGlide(uint32_t a) override { return tm("fn_1120960", a, 0, 0, 0xffffffff); }
  bool SwingCorner() override { return tm("TM_TransitionSwingCorner", 1, 0); }
  bool Tm1c0() override { return tm("fn_110aa60"); }
  bool Tm1f8() override { return tm("fn_110af30"); }
  bool PointLaunch(uint32_t id) override { return tm("tm_pointlaunch", 0, id, ~0ull, 0xffffffff); }
  bool Tm450() override { return tm("fn_111fcb0", 0, 0, 0); }
  bool Tm490() override { return tm("fn_11210b0", 0, 0, 0); }
  bool Jump() override {
    auto k = take("TM_TransitionJump");
    if (!k) return false;
    chk.eq_f32(F(0x3e4ccccd), k->pre_regs().xmm_f(1), "jump xmm1", c.frame);
    arg(k, k->pre_regs().r8 & 0xff, 0, "r8");
    arg(k, k->pre_regs().r9 & 0xff, 0, "r9");
    return al(k);
  }
  static float F(uint32_t b) { return __builtin_bit_cast(float, b); }
};

}  // namespace

static const std::set<std::string> kHooks = {
      "HeroStateSwingLocal_CheckTransitions", "Swing_ComputeRelease", "anim_instance", "fn_13311d0", "fn_2a3eea0",
      "TM_TransitionJump", "TM_TransitionSwingCorner", "TM_TransitionSwingJump", "TM_TransitionWallRun",
      "fn_11074a0", "fn_110aa60", "fn_110af30", "fn_110c510", "fn_110c8a0", "fn_110dd50", "fn_111b2c0",
      "fn_111d9d0", "fn_111f540", "fn_111f910", "fn_111fcb0", "fn_1120100", "fn_1120960", "fn_11210b0",
      "fn_1121400", "fn_112c7e0", "fn_112ede0", "fn_1130c50", "fn_1138d30", "fn_1466b70",
      "fn_1468470", "fn_1596290", "fn_f2f010", "fn_f2fcf0", "fn_f30f70", "fn_f37b80",
      "hero_request_transition", "tm_pointlaunch", "zip_tm_webzip", "zip_volh"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_exit"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_exit"};
    st::Tree tree(rec, kHooks);
    for (const st::Node* c : tree.calls("HeroStateSwingLocal_CheckTransitions")) {
      SwingLocal s = st::load<SwingLocal>(c->pre_dump("drv"));
      TransitionManager tm = st::load<TransitionManager>(c->pre_dump("tm"));
      RecordedEnv env(*c, chk, s, rec);
      bool got = SwingCheckTransitions(s, tm, env);
      if (env.desync) continue;
      if (env.cur != c->kids.size())
        env.fail("recording has further calls from " + c->kids[env.cur]->name());
      chk.eq_u32(got, (uint32_t)(c->post_regs().rax & 0xff), "decision", c->frame);
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c->post_dump("drv"), "driver post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

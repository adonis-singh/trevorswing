// Differential test of JumpLandIdleLocal vf12 0x1366330 (JumpLandIdleCheckTransitions, port/state/jump_land_idle.cpp)
// on recordings made with harness/hook/specs/testset/land_states.spec. Every recorded call is replayed from the
// driver's pre dump and the graph's +0xa0 block; the port's env answers from the recorded callees (clip lookup,
// window reset, ranges, graph phase and event, time in state, 0x3471260, tracker mode, anim transition with its
// request, driver vf20, the HeroTransitionManager slots), which must come in the recorded order with the recorded
// register arguments. The result and the driver after the call must match.
// Usage: state_jump_land_idle <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <set>

#include "msm2/state_jump_land_idle.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct Replay final : JumpLandIdleEnv {
  const st::Node& on;
  ts::Checker& chk;
  JumpLandIdleDriver& d;
  size_t next = 0;
  bool desync = false;
  std::span<const uint8_t> graph;
  bool c2d8;

  Replay(const st::Node& n, ts::Checker& c, JumpLandIdleDriver& drv) : on(n), chk(c), d(drv) {
    graph = on.pre_dump("graph");
    c2d8 = on.dump(0, "c2d8").has_value();
  }
  void fail(const char* what) {
    chk.eq_u32(0, 1, what, on.frame);
    desync = true;
  }
  bool done() {
    if (desync) return false;
    if (next != on.kids.size()) {
      std::fprintf(stderr, "frame %llu: recording has further calls: %s\n", (unsigned long long)on.frame,
                   on.kids[next]->name().c_str());
      chk.eq_u32(0, 1, "call order", on.frame);
      return false;
    }
    return true;
  }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    if (next >= on.kids.size() || on.kids[next]->name() != name) {
      std::fprintf(stderr, "frame %llu: expected %s, recording has %s\n", (unsigned long long)on.frame, name,
                   next < on.kids.size() ? on.kids[next]->name().c_str() : "no further call");
      fail("call order");
      return nullptr;
    }
    return on.kids[next++];
  }
  void arg(uint64_t got, uint64_t want, const char* what) { chk.eq_u32(uint32_t(got), uint32_t(want), what, on.frame); }
  static bool al(const st::Node* k) { return k && uint8_t(k->post_regs().rax); }
  static float xmm0(const st::Node* k) { return k ? k->post_regs().xmm_f(0) : 0.0f; }

  // Not called by the check.
  void IdleOnEnter(const JumpLandIdleData&) override { fail("IdleOnEnter"); }
  void IdleOnExit() override { fail("IdleOnExit"); }
  bool IdleVf23() override { return fail("IdleVf23"), false; }
  void WindowInit() override { fail("WindowInit"); }
  void Lock60Hold() override { fail("Lock60Hold"); }
  bool Begin2d8() override { return fail("Begin2d8"), false; }
  bool HasGraph() override { return fail("HasGraph"), false; }

  bool CurrentClip(uint32_t* id) override {
    const st::Node* k = kid("ld_clip");
    if (!k || !k->post_regs().rax) return false;
    *id = st::load<uint32_t>(k->post_dump("clip"));
    return true;
  }
  float ClipRange(uint32_t key) override {
    const st::Node* k = kid("ld_range");
    if (k) arg(key, k->pre_regs().r8, "range key");
    return xmm0(k);
  }
  void WindowReset() override {
    const st::Node* k = kid("ld_winreset");
    if (!k) return;
    arg(k->pre_regs().r8, 0, "window reset arg 3");
    const auto win = k->post_dump("win");
    if (win.size() != 0x20 && win.size() != sizeof d.window) {
      fail("window reset dump size");
      return;
    }
    // Earlier takes end at +0x19f; the repaired ld_winreset also captures the lock, combo and mask.
    std::memcpy(&d.window, win.data(), win.size());
  }
  float GraphTime() override { return xmm0(kid("ld_gphase")); }
  bool GraphA0() override { return graph[0] & 1; }
  bool GraphA8() override { return graph[8] & 1; }
  bool GraphEvent() override { return al(kid("ld_gevent")); }
  float TimeInState() override { return xmm0(kid("ld_tis")); }
  void Lock60Release() override {}
  bool Actor3471260() override { return al(kid("ld_hard")); }
  bool End2d8() override { return c2d8; }
  int32_t TrackerMode() override {
    const st::Node* k = kid("ld_trkmode");
    return k ? int32_t(k->post_regs().rax) : 0;
  }
  bool AnimTransition(const AnimTransitionRequest& q) override {
    const st::Node* k = kid("ld_animtrans");
    if (!k) return false;
    arg(k->pre_regs().r8, 0xffffffff, "anim transition arg 3");
    uint8_t got[0x26], want[0x26];
    std::memcpy(got, &q, sizeof got);
    std::memcpy(want, k->pre_dump("req").data(), sizeof want);
    for (uint8_t* b : {got, want}) std::memset(b + 0x10, 0, 4), b[0x25] &= 1;
    chk.eq_bytes({got, sizeof got}, {want, sizeof want}, "anim transition request", on.frame);
    return al(k);
  }
  bool DriverVf20() override { return al(kid("ld_vf20")); }

  bool Tm398() override {
    const st::Node* k = kid("ld_tm398");
    if (k) arg(k->pre_regs().rdx, 0, "tm398 a"), arg(k->pre_regs().r8, 1, "tm398 b"), arg(uint8_t(k->pre_regs().r9), 1, "tm398 c");
    return al(k);
  }
  bool Tm6f8() override {
    const st::Node* k = kid("ld_tm6f8");
    if (k) arg(k->pre_regs().rdx, 0x85a6f299, "tm6f8 a"), arg(k->pre_regs().r8, 0, "tm6f8 b");
    return al(k);
  }
  bool Tm700() override {
    const st::Node* k = kid("ld_tm700");
    if (k) arg(k->pre_regs().rdx, 0, "tm700 a"), arg(k->pre_regs().r8, 0, "tm700 b"), arg(k->pre_regs().r9, 0, "tm700 c");
    return al(k);
  }
  bool TmB0(const Vec3&) override {
    const st::Node* k = kid("ld_tmb0");
    if (k) arg(k->pre_regs().r8, 0, "tmb0 b"), arg(k->pre_regs().r9, 0, "tmb0 c");
    return al(k);
  }
  bool Tm7c0() override { return al(kid("ld_tm7c0")); }
  bool Tm728() override { return al(kid("ld_tm728")); }
  bool Tm2a8() override {
    const st::Node* k = kid("ld_tm2a8");
    if (k) {
      arg(uint8_t(k->pre_regs().rdx), 3, "tm2a8 type"), arg(k->pre_regs().r8, 0x22, "tm2a8 flags");
      arg(k->pre_regs().r9, 0, "tm2a8 direction");
    }
    return al(k);
  }
  bool Tm68(uint8_t a, uint8_t, uint32_t) override {
    const st::Node* k = kid("ld_tm68");
    if (k) arg(uint8_t(k->pre_regs().rdx), a, "tm68 a"), arg(k->pre_regs().r8, 0, "tm68 b"), arg(k->pre_regs().r9, 0, "tm68 c");
    return al(k);
  }
  bool Tm70(uint32_t mode) override {
    const st::Node* k = kid("ld_tm70");
    if (k) arg(k->pre_regs().rdx, mode, "tm70 mode"), arg(k->pre_regs().r8, 0, "tm70 b"), arg(k->pre_regs().r9, 0, "tm70 c");
    return al(k);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_jump_land_idle"};
  const std::set<std::string> keep = {"jli_dcheck", "ld_clip",   "ld_winreset", "ld_range", "ld_gphase",
                                      "ld_gevent",  "ld_tis",    "ld_hard",     "ld_trkmode", "ld_animtrans",
                                      "ld_vf20",    "ld_tm398",  "ld_tm6f8",    "ld_tm700", "ld_tmb0",
                                      "ld_tm7c0",   "ld_tm728",  "ld_tm2a8",    "ld_tm68",  "ld_tm70"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_jump_land_idle"};
    st::Tree tree(rec, keep);
    int n = 0, nTrue = 0;
    for (const st::Node* on : tree.calls("jli_dcheck")) {
      JumpLandIdleDriver d = st::load<JumpLandIdleDriver>(on->pre_dump("obj"));
      Replay env(*on, chk, d);
      const bool got = JumpLandIdleCheckTransitions(d, env);
      if (!env.done()) continue;
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "result", on->frame);
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, on->post_dump("obj"), "driver", on->frame);
      n++;
      nTrue += got;
    }
    std::fprintf(stderr, "%s: %d calls (%d true)\n", st::session_name(dir).c_str(), n, nTrue);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

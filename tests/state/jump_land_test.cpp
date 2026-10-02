// Differential test of JumpLandLocal vf12 0x12e61d0 (JumpLandCheckTransitions, port/state/jump_land.cpp) on
// recordings made with harness/hook/specs/testset/land_states.spec. Every recorded call is replayed from the
// driver's pre dump, the graph's +0xa0 block and the [cache+0x128] +0x68 byte; the port's env answers from the
// recorded callees (processor anim vf21, clip lookups with their ranges and length, graph phase and event,
// 0x115e000, time in state, mover velocity, driver vf37 / vf45 / vf52 and the HeroTransitionManager slots), which
// must come in the recorded order. The result and the driver after the call must match.
// Usage: state_jump_land <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <set>

#include "msm2/state_jump_land.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct Replay final : JumpLandCheckEnv {
  const st::Node& on;
  ts::Checker& chk;
  std::vector<const st::Node*> kids;  // with vf52 (jl_dvf52), which the port runs inline, replaced by its calls
  size_t next = 0;
  bool desync = false;
  std::span<const uint8_t> graph;
  bool lock;

  Replay(const st::Node& n, ts::Checker& c) : on(n), chk(c) {
    for (const st::Node* k : on.kids)
      if (k->name() == "jl_dvf52")
        kids.insert(kids.end(), k->kids.begin(), k->kids.end());
      else
        kids.push_back(k);
    graph = on.pre_dump("graph");
    lock = on.pre_dump("lock")[0] != 0;
  }
  void fail(const char* what) {
    chk.eq_u32(0, 1, what, on.frame);
    desync = true;
  }
  bool done() {
    if (desync) return false;
    if (next != kids.size()) {
      std::fprintf(stderr, "frame %llu: recording has further calls: %s\n", (unsigned long long)on.frame,
                   kids[next]->name().c_str());
      chk.eq_u32(0, 1, "call order", on.frame);
      return false;
    }
    return true;
  }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    if (next >= kids.size() || kids[next]->name() != name) {
      std::fprintf(stderr, "frame %llu: expected %s, recording has %s\n", (unsigned long long)on.frame, name,
                   next < kids.size() ? kids[next]->name().c_str() : "no further call");
      fail("call order");
      return nullptr;
    }
    return kids[next++];
  }
  void arg(uint64_t got, uint64_t want, const char* what) { chk.eq_u32(uint32_t(got), uint32_t(want), what, on.frame); }
  static bool al(const st::Node* k) { return k && uint8_t(k->post_regs().rax); }
  static float xmm0(const st::Node* k) { return k ? k->post_regs().xmm_f(0) : 0.0f; }
  bool tm(const char* name) { return al(kid(name)); }

  uint32_t ProcAnim() override {
    const st::Node* k = kid("jl_panim");
    return k ? uint32_t(k->post_regs().rax) : 0;
  }
  bool ClipRanges(uint32_t, float* end, float* fallFrom, float* length) override {
    const st::Node* k = kid("ld_clip");
    if (!k || !k->post_regs().rax) return false;
    auto clip = k->post_dump("clip");
    const st::Node* e = kid("ld_range");
    if (e) arg(e->pre_regs().r8, 0x3bff28c9, "end range key");
    *end = xmm0(e);
    *length = st::load<float>(clip, 0x400 - 0x3c8);
    const st::Node* f = kid("ld_range");
    if (f) arg(f->pre_regs().r8, 0x4b4fc056, "fall range key");
    *fallFrom = xmm0(f);
    return true;
  }
  uint32_t CurrentAnim() override {
    const st::Node* k = kid("ld_clip");
    return k && k->post_regs().rax ? st::load<uint32_t>(k->post_dump("head")) : 0;
  }
  float GraphTime() override { return xmm0(kid("ld_gphase")); }
  bool GraphA0() override { return graph[0] & 1; }
  bool GraphA8() override { return graph[8] & 1; }
  bool GraphEvent() override { return al(kid("ld_gevent")); }
  bool Ready() override { return al(kid("ld_ready")); }
  float TimeInState() override { return xmm0(kid("ld_tis")); }
  Vec3 MoverVelocity() override {
    const st::Node* k = kid("ld_movervel");
    return k ? st::load<Vec3>(k->post_dump("vel")) : Vec3{};
  }
  bool Lock128() override { return lock; }
  bool DriverVf37() override { return al(kid("ld_vf37")); }
  bool Jump() override { return al(kid("jl_djump")); }

  bool Tm6f8() override { return tm("ld_tm6f8"); }
  bool Tm700() override { return tm("ld_tm700"); }
  bool TmB0(const Vec3&) override { return tm("ld_tmb0"); }
  bool Tm7c0() override { return tm("ld_tm7c0"); }
  bool Tm68(uint8_t a, uint8_t, uint32_t) override {
    const st::Node* k = kid("ld_tm68");
    if (k) arg(uint8_t(k->pre_regs().rdx), a, "tm68 a");
    return al(k);
  }
  bool Tm70(uint32_t mode) override {
    const st::Node* k = kid("ld_tm70");
    if (k) arg(k->pre_regs().rdx, mode, "tm70 mode");
    return al(k);
  }
  bool Tm1c0() override { return tm("ld_tm1c0"); }
  bool TmF8() override { return tm("ld_tmf8"); }
  bool Tm1f8() override { return tm("ld_tm1f8"); }
  bool Tm170() override { return tm("ld_tm170"); }
  bool TmC8() override { return tm("ld_tmc8"); }
  bool Tm330() override { return tm("ld_tm330"); }
  bool Tm78() override { return tm("ld_tm78"); }
  bool Tm260() override { return tm("ld_tm260"); }
  bool Tm270() override { return tm("ld_tm270"); }
  bool Tm3e0() override { return tm("ld_tm3e0"); }
  bool Tm490() override { return tm("ld_tm490"); }
  bool Tm688() override { return tm("ld_tm688"); }
  bool Tm640() override { return tm("ld_tm640"); }
  bool Tm6b8() override { return tm("ld_tm6b8"); }
  bool Tm6f0(const StrafeStandData&) override { return tm("ld_tm6f0"); }
  bool Tm6e8() override { return tm("ld_tm6e8"); }
  bool Tm250() override { return tm("ld_tm250"); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_jump_land"};
  const std::set<std::string> keep = {
      "jl_dcheck", "jl_panim",  "jl_djump",  "jl_dvf52",  "ld_clip",   "ld_range",  "ld_gphase", "ld_gevent",
      "ld_ready",  "ld_tis",    "ld_movervel", "ld_vf37", "ld_tm68",   "ld_tm70",   "ld_tm78",   "ld_tmb0",
      "ld_tmc8",   "ld_tmf8",   "ld_tm170",  "ld_tm1c0",  "ld_tm1f8",  "ld_tm250",  "ld_tm260",  "ld_tm270",
      "ld_tm330",  "ld_tm3e0",  "ld_tm490",  "ld_tm640",  "ld_tm688",  "ld_tm6b8",  "ld_tm6e8",  "ld_tm6f0",
      "ld_tm6f8",  "ld_tm700",  "ld_tm7c0"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_jump_land"};
    st::Tree tree(rec, keep);
    int n = 0, nTrue = 0;
    for (const st::Node* on : tree.calls("jl_dcheck")) {
      JumpLandDriver d = st::load<JumpLandDriver>(on->pre_dump("obj"));
      Replay env(*on, chk);
      const bool got = JumpLandCheckTransitions(d, env);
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

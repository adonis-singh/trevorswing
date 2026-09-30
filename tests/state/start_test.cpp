// Differential test of HeroTransitionManager::TransitionSwing 0x1119d70: every recorded call is replayed from
// its pre-state; hooked callees answer from the recording and must be called in the same order; the
// decision, the transition manager after the call and the swing data bytes +0x44..+0x80 must match.
#include "msm2/state.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct Session {
  const ts::Recording& rec;
  std::map<uint64_t, uint8_t> rt;  // frame -> pad RT
  int assist = -1;                 // game setting 0x59 == 1 (constant in a session)
  explicit Session(const ts::Recording& r, const st::Tree& t) : rec(r) {
    for (auto& p : r.pads) rt[p.frame] = p.rt;
    for (const st::Node* k : t.calls("fn_1138d30")) {
      int v = (k->post_regs().rax & 0xff) != 0;
      if (assist >= 0 && assist != v) {
        std::fprintf(stderr, "game setting 0x59 changed during the session\n");
        std::abort();
      }
      assist = v;
    }
  }
};

struct RecordedEnv final : SwingStartEnv {
  const st::Node& c;
  ts::Checker& chk;
  const Session& ses;
  uint64_t img;
  size_t cur = 0;
  bool desync = false;

  RecordedEnv(const st::Node& c, ts::Checker& chk, const Session& ses) : c(c), chk(chk), ses(ses), img(ses.rec.image_base) {}
  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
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
  static bool al(const st::Node* k) { return (k->post_regs().rax & 0xff) != 0; }

  bool HunterPoint(uint32_t* handle) override {
    auto k = take("fn_f47550");
    if (!k) return false;
    *handle = st::load<uint32_t>(k->post_dump("handle"));
    return al(k);
  }
  bool SwingTrigger(float* v) override {
    auto it = ses.rt.find(c.frame);
    if (it == ses.rt.end()) {
      std::fprintf(stderr, "no pad record for frame %llu\n", (unsigned long long)c.frame);
      std::abort();
    }
    *v = it->second / 255.0f;
    return true;
  }
  bool AssistSetting() override {
    if (ses.assist < 0) {
      std::fprintf(stderr, "session has no fn_1138d30 call to read game setting 0x59 from\n");
      std::abort();
    }
    return ses.assist != 0;
  }
  bool SwingPress(float* v) override {
    if (cur >= c.kids.size() || c.kids[cur]->name() != "fn_29de5d0") return false;
    auto k = take("fn_29de5d0");
    *v = k->post_regs().xmm_f(0);
    return true;
  }
  bool DiveAssist() override { auto k = take("fn_f30f70"); return k && al(k); }
  float Setting5b() override {
    auto k = take("GetGameSetting");
    if (!k) return 0.0f;
    chk.eq_u32(st::load<uint32_t>(k->pre_dump("key")), 0x5b, "setting key", c.frame);
    return k->post_regs().xmm_f(0);
  }
  float MoverF440() override { return st::load<float>(c.pre_dump("mover"), 0x440); }
  uint32_t HunterF68() override { return st::load<uint32_t>(c.pre_dump("f68")); }
  bool HunterFbc9() override { return st::load<uint8_t>(c.pre_dump("hunt"), 1) != 0; }
  void SwingFailEvent() override {}
  bool AssistMode() override { auto k = take("fn_1138d30"); return k && al(k); }
  bool DivePerk() override {
    if (st::load<uint8_t>(c.pre_dump("g3c43"))) return true;
    auto s = c.pre_dump("kslot");
    for (size_t i = 0; i + 16 <= s.size(); i += 16) {
      uint64_t key = st::load<uint64_t>(s, i);
      if (key == img + 0xb6b7810) return st::load<uint64_t>(s, i + 8) != 0;
      if (key == 0) return false;
    }
    std::fprintf(stderr, "ClassInfo 0xb6b7810 lookup probes past the recorded slots\n");
    std::abort();
  }
  uint8_t TrackerFcd0() override { auto k = take("fn_f2fcd0"); return k ? (uint8_t)k->post_regs().rax : 0; }
  uint8_t TrackerFcb0() override { auto k = take("fn_f2fcb0"); return k ? (uint8_t)k->post_regs().rax : 0; }
  uint8_t TrackerFcc0() override { auto k = take("fn_f2fcc0"); return k ? (uint8_t)k->post_regs().rax : 0; }
  bool TrackerF310d0() override { auto k = take("fn_f310d0"); return k && al(k); }
  bool RequestSwing(uint32_t, const SwingStartData& d) override {
    auto k = take("SSM_RequestState");
    if (!k) return false;
    chk.eq_u32((uint32_t)(k->pre_regs().rdx - img), 0xb24b740, "RequestState class", c.frame);
    auto m = k->pre_dump("data");
    chk.eq_bytes({(const uint8_t*)&d, 0x3d}, m.subspan(0x44, 0x3d), "swing data +0x44..+0x80", c.frame);
    return al(k);
  }
  void CommitHistory() override { take("SPH_CommitHistory"); }
};

}  // namespace

static const std::set<std::string> kHooks = {
      "GetGameSetting", "SPH_CommitHistory", "SSM_RequestState", "TM_TransitionSwing", "fn_1138d30",
      "fn_29de5d0", "fn_f2fcb0", "fn_f2fcc0", "fn_f2fcd0", "fn_f30f70", "fn_f310d0", "fn_f47550"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_start"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_start"};
    st::Tree tree(rec, kHooks);
    Session ses(rec, tree);
    for (const st::Node* c : tree.calls("TM_TransitionSwing")) {
      TransitionManager tm = st::load<TransitionManager>(c->pre_dump("tm"));
      FrameClock clk = st::load<FrameClock>(c->pre_dump("clock"));
      auto pd = c->dump(0, "p");
      SwingRequest req{};
      if (pd) req = st::load<SwingRequest>(*pd);
      RecordedEnv env(*c, chk, ses);
      bool got = TransitionSwing(tm, clk, pd ? &req : nullptr, env);
      if (env.desync) continue;
      if (env.cur != c->kids.size()) {
        env.fail("recording has further calls from " + c->kids[env.cur]->name());
        continue;
      }
      chk.eq_u32(got, (uint32_t)(c->post_regs().rax & 0xff), "decision", c->frame);
      chk.eq_bytes({(const uint8_t*)&tm, sizeof tm}, c->post_dump("tm"), "transition manager post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

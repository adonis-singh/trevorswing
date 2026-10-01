// Differential test of HeroTransitionManager::TransitionFall 0x1103dc0: every recorded call is replayed from its
// arguments and pre-state; the callees answer from the recording in call order, the HeroStateFall request data
// (every byte the function writes), the decision and the transition manager after the call must match.
#include "msm2/state_fall_enter.h"
#include "tree.h"

#include <cstring>

using namespace msm2;
using namespace msm2::state;

namespace {

// Request data bytes the constructors and TransitionFall leave unwritten (stack contents).
bool Unwritten(size_t o) {
  return (o >= 0x1d && o <= 0x20) || o == 0x23 || o == 0x93 || o == 0x9b || o >= 0xad;
}

struct RecordedEnv final : TransitionFallEnv {
  const st::Node& c;
  ts::Checker& chk;
  uint64_t img, actor;
  size_t cur = 0;
  bool desync = false;
  uint64_t refIn = 0;
  bool refNonZero = false;

  RecordedEnv(const st::Node& c, ts::Checker& chk, uint64_t img, uint64_t actor) : c(c), chk(chk), img(img), actor(actor) {}
  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* peek(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
    if (!k || k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing"));
      return nullptr;
    }
    return k;
  }
  const st::Node* take(const char* name) {
    const st::Node* k = peek(name);
    if (k) cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }

  float JumpConfigF10(uint32_t type) override {
    auto k = take("fn_f3c610");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, actor, "rcx");
    arg(k, (uint32_t)k->pre_regs().rdx, type, "type");
    return st::load<float>(k->post_dump("cfg"), 0x10);
  }
  float HeroGravity() override {
    auto k = take("fn_f2fcf0");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, actor, "rcx");
    return k->post_regs().xmm_f(0);
  }
  // 0x34d2d20/0x34d2ea0 are not hooked: a null reference resolves to 0; a non-null one takes the value the
  // request data holds.
  uint64_t ResolveRef(uint64_t ref) override {
    if (!ref) return 0;
    refNonZero = true;
    for (size_t i = cur; i < c.kids.size(); i++)
      if (c.kids[i]->name() == "SSM_RequestState") return st::load<uint64_t>(c.kids[i]->pre_dump("data"), 0x24);
    fail("reference without a recorded request");
    return 0;
  }
  uint8_t TrackerFcd0() override { auto k = take("fn_f2fcd0"); return k ? (uint8_t)k->post_regs().rax : 0; }
  uint8_t TrackerFcb0() override { auto k = take("fn_f2fcb0"); return k ? (uint8_t)k->post_regs().rax : 0; }
  bool TrackerFcc0() override { auto k = take("fn_f2fcc0"); return k && (uint8_t)k->post_regs().rax; }
  bool RequestFall(const FallData& d) override {
    auto k = take("SSM_RequestState");
    if (!k) return false;
    chk.eq_u32((uint32_t)(k->pre_regs().rdx - img), 0xb244ea0, "RequestState class", c.frame);
    auto m = k->pre_dump("data");
    const uint8_t* got = (const uint8_t*)&d;
    for (size_t o = 0; o < sizeof d; o++) {
      if (Unwritten(o)) continue;
      uint8_t want = m[o];
      if (o == 0x9a) {  // bits 0..1 cleared by 0x12dec80, bits 2..7 not written
        want &= 3;
      }
      if (got[o] != want) {
        char what[64];
        std::snprintf(what, sizeof what, "fall data byte +0x%zx", o);
        chk.eq_u32(got[o], want, what, c.frame);
      } else {
        chk.checked++;
      }
    }
    return (k->post_regs().rax & 0xff) != 0;
  }
};

}  // namespace

static const std::set<std::string> kHooks = {"TM_TransitionFall", "fn_f3c610", "fn_f2fcf0", "fn_f2fcd0",
                                             "fn_f2fcb0", "fn_f2fcc0", "SSM_RequestState"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_transition_fall"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_transition_fall"};
    st::Tree tree(rec, kHooks);
    std::map<uint32_t, int> callers;
    int calls = 0, forced = 0, withReq = 0, requested = 0, accepted = 0, refs = 0, desyncs = 0;
    for (const st::Node* c : tree.calls("TM_TransitionFall")) {
      calls++;
      auto regs = c->pre_regs();
      TransitionManager tm = st::load<TransitionManager>(c->pre_dump("tm"));
      Vec3 vel = st::load<Vec3>(c->pre_dump("vel"));
      bool force = (regs.r8 & 0xff) != 0;
      auto pd = c->dump(0, "data");
      if (!pd != (regs.r9 == 0)) chk.eq_u32(regs.r9 != 0, !!pd, "request pointer readable", c->frame);
      FallRequest p{};
      if (pd) p = st::load<FallRequest>(*pd);
      TransitionFallMover m = st::load<TransitionFallMover>(c->pre_dump("mover"));
      uint32_t typeId = st::load<uint32_t>(c->pre_dump("gfd"));
      uint64_t actor = st::load<uint64_t>(c->pre_dump("tm"), 0x10);
      callers[(uint32_t)(st::load<uint64_t>(c->pre_dump("ret")) - rec.image_base)]++;
      forced += force;
      withReq += !!pd;
      RecordedEnv env(*c, chk, rec.image_base, actor);
      bool got = TransitionFall(tm, vel, force, pd ? &p : nullptr, m, typeId, env);
      if (env.desync) {
        desyncs++;
        continue;
      }
      if (env.cur != c->kids.size()) {
        chk.eq_u32(1, 0, ("recording has further calls from " + c->kids[env.cur]->name()).c_str(), c->frame);
        continue;
      }
      requested += !c->kids.empty();
      accepted += got;
      refs += env.refNonZero;
      chk.eq_u32(got, (uint32_t)(c->post_regs().rax & 0xff), "decision", c->frame);
      chk.eq_bytes({(const uint8_t*)&tm, sizeof tm}, c->post_dump("tm"), "transition manager post-state", c->frame);
    }
    std::printf("%s: %d calls (%d forced, %d with a request block, %d past the gate, %d accepted, %d with a "
                "reference, %d desynced)\n",
                st::session_name(dir).c_str(), calls, forced, withReq, requested, accepted, refs, desyncs);
    for (auto [r, n] : callers) std::printf("  return 0x%x: %d\n", r, n);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

// Differential test of TM_TransitionPointLaunch 0x111cb10 with the transition data builders 0x13a0dc0,
// 0x13a08d0, 0x13a0740. Each recorded call is replayed from the TM fields, targeting, tracker and input
// state at entry; world queries (target record, entity components, gate, trigger, entity transforms, second
// handle, custom launch getters) come from their hooks inside the call, matched by return address.
// Compared: return value, TM +0xa28, the button check against 0x1048c50, query arguments, which queries run,
// and for launches the transition data against the HeroStateZipToPointLaunchLocal::OnEnter argument.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>

#include "msm2/launch_tm.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }
uint64_t g_img;

// ToLocal 0x3535fd0 is shared with anim.spec (anim_tolocal); older sessions name it ent_to_local.
const std::string& hook_name_at(const ts::Recording& rec, uint64_t rva) {
  for (auto& [id, h] : rec.hooks)
    if (h.rva == rva) return h.name;
  std::fprintf(stderr, "%s: no hook at %llx\n", rec.path.c_str(), (unsigned long long)rva);
  std::abort();
}

uint64_t ret_of(const ts::Call& c) { return ts::at<uint64_t>(c.pre_dump("ret"), 0); }

// Calls of `cs` inside `outer` (optionally with return address img+ret), in order.
std::deque<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer, uint64_t ret = 0) {
  std::deque<const ts::Call*> r;
  for (auto& c : cs)
    if (pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer) && (!ret || ret_of(c) == g_img + ret)) r.push_back(&c);
  return r;
}

Vec3 v3(std::span<const uint8_t> d) { return {ts::at<float>(d, 0), ts::at<float>(d, 4), ts::at<float>(d, 8)}; }

struct Replay : TmQueries {
  ts::Checker* chk;
  uint64_t frame;
  const ts::Call* target = nullptr;
  std::deque<const ts::Call*> alt, gate, btn, trig, toLocal, toWorld, h48, pdist, cAnim, cA, cPick, cB, cB2;
  bool tmRet = false;
  bool entityCalled = false, requested = false;
  uint32_t reqCls = 0;
  PerchRecord recBuf{}, altBuf{};
  LedgePathComponent ledgeBuf{};

  static const ts::Call* pop(std::deque<const ts::Call*>& q, uint64_t frame, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  const PerchRecord* Target() override {
    if (!target) fail(frame, "no perch_target_get call");
    if (!target->post_regs().rax) return nullptr;
    recBuf = load<PerchRecord>(target->post_dump("rec"));
    return &recBuf;
  }
  const PerchRecord* TargetAlt() override {
    auto c = pop(alt, frame, "no perch_target_alt call");
    altBuf = load<PerchRecord>(c->post_dump("rec"));
    return &altBuf;
  }
  bool TransitionPerch(bool) override { return tmRet; }
  bool Entity(const EntHandle&, uint32_t* id, const LedgePathComponent** ledge, bool* custom, EntHandle* ent) override {
    entityCalled = true;
    const ts::Call* c = !gate.empty() ? gate.front() : !btn.empty() ? btn.front() : nullptr;
    if (!c) return false;
    auto e = c->pre_dump("ent");
    *id = (uint32_t)(ts::at<uint16_t>(e, 8) & 0x7ff) << 20 | (ts::at<uint32_t>(e, 0xc) & 0xfffff);
    ledgeBuf = load<LedgePathComponent>(c->pre_dump("ledge"));
    *ledge = &ledgeBuf;
    *custom = !(cAnim.empty() && cA.empty() && cB.empty());
    *ent = toLocal.empty() ? EntHandle{} : load<EntHandle>(toLocal.front()->pre_dump("h"));
    return true;
  }
  bool Trigger(uint32_t) override { return pop(trig, frame, "no trigger call")->post_regs().rax & 0xff; }
  bool Gate() override { return pop(gate, frame, "no gate call")->post_regs().rax & 0xff; }
  Vec3 ToLocal(const EntHandle& h, const Vec3& w) override {
    auto c = pop(toLocal, frame, "no ToLocal 0x3535fd0 call");
    auto hw = load<EntHandle>(c->pre_dump("h"));
    chk->eq_bytes({(const uint8_t*)&h, 8}, {(const uint8_t*)&hw, 8}, "ToLocal handle", frame);
    auto p = v3(c->pre_dump("pos"));
    chk->eq_bytes({(const uint8_t*)&w, 12}, {(const uint8_t*)&p, 12}, "ToLocal argument", frame);
    return v3(c->post_dump("out"));
  }
  Vec3 ToWorld(const EntHandle& h, const Vec3& l) override {
    auto c = pop(toWorld, frame, "no ent_to_world call");
    auto hw = load<EntHandle>(c->pre_dump("h"));
    chk->eq_bytes({(const uint8_t*)&h, 8}, {(const uint8_t*)&hw, 8}, "ToWorld handle", frame);
    auto p = v3(c->pre_dump("loc"));
    chk->eq_bytes({(const uint8_t*)&l, 12}, {(const uint8_t*)&p, 12}, "ToWorld argument", frame);
    return v3(c->post_dump("out"));
  }
  EntHandle Handle48(bool) override { return load<EntHandle>(pop(h48, frame, "no handle48 call")->post_dump("h")); }
  float PerchDist() override { return pop(pdist, frame, "no perch dist call")->post_regs().xmm_f(0); }
  uint32_t CustomAnim() override { return (uint32_t)pop(cAnim, frame, "no custom anim call")->post_regs().rax; }
  bool CustomModeA() override { return pop(cA, frame, "no custom mode call")->post_regs().rax & 0xff; }
  bool CustomPickA(EntHandle* h, const Vec3&, const Vec3&) override {
    auto c = pop(cPick, frame, "no custom pick call");
    *h = load<EntHandle>(c->post_dump("h"));
    return c->post_regs().rax & 0xff;
  }
  bool CustomModeB(EntHandle*, const Vec3&) override { fail(frame, "custom mode B not recorded"); }
  bool CustomModeB2() override { return pop(cB2, frame, "no custom mode B2 call")->post_regs().rax & 0xff; }
  bool CustomEntityDist(const EntHandle&, const Vec3&, float*) override { fail(frame, "custom entity not recorded"); }
  bool Request(uint32_t cls, const PointLaunchTD&) override {
    requested = true, reqCls = cls;
    return tmRet;
  }
  bool RequestLedge(uint32_t, const PerchRecord&) override {
    requested = true;
    return tmRet;
  }
  void ClearTarget() override {}
  void SetTarget(uint32_t) override {}
  void SetTargetOwner() override {}
  void Sound(uint32_t) override {}
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("tm_gate")) {
      std::printf("%s: no TM hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    g_img = rec.image_base;
    ts::Checker chk{"launch_tm " + dir};
    auto tms = rec.calls("tm_pointlaunch");
    auto targets = rec.calls("perch_target_get");
    auto alts = rec.calls("perch_target_alt"), gates = rec.calls("tm_gate"), btns = rec.calls("tm_btn");
    auto trigs = rec.hook_by_name("tm_trigger") ? rec.calls("tm_trigger") : std::vector<ts::Call>{};
    auto locs = rec.calls(hook_name_at(rec, 0x3535fd0)), worlds = rec.calls("ent_to_world");
    auto h48s = rec.calls("tm_sethandle2"), pds = rec.calls("tm_perchdist"), enters = rec.calls("pl_enter");
    auto cAnims = rec.calls("cpl_anim"), cAs = rec.calls("cpl_f98530"), cPicks = rec.calls("cpl_f97f30");
    auto cBs = rec.calls("cpl_f98200"), cB2s = rec.calls("cpl_f98540");
    int nPath[7] = {}, nRet = 0, nTd = 0, nBtn = 0;
    for (auto& c : tms) {
      uint64_t f = c.frame;
      const auto& r = c.pre_regs();
      TmFields tm = load<TmFields>(c.pre_dump("tm"));
      const TmFields tm1 = load<TmFields>(c.post_dump("tm"));
      auto inp = c.pre_dump("inp");
      if (inp.size() != 0x320) fail(f, "input dump size");
      auto pt = c.pre_dump("pt");
      TmInputs in{};
      in.TrackerSpeed = ts::at<float>(c.pre_dump("trk"), 0);
      in.TargetLocked = pt[0], in.HasTarget = pt[1];
      in.CurTargetId = ts::at<uint32_t>(pt, 0x14);
      in.Input = inp.data();
      in.Has1c0 = ts::at<uint64_t>(c.pre_dump("o1c0"), 0) != 0;
      in.Frame = ts::at<uint32_t>(c.pre_dump("frame"), 0);

      Replay q;
      q.chk = &chk, q.frame = f;
      auto tg = inside(targets, c);
      q.target = tg.empty() ? nullptr : tg.front();
      q.alt = inside(alts, c, 0x111cc94);
      q.gate = inside(gates, c, 0x111ce67);
      q.btn = inside(btns, c, 0x111ce2a);
      q.trig = inside(trigs, c, 0x111ce55);
      q.toLocal = inside(locs, c, 0x13a0dd7);
      for (uint64_t ret : {0x13a07baull, 0x13a0a1full, 0x13a0cb2ull})
        for (auto* w : inside(worlds, c, ret)) q.toWorld.push_back(w);
      std::sort(q.toWorld.begin(), q.toWorld.end(), [](auto* a, auto* b) { return pre_ix(*a) < pre_ix(*b); });
      q.h48 = inside(h48s, c, 0x111d1f5);
      q.pdist = inside(pds, c, 0x111d2a3);
      q.cAnim = inside(cAnims, c, 0x111d3ec);
      q.cA = inside(cAs, c, 0x111d3ff);
      q.cPick = inside(cPicks, c, 0x111d41a);
      q.cB = inside(cBs, c, 0x111d42c);
      q.cB2 = inside(cB2s, c, 0x111d438);
      q.tmRet = (c.post_regs().rax & 0xff) != 0;
      const bool btnCalled = !q.btn.empty();
      const bool btnRet = btnCalled && (q.btn.front()->post_regs().rax & 0xff);
      const bool entityRecorded = !q.gate.empty() || btnCalled;
      const size_t nTrig = q.trig.size();

      TmOut o = TransitionPointLaunch(tm, (uint32_t)r.rdx, (uint32_t)r.r8, in, q);
      nPath[(int)o.Path]++;
      nRet += o.Ret;
      nBtn += btnCalled;
      chk.eq_u32(o.Ret, q.tmRet, "return value", f);
      chk.eq_u32(tm.LastFrame, tm1.LastFrame, "TM +0xa28", f);
      chk.eq_u32(q.entityCalled ? entityRecorded : 0, entityRecorded, "entity lookup reached", f);
      chk.eq_u32(q.trig.size() < nTrig, btnRet, "button check 0x1048c50", f);
      chk.eq_u32((uint32_t)(q.toLocal.size() + q.toWorld.size() + q.h48.size() + q.pdist.size() + q.gate.size() +
                            q.trig.size() + q.alt.size()),
                 0, "unconsumed queries", f);
      if (o.Ret && q.requested && q.reqCls == kClassPointLaunch) {
        const ts::Call* e = nullptr;
        for (auto& x : enters)
          if (pre_ix(x) > post_ix(c)) {
            e = &x;
            break;
          }
        if (!e || e->frame != c.frame) fail(f, "launch without OnEnter in the same frame");
        auto want = e->pre_dump("td");
        auto got = std::span<const uint8_t>((const uint8_t*)&o.Td, sizeof(o.Td));
        chk.eq_bytes(got.subspan(0x24, 0x61), want.subspan(0x24, 0x61), "transition data +0x24..+0x84", f);
        chk.eq_u32(o.Td.F85 & 3, want[0x85] & 3, "transition data +0x85 bits 0-1", f);
        nTd++;
      }
    }
    std::printf("%s: %zu TM calls, %d return 1 (normal %d, hang %d, scaled ledge %d, ledge near %d, ledge far %d, "
                "perch %d), %d button checks, %d transition data compared\n",
                dir.c_str(), tms.size(), nRet, nPath[2], nPath[3], nPath[4], nPath[5], nPath[6], nPath[1], nBtn, nTd);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_tm: no TM calls in the test set\n");
    return 1;
  }
  return rc;
}

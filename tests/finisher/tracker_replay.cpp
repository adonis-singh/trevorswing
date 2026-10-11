// Replay of CanFinish 0xfc4580 and the level 0xfc4500 (port/finisher/tracker.cpp) on the take data/recordings/dev/finisher-4
// (re/specs/enemyreact/finisher_gates.spec, picks.spec, focus.spec): every call the target pick and the graph node
// CanDoFinisherOnTarget made. Per call: the recorded tracker image (hook fin_trk_ok, pre "trk", 0x80 bytes) and the bars
// (edx) go to the port; the result (post rax) and the level (hook fin_trk_level) must match. Answers the port's environment
// takes from the take: the target's WAMTarget flags (+0x108 / +0x10c) from the last wt_upd record of that component (matched
// by its handle at +0x1c) before the call, the blocking behavior from fin_trk_blocker's result. Answers the take does not
// record, so supplied: the health component (a health component whose +0x1a1 byte is set exactly when the recorded level is 0
// and the tracker's state bit 3 is clear), WAMTargetExclude.AllowActiveFinishers (allowed). Every recorded call is a positive
// one (all 10099 return true): the negative decisions are the oracle's.
// Usage: finisher_tracker_replay <recordings dir> <test set file> [session, default dev/finisher-4]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/finisher.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::finisher;

namespace {
struct Replay final : TrackerEnv {
  Switches sw{};
  alignas(16) uint8_t wt[0x150] = {}, health[0x200] = {};
  uint32_t targetHandle = 0, healthHandle = 0;
  bool blocker = false, wtKnown = false;
  const Switches& Globals() override { return sw; }
  Obj Resolve(uint32_t h) override {
    if (h == targetHandle && wtKnown) return wt;
    if (h == healthHandle) return health;
    return nullptr;
  }
  bool IsHealth(Obj) override { return true; }
  uint8_t HealthLocked(Obj) override { return health[0x1a1]; }
  float HealthMax(Obj) override { __builtin_trap(); }
  float HealthNow(Obj) override { __builtin_trap(); }
  float HealthFraction(Obj) override { __builtin_trap(); }
  float HealthPhase(Obj) override { __builtin_trap(); }
  Obj ResolveSelf(Obj) override { __builtin_trap(); }
  bool HealthDead(Obj) override { __builtin_trap(); }
  uint8_t HealthByte100(Obj) override { __builtin_trap(); }
  uint32_t TargetFlagsLow(Obj) override { return ts::at<uint32_t>({wt, sizeof wt}, 0x108); }
  uint32_t TargetFlagsHigh(Obj) override { return ts::at<uint32_t>({wt, sizeof wt}, 0x10c); }
  uint32_t TargetPartHandle(Obj) override { __builtin_trap(); }
  bool PartHas(Obj, int) override { __builtin_trap(); }
  bool BlockingBehavior(Actor, bool) override { return blocker; }
  bool AllowActiveFinishers(Actor, uint8_t* allow) override { return *allow = 1, true; }
  bool Hostile(Actor, Actor) override { __builtin_trap(); }
  bool NearGroundActor(Actor) override { __builtin_trap(); }
  Obj Comp5ea5b0(Actor) override { __builtin_trap(); }
  bool Test4b1010(Obj) override { __builtin_trap(); }
  float UserThreshold(const wamuser::HeroWAMUser&) override { __builtin_trap(); }
  Obj BotWeaponActor(Obj) override { __builtin_trap(); }
  Obj FindWeaponComponent(Obj) override { __builtin_trap(); }
  Obj Weapon760810(Obj) override { __builtin_trap(); }
  float WeaponPercent(Obj) override { __builtin_trap(); }
  int BotKind(Obj) override { __builtin_trap(); }
  bool BotIsType(Obj, int) override { __builtin_trap(); }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/finisher-4");
  ts::Checker k{"finisher_tracker_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"fin_trk_ok", "fin_trk_level", "fin_trk_blocker", "wt_upd"});
  const auto oks = rec.calls("fin_trk_ok"), levels = rec.calls("fin_trk_level"), blockers = rec.calls("fin_trk_blocker"),
             wts = rec.calls("wt_upd");
  // WAMTarget components by handle (+0x1c), in call order.
  std::map<uint32_t, std::vector<const ts::Call*>> byHandle;
  for (const auto& w : wts) byHandle[ts::at<uint32_t>(w.pre_dump("c"), 0x1c)].push_back(&w);
  size_t li = 0, bi = 0, calls = 0, noWt = 0, finishTrue = 0, levelTwo = 0, blocked = 0;
  for (const auto& c : oks) {
    // The nested level and blocker calls of this call: the same thread, between its pre and post.
    while (li < levels.size() && levels[li].post->qpc < c.pre->qpc) ++li;
    while (bi < blockers.size() && blockers[bi].post->qpc < c.pre->qpc) ++bi;
    const bool hasLevel = li < levels.size() && levels[li].post->tid == c.pre->tid && levels[li].post->qpc <= c.post->qpc;
    const bool hasBlocker = bi < blockers.size() && blockers[bi].post->tid == c.pre->tid && blockers[bi].post->qpc <= c.post->qpc;
    alignas(16) Tracker t;
    const auto trk = c.pre_dump("trk");
    std::memcpy(t.b, trk.data(), sizeof t.b);
    const uint32_t bars = uint32_t(c.pre_regs().rdx);
    const bool want = (c.post_regs().rax & 0xff) != 0;
    Replay r;
    r.targetHandle = t.target();
    r.healthHandle = t.health();
    // The WAMTarget component: the last record of that handle before this call.
    const auto it = byHandle.find(t.target());
    if (it != byHandle.end()) {
      const ts::Call* best = nullptr;
      for (const ts::Call* w : it->second)
        if (w->pre->qpc < c.pre->qpc) best = w;
      if (best) {
        const auto comp = best->pre_dump("c");
        std::memcpy(r.wt, comp.data(), std::min(sizeof r.wt, comp.size()));
        r.wtKnown = true;
      }
    }
    if (!r.wtKnown) ++noWt;
    if (hasBlocker) r.blocker = blockers[bi].post_regs().rax != 0;
    uint32_t recordedLevel = t.at<uint32_t>(Tracker::kLevel);
    if (hasLevel) recordedLevel = uint32_t(levels[li].post_regs().rax);
    r.health[0x1a1] = recordedLevel == 0 && !(t.at<uint8_t>(Tracker::kState) & 8);
    if (hasLevel) k.eq_u32(Level(t, r), recordedLevel, "0xfc4500 level", c.frame);
    if (r.wtKnown) {
      k.eq_u32(CanFinish(t, bars, r), want, "0xfc4580 CanFinish", c.frame);
      finishTrue += want;
    }
    levelTwo += recordedLevel == 2;
    blocked += r.blocker;
    ++calls;
  }
  std::fprintf(stderr, "%zu CanFinish calls replayed (%zu true, level 2 on %zu, blocked %zu); %zu without a recorded WAMTarget\n", calls,
               finishTrue, levelTwo, blocked, noWt);
  return k.report();
}

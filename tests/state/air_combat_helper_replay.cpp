// Replay of the hero's air combat helper (port/state/air_combat_helper.cpp) on takes recorded with re/specs/enemyreact/air_combat_motion.spec (the hac_*
// and acm_* hooks). Each call of the helper's entry points is replayed on the helper image the take holds before it, with the engine's answers
// read from the calls inside it, and compared with the image after and with the params the hero's AirCombatMotion got (acm_init):
//  - hac_hit 0x10533b0 and hac_enter_a 0x1053560 (inside them the pick 0x1052f30, the count entries 0x1ee2fc0, the builder 0x1052b40 and the copy to the
//    target), hac_enter_b 0x10536a0 (with 0x1053210, the pick and 0x1053dd0), hac_exit 0x10537b0, hac_3dd0 0x1053dd0 alone.
//  - What the take gives the replay: the helper before and after, the arguments, the config (the scalars, the default cushion, the count entries the
//    walk visited with the curve nodes), the entry the exe picked (its bytes, nodes, cushion type), the hero's fall speed, 0x1053210's answer, whether the
//    target got a copy, the mover's +0x6dc at the exit. The node types are the classes of the nodes' vtables (re/rtti.py).
//  - What it cannot tell: the hit record (0xfbe2c0's object: its +0xd0 bit 0, +0x60 / +0x68, [+0x90]+0x1f2 / +0x451) is not dumped, so the
//    record's fields are those the helper's output implies (flag 3 for the hit means bit 0 set; the target and the no-target byte of the enter);
//    the WAM selector match is "the entry the exe picked"; the entries before it are placeholders (disabled), so the pick's index and its filters are
//    checked for the picked entry only; the entries after it, and every entry the exe did NOT pick, are not in the take.
// Usage: state_air_combat_helper_replay <recordings dir> [session ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/air_combat_helper.h"
#include "recording.h"

using namespace msm2;

namespace {
[[noreturn]] void Die(const std::string& what) {
  std::fprintf(stderr, "state_air_combat_helper_replay: %s\n", what.c_str());
  std::exit(2);
}
// The classes of the nodes' vtables (re/rtti.py vt, image RVAs).
uint32_t CurveType(uint64_t vt) {
  switch (vt) {
    case 0x57bfe60: return 0x7c95d2b7;  // AirCombatMotionHeightEaseIn
    case 0x57bfed8: return 0xafaab1f0;  // AirCombatMotionHeightEaseOut
    case 0x57c00b8: return 0xafb071d8;  // AirCombatMotionGravity
    case 0x57bfde8: return kAirCombatMotionBase;
  }
  Die("a curve node of an unknown class, vtable " + std::to_string(vt));
}
uint32_t RampType(uint64_t vt) {
  switch (vt) {
    case 0x57bff50: return kAirCombatCushionBase;
    case 0x57bffc8: return 0xd47b6d68;  // AirCombatGroundCushionNone
    case 0x57c0040: return 0x52e7b3dd;  // AirCombatGroundCushionSimple
  }
  Die("a cushion node of an unknown class, vtable " + std::to_string(vt));
}
// A dump of a call, or none when the game could not read it (a null pointer).
std::optional<std::span<const uint8_t>> Dump(const ts::Call& c, int phase, const char* label) {
  const ts::CallRecord* cr = phase ? c.post : c.pre;
  if (!cr) return std::nullopt;
  for (const auto& def : c.hook->dumps) {
    if (def.phase != phase || def.label != label) continue;
    for (const auto& d : cr->dumps)
      if (d.id == def.id) return d.ok ? std::optional<std::span<const uint8_t>>(d.data) : std::nullopt;
  }
  Die(std::string("hook ") + c.hook->name + " has no dump " + label);
}
template <class T> T At(std::span<const uint8_t> d, size_t off) { return ts::at<T>(d, off); }

struct Ev {
  const ts::Call* call;
  int kind;
  uint64_t t0, t1;
};
enum Kind { kHit, kEnterA, kEnterB, kExit, kAdd, kFlag, kPick, kSet, kCfg, kCfgAt, kF154, kStep, kInit, kCopy, kUpdate };
}  // namespace

int main(int argc, char** argv) {
  ts::Checker k{"state_air_combat_helper_replay"};
  std::vector<std::string> sessions;
  for (int i = 2; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/aircombat-1"};
  size_t nHit = 0, nEnterA = 0, nEnterB = 0, nExit = 0, nAdd = 0, nBuilt = 0, nParamsOk = 0, nCopies = 0, nSteps = 0, nStepsChecked = 0, nNoOps = 0, nPickIndex = 0, nCounts = 0;
  for (const auto& name : sessions) {
    const ts::Recording rec = ts::Recording::load(
        std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name,
        {"hac_hit", "hac_enter_a", "hac_enter_b", "hac_exit", "hac_3dd0", "hac_3210", "hac_pick", "hac_set", "hac_cfg", "hac_cfg_at", "hac_f154", "hac_step",
         "acm_init", "acm_copy", "acm_update"});
    std::vector<Ev> evs;
    const std::pair<const char*, int> hooks[] = {{"hac_hit", kHit}, {"hac_enter_a", kEnterA}, {"hac_enter_b", kEnterB}, {"hac_exit", kExit}, {"hac_3dd0", kAdd},
                                                 {"hac_3210", kFlag}, {"hac_pick", kPick}, {"hac_set", kSet}, {"hac_cfg", kCfg}, {"hac_cfg_at", kCfgAt},
                                                 {"hac_f154", kF154}, {"hac_step", kStep}, {"acm_init", kInit}, {"acm_copy", kCopy}, {"acm_update", kUpdate}};
    static std::vector<ts::Call> store[16];
    for (const auto& [hook, kind] : hooks) {
      store[kind] = rec.calls(hook);
      for (const ts::Call& c : store[kind]) evs.push_back({&c, kind, c.pre ? c.pre->qpc : c.post->qpc, c.post ? c.post->qpc : c.pre->qpc});
    }
    std::sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.t0 < b.t0; });
    // the config's scalars: the same in every call
    AirCombatConfig base;
    bool haveCfg = false;
    std::vector<uint8_t> cfgBytes;
    for (const Ev& e : evs) {
      if (e.kind != kCfg) continue;
      const auto cfg = *Dump(*e.call, 1, "cfg");
      if (!haveCfg) {
        haveCfg = true;
        cfgBytes.assign(cfg.begin(), cfg.end());
        base.resetMoveCountForFlyers = cfg[0x30] != 0;
        base.noMeleeResetTime = At<float>(cfg, 0x34);
        const auto c58 = *Dump(*e.call, 1, "c58");
        base.defaultCushion = AirCombatRampNode{RampType(At<uint64_t>(c58, 0) - rec.image_base), At<uint32_t>(c58, 8), At<uint32_t>(c58, 0xc)};
      }
      // (+0x58 is the node's pointer, which differs by call only if the config is rebuilt)
      k.eq_bytes(cfg.subspan(0x30, 0x30), std::span<const uint8_t>(cfgBytes).subspan(0x30, 0x30), "the config is one object (0x107d240)", e.call->frame);
    }
    if (!haveCfg) Die("no config read in the take");
    const uint32_t countTotal = At<uint32_t>(std::span<const uint8_t>(cfgBytes), 0x50);

    struct Env final : AirCombatHelperEnv {
      AirCombatConfig cfg;
      bool recordExists = false, copyInWindow = false, flagAsked = false, flagYes = false, cfgAsked = false, hasFall = false;
      AirCombatRecord rec{};
      float fall = 0, mover = 0, step = 0;
      uint32_t handle = 0;
      int adds = 0, copies = 0, ends = 0, removes = 0;
      uint8_t params[0x90] = {};
      const AirCombatConfig* Config() override { return cfgAsked = true, &cfg; }
      const std::vector<AirCombatMoveEntry>* Overrides(uint32_t) override { return nullptr; }
      const AirCombatRecord* Record(uint32_t) override { return recordExists ? &rec : nullptr; }
      bool WamMatches(const AirCombatRecord&, const AirCombatMoveEntry& e) override { return &e == pickedEntry; }
      float HeroFallSpeed() override {
        if (!hasFall) Die("the hero's fall speed is asked for (not in the window)");
        return fall;
      }
      void RemoveComponent(uint32_t) override { ++removes; }
      uint32_t AddComponent(const uint8_t* p) override { return ++adds, std::memcpy(params, p, 0x90), handle; }
      bool TargetHasCharacter(uint32_t t) override { return t != 0 && copyInWindow; }
      void CopyToTarget(uint32_t) override { ++copies; }
      bool TargetFlags(uint32_t t, uint32_t* a, uint32_t* b) override {
        flagAsked = true;
        if (!t) return false;
        *a = 0, *b = flagYes ? 1u << 29 : 0;
        return true;
      }
      bool ComponentStep(uint32_t, float* s) override { return *s = step, true; }
      void EndComponent(uint32_t) override { ++ends; }
      void ReleaseCurveB(uint32_t) override {}
      void ReleaseTargetCurveB(uint32_t) override {}
      float MoverField6dc() override { return mover; }
      const AirCombatMoveEntry* pickedEntry = nullptr;
    };
    const auto curveOf = [&](std::optional<std::span<const uint8_t>> d) -> std::optional<AirCombatCurveNode> {
      if (!d) return std::nullopt;
      AirCombatCurveNode n{};
      n.type = CurveType(At<uint64_t>(*d, 0) - rec.image_base);
      n.enabled = (*d)[8];
      n.f10 = At<float>(*d, 0x10), n.f14 = At<float>(*d, 0x14), n.f18 = At<float>(*d, 0x18), n.f1c = At<uint32_t>(*d, 0x1c), n.f20 = At<float>(*d, 0x20);
      return n;
    };
    const auto rampOf = [&](std::optional<std::span<const uint8_t>> d) -> std::optional<AirCombatRampNode> {
      if (!d) return std::nullopt;
      return AirCombatRampNode{RampType(At<uint64_t>(*d, 0) - rec.image_base), At<uint32_t>(*d, 8), At<uint32_t>(*d, 0xc)};
    };
    // hero's component handle seen last, for the step getter's check
    uint32_t lastHandle = 0;
    for (size_t ei = 0; ei < evs.size(); ++ei) {
      const Ev& top = evs[ei];
      if (top.kind == kStep) {
        ++nSteps;
        const float out = At<float>(*Dump(*top.call, 1, "out"), 0);
        // the component's step is its +0xd8 as the last update of it left it
        const ts::Call* upd = nullptr;
        for (size_t j = ei; j-- > 0;)
          if (evs[j].kind == kUpdate && evs[j].call->post && At<uint32_t>(*Dump(*evs[j].call, 1, "comp"), 0x1c) == lastHandle && lastHandle) {
            upd = evs[j].call;
            break;
          }
        if (upd) {
          k.eq_f32(out, At<float>(*Dump(*upd, 1, "comp"), 0xd8), "0x1053150: the step is the component's +0xd8 after its last update", top.call->frame);
          ++nStepsChecked;
        }
        continue;
      }
      if (top.kind != kHit && top.kind != kEnterA && top.kind != kEnterB && top.kind != kExit && top.kind != kAdd) continue;
      const ts::Call& call = *top.call;
      const auto inWindow = [&](int kind) {
        std::vector<const Ev*> out;
        for (const Ev& e : evs)
          if (e.kind == kind && e.t0 >= top.t0 && e.t0 <= top.t1 && &e != &top) out.push_back(&e);
        return out;
      };
      const auto helperPre = *Dump(call, 0, "helper"), helperPost = *Dump(call, 1, "helper");
      uint8_t h[0x90];
      std::memcpy(h, helperPre.data(), 0x90);
      if (At<uint32_t>(helperPre, 0x58) != 0) Die("an override object in the take (helper +0x58)");
      if (top.kind != kAdd) lastHandle = At<uint32_t>(helperPost, 0x50);
      Env env;
      env.cfg = base;
      const auto picks = inWindow(kPick), sets = inWindow(kSet), flags = inWindow(kFlag), f154 = inWindow(kF154), inits = inWindow(kInit), copiesIn = inWindow(kCopy);
      env.copyInWindow = !copiesIn.empty();
      env.handle = At<uint32_t>(helperPost, 0x50);
      if (!f154.empty()) env.hasFall = true, env.fall = f154[0]->call->post_regs().xmm_f(0);
      if (!flags.empty()) env.flagYes = (flags[0]->call->post_regs().rax & 0xff) != 0;
      // the entry the exe picked, with its nodes
      int pickIndex = 0;
      if (!picks.empty() && (top.kind == kHit || top.kind == kEnterA || top.kind == kEnterB)) {
        const ts::Call& pk = *picks[0]->call;
        if (pk.post_regs().rax != 0) {
          const auto eb = *Dump(pk, 1, "entry");
          AirCombatMoveEntry e;
          e.enabled = eb[0x18], e.applyMoveCount = eb[0x19];
          e.count1c = At<int32_t>(eb, 0x1c), e.count20 = At<int32_t>(eb, 0x20);
          e.ignoreVsFlyers = eb[0x24];
          e.moveCount = At<int32_t>(eb, 0x28), e.maxFallSpeed = At<float>(eb, 0x2c);
          e.fallOverride = eb[0x38], e.fallHold = At<float>(eb, 0x3c), e.fallBlend = At<float>(eb, 0x40);
          e.move = AirCombatMoveNode{kAirCombatMoveWAM, 0, 1};  // (the closure 0x1052a90 takes only the WAM kind)
          if (At<uint64_t>(eb, 0x58)) e.moveMotion = curveOf(Dump(pk, 1, "e58"));
          if (At<uint64_t>(eb, 0x68)) e.impactMotion = curveOf(Dump(pk, 1, "e68"));
          if (At<uint64_t>(eb, 0x78)) e.cushion = rampOf(Dump(pk, 1, "e78"));
          e.cushionType = At<uint64_t>(eb, 0x80) ? At<uint32_t>(*Dump(pk, 1, "e80"), 8) : 0;
          if (top.kind != kEnterB) pickIndex = int(At<uint32_t>(helperPost, 0x70));
          if (pickIndex < 0) Die("a picked entry with index -1");
          AirCombatMoveEntry placeholder;
          placeholder.enabled = false;
          for (int j = 0; j < pickIndex; ++j) env.cfg.moves.push_back(placeholder);
          env.cfg.moves.push_back(e);
          env.pickedEntry = &env.cfg.moves.back();
          ++nPickIndex;
        }
      }
      // the count entries the walk visited, as many as the config holds
      env.cfg.counts.assign(countTotal, AirCombatCountEntry{INT32_MAX, std::nullopt});
      for (const Ev* ce : inWindow(kCfgAt)) {
        const uint32_t index = uint32_t(ce->call->pre_regs().rdx);
        if (index >= countTotal) Die("a count entry past the config's end");
        const auto eb = *Dump(*ce->call, 1, "e");
        env.cfg.counts[index].maxHitCount = At<int32_t>(eb, 0x18);
        env.cfg.counts[index].moveMotion = At<uint64_t>(eb, 0x20) ? curveOf(Dump(*ce->call, 1, "e20")) : std::nullopt;
        ++nCounts;
      }
      // the record, as far as the helper's output implies it
      const bool innerRan = !picks.empty() || !flags.empty() || !sets.empty();
      env.recordExists = innerRan;
      if (top.kind == kHit) {
        const uint8_t byteArg = uint8_t(At<uint64_t>(*Dump(call, 0, "stk"), 0));
        if (!sets.empty()) {
          const uint32_t f = uint32_t(sets[0]->call->pre_regs().rdx), flagsArg = At<uint32_t>(*Dump(*sets[0]->call, 0, "stk"), 8);
          (void)f;
          k.eq_u32(flagsArg == 7 || (flagsArg == 3 && !byteArg), 1, "0x10533b0: the builder's flags are 7, or 3 with the byte clear", call.frame);
          env.rec.flags = flagsArg == 3 ? 1 : 0;
        }
        AirCombatHit(h, uint32_t(call.pre_regs().rdx), uint32_t(call.pre_regs().r8), uint32_t(call.pre_regs().r9), byteArg, env);
        ++nHit;
      } else if (top.kind == kEnterA) {
        if (!sets.empty()) {
          const uint32_t flagsArg = At<uint32_t>(*Dump(*sets[0]->call, 0, "stk"), 8);
          k.eq_u32(flagsArg, (uint32_t(call.pre_regs().r8 & 0xff) << 4) + 6, "0x1053560: the builder's flags", call.frame);
        }
        AirCombatEnterA(h, uint32_t(call.pre_regs().rdx), uint8_t(call.pre_regs().r8), env);
        ++nEnterA;
      } else if (top.kind == kEnterB) {
        env.rec.count = At<uint32_t>(helperPost, 0x64) ? 1 : 0;
        env.rec.target = At<uint32_t>(helperPost, 0x64);
        env.rec.noTarget = At<uint32_t>(helperPost, 0x7c) == At<uint32_t>(helperPre, 0x7c) + 1 ? 0 : 1;
        AirCombatEnterB(h, uint32_t(call.pre_regs().rdx), env);
        ++nEnterB;
      } else if (top.kind == kExit) {
        env.mover = At<float>(*Dump(call, 0, "mover"), 0x1c);
        AirCombatExit(h, env);
        ++nExit;
      } else {
        AirCombatAddMoves(h, int32_t(call.pre_regs().rdx), env);
        ++nAdd;
      }
      k.eq_bytes({h, 0x90}, helperPost, "the helper after the call", call.frame);
      if (!innerRan && (top.kind == kHit || top.kind == kEnterA || top.kind == kEnterB)) ++nNoOps;
      // the params the hero's component got
      if (!sets.empty()) {
        if (inits.empty()) Die("a builder call without the component's vf0");
        uint8_t want[0x90], got[0x90];
        std::memcpy(want, Dump(*inits[0]->call, 0, "params")->data(), 0x90);
        std::memcpy(got, env.params, 0x90);
        for (int j : {0x2a, 0x2b, 0x4e, 0x4f, 0x72, 0x73, 0x7d, 0x7e, 0x7f, 0x85, 0x86, 0x87}) want[j] = got[j] = 0;  // the stack's, not the builder's
        k.eq_bytes({got, 0x90}, {want, 0x90}, "the hero's params from the take's entry and nodes (acm_init)", call.frame);
        k.eq_u32(uint32_t(env.adds), 1, "one component added", call.frame);
        k.eq_u32(uint32_t(env.copies), uint32_t(copiesIn.size()), "the copy to the target", call.frame);
        ++nBuilt, nParamsOk += std::memcmp(want, got, 0x90) == 0, nCopies += env.copies;
      } else {
        k.eq_u32(uint32_t(env.adds), 0, "no component added", call.frame);
      }
    }
  }
  std::fprintf(stderr,
               "hits %zu, enter A %zu, enter B %zu, exits %zu, 0x1053dd0 alone %zu (no-ops: the record absent %zu); builder runs %zu (params equal %zu, copies to the target %zu); "
               "picked entries %zu, count entries visited %zu; step getter calls %zu (checked against the component %zu)\n",
               nHit, nEnterA, nEnterB, nExit, nAdd, nNoOps, nBuilt, nParamsOk, nCopies, nPickIndex, nCounts, nSteps, nStepsChecked);
  if (!nHit || !nBuilt) Die("no hit or builder run in the takes");
  return k.report();
}

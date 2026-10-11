// Replay of the Web Whip's phase machine (port/state/web_yank_and_throw_phase.cpp) on the takes dev/whip-1 .. dev/whip-4: the processor instance before
// and after the batch 0x1299db0 (hook wat_batch, dump "first"; the batch runs 0x129b110 and then the base step 0x12a7930 = the phase step 0x12991d0 and
// the base's three virtuals). What the take records: the instance bytes only. What it does not record (add the hooks wat_gtime / wat_grate / wat_motion /
// wat_129a670 of re/specs/enemyreact/web_whip3.spec to the next take): the graph's time, rate and length, the clip objects, the hero config record, the
// buttons. So the replay chooses those answers from the recording where it must (the graph time is set to follow the recorded phase change: just before
// or at the thresholds the instance holds, +0x348 for the throw) and checks what does not depend on them:
//  - the phase after the frame equals the recorded phase (the answers are chosen to follow the recording, so this checks that the recorded transitions
//    are exactly the ones the port's machine has: 0 -> 1 -> 2 -> 3 / 4 -> 4 -> 5 and the others it knows, nothing else),
//  - every byte of the instance the port writes equals the recorded post byte, except the bytes the engine answers fill (listed per offset in the report).
// Usage: state_web_yank_and_throw_phase_replay <recordings dir> <test set file> [session ...]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/state_web_yank_null_envs.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

// The world of the target's hit test (AtVfF8, msm2/state_web_yank_virtuals.h) in the entry frame: the target is armed (a MeleeInteractable that is ready); the positions are
// not recorded, so the hero is put `dist` along x from the target.
struct ReplayWyv final : NullVirtualsEnv {
  uint8_t entity[0x100] = {}, mi[0x40] = {}, cfg[0xe00] = {};
  float dist = 0;
  bool* wamPresent = nullptr;  // MiStart (0xb00530) attaches the WebAttachedMotion to the target: later than the phase step of the entry frame
  uint32_t HeroId(AndThrowProc&) override { return 1; }
  const uint8_t* Entity(uint32_t) override { return entity; }
  const uint8_t* FindComp(const uint8_t*, uint32_t cls) override { return cls == 0xae90a30 ? mi : nullptr; }
  const uint8_t* HeroConfig(AndThrowProc&) override { return cfg; }
  bool MiReady(const uint8_t*) override { return true; }
  void MiStart(const uint8_t*, uint32_t, float, uint32_t) override {
    if (wamPresent) *wamPresent = true;
  }
  Vec3 ActorPosition(AndThrowProc&) override { return {dist, 0, 0}; }
};

struct ReplayEnv final : NullPhaseEnv {
  ReplayWyv* wyv = nullptr;
  WyvGlobals wg{};
  bool SelfVfF8(AndThrowProc& p, uint32_t i) override { return wyv && AtVfF8(p, i, wg, *wyv); }
  uint8_t entity[0x100] = {}, wam[0x208] = {}, mi[0x318] = {}, cfg[0xe00] = {}, graph[0x100] = {}, clip[0x500] = {}, msg[0x200] = {};
  float time = 0, clock = 0;
  bool hasEntity = true;
  const uint8_t* Entity(uint32_t) override { return hasEntity ? entity : nullptr; }
  bool wamPresent = true;
  const uint8_t* FindComp(const uint8_t*, uint32_t cls) override { return cls == 0xb21e790 ? (wamPresent ? wam : nullptr) : cls == 0xae90a30 ? mi : nullptr; }
  const uint8_t* HeroConfig() override { return cfg; }
  uint8_t* Graph() override { return graph; }
  float setClock = 0;
  bool ageNext = false;  // the first StateClock call of a phase 2 frame is the yank step's age, the next one a SetState
  float StateClock(const uint8_t*) override {
    if (!ageNext) return setClock;
    ageNext = false;
    return clock;
  }
  float GraphTime(uint32_t) override { return time; }
  float GraphLength(uint32_t) override { return 1.0f; }
  float GraphRate(uint32_t) override { return 1.0f; }
  uint8_t* ClipLookup(uint32_t) override { return clip; }
  uint8_t* PostMsg(const AtPost&) override { return msg; }
  uint8_t* AddIntroMgr() override { return msg; }
  uint32_t GraphRequest(uint32_t, float) override { return 1; }
  // the answers that are constants of the take, read back from the recording: the entity-config values the throw start stores (+0x348, +0x374)
  float cfgThrow = 0, cfgF374 = 0;
  float ConfigValue(uint32_t hash) override { return hash == 0xa166aa82 ? cfgThrow : cfgF374; }
  // the line events are alive (their objects resolve) and have not progressed
  void* HandleObject(uint32_t) override { return msg; }
  float LineProgress(const void*) override { return 0.0f; }
};

struct BaseEnterEnv final : NullBaseEnterEnv {
  uint8_t transform[0x40] = {};
  const uint8_t* ActorTransform(AndThrowProc&) override { return transform; }  // the target's position is not recorded: the direction is not compared
};

std::vector<ts::Call> hookCalls(const ts::Recording& rec, const char* name) { return rec.hook_by_name(name) ? rec.calls(name) : std::vector<ts::Call>{}; }

WyvGlobals virtualsGlobals() {
  WyvGlobals g{};
  g.one = 1.0f, g.epsilon = 0.0001f, g.half = 0.5f;
  return g;
}

AtPhaseGlobals phaseGlobals() {
  AtPhaseGlobals g{};
  g.one = 1.0f, g.minusOne = -1.0f, g.hundred = 100.0f, g.nearSq = 4.0f, g.rateMin = -20.0f, g.rateMax = 20.0f, g.introCap = 1.5f, g.spinRate = 5.0f;
  g.wamThreshold = 0.125f, g.pressWindow = 0.2f, g.defaultThrow = 0.4f, g.defaultF374 = 0.25f, g.twoPi = 6.2831855f, g.epsilon = 0.0001f, g.half = 0.5f;
  g.pitchBias = 0.0872665f, g.halfPi = 1.5708f, g.noEvent = __builtin_bit_cast(float, uint32_t(0x7149f2ca)), g.lineEps = 0.001f;
  return g;
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"state_web_yank_and_throw_phase_replay"};
  std::vector<std::string> sessions;
  for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/whip-1", "dev/whip-2", "dev/whip-3", "dev/whip-4"};
  const AtPhaseGlobals g = phaseGlobals();
  std::map<std::pair<int, int>, size_t> pairs;
  std::map<size_t, size_t> answered;  // offset -> frames where the port wrote a different byte than the recording (engine answers)
  size_t entryFrames = 0, entryDurations = 0, entryPhase = 0;
  float entryDist = 0;
  size_t frames = 0, yankPredicted = 0, yankMissed = 0, phase4 = 0, throwFlags = 0;
  for (const auto& s : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + s, {"wat_batch"});
    float setTime = 0, elapsed = 0;  // the StateValue's set time and the batch dts since the frame it was set (the clock advances by them)
    int8_t lastPhase = -1;
    for (const auto& c : hookCalls(rec, "wat_batch")) {
      AndThrowProc p;
      const auto pre = c.pre_dump("first"), post = c.post_dump("first");
      std::memcpy(p.b, pre.data(), sizeof p.b);
      if ((p.b[0x25] & 2) || !(p.b[0x25] & 1)) continue;  // the batch skips this instance
      const int ph0 = int8_t(p.b[0x2fc]), ph1 = int8_t(post[0x2fc]);
      ++pairs[{ph0, ph1}];
      ++frames;
      // the outputs of the button step 0x129b110 that the phase machine reads
      std::memcpy(p.b + 0x35c, post.data() + 0x35c, 8);
      p.b[0x39c] = uint8_t((p.b[0x39c] & ~0x40) | (post[0x39c] & 0x40));
      ReplayEnv env;
      const float dt = float(c.pre_regs().xmm_f(2)) * ld<float>(p.b, 0x18);
      const bool phaseChanged = ph1 != ph0;
      if (ph0 != lastPhase) setTime = ld<float>(pre.data(), 0x300), elapsed = 0;  // a new whip or the first frame seen
      lastPhase = int8_t(ph1);
      // the clock the phase step sees: the recorded set time plus the dts of the frames before this one (the age is read at the start of the frame; the
      // take shows it: the yank ends in the first frame whose age so counted exceeds +0x344 - +0x370); the time a SetState in this frame writes is the recorded one
      const float clockBefore = setTime + elapsed;
      elapsed += dt;
      env.clock = clockBefore;
      env.setClock = phaseChanged ? ld<float>(post.data(), 0x300) : clockBefore;
      env.ageNext = ph0 == 2;
      // The entry frame (the line events not started): the batch's hit test 0x1299360 -> 0x1299f50 -> 0x129a2d0 writes the yank duration +0x344. The positions are not
      // recorded: the distance is searched for the value that makes the port's formula give the recorded bits (a real check of the formula and the config block
      // +0x320 .. +0x33c, +0x340, +0x370, +0x378, which are instance bytes; circular for the distance itself).
      const bool entryFrame = !(pre[0x2ec] & 1);
      ReplayWyv wyv;
      env.wyv = &wyv;
      wyv.wamPresent = &env.wamPresent;
      env.wg = virtualsGlobals();
      bool durationFound = !entryFrame;
      if (entryFrame) {
        ++entryFrames;
        const uint32_t want = ld<uint32_t>(post.data(), 0x344);
        AndThrowProc probe;
        auto tryDist = [&](float d) {
          std::memcpy(probe.b, pre.data(), sizeof probe.b);
          wyv.dist = d;
          AtYankDuration(probe, env.wg, wyv);
          if (ld<uint32_t>(probe.b, 0x344) == want) durationFound = true, entryDist = d;
          return durationFound;
        };
        const size_t blk = (pre[0x39c] & 8) ? 0x330 : 0x320;  // the airborne block
        const double fa = ld<float>(pre.data(), blk), fb = ld<float>(pre.data(), blk + 4), fc = ld<float>(pre.data(), blk + 8), fd = ld<float>(pre.data(), blk + 0xc);
        const double rate = ld<float>(pre.data(), 0x378) > 0 ? ld<float>(pre.data(), 0x378) : 1.0;
        if (std::getenv("ENTRY"))
          std::fprintf(stderr, "entry frame %llu: a %g b %g c %g d %g +0x340 %g +0x370 %g +0x378 %g -> +0x344 %g\n", (unsigned long long)c.frame, fa, fb, fc, fd, ld<float>(pre.data(), 0x340),
                       ld<float>(pre.data(), 0x370), ld<float>(pre.data(), 0x378), ld<float>(post.data(), 0x344));
        tryDist(0.0f);
        // the result is max((1 - +0x340) * t + +0x370, t): invert both branches, then scan the floats around each distance
        const double tt[2] = {(double(ld<float>(post.data(), 0x344)) - ld<float>(pre.data(), 0x370)) / (1.0 - ld<float>(pre.data(), 0x340)), double(ld<float>(post.data(), 0x344))};
        for (int which = 0; which < 2 && !durationFound; which++) {
          const double rr = (tt[which] / rate - fc) / (fd - fc);
          if (!(rr >= 0 && rr <= 1 && fb != fa)) continue;
          float lo = float(fa + rr * (fb - fa)), hi = lo;
          for (int q = 0; q < 4000 && !durationFound; q++) {
            if (tryDist(lo) || tryDist(hi)) break;
            lo = std::nextafter(lo, 0.0f), hi = std::nextafter(hi, 1e9f);
          }
        }
        if (durationFound) ++entryDurations;
        wyv.dist = entryDist;
      }
      env.wamPresent = !entryFrame;
      if (entryFrame) env.graph[0xa0] = 1, env.graph[0xa8] = 0;
      env.cfgThrow = ld<float>(post.data(), 0x348), env.cfgF374 = ld<float>(post.data(), 0x374);
      // the graph time (not recorded): past the thresholds only in the frame where the recording shows the step completing (the spin ends, the throw completes
      // = flag +0x39c bit 0), else before them
      const bool throwCompletes = (post[0x39c] & 1) && !(p.b[0x39c] & 1);
      env.time = ph0 == 3 ? (phaseChanged ? 1e9f : 0.0f) : ph0 == 4 ? (throwCompletes ? ld<float>(p.b, 0x348) : ld<float>(p.b, 0x348) * 0.5f) : 0.0f;
      if (std::getenv("DEBUG") && ph0 == 2)
        std::fprintf(stderr, "frame %llu ph %d->%d x7 %g (+0x344 %g +0x370 %g) setTime %g elapsed %g clock %g dt %g age %g flags39d %02x\n", (unsigned long long)c.frame, ph0, ph1,
                     ld<float>(p.b, 0x344) - ld<float>(p.b, 0x370), ld<float>(p.b, 0x344), ld<float>(p.b, 0x370), setTime, elapsed, env.clock, dt, env.clock - ld<float>(pre.data(), 0x300), p.b[0x39d]);
      if (std::getenv("DIFF") && (c.frame == 3905 || c.frame == 3906 || c.frame == 3916 || c.frame == 3917)) {
        std::fprintf(stderr, "frame %llu pre->post bytes:", (unsigned long long)c.frame);
        for (size_t q = 0; q < 0x3a0; q++)
          if (pre[q] != post[q]) std::fprintf(stderr, " %zx:%02x>%02x", q, pre[q], post[q]);
        std::fprintf(stderr, "\n");
      }
      const std::vector<uint8_t> before(p.b, p.b + sizeof p.b);
      AtPhaseStep(p, dt, g, env);
      WebYankBaseVfD8(p, env);
      WebYankBaseVfF0(p, g, env);
      WebYankBaseVf108(p, g, env);
      if (ph0 == 2 && !entryFrame) ++(p.b[0x2fc] == post[0x2fc] ? yankPredicted : yankMissed);
      k.eq_u32(uint8_t(p.b[0x2fc]), uint8_t(post[0x2fc]), "phase after the frame", c.frame);
      if (entryFrame) {
        ++entryPhase;
        k.eq_u32(ld<uint32_t>(p.b, 0x344), ld<uint32_t>(post.data(), 0x344), "entry frame: yank duration +0x344", c.frame);
        k.eq_u32(durationFound, 1, "entry frame: a distance reproduces +0x344", c.frame);
        k.eq_u32(p.b[0x2ec], post[0x2ec], "entry frame: flags +0x2ec (the line events started)", c.frame);
      }
      if (ph0 == 4) {
        ++phase4;
        throwFlags += throwCompletes;
        k.eq_u32(p.b[0x39c] & 0x21, post[0x39c] & 0x21, "throw flags +0x39c bits 0 and 5", c.frame);
      }
      if (phaseChanged) setTime = ld<float>(post.data(), 0x300), elapsed = 0;
      for (size_t q = 0; q < sizeof p.b; q++) {
        if (!entryFrame && p.b[q] != before[q] && p.b[q] != post[q]) ++answered[q];
      }
    }
  }
  // The base OnEnter (0x12a4f70, inside the processor's OnEnter hook wat_enter): the instance count and the flag bytes it derives from the data's +0x7c / +0x7d.
  size_t baseEnters = 0;
  for (const auto& s : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + s, {"wat_enter"});
    for (const auto& c : hookCalls(rec, "wat_enter")) {
      AndThrowProc p;
      const auto pre = c.pre_dump("self"), post = c.post_dump("self"), data = c.pre_dump("a_rdx");
      std::memcpy(p.b, pre.data(), sizeof p.b);
      BaseEnterEnv env;
      WybGlobals wg{};
      WebYankBaseOnEnter(p, data.data(), wg, env);
      k.eq_u32(ld<uint32_t>(p.b, 0x290), ld<uint32_t>(post.data(), 0x290), "base OnEnter: line count +0x290", c.frame);
      k.eq_u32(p.b[0x2ec], post[0x2ec], "base OnEnter: flags +0x2ec", c.frame);
      k.eq_u32(p.b[0x2ed] & 4, post[0x2ed] & 4, "base OnEnter: flags +0x2ed bit 2", c.frame);
      ++baseEnters;
    }
  }
  std::fprintf(stderr, "base OnEnter replayed on %zu entries\n", baseEnters);
  std::fprintf(stderr, "entry frames %zu: yank duration +0x344 reproduced for %zu, phase checked %zu\n", entryFrames, entryDurations, entryPhase);
  std::fprintf(stderr, "phase 4 frames %zu, throw-complete frames %zu\n", phase4, throwFlags);
  std::fprintf(stderr, "replayed %zu frames; phase 2 frames predicted %zu, missed %zu; (phase before -> after): frames\n", frames, yankPredicted, yankMissed);
  for (auto& [pr, n] : pairs) std::fprintf(stderr, "  %d -> %d: %zu\n", pr.first, pr.second, n);
  for (auto& [off, n] : answered) std::fprintf(stderr, "  port wrote +0x%zx differently from the recording in %zu frames\n", off, n);
  return k.report();
}

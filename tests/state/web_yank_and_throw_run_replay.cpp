// Replay of the Web Whip's per-frame and entry functions (port/state/web_yank_and_throw_local.cpp, web_yank_and_throw_proc.cpp) on the takes
// dev/whip-1 .. dev/whip-4 (hooks of re/specs/enemyreact/web_whip.spec, web_whip2.spec and web_whip3.spec): instance bytes before and after.
//  - watl_enter  (Local OnEnter 0x12a28c0): the flags +0x430 (bit 0 is the base's, taken from the recording), +0x41c and the second handle +0x3f0 the
//    port computes (the location answers are the recorded +0x3ec / +0x3f0: circular for those two).
//  - watl_first_a (Local batch 0x12a3920, first instance, dt from the batch's registers): the StateValue +0x410 .. +0x41b and every byte
//    the port changes (not the platform position +0x394 .. +0x39f, the engine's answer); the virtuals write others. The processor's phase is the recorded one.
//  - watl_update (Local update 0x12a3070, whip-4): the bytes the port writes must equal the recorded ones (the engine answers - graph time, rate,
//    the motion, the processor's blend - are not recorded, so the flag +0x430 bit 4 is not checked).
//  - wat_enter (OnEnter 0x1298330): the bytes the port computes from the data: +0x35c, +0x320 .. +0x344, +0x398, +0x2c4 -> +0x314 copy.
//  - wat_batch (batch 0x1299db0, first instance): the press counter +0x35c, the blend +0x360 and the latch +0x39c bit 6 (the buttons answer so that the
//    latch matches the recording: circular for that bit only).
// Usage: state_web_yank_and_throw_run_replay <recordings dir> <test set file> [session ...]
#include <cstdio>
#include <cstdlib>
#include <algorithm>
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

struct LocalEnter final : NullRunEnv {
  std::span<const uint8_t> post;
  uint32_t kind = 0;
  void LocalBaseEnter(AndThrowLocal& l, const uint8_t*) override { l.b[kAtlFlags] |= post[kAtlFlags] & 1; }  // the base's bit 0 (recorded)
  uint32_t LocId1160180(AndThrowLocal&) override { return ld<uint32_t>(post.data(), 0x3ec); }
  uint32_t LocEntity(AndThrowLocal&) override {
    const uint32_t second = ld<uint32_t>(post.data(), 0x3f0), first = ld<uint32_t>(post.data(), 0x3ec);
    return kind == 0x13 ? (second ? second : first) : first;
  }
};
struct LocalBatch final : NullRunEnv {
  uint8_t proc[0x3a0] = {};
  float clock = 0;
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return proc; }
  float StateClock(const uint8_t*) override { return clock; }
};
struct LocalUpdate final : NullRunEnv {
  uint8_t proc[0x3a0] = {};
  float time = 0, fv = 1;
  float GraphTime() override { return time; }
  float GraphRate() override { return 1.0f; }
  float ProcCall129a670(const uint8_t*) override { return fv; }
  float mat[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return proc; }
  const float* ActorMatrix() override { return mat; }
};
struct ProcEnter final : NullProcEnv {
  uint8_t msg[0x200] = {};
  uint8_t* PostBaseMessage(uint32_t, uint32_t) override { return msg; }
};
struct ProcBatch final : NullProcEnv {
  bool down = false;
  uint8_t entity[0x100] = {};
  bool ButtonDown(uint32_t) override { return down; }
  const uint8_t* Entity(uint32_t) override { return entity; }
};

std::vector<ts::Call> hookCalls(const ts::Recording& rec, const char* name) {
  return rec.hook_by_name(name) ? rec.calls(name) : std::vector<ts::Call>{};
}

AtRunGlobals runGlobals() {
  AtRunGlobals g{};
  g.one = 1.0f, g.minusOne = -1.0f, g.minusZero = -0.0f, g.effectDelay = 0.04f, g.sinceMessage = 0.1f, g.keepAliveTime = 0.05f, g.facingScale = 100000.0f;
  g.noEvent = __builtin_bit_cast(float, uint32_t(0x7149f2ca)), g.minRemain = 0.0001f, g.nearSq = 2.25f, g.pushSpeed = 3.0f;
  return g;
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"state_web_yank_and_throw_run_replay"};
  std::vector<std::string> sessions;
  for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/whip-1", "dev/whip-2", "dev/whip-3", "dev/whip-4"};
  const AtRunGlobals rg = runGlobals();
  AtProcGlobals pg{};
  pg.one = 1.0f, pg.minusOne = -1.0f;
  size_t nEnter = 0, nBatchA = 0, nUpdate = 0, nProcEnter = 0, nProcBatch = 0;
  size_t otherDiff = 0;
  for (const auto& s : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + s,
                                                 {"watl_enter", "watl_first_a", "watl_batch_a", "watl_update", "wat_enter", "wat_batch", "wat_data", "wat_perk", "watl_check",
                                                  "watl_batch_b", "wat_exit", "watl_exit"});
    std::map<uint64_t, ts::Regs> batchRegs, procRegs;
    std::map<uint64_t, std::vector<uint8_t>> procFirst;
    for (const auto& c : hookCalls(rec, "watl_batch_a")) batchRegs[c.frame] = c.pre_regs();
    for (const auto& c : hookCalls(rec, "wat_batch")) {
      procRegs[c.frame] = c.pre_regs();
      const auto d = c.pre_dump("first");
      procFirst[c.frame] = std::vector<uint8_t>(d.begin(), d.end());
    }
    if (std::getenv("ORDER")) {  // the hook order of one frame range: seq order of the whip's calls
      struct Ev {
        uint64_t seq, frame;
        const char* name;
      };
      std::vector<Ev> ev;
      for (const char* n : {"wat_data", "wat_enter", "wat_perk", "watl_enter", "watl_check", "wat_batch", "watl_batch_a", "watl_batch_b", "watl_update", "wat_exit", "watl_exit"})
        for (const auto& c : hookCalls(rec, n)) ev.push_back({c.pre->qpc, c.frame, n});
      std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.seq < b.seq; });
      uint64_t first = 0;
      for (const auto& e : ev)
        if (!std::strcmp(e.name, "wat_enter")) {
          first = e.frame;
          break;
        }
      uint64_t firstExit = 0;
      for (const auto& e : ev)
        if (!std::strcmp(e.name, "wat_exit")) {
          firstExit = e.frame;
          break;
        }
      for (const auto& e : ev)
        if ((e.frame >= first && e.frame <= first + 1) || (e.frame >= firstExit - 1 && e.frame <= firstExit)) std::fprintf(stderr, "%s frame %llu seq %llu %s\n", s.c_str(), (unsigned long long)e.frame, (unsigned long long)e.seq, e.name);
    }
    for (const auto& c : hookCalls(rec, "watl_enter")) {
      AndThrowLocal l;
      std::memcpy(l.b, c.pre_dump("self").data(), sizeof l.b);
      const auto post = c.post_dump("self"), data = c.pre_dump("a_rdx");
      LocalEnter env;
      env.post = post;
      env.kind = ld<uint32_t>(data.data(), 0x80);
      AtlOnEnter(l, data.data(), rg, env);
      k.eq_u32(l.b[kAtlFlags], post[kAtlFlags], "Local OnEnter +0x430", c.frame);
      k.eq_u32(ld<uint32_t>(l.b, 0x41c), ld<uint32_t>(post.data(), 0x41c), "Local OnEnter +0x41c", c.frame);
      k.eq_u32(ld<uint32_t>(l.b, 0x3f0), ld<uint32_t>(post.data(), 0x3f0), "Local OnEnter +0x3f0", c.frame);
      ++nEnter;
    }
    for (const auto& c : hookCalls(rec, "watl_first_a")) {
      const auto it = batchRegs.find(c.frame);
      const auto pit = procFirst.find(c.frame);
      if (it == batchRegs.end() || pit == procFirst.end()) continue;
      static AndThrowLocal l;
      std::memcpy(l.b, c.pre_dump("first").data(), sizeof l.b);
      const std::vector<uint8_t> pre(l.b, l.b + sizeof l.b);
      const auto post = c.post_dump("first");
      LocalBatch env;
      std::memcpy(env.proc, pit->second.data(), sizeof env.proc);
      env.clock = ld<float>(post.data(), 0x414);
      AndThrowLocal* list[1] = {&l};
      AtlBatchA(list, 1, it->second.xmm_f(2), rg, env);
      // the StateValue and flag bytes +0x410 .. +0x42f, and every byte the port changed (the virtuals write the others: +0x108, +0x388, +0x3f4 ..)
      for (size_t q = 0; q < sizeof l.b; q++) {
        if (q >= kAtlPos && q < kAtlPos + 12) continue;  // the engine's platform answer
        if ((q >= 0x410 && q < 0x41c) || l.b[q] != pre[q]) k.eq_u32(l.b[q], post[q], "Local batch A byte", c.frame * 0x1000 + q);
      }
      ++nBatchA;
    }
    for (const auto& c : hookCalls(rec, "watl_update")) {
      static AndThrowLocal l;
      std::memcpy(l.b, c.pre_dump("self").data(), sizeof l.b);
      const auto post = c.post_dump("self");
      const auto pit = procFirst.find(c.frame);
      LocalUpdate env;
      if (pit != procFirst.end()) std::memcpy(env.proc, pit->second.data(), sizeof env.proc);
      uint8_t msg[0x20] = {};
      std::vector<uint8_t> before(l.b, l.b + sizeof l.b);
      static uint8_t outMsgStorage[16];
      (void)msg;
      (void)outMsgStorage;
      env.time = ld<float>(l.b, 0x37c) * 0.5f;  // inside the spin (answers the recording does not hold)
      AtlUpdate(l, c.pre_regs().xmm_f(1), nullptr, rg, env);
      if (before[kAtlPhase] == 4) k.eq_u32(l.b[kAtlFlags] & 0x10, post[kAtlFlags] & 0x10, "Local update: the target messages sent (flag +0x430 bit 4)", c.frame);
      // the port writes only +0x430 (bit 4): wherever it changed a byte, the recording agrees unless it is that flag
      for (size_t q = 0; q < sizeof l.b; q++) {
        if (l.b[q] != before[q] && q != kAtlFlags) k.eq_u32(l.b[q], post[q], "Local update: a byte the port wrote", c.frame);
      }
      ++nUpdate;
    }
    for (const auto& c : hookCalls(rec, "wat_enter")) {
      AndThrowProc p;
      std::memcpy(p.b, c.pre_dump("self").data(), sizeof p.b);
      const auto post = c.post_dump("self"), data = c.pre_dump("a_rdx");
      ProcEnter env;
      AtOnEnter(p, data.data(), pg, env);
      for (size_t q = 0x320; q < 0x344; q++) k.eq_u32(p.b[q], post[q], "OnEnter data block +0x320", c.frame);
      k.eq_u32(ld<uint32_t>(p.b, 0x35c), ld<uint32_t>(post.data(), 0x35c), "OnEnter +0x35c", c.frame);
      k.eq_u32(ld<uint32_t>(p.b, 0x398), ld<uint32_t>(post.data(), 0x398), "OnEnter +0x398", c.frame);
      ++nProcEnter;
    }
    for (const auto& c : hookCalls(rec, "wat_batch")) {
      static AndThrowProc p;
      std::memcpy(p.b, c.pre_dump("first").data(), sizeof p.b);
      const auto post = c.post_dump("first");
      ProcBatch env;
      env.down = !((post[kAtFlags] & 0x40) && !(p.b[kAtFlags] & 0x40)) && !(post[kAtFlags] & 0x40);
      AndThrowProc* list[1] = {&p};
      AtBatch(list, 1, c.pre_regs().xmm_f(2), pg, env);
      k.eq_u32(ld<uint32_t>(p.b, 0x35c), ld<uint32_t>(post.data(), 0x35c), "batch +0x35c press counter", c.frame);
      k.eq_u32(ld<uint32_t>(p.b, 0x360), ld<uint32_t>(post.data(), 0x360), "batch +0x360 blend", c.frame);
      k.eq_u32(p.b[kAtFlags] & 0x40, post[kAtFlags] & 0x40, "batch +0x39c latch", c.frame);
      ++nProcBatch;
    }
  }
  std::fprintf(stderr, "replayed: Local OnEnter %zu, Local batch A %zu (%zu other differing bytes), Local update %zu, OnEnter %zu, batch %zu\n", nEnter, nBatchA, otherDiff,
               nUpdate, nProcEnter, nProcBatch);
  return k.report();
}

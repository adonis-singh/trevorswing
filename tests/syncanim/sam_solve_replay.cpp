// Replay of the anchor solve (port/syncanim/anchor_solve.cpp) on the recorded calls of 0x36a25d0 (hook sam_solve: the
// whole manager before and after, and the call's xmm1 = dt): the port runs on each pre image and the result is compared
// with the post image byte for byte (the owner pointer put back). What the recording does not hold is the engine: the
// sync joint matrix (the engine's answer is the post image's cache when the cache moved) and the anchor modifiers (none:
// a recorded anchor that differs from the port's is reported, with the record). dev/finisher-feel-4 (hook cc_solve of finisher_feel.spec): 558
// solves of ordinary melee and two finishers, with no SAAM component created in the take (ts_comp), all exact without a modifier.
// Usage: syncanim_sam_solve_replay <recordings> <session> [<session> ...]
#include <cstdlib>

#include "sam_replay.h"

using namespace samreplay;

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings> <session>...\n", argv[0]);
    return 2;
  }
  ts::Checker k{"syncanim_sam_solve_replay"};
  uint64_t calls = 0, bytesCompared = 0, cacheMoves = 0;
  uint64_t modeCount[16] = {};
  for (int a = 2; a < argc; a++) {
    const std::string dir = std::string(argv[1]) + "/" + argv[a];
    ts::Recording rec = ts::Recording::load(dir, {"sam_solve", "cc_solve"});  // the same call, hooked by fight.spec and finisher_feel.spec
    uint64_t sessionCalls = 0, before = k.failed;
    std::vector<ts::Call> solves;
    for (const char* hook : {"sam_solve", "cc_solve"})
      if (rec.hook_by_name(hook)) for (const ts::Call& c : rec.calls(hook)) solves.push_back(c);
    for (const ts::Call& c : solves) {
      Image img(c.pre_dump("mgr"));
      const auto post = c.post_dump("mgr");
      ReplayEnv env;
      SyncedAnimManager& m = img.m();
      const SyncedAnimManager& want = *reinterpret_cast<const SyncedAnimManager*>(post.data());
      env.lookupOk = want.cacheIndex != m.cacheIndex;
      if (env.lookupOk) {
        env.joint = want.syncCache;
        cacheMoves++;
      }
      modeCount[m.mode & 15]++;
      SolveAnchor(m, c.pre_regs().xmm_f(1), env);
      const std::vector<uint8_t> got = img.result();
      k.eq_bytes(got, post, "manager", c.seq);
      sessionCalls++, calls++, bytesCompared += got.size();
    }
    std::fprintf(stderr, "%s: %llu calls, %llu failed\n", argv[a], (unsigned long long)sessionCalls,
                 (unsigned long long)(k.failed - before));
  }
  std::fprintf(stderr, "%llu calls, %llu bytes compared, %llu cache moves; anchor modes:", (unsigned long long)calls,
               (unsigned long long)bytesCompared, (unsigned long long)cacheMoves);
  for (int i = 0; i < 16; i++)
    if (modeCount[i]) std::fprintf(stderr, " %d x%llu", i, (unsigned long long)modeCount[i]);
  std::fprintf(stderr, "\n");
  return k.report();
}

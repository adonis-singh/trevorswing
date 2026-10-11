// Replay of the whole update (port/syncanim/update.cpp, 0x36a3d60) on the recorded calls (hook sam_update: the manager before
// and after, xmm1 = dt) with the engine's answers taken from the calls recorded inside it (hooks eu_<rva>, sam_recorded.h).
// The port runs on each pre image and the result is compared with the post image byte for byte (the owner pointer put back),
// except the bytes an unrecorded input decides (listed in the summary).
// Usage: syncanim_sam_update_replay <recordings> <session> [<session> ...]
#include "sam_recorded.h"

using namespace samreplay;

namespace {

// The engine functions the update's ported functions call (hooks eu_<rva> of re/specs/enemyreact/syncanim_env.spec).
const uint32_t kEngineRvas[] = {0x28a8970, 0x29bd7b0, 0x29bea20, 0x29bd860, 0x28d2480, 0x28ce180, 0x28b6720, 0x28cc1a0, 0x28cc750,
                                0x28cc330, 0x28cc700, 0x28ce660, 0x28ce590, 0x28cc150, 0x28d3e60, 0x28f3b50, 0x28ce990, 0x28cb870,
                                0x28da300, 0x3256630, 0x28d7820, 0x28d79e0, 0x3967b0, 0x2afa210, 0x3533c10, 0x3533ae0, 0x3257000,
                                0x28cbd60, 0x29be8a0, 0x29be600, 0x3257200, 0x32577b0, 0x3256da0, 0x3257960};
// The functions the port has: their hooks only bracket the engine calls the port makes.
const std::set<uint32_t> kPorted = {0x16ec510, 0x16ec580, 0x16ec2b0, 0x36a4530, 0x369dcf0};
// The unported functions with a hook (still Env calls or not reached).
const uint32_t kBracketOnly[] = {0x36a1160, 0x36a18a0};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings> <session>...\n", argv[0]);
    return 2;
  }
  ts::Checker k{"syncanim_sam_update_replay"};
  std::set<std::string> keep = {"sam_update"};
  char name[32];
  for (uint32_t r : kEngineRvas) std::snprintf(name, sizeof name, "eu_%x", r), keep.insert(name);
  std::set<uint32_t> transparent = kPorted;
  for (uint32_t r : kPorted) std::snprintf(name, sizeof name, "eu_%x", r), keep.insert(name);
  for (uint32_t r : kBracketOnly) std::snprintf(name, sizeof name, "eu_%x", r), keep.insert(name);
  uint64_t shown = 0;
  uint64_t updates = 0, calls = 0, checks = 0, bytesCompared = 0, bytesExcluded = 0, errors = 0, notInDumps = 0, fromOther = 0, maxDistance = 0;
  for (int a = 2; a < argc; a++) {
    const std::string dir = std::string(argv[1]) + "/" + argv[a];
    ts::Recording rec = ts::Recording::load(dir, keep);
    const std::vector<Parent> parents = CollectParents(rec, "sam_update", "eu_", transparent);
    GlobalMemory global;
    for (size_t i = 0; i < parents.size(); i++) global.Add(parents[i], i);
    uint64_t sessionFailed = k.failed;
    for (size_t i = 0; i < parents.size(); i++) {
      const Parent& p = parents[i];
      const EnvCall pc{0, &rec, p.pre, p.post};
      const auto preMgr = pc.dump(0, "mgr");
      const auto postMgr = pc.dump(1, "mgr");
      Image img(preMgr);
      const std::vector<uint8_t> want(postMgr.begin(), postMgr.end());
      RecordedEnv env(p, rec.image_base, global, k, i);
      env.mgrRec = pc.preRegs().rcx;
      env.arena.AddView(env.mgrRec, img.bytes, sizeof img.bytes);
      env.post = &want;
      env.ScanSelectors();
      // the owner's entity record: the dump of the first Entity answer that returned it
      std::span<const uint8_t> ownerDump;
      for (const EnvCall& c : p.calls)
        if (c.rva == 0x28a8970 && c.postRegs().rax == img.recordedOwner) {
          ownerDump = c.dump(1, "o_rax");
          break;
        }
      img.m().owner = env.EntityRegion(img.recordedOwner, ownerDump);
      bool ok = true;
      try {
        Update(img.m(), pc.preRegs().xmm_f(1), env);
        if (env.cursor() != env.total()) throw ReplayError("the recording holds " + std::to_string(env.total() - env.cursor()) +
                                                           " engine calls the port did not make");
      } catch (const ReplayError& e) {
        ok = false;
        ++errors, ++k.failed;
        if (errors <= 20) std::fprintf(stderr, "[%s] parent %zu: %s\n", k.name.c_str(), i, e.what());
      }
      calls += env.calls, checks += env.checks, notInDumps += env.objectsNotInDumps, fromOther += env.objectsFromOtherParent;
      maxDistance = std::max(maxDistance, env.maxObjectDistance);
      ++updates;
      if (!ok) continue;
      std::vector<uint8_t> got = img.result();
      size_t excluded = 0;
      for (int pi : env.blocksFromPost)
        for (size_t blk : {size_t(0x228), size_t(0x2a0)}) {
          const size_t o = 0x4c + 0x344 * size_t(pi) + blk;
          got[o] = want[o], ++excluded;
          for (size_t q = 4; q < 0x78; q++) got[o + q] = want[o + q], ++excluded;
        }
      if (got != want && ++shown <= 6) {
        std::fprintf(stderr, "update %zu differs at:", i);
        int n = 0;
        for (size_t o = 0; o < got.size() && n < 24; o++)
          if (got[o] != want[o]) {
            if (o >= 0x4c && o < 0xa18) std::fprintf(stderr, " p%zu+0x%zx", (o - 0x4c) / 0x344, (o - 0x4c) % 0x344);
            else std::fprintf(stderr, " m+0x%zx", o);
            n++;
          }
        std::fprintf(stderr, "\n");
      }
      k.eq_bytes(got, want, "manager", i);
      bytesCompared += got.size() - excluded, bytesExcluded += excluded;
    }
    std::fprintf(stderr, "%s: %zu updates, %llu failed\n", argv[a], parents.size(), (unsigned long long)(k.failed - sessionFailed));
  }
  std::fprintf(stderr,
               "%llu updates, %llu engine calls replayed, %llu argument checks, %llu bytes compared, %llu bytes excluded (component root blocks "
               "from the post image), %llu run errors, actor objects: %llu not in any dump, %llu taken from another update's dump (up to %llu updates away)\n",
               (unsigned long long)updates, (unsigned long long)calls, (unsigned long long)checks, (unsigned long long)bytesCompared,
               (unsigned long long)bytesExcluded, (unsigned long long)errors, (unsigned long long)notInDumps, (unsigned long long)fromOther, (unsigned long long)maxDistance);
  return k.report();
}

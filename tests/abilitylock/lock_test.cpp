// HeroAbilityLock (port/abilitylock/lock.cpp, spec ability_lock.spec): every recorded add (vf10 0x33cf040) and
// release (vf11 0x33cf200) replayed on the component bytes +0x48..+0x3c8 dumped at entry and compared, all of
// them, with the bytes at return; every mask query 0x33cf900 replayed on the entry bytes and compared with the
// mask it wrote; every IsLocked query vf14 0x33cf2b0 (al_locked) replayed and compared with its result. Prints the
// add and release calls by caller, index, set and time, and the IsLocked queries by caller and index.
#include <map>
#include <tuple>

#include "../zip/zip_common.h"
#include "msm2/ability_lock.h"

using namespace msm2::abilitylock;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"ability_lock"};
  uint64_t nadd = 0, nrel = 0, nmask = 0, nlocked = 0, nquery = 0, nheld = 0;
  std::map<std::tuple<char, uint64_t, uint32_t, int32_t, float>, uint64_t> callers;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("al_add")) {
      std::printf("%s: skipped, recorded without ability_lock.spec\n", dir.c_str());
      continue;
    }
    auto ret = [&](const ts::Call& c) { return ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base; };
    for (const char* hook : {"al_add", "al_release"}) {
      const bool add = hook[3] == 'a';
      for (auto& c : rec.calls(hook)) {
        if (!c.post) continue;
        auto l = zt::load<Lock>(c.pre_dump("lock"));
        const auto& r = c.pre_regs();
        const uint32_t index = uint32_t(r.rdx);
        const int32_t set = int32_t(r.r8);
        if (add) {
          Add(l, index, set, r.xmm_f(3), ts::at<double>(c.pre_dump("now"), 0));
          nadd++;
        } else {
          Release(l, index, set);
          nrel++;
        }
        callers[{add ? 'A' : 'R', ret(c), index, set, add ? r.xmm_f(3) : 0.0f}]++;
        chk.eq_bytes({reinterpret_cast<const uint8_t*>(&l), sizeof l}, c.post_dump("lock"),
                     add ? "add: lock bytes" : "release: lock bytes", c.frame);
      }
    }
    for (auto& c : rec.calls("al_mask")) {
      if (!c.post) continue;
      const auto l = zt::load<Lock>(c.pre_dump("lock"));
      const uint32_t words = uint32_t(c.pre_regs().r8);
      if (words > 4) std::abort();
      uint32_t out[4] = {};
      Mask(l, out, words, ts::at<double>(c.pre_dump("now"), 0));
      auto want = c.post_dump("mask");
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(out), words * 4u}, want.first(words * 4u), "mask", c.frame);
      nmask++;
      nlocked += (out[0] | out[1] | out[2] | out[3]) != 0;
    }
    if (rec.hook_by_name("al_locked")) {
      for (auto& c : rec.calls("al_locked")) {
        if (!c.post) continue;
        const auto l = zt::load<Lock>(c.pre_dump("lock"));
        const uint32_t index = uint32_t(c.pre_regs().rdx);
        const bool got = Locked(l, index, ts::at<double>(c.pre_dump("now"), 0));
        chk.eq_u32(got, uint32_t(c.post_regs().rax & 0xff), "IsLocked", c.frame);
        callers[{'Q', ret(c), index, 0, 0.0f}]++;
        nquery++;
        nheld += got;
      }
    }
  }
  for (auto& [k, n] : callers) {
    auto [kind, caller, index, set, time] = k;
    std::printf("  %s caller 0x%llx index %u set %d time %g: %llu\n",
                kind == 'A' ? "add" : kind == 'R' ? "release" : "locked?",
                (unsigned long long)caller, index, set, time, (unsigned long long)n);
  }
  std::printf("ability_lock: %llu adds, %llu releases, %llu mask queries (%llu with a lock held), %llu IsLocked "
              "queries (%llu held)\n",
              (unsigned long long)nadd, (unsigned long long)nrel, (unsigned long long)nmask,
              (unsigned long long)nlocked, (unsigned long long)nquery, (unsigned long long)nheld);
  return chk.report();
}

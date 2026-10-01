// HeroTraversalTracker timers 0xf35280 (port/tracker/timers.cpp, spec tracker_timers.spec): every recorded call
// replayed from the 0x780-byte tracker dumped at entry and compared, all of it, with the tracker at return. The
// TM_Bit802_5 answer is the call recorded inside it (trk_tim_bit); the lock releases are compared with the
// recorded HeroAbilityLock vf11 calls inside it (ability_lock.spec al_release: index rdx, set r8). Every zip lock
// time query 0xf308e0 (trk_ziplock) replayed on its tracker and lock and compared with its result.
#include "../zip/zip_common.h"
#include "msm2/tracker_timers.h"

using namespace msm2;
using namespace msm2::tracker;

namespace {

constexpr uint32_t kTrackerSize = 0x780;

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

struct RecHost final : TimersHost {
  uint64_t frame = 0;
  std::vector<bool> bits;
  size_t ibit = 0;
  std::vector<uint32_t> released;
  bool Bit802_5() override {
    if (ibit >= bits.size()) fail("TM_Bit802_5 not recorded", frame);
    return bits[ibit++];
  }
  void LockAdd(uint32_t) override { fail("the timers take a lock", frame); }
  void LockRelease(uint32_t index) override { released.push_back(index); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"tracker_timers"};
  uint64_t ncalls = 0, nreleases = 0, nexpired = 0, nzip = 0, nzipOwn = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("trk_timers") || !rec.hook_by_name("al_release")) {
      std::printf("%s: skipped, recorded without tracker_timers.spec and ability_lock.spec\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    auto bits = rec.calls("trk_tim_bit"), rels = rec.calls("al_release");
    for (auto& c : rec.calls("trk_timers")) {
      if (!c.post) continue;
      std::vector<uint8_t> trk(c.pre_dump("trk").begin(), c.pre_dump("trk").end());
      auto want = c.post_dump("trk");
      if (trk.size() != kTrackerSize || want.size() != kTrackerSize) fail("tracker dump", c.frame);
      RecHost host;
      host.frame = c.frame;
      for (auto* b : zt::inner_all(rec, bits, c)) host.bits.push_back((b->post_regs().rax & 0xff) != 0);

      Timers(trk.data(), host, ts::at<uint64_t>(c.pre_dump("ca0"), 0) != 0, c.pre_regs().xmm_f(1));

      char what[48];
      for (uint32_t off = 0; off < kTrackerSize; off += 4) {
        std::snprintf(what, sizeof what, "trk +0x%x", off);
        chk.eq_u32(ts::at<uint32_t>(trk, off), ts::at<uint32_t>(want, off), what, c.frame);
      }
      chk.eq_u32((uint32_t)host.ibit, (uint32_t)host.bits.size(), "TM_Bit802_5 calls", c.frame);
      std::vector<uint32_t> recorded;
      for (auto* r : zt::inner_all(rec, rels, c)) {
        chk.eq_u32((uint32_t)r->pre_regs().r8, 2, "release set", c.frame);
        recorded.push_back((uint32_t)r->pre_regs().rdx);
      }
      chk.eq_u32((uint32_t)host.released.size(), (uint32_t)recorded.size(), "lock releases", c.frame);
      for (size_t i = 0; i < std::min(host.released.size(), recorded.size()); i++)
        chk.eq_u32(host.released[i], recorded[i], "released index", c.frame);
      ncalls++;
      nreleases += recorded.size();
      for (uint32_t off = 0x3cc; off <= 0x3e0; off += 4)
        nexpired += ts::at<float>(want, off) == -1.0f && ts::at<float>(c.pre_dump("trk"), off) != -1.0f;
    }
    for (auto& c : rec.calls("trk_ziplock")) {
      if (!c.post) continue;
      const auto lock = zt::load<abilitylock::Lock>(c.pre_dump("lock"));
      const float got = ZipLockTime(c.pre_dump("trk").data(), lock);
      chk.eq_f32(got, c.post_regs().xmm_f(0), "ZipLockTime", c.frame);
      nzip++;
      nzipOwn += got >= 0.0f && got < 1e29f;
    }
  }
  std::printf("tracker_timers: %llu calls, %llu lock releases, %llu timers expired; %llu ZipLockTime (%llu own)\n",
              (unsigned long long)ncalls, (unsigned long long)nreleases, (unsigned long long)nexpired,
              (unsigned long long)nzip, (unsigned long long)nzipOwn);
  return chk.report();
}

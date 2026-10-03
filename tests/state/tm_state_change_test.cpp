// HTM state change 0x11396f0, its TM tail at 0x1139aa7 (port/state/tm_update.cpp TmStateChange, spec airdive.spec
// tm_state_change): every recorded call replayed on the 0xbc0-byte TM dumped at entry and compared at the fields the
// tail writes (+0x9c, +0xa54 word, +0xa56, +0xa7c, +0xa88, +0xae0) with the TM at return. nextIsJump answers from
// the ClassInfo_IsA call recorded inside it (tm_sc_isa), made only when +0xae0 is neither 0 nor 3.
#include "../zip/zip_common.h"
#include "msm2/tm_update.h"

using namespace msm2;
using namespace msm2::state;

namespace {

constexpr uint32_t kTmSize = 0xbc0;

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"tm_state_change"};
  uint64_t ncalls = 0, nAe0 = 0, nA88 = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("tm_state_change")) {
      std::printf("%s: skipped, recorded without airdive.spec tm_state_change\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    auto isas = rec.calls("tm_sc_isa");
    for (auto& c : rec.calls("tm_state_change")) {
      if (!c.post) continue;
      std::vector<uint8_t> tm(c.pre_dump("tm").begin(), c.pre_dump("tm").end());
      auto want = c.post_dump("tm");
      if (tm.size() != kTmSize || want.size() != kTmSize) fail("TM dump", c.frame);
      auto inner = zt::inner_all(rec, isas, c);
      if (inner.size() > 1) fail("more than one ClassInfo_IsA", c.frame);
      const int32_t ae0 = ts::at<int32_t>(tm, 0xae0);
      chk.eq_u32(!inner.empty(), ae0 != 0 && ae0 != 3, "ClassInfo_IsA calls", c.frame);
      const bool nextIsJump = !inner.empty() && (inner[0]->post_regs().rax & 0xff) != 0;

      TmStateChange(*reinterpret_cast<TransitionManager*>(tm.data()), nextIsJump);

      chk.eq_u32(ts::at<uint32_t>(tm, 0x9c), ts::at<uint32_t>(want, 0x9c), "tm +0x9c", c.frame);
      chk.eq_u32(ts::at<uint32_t>(tm, 0xa54) & 0xffffff, ts::at<uint32_t>(want, 0xa54) & 0xffffff, "tm +0xa54..56",
                 c.frame);
      chk.eq_u32(ts::at<uint32_t>(tm, 0xa7c), ts::at<uint32_t>(want, 0xa7c), "tm +0xa7c", c.frame);
      chk.eq_u32(ts::at<uint32_t>(tm, 0xa88), ts::at<uint32_t>(want, 0xa88), "tm +0xa88", c.frame);
      chk.eq_u32(ts::at<uint32_t>(tm, 0xae0), ts::at<uint32_t>(want, 0xae0), "tm +0xae0", c.frame);
      ncalls++;
      nAe0 += ae0 != 0;
      nA88 += ts::at<int32_t>(tm, 0xa88) != 0;
    }
  }
  std::printf("tm_state_change: %llu calls, %llu with +0xae0 set, %llu with +0xa88 counting\n",
              (unsigned long long)ncalls, (unsigned long long)nAe0, (unsigned long long)nA88);
  return chk.report();
}

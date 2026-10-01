// HTM batch update 0x113cf10 (port/state/tm_update.cpp, spec airdive.spec tm_upd): every recorded call replayed
// from the 0xbc0-byte TM dumped at entry and compared, all of it except +0x98 and +0xa54 (help prompt state of
// 0x113cc30, not ported), with the TM at return. StateIsJump answers from the ClassInfo_IsA call recorded inside
// it (tm_upd_isa). The state's class itself is not recorded: with an IsA call it is a class other than AirDive and
// 0xb2550a0; without one, +0xab0 == 2 kept means AirDive and +0xab0 cleared means no state.
#include "../zip/zip_common.h"
#include "msm2/tm_update.h"

using namespace msm2;
using namespace msm2::state;

namespace {

constexpr uint32_t kTmSize = 0xbc0;
constexpr uint32_t kOtherClass = 0xffffffff;

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

struct RecEnv final : TmUpdateEnv {
  uint64_t frame = 0;
  uint32_t cls = 0;
  const ts::Call* isa = nullptr;
  bool isaAsked = false;
  uint32_t StateClass() override { return cls; }
  bool StateIsJump() override {
    if (!isa) fail("ClassInfo_IsA not recorded", frame);
    isaAsked = true;
    return (isa->post_regs().rax & 0xff) != 0;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"tm_update"};
  uint64_t ncalls = 0, nTimer = 0, nAb0 = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("tm_upd")) {
      std::printf("%s: skipped, recorded without airdive.spec tm_upd\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    auto isas = rec.calls("tm_upd_isa");
    for (auto& c : rec.calls("tm_upd")) {
      if (!c.post) continue;
      std::vector<uint8_t> tm(c.pre_dump("tm").begin(), c.pre_dump("tm").end());
      auto want = c.post_dump("tm");
      if (tm.size() != kTmSize || want.size() != kTmSize) fail("TM dump", c.frame);
      RecEnv env;
      env.frame = c.frame;
      auto inner = zt::inner_all(rec, isas, c);
      if (inner.size() > 1) fail("more than one ClassInfo_IsA", c.frame);
      if (!inner.empty()) env.isa = inner[0];
      const uint8_t ab0 = tm[0xab0];
      if (env.isa) env.cls = kOtherClass;
      else if (ab0 == 2 && want[0xab0] == 2) env.cls = kClassHeroStateAirDive;

      TmUpdate(*reinterpret_cast<TransitionManager*>(tm.data()), c.pre_regs().xmm_f(1),
               ts::at<float>(c.pre_dump("clock"), 0x28), c.pre_dump("m716")[0], env);

      char what[48];
      for (uint32_t off = 0; off < kTmSize; off += 4) {
        if (off == 0x98) continue;
        const uint32_t mask = off == 0xa54 ? 0xffffff00u : 0xffffffffu;
        std::snprintf(what, sizeof what, "tm +0x%x", off);
        chk.eq_u32(ts::at<uint32_t>(tm, off) & mask, ts::at<uint32_t>(want, off) & mask, what, c.frame);
      }
      chk.eq_u32(env.isaAsked, env.isa != nullptr, "ClassInfo_IsA calls", c.frame);
      ncalls++;
      nTimer += ts::at<float>(want, 0xb54) > 0.0f;
      nAb0 += want[0xab0] != ab0;
    }
  }
  std::printf("tm_update: %llu calls, %llu with the swing-fail timer running, %llu +0xab0 changes\n",
              (unsigned long long)ncalls, (unsigned long long)nTimer, (unsigned long long)nAb0);
  return chk.report();
}

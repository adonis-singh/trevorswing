// HTM state-change tail 0x1139aa7..0x1139b1f from Spider-Man2.exe against TmStateChange. After the original prologue
// sets RBX (TM) and RDI (next class), a jump skips the component calls with R14 zero as at 0x1139773.
// Only ClassInfo_IsA is stubbed; the countdown, stores and branches run from the user's executable unchanged.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/tm_update.h"
#include "msm2/state_air.h"
#include "oracle.h"
#include "recording.h"

#define MSABI __attribute__((ms_abi))

namespace {
uint64_t jumpClass = 0;
uint32_t isaCalls = 0;
MSABI bool next_is_jump(const bool* next, uint64_t cls) {
  if (cls != jumpClass) std::abort();
  isaCalls++;
  return *next;
}
MSABI void component_cleanup(void*) {}

uint64_t random_bits(uint64_t& s) {
  s ^= s << 13;
  s ^= s >> 7;
  s ^= s << 17;
  return s;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& oracle = ts::Oracle::get();
  const uint8_t zeroR14[]{0x45, 0x33, 0xf6};  // xor r14d,r14d; the skipped code does this at 0x1139773.
  std::memcpy(oracle.exe.at(0x1139713), zeroR14, sizeof zeroR14);
  oracle.exe.patch_jump(0x1139716, oracle.exe.at(0x1139aa7));
  oracle.exe.patch_jump(0x237ac70, reinterpret_cast<const void*>(&component_cleanup));
  const auto runTail = oracle.fn<MSABI void (*)(void*, const void*)>(0x11396f0);
  jumpClass = oracle.exe.base + 0xb245e90;
  oracle.exe.patch_jump(0x29ba530, reinterpret_cast<const void*>(&next_is_jump));
  const uint32_t cases = argc > 3 ? std::strtoul(argv[3], nullptr, 10) : 100000;
  const std::array<uint32_t, 8> limits{0, 1, 2, 3, 4, 0x7fffffff, 0x80000000, 0xffffffff};
  std::array<uint64_t, 4> branches{};  // zero, three, decrement, clear
  ts::Checker check{"tm_state_change_oracle"};
  uint64_t rng = 0xb68e10bcfe27ac91ull;
  for (uint32_t i = 0; i < cases; i++) {
    msm2::state::TransitionManager original, port;
    for (size_t j = 0; j < sizeof original; j += sizeof(uint64_t)) {
      const uint64_t bits = random_bits(rng);
      std::memcpy(reinterpret_cast<uint8_t*>(&original) + j, &bits, sizeof bits);
    }
    const uint32_t ae0 = i % 3 == 0 ? uint32_t(random_bits(rng)) : limits[i % limits.size()];
    const uint32_t a88 = i % 3 == 0 ? uint32_t(random_bits(rng)) : limits[(i / limits.size()) % limits.size()];
    const bool next = (i / limits.size()) % 2;
    msm2::state::TmSet(original, 0xae0, ae0);
    msm2::state::TmSet(original, 0xa88, a88);
    std::memcpy(&port, &original, sizeof port);
    isaCalls = 0;
    runTail(&original, &next);
    msm2::state::TmStateChange(port, next);
    check.eq_u32(isaCalls, ae0 != 0 && ae0 != 3, "IsA calls", i);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(&port), sizeof port},
                   {reinterpret_cast<const uint8_t*>(&original), sizeof original}, "whole TM", i);
    branches[ae0 == 0 ? 0 : ae0 == 3 ? 1 : next ? 2 : 3]++;
  }
  std::printf("%u cases: zero %llu, three %llu, decrement %llu, clear %llu\n", cases,
               (unsigned long long)branches[0], (unsigned long long)branches[1],
               (unsigned long long)branches[2], (unsigned long long)branches[3]);
  return check.report();
}

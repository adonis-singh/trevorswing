// Original event policy and binary search, complete retained output/metadata bytes, no patched functions.
#include "msm2/sound_event.h"
#include "oracle.h"
#include "tse/simd.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<std::byte*>(p) + at, &v, sizeof v); }
}
int main() {
  auto& o = ts::Oracle::get();
  const auto policy = o.fn<MSABI bool (*)(void*, EventPlayPolicy*, uint32_t)>(0x2d331e0);
  std::mt19937 rng(0x2d331e0);
  std::array<std::byte, 0x40000> resources{};
  size_t checks = 0, bad = 0, found = 0, enabled = 0;
  const auto check = [&](bool good, unsigned n, unsigned step, const char* what) {
    ++checks;
    if (!good && bad++ < 12) std::printf("case%u step%u %s differs\n", n, step, what);
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 25000; ++n) {
      std::array<std::byte, 0x68> metadata;
      for (auto& b : metadata) b = std::byte(rng());
      std::array<EventPolicyRow, 129> rows;
      for (auto& row : rows) row = {uint32_t(rng() % 256), uint16_t(rng()), uint16_t(rng()),
                                    std::bit_cast<float>(uint32_t(rng())), uint32_t(rng())};
      std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.event < b.event; });
      const uint16_t count = rng() % 130;
      const bool hasRows = rng() % 5, hasResources = rng() % 3;
      Put(metadata.data(),0x3a,count);
      Put(metadata.data(),0x48,hasResources ? resources.data() : nullptr);
      Put(metadata.data(),0x50,hasRows ? rows.data() : nullptr);
      const auto beforeMetadata = metadata;
      alignas(8) std::array<std::byte, sizeof(EventPlayPolicy) + 16> expected;
      for (auto& b : expected) b = std::byte(rng());
      alignas(8) auto actual = expected;
      for (unsigned step = 0; step < 8; ++step) {
        const uint32_t event = step % 2 && count ? rows[rng() % count].event : rng() % 300;
        if (count && step < 4) {
          // Exercise enabled/disabled, NaN/zero/subnormal and absent resources with retained output.
          const uint16_t index = rng() % count;
          rows[index].flags = step == 0 ? 0 : uint16_t((rng() & 0x7fff) | 0x80);
          rows[index].resourceOffset = step == 1 ? 0 : uint16_t(rng());
          rows[index].maxDistance = step == 2 ? std::bit_cast<float>(0x7fc12345u)
                                           : std::bit_cast<float>(uint32_t(rng()) & 0x807fffffu);
        }
        const auto beforeCallRows = rows;
        bool a = policy(metadata.data(),reinterpret_cast<EventPlayPolicy*>(expected.data()+8),event);
        bool b = ReadEventPlayPolicy(hasRows ? std::span<const EventPolicyRow>(rows).first(count) : std::span<const EventPolicyRow>{},
                                    hasResources ? resources.data() : nullptr,event,*reinterpret_cast<EventPlayPolicy*>(actual.data()+8));
        enabled += a;
        found += hasRows && std::any_of(rows.begin(),rows.begin()+count,[&](const auto& row) { return row.event == event; });
        check(a == b && expected == actual,n,step,"return/retained output/guards");
        check(metadata == beforeMetadata && std::memcmp(rows.data(),beforeCallRows.data(),sizeof rows)==0,n,step,"metadata/row immutability");
      }
    }
  }
  simd::setcsr(oldCsr);
  std::printf("sound-event-policy:400000 retained queries/%zu matching/%zu enabled/%zu checks/%zu mismatches\n",found,enabled,checks,bad);
  return bad ? 1 : 0;
}

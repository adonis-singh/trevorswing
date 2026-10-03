// Full native matrix writes and untouched row padding vs4dc79d0/4dc7e50/4dbf660.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#include "msm2/wwise_matrix.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
int main() {
  auto& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", o.crt<const void*>("memset"));
  const auto def = o.fn<MSABI void (*)(uint32_t, uint32_t, float*)>(0x4dc79d0);
  const auto lfe = o.fn<MSABI void (*)(uint32_t, uint32_t, float*)>(0x4dc7e50);
  const auto speakers = o.fn<MSABI void (*)(uint32_t, uint32_t, uint32_t, float*)>(0x4dbf660);
  std::mt19937 rng(0x4dc79d0);
  size_t checks = 0, bad = 0;
  const auto check = [&](const auto& a, const auto& b, uint32_t n, const char* name) {
    ++checks;
    if (std::memcmp(a.data(), b.data(), sizeof a)) {
      if (bad++ < 12) {
        std::printf("case%u %s", n, name);
        unsigned printed = 0;
        for (size_t i = 0; i < a.size() && printed < 8; ++i)
          if (std::memcmp(&a[i], &b[i], 4)) {
            std::printf(" [%zu]%08x/%08x", i, std::bit_cast<uint32_t>(a[i]), std::bit_cast<uint32_t>(b[i]));
            ++printed;
          }
        std::puts("");
      }
    }
  };
  for (uint32_t n = 0; n < 200000; ++n) {
    std::array<float, 1100> a, b;
    for (auto& v : a) v = std::bit_cast<float>(uint32_t(rng()));
    b = a;
    const uint32_t ni = n % 33, no = (n / 33) % 33;
    uint32_t input = ni | ((n / 1089) % 16) << 8 | ((rng() & 0xfffff) << 12);
    uint32_t output = no | ((rng() % 16) << 8) | ((rng() & 0xfffff) << 12);
    if (!ni) input &= ~0x8000;
    if (!no) output &= ~0x8000;
    def(input, output, a.data() + 8);
    DefaultMatrix(input, output, std::span(b).subspan(8));
    check(a, b, n, "default/guards");
    lfe(input, output, a.data() + 8);
    LfeMatrix(input, output, std::span(b).subspan(8));
    check(a, b, n, "LFE/guards");
  }
  constexpr uint32_t outputs[] = {4, 3, 7, 0x603, 0x607, 0x633, 0x637, 0, 1, 0x30, 0x137};
  for (uint32_t n = 0; n < 200000; ++n) {
    const uint32_t im = rng() & 0x3ffff;
    uint32_t om = outputs[n % std::size(outputs)];
    // Extra speakers retain the native separate identity row pass, including unusual sparse masks.
    if (n & 1) om |= rng() & 0x3f800;
    if (n & 2) om |= 8;
    const uint32_t channels = std::popcount(om) + rng() % 5;
    const uint32_t input = (im << 12) | 0x100 | std::popcount(im);
    const uint32_t output = (om << 12) | 0x100 | channels;
    std::array<float, 1100> a, b;
    for (auto& v : a) v = std::bit_cast<float>(uint32_t(rng()));
    b = a;
    speakers(input, output, channels, a.data() + 8);
    SpeakerMatrix(input, output, channels, std::span(b).subspan(8));
    check(a, b, n, "speaker/guards");
  }
  std::printf("wwise-matrix:400000 cases/%zu whole-matrix checks/%zu mismatches\n", checks, bad);
  return bad ? 1 : 0;
}

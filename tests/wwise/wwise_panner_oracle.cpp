#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#include "msm2/wwise_panner.h"
#include "oracle.h"
#include "tse/simd.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
int main() {
  auto& o = ts::Oracle::get();
  *reinterpret_cast<uint8_t*>(o.exe.base + 0x50672d0) = 0xc3;  // Windows stack probe; small Linux stack already committed
  const auto basis = o.fn<MSABI void (*)(const float*, float*)>(0x4dbf2d0);
  const auto transform = o.fn<MSABI void (*)(const void*, uint32_t, const void*, void*)>(0x4dca600);
  const auto zero = o.fn<MSABI void (*)(uint32_t, const void*, void*)>(0x4dc4540);
  const auto pan = o.fn<MSABI void (*)(const void*, uint32_t, const float*, float, const void*, float*)>(0x4dbe1d0);
  const auto build = o.fn<MSABI void (*)(uint32_t, const float*, void*)>(0x4dc1f20);
  std::mt19937 rng(0x4dbe1d0);
  const auto real = [&] { return std::uniform_real_distribution<float>(-10, 10)(rng); };
  const auto any = [&] { return std::bit_cast<float>(uint32_t(rng())); };
  size_t bad = 0, checks = 0;
  const auto check = [&](const void* a, const void* b, size_t size, uint32_t n, const char* what) {
    ++checks;
    if (std::memcmp(a, b, size)) {
      if (bad++ < 12) {
        std::printf("case%u %s", n, what);
        for (size_t i = 0; i < size / 4; ++i) {
          uint32_t x, y;
          std::memcpy(&x, static_cast<const char*>(a) + i * 4, 4);
          std::memcpy(&y, static_cast<const char*>(b) + i * 4, 4);
          if (x != y) std::printf(" [%zu]%08x/%08x", i, x, y);
        }
        std::puts("");
      }
    }
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (uint32_t n = 0; n < 200000; ++n) {
      std::array<float, 3> direction;
      for (auto& v : direction) v = n % 3 ? real() : any();
      if (n % 11 < 4) {
        direction = {};
        if (n % 11) direction[n % 11 - 1] = n & 16 ? 1 : -1;
      }
      if (n % 13 == 0) for (auto& v : direction) v = std::bit_cast<float>(uint32_t(rng()) & 0x807fffffu);
      PanBasis a;
      basis(direction.data(), a.data());
      const auto b = DirectionBasis(direction);
      check(a.data(), b.data(), sizeof a, n, "basis");
      std::array<float, 16> frame;
      for (auto& v : frame) v = any();
      std::memcpy(frame.data() + 6, direction.data(), sizeof direction);
      const uint32_t count = 1 + rng() % 12;
      std::array<PanVector, 14> input, outputA, outputB;
      for (auto& p : input) for (auto& v : p) v = n % 3 ? real() : any();
      for (auto& p : outputA) for (auto& v : p) v = any();
      outputB = outputA;
      transform(input.data(), count, frame.data(), outputA.data());
      TransformDirections(std::span(input).first(count), direction, std::span(outputB).first(count));
      check(outputA.data(), outputB.data(), sizeof outputA, n, "transform+guards");
      // Native supports same-buffer transform, including fourth-lane preservation.
      outputA = outputB = input;
      transform(outputA.data(), count, frame.data(), outputA.data());
      TransformDirections(std::span(outputB).first(count), direction, std::span(outputB).first(count));
      check(outputA.data(), outputB.data(), sizeof outputA, n, "inplace");
      zero(count, frame.data(), outputA.data());
      ZeroSpreadDirections(direction, std::span(outputB).first(count));
      check(outputA.data(), outputB.data(), sizeof outputA, n, "zero-spread");
      std::array<std::array<float, 4>, 8> pairs;
      std::array<SpeakerEdge, 9> edges;
      const uint32_t np = 1 + rng() % pairs.size();
      for (auto& p : pairs) for (auto& v : p) v = n % 3 ? real() : any();
      for (auto& e : edges) e = {uint16_t(rng()), uint16_t(rng() % 8)};
      std::array<float, 10> powersA, powersB;
      for (auto& v : powersA) v = n % 3 ? real() : any();
      powersB = powersA;
      const float gain = n % 3 ? real() : any();
      pan(pairs.data(), np, direction.data(), gain, edges.data(), powersA.data());
      PanDirection(std::span(pairs).first(np), std::span(edges).first(np + 1), direction, gain, powersB);
      check(powersA.data(), powersB.data(), sizeof powersA, n, "pair-power+guards");
      std::array<std::array<float, 4>, 9> builtA, builtB;
      for (auto& p : builtA) for (auto& v : p) v = any();
      builtB = builtA;
      std::array<float, 3> angles;
      for (auto& v : angles) v = std::uniform_real_distribution<float>(0, 3.1415927f)(rng);
      if (n % 7 == 0) for (auto& v : angles) v = real();
      if (n % 19 == 0) for (auto& v : angles) v = std::uniform_real_distribution<float>(-100000, 100000)(rng);
      if (n % 29 == 0) for (auto& v : angles) v = std::bit_cast<float>(uint32_t(rng()) & 0x807fffffu);
      if (n % 17 == 0) angles = {0, 0, 0};
      const uint32_t channels = 2 + n % 6;
      auto* ptr = builtA.data();
      build(0x100 | channels, angles.data(), &ptr);
      BuildHorizontalPairs(channels, angles, builtB);
      check(builtA.data(), builtB.data(), sizeof builtA, n, "pair-builder+guards");
    }
  }
  simd::setcsr(oldCsr);
  std::printf("wwise-panner:400000 cases/%zu checks/%zu mismatches\n", checks, bad);
  return bad ? 1 : 0;
}

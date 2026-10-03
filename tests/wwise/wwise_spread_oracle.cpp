// Native4dc2b30+4dc8680 retained templates with only pool0 allocation controlled; original CRT/vector math.
#include "msm2/wwise_panner.h"
#include "oracle.h"
#include "tse/simd.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
struct Call {
  uint32_t pool;
  bool hadData;
  uint64_t bytes;
  uint32_t alignment;
  bool operator==(const Call&) const = default;
};
struct Env : SpreadSampleEnv {
  alignas(16) std::array<PanVector, 2064> storage;
  bool fail = false;
  size_t bad = 0;
  std::vector<Call> calls;
  PanVector* Reallocate(PanVector* prior, uint64_t bytes, uint32_t alignment) override {
    calls.push_back({0, prior != nullptr, bytes, alignment});
    bad += prior && prior != storage.data() + 8;
    bad += alignment != 16 || bytes > 2048 * sizeof(PanVector);
    if (fail || bytes > 2048 * sizeof(PanVector)) return nullptr;
    return storage.data() + 8;
  }
} nativeEnv, portEnv;
MSABI void* Allocate(uint32_t pool, void* prior, uint64_t bytes, uint32_t alignment) {
  nativeEnv.bad += pool != 0;
  return nativeEnv.Reallocate(static_cast<PanVector*>(prior), bytes, alignment);
}
}
int main() {
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x4cec9a0, (const void*)&Allocate);
  const auto native = o.fn<MSABI uint32_t (*)(uint32_t, float, SpreadSampleBuffer*)>(0x4dc2b30);
  std::mt19937 rng(0x4dc2b30);
  const auto real = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng); };
  size_t checks = 0, bad = 0, calls = 0, failures = 0;
  const auto check = [&](bool equal, unsigned scene, unsigned step, const char* label) {
    ++checks;
    if (!equal && bad++ < 16) std::printf("scene%u step%u %s differs\n", scene, step, label);
  };
  const auto prior = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned scene = 0; scene < 2000; ++scene) {
      for (auto& v : nativeEnv.storage)
        for (auto& lane : v) lane = real(-100, 100);
      portEnv.storage = nativeEnv.storage;
      const uint32_t capacity = rng() % 129, count = rng() % (capacity + 1);
      SpreadSampleBuffer a{capacity ? nativeEnv.storage.data() + 8 : nullptr, count, capacity};
      SpreadSampleBuffer b{capacity ? portEnv.storage.data() + 8 : nullptr, count, capacity};
      for (unsigned step = 0; step < 20; ++step) {
        const uint32_t channels = 1 + rng() % 7;
        const bool threeD = rng() % 2;
        float density = step % 5 ? real(0, 32) : 0;
        if (step % 7 == 0) {
          const float half = simd::mul_ss(simd::div_ss(1, float(channels)), std::bit_cast<float>(0x40490fdbu));
          density = simd::div_ss(float(1 + rng() % 50), half);
          if (rng() % 2) density = std::bit_cast<float>(std::bit_cast<uint32_t>(density) - 1);
        }
        nativeEnv.fail = portEnv.fail = rng() % 5 == 0;
        nativeEnv.calls.clear(); portEnv.calls.clear();
        const auto result = native(channels | (threeD ? 0x80000000u : 0), density, &a);
        const auto actual = BuildSpreadSamples(channels, threeD, density, b, portEnv);
        failures += result == 2;
        calls += nativeEnv.calls.size();
        if (std::memcmp(nativeEnv.storage.data(), portEnv.storage.data(), sizeof nativeEnv.storage) && bad < 16) {
          std::printf("channels%u threeD%u density%g count%u/%u capacity%u/%u result%u/%u\n", channels, threeD, density, a.count, b.count, a.capacity, b.capacity, result, actual);
          for (size_t i = 0, shown = 0; i < nativeEnv.storage.size() && shown < 4; ++i)
            for (unsigned j = 0; j < 4 && shown < 4; ++j)
              if (std::bit_cast<uint32_t>(nativeEnv.storage[i][j]) != std::bit_cast<uint32_t>(portEnv.storage[i][j])) {
                std::printf("[%zu,%u] %08x/%08x\n", i, j, std::bit_cast<uint32_t>(nativeEnv.storage[i][j]), std::bit_cast<uint32_t>(portEnv.storage[i][j])); ++shown;
              }
        }
        check(result == actual && a.count == b.count && a.capacity == b.capacity && bool(a.data) == bool(b.data), scene, step, "return/buffer metadata");
        check(std::memcmp(nativeEnv.storage.data(), portEnv.storage.data(), sizeof nativeEnv.storage) == 0, scene, step, "all samples/retained/guards");
        check(nativeEnv.calls == portEnv.calls, scene, step, "allocation arguments");
      }
    }
  }
  simd::setcsr(prior);
  check(nativeEnv.bad == 0 && portEnv.bad == 0, 0, 0, "allocation domain");
  std::printf("wwise-spread:80000 retained calls/%zu allocations/%zu failures/%zu checks/%zu mismatches\n", calls, failures, checks, bad);
  return bad ? 1 : 0;
}

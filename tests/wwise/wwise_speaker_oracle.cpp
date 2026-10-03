// Entire native4dc5690 horizontal dispatch versus the translation with shared typed math; cache services controlled.
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "msm2/wwise_panner.h"
#include "msm2/wwise_position.h"
#include "msm2/wwise_matrix.h"
#include "oracle.h"
#include "tse/simd.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
struct Call {
  uint32_t kind, key, flag;
  bool operator==(const Call&) const = default;
};
struct Record { const PanVector* data; uint32_t count, reserved; };
struct Tables {
  std::array<std::array<PanVector, 9>, 8> pairs;
  std::array<PanVector, 32> samples;
} tables;
struct Env : SpeakerPanEnv {
  bool pairAvailable = true, spreadAvailable = true;
  uint32_t sampleCount = 4;
  std::vector<Call> calls;
  std::span<const PanVector> HorizontalPairs(uint32_t config) override {
    calls.push_back({0, config, 0});
    const uint32_t count = config & 255;
    if (!pairAvailable) return {};
    if (count < 2 || count > 7) std::abort();
    return std::span(tables.pairs[count]).first(count < 4 ? count + 2 : count);
  }
  std::span<const PanVector> SpreadSamples(uint32_t channels, bool threeDimensional) override {
    calls.push_back({1, channels, uint32_t(threeDimensional)});
    if (!spreadAvailable || channels == 0) return {};
    if (channels > 7) std::abort();
    return std::span(tables.samples).first(sampleCount);
  }
} nativeEnv;
const void* nativeDevice;
size_t identityErrors = 0;
MSABI const void* Pairs(const void* device, uint32_t config) {
  identityErrors += device != nativeDevice;
  const auto pairs = nativeEnv.HorizontalPairs(config);
  return pairs.empty() ? nullptr : pairs.data();
}
MSABI const void* Samples(const void* device, uint32_t channels, uint8_t threeDimensional) {
  identityErrors += device != nativeDevice;
  const auto samples = nativeEnv.SpreadSamples(channels, threeDimensional != 0);
  static Record record;
  record = {samples.data(), uint32_t(samples.size()), 0};
  return samples.empty() ? nullptr : &record;
}
}
int main() {
  auto& o = ts::Oracle::get();
  *reinterpret_cast<uint8_t*>(o.exe.base + 0x50672d0) = 0xc3; // native Windows stack probe; Linux stack committed
  o.exe.set_import("vcruntime140.dll!memcpy", o.crt<const void*>("memcpy"));
  o.exe.set_import("vcruntime140.dll!memset", o.crt<const void*>("memset"));
  o.exe.patch_jump(0x4dc4ac0, (const void*)&Pairs);
  o.exe.patch_jump(0x4dc7bf0, (const void*)&Samples);
  const auto build = o.fn<MSABI void (*)(uint32_t, const float*, void*)>(0x4dc1f20);
  const auto native = o.fn<MSABI void (*)(const void*, float, float, float, float*, uint32_t, uint32_t, uint32_t, const void*)>(0x4dc5690);
  const std::array<float, 3> angles{0.7f, 1.6f, 2.6f};
  for (uint32_t count = 2; count <= 7; ++count) {
    auto* ptr = tables.pairs[count].data();
    build(0x100 | count, angles.data(), &ptr);
  }
  std::mt19937 rng(0x4dc5690);
  const auto real = [&] { return std::uniform_real_distribution<float>(-3, 3)(rng); };
  constexpr uint32_t masks[] = {4,3,7,0x603,0x607,0x633,0x637};
  constexpr float knobs[] = {0,0.25f,0.5f,0.75f,1};
  size_t bad = 0, checks = 0, cacheCalls = 0;
  const auto check = [&](bool good, unsigned n, const char* label) {
    ++checks;
    if (!good && bad++ < 16) std::printf("case%u %s differs\n", n, label);
  };
  const auto priorCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 20000; ++n) {
      SpatialFrame frame;
      for (auto& v : frame.position) v = real();
      if (n % 13 == 0) frame.position = {};
      if (n % 17 == 0) frame.position = {0, 1, 0};
      if (n % 19 == 0) { frame.front = {real(), real(), real()}; frame.up = {real(), real(), real()}; }
      const uint32_t inputCount = 1 + rng() % 7, outputCount = 1 + rng() % 7;
      const uint32_t input = 0x100 | inputCount | (masks[inputCount - 1] << 12);
      const bool lfe=n%2!=0;
      const uint32_t output = 0x100 | (outputCount+uint32_t(lfe)) | ((masks[outputCount - 1]|(lfe?8:0)) << 12);
      const uint32_t channels = rng() % 7 ? 0xffff : rng() & 0x637;
      std::array<float, 64> a, b;
      for (auto& v : a) v = n % 7 ? 0 : std::uniform_real_distribution<float>(0, 1)(rng);
      b = a;
      std::array<uint8_t, 0x34> device{};
      device[0x30] = uint8_t(rng() % 2);
      nativeDevice = device.data();
      nativeEnv.pairAvailable = rng() % 19 != 0;
      nativeEnv.spreadAvailable = rng() % 19 != 0;
      nativeEnv.sampleCount = 4 * (1 + rng() % 8);
      for (auto& sample : tables.samples) {
        sample = {real(), real(), real(), 1};
        const float norm = std::sqrt(sample[0]*sample[0] + sample[1]*sample[1] + sample[2]*sample[2]);
        for (unsigned i = 0; i < 3; ++i) sample[i] /= norm;
      }
      Env portEnv = nativeEnv;
      nativeEnv.calls.clear(); portEnv.calls.clear();
      const auto knob = [&] { return n % 3 ? std::uniform_real_distribution<float>(0, 1)(rng) : knobs[rng() % 5]; };
      const float center = knob(), spread = knob(), focus = knob();
      const auto expectedFrame = frame;
      const auto expectedDevice = device;
      const auto expectedTables = tables;
      native(&frame, center, spread, focus, a.data(), input, channels, output, device.data());
      PanSpeakers(frame, center, spread, focus, input, channels, output, device[0x30] != 0,
                  portEnv, std::span(b).first(MatrixSize(input, output)));
      cacheCalls += nativeEnv.calls.size();
      if (std::memcmp(a.data(), b.data(), sizeof a) && bad < 16) {
        std::printf("input%u output%u mask%x center%g spread%g focus%g hp%u", inputCount, outputCount, channels, center, spread, focus, device[0x30]);
        for (unsigned i = 0, printed = 0; i < a.size() && printed < 6; ++i)
          if (std::bit_cast<uint32_t>(a[i]) != std::bit_cast<uint32_t>(b[i])) {
            std::printf(" [%u]%08x/%08x", i, std::bit_cast<uint32_t>(a[i]), std::bit_cast<uint32_t>(b[i])); ++printed;
          }
        std::puts("");
      }
      check(std::memcmp(a.data(), b.data(), sizeof a) == 0, n, "full matrix/guards");
      check(nativeEnv.calls == portEnv.calls, n, "cache call order");
      check(std::memcmp(&frame, &expectedFrame, sizeof frame) == 0 && device == expectedDevice &&
            std::memcmp(&tables, &expectedTables, sizeof tables) == 0, n, "frame/device/cache inputs");
    }
  }
  simd::setcsr(priorCsr);
  check(identityErrors == 0, 40000, "native device identity");
  std::printf("wwise-speaker:40000 cases/%zu cache calls/%zu checks/%zu mismatches\n", cacheCalls, checks, bad);
  return bad ? 1 : 0;
}

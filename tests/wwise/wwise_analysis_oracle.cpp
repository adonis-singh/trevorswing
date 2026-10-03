// The akd reader and cached envelope against MSM2's source vf0x90 (0x4db0110), generic reader 0x4db2e10
// and its source wrapper 0x4dadd80: real media plus random packed points, seeks, loops and delayed samples.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <vector>

#include "msm2/wwise.h"
#include "msm2/wwise_curve.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

using namespace msm2::wwise;
namespace fs = std::filesystem;

namespace {

template <class T> T Get(const uint8_t* p) {
  T value;
  std::memcpy(&value, p, sizeof value);
  return value;
}

template <class T> void Put(uint8_t* p, T value) { std::memcpy(p, &value, sizeof value); }

struct Test {
  const ts::Oracle& o = ts::Oracle::get();
  const decltype(o.fn<MSABI float (*)(uint32_t*, const void*, uint32_t)>(0)) eval =
      o.fn<MSABI float (*)(uint32_t*, const void*, uint32_t)>(0x4db2e10);
  const decltype(o.fn<MSABI float (*)(void*, uint32_t)>(0)) source =
      o.fn<MSABI float (*)(void*, uint32_t)>(0x4db0110);
  const decltype(source) wrapper = o.fn<MSABI float (*)(void*, uint32_t)>(0x4dadd80);
  const decltype(o.fn<MSABI void (*)(void*, const void*, const void*)>(0)) gainUpdate =
      o.fn<MSABI void (*)(void*, const void*, const void*)>(0x4ded740);
  std::mt19937_64 random{1};
  size_t checks = 0, bad = 0, media = 0, envelopes = 0;

  uint32_t Uniform(uint32_t lo, uint32_t hi) { return std::uniform_int_distribution<uint32_t>(lo, hi)(random); }

  void Check(std::span<const uint8_t> blob, size_t evaluations) {
    const Analysis a = ReadAnalysis(blob);
    const void* data = blob.empty() ? nullptr : blob.data();
    if (data) {
      checks += 3 + 2 * a.points.size();
      bad += std::bit_cast<uint32_t>(a.loudnessGain) != Get<uint32_t>(blob.data());
      bad += std::bit_cast<uint32_t>(a.downmixGain) != Get<uint32_t>(blob.data() + 4);
      bad += std::bit_cast<uint32_t>(a.peak) != Get<uint32_t>(blob.data() + 12);
      for (size_t k = 0; k < a.points.size(); ++k) {
        bad += a.points[k].sample != Get<uint32_t>(blob.data() + 16 + k * 6);
        bad += a.points[k].attenuation != Get<uint16_t>(blob.data() + 20 + k * 6);
      }
    }
    uint32_t mine = a.points.empty() ? 17 : Uniform(0, uint32_t(a.points.size() - 1)), theirs = mine;
    std::array<uint8_t, 0x90> src{};
    std::array<uint8_t, 0x258> pbi{};
    std::array<uint8_t, 0x16c> node{};
    Put(src.data() + 0x10, data);
    Put(src.data() + 0x18, pbi.data());
    Put(src.data() + 0x50, mine);
    Put(src.data() + 0x88, mine);
    for (size_t k = 0; k < evaluations; ++k) {
      const uint32_t last = a.points.empty() ? 1000 : a.points.back().sample;
      uint32_t sample = Uniform(0, last + 1000);
      if (!a.points.empty() && k % 5 == 0) sample = a.points[Uniform(0, uint32_t(a.points.size() - 1))].sample;
      if (k % 5 == 1) sample = 0;  // a loop or a backwards seek from the previous cached segment
      uint32_t delay = Uniform(0, 1024), current = sample + delay;
      if (k % 5 == 2) current = 0;  // delay exceeds the decoded position, clamped to sample 0 by both sources
      sample = current > delay ? current - delay : 0;
      Put(src.data() + 0x2c, current);
      const float ours = a.Envelope(sample, mine), original = eval(&theirs, data, sample);
      const float originalSource = source(src.data(), delay), originalWrapper = wrapper(src.data(), delay);
      checks += 6;
      const bool same = std::bit_cast<uint32_t>(ours) == std::bit_cast<uint32_t>(original) &&
                        std::bit_cast<uint32_t>(ours) == std::bit_cast<uint32_t>(originalSource) &&
                        std::bit_cast<uint32_t>(ours) == std::bit_cast<uint32_t>(originalWrapper) && mine == theirs &&
                        mine == Get<uint32_t>(src.data() + 0x50) && mine == Get<uint32_t>(src.data() + 0x88);
      if (!same && ++bad <= 10)
        std::printf("sample %u: ours %a cursor %u; exe %a/%a/%a cursors %u/%u/%u\n", sample, ours, mine,
                    original, originalSource, originalWrapper, theirs, Get<uint32_t>(src.data() + 0x50),
                    Get<uint32_t>(src.data() + 0x88));
      const bool normalize = k & 1;
      pbi[0x156] = normalize ? 0x20 : 0;
      const float db1 = std::uniform_real_distribution<float>(-150.f, 24.f)(random);
      const float db2 = std::uniform_real_distribution<float>(-12.f, 12.f)(random);
      Put(pbi.data() + 0xb4, db1);
      Put(pbi.data() + 0x254, db2);
      Put(node.data() + 0x164, 101.f);  // outside the generated range, so the cache refreshes
      gainUpdate(node.data(), pbi.data(), src.data());
      const float mixGain = Pow10((db2 + db1) * 0.05f) * a.Gain(normalize);
      checks += 3;
      bad += std::bit_cast<uint32_t>(mixGain) != Get<uint32_t>(node.data() + 0x168);
      bad += std::bit_cast<uint32_t>(db2 + db1) != Get<uint32_t>(node.data() + 0x164);
      Put(node.data() + 0x168, 0.123f);
      gainUpdate(node.data(), pbi.data(), src.data());
      bad += Get<uint32_t>(node.data() + 0x168) != std::bit_cast<uint32_t>(0.123f);  // unchanged dB keeps the cache
    }
  }

  void Media(const fs::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) { ++bad; return; }
    std::vector<uint8_t> bytes(size_t(f.tellg()));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()));
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4)) { ++bad; return; }
    ++media;
    for (size_t at = 12; at + 8 <= bytes.size();) {
      const uint32_t size = Get<uint32_t>(bytes.data() + at + 4);
      if (size > bytes.size() - at - 8) { ++bad; return; }
      if (!std::memcmp(bytes.data() + at, "akd ", 4)) {
        ++envelopes;
        Check(std::span(bytes).subspan(at + 8, size), 50);
      }
      at += 8 + size + (size & 1);
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
  Test t;
  t.Check({}, 50);
  for (int k = 0; k < 100000; ++k) {
    const uint32_t n = t.Uniform(0, 16);
    std::vector<uint8_t> blob(16 + n * 6);
    Put(blob.data(), std::uniform_real_distribution<float>(0.01f, 2.f)(t.random));
    Put(blob.data() + 4, std::uniform_real_distribution<float>(0.01f, 2.f)(t.random));
    Put(blob.data() + 8, n);
    Put(blob.data() + 12, std::uniform_real_distribution<float>(-96.f, 0.f)(t.random));
    uint32_t sample = 0;
    for (uint32_t i = 0; i < n; ++i) {
      Put(blob.data() + 16 + i * 6, sample);
      Put(blob.data() + 20 + i * 6, uint16_t(t.Uniform(0, 65535)));
      sample += t.Uniform(0, 4) ? t.Uniform(1, 1 << 24) : 0;
    }
    t.Check(blob, 50);
  }
  if (argc > 1) {
    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(argv[1]))
      if (entry.path().extension() == ".wem") paths.push_back(entry.path());
    std::sort(paths.begin(), paths.end());
    if (paths.empty()) ++t.bad;
    for (const auto& path : paths) t.Media(path);
  }
  std::printf("wwise_analysis_oracle: 100000 random envelopes, %zu media (%zu akd), %zu checks, %zu mismatches\n",
              t.media, t.envelopes, t.checks, t.bad);
  return t.bad ? 1 : 0;
}

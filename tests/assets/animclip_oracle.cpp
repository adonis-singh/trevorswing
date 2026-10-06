// Oracle test of port/assets/animclip.cpp: every clip of Peter's and Miles's traversal animsets, the exe's AnimClip
// init 0x28b6a50 and both samplers, the dispatcher 0x28c5b40 and the pose op's 0x28c4450 (Spider-Man2.exe mapped
// in-process), against msm2::assets::AnimClip Sample and SampleSimd, at every frame, every half frame and random times (before the start and past the end for clips that do not loop).
// Compares the 48-byte joints, the joint mask and the joint index map word for word. Needs the game files.
// Usage: animclip_oracle [clips per animset]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

#include "msm2/animclip.h"
#include "msm2/assets.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace {

using Init = MSABI uint64_t (*)(void* clip, const void* header, void* dat1, void* bulk);
using Sample = MSABI void (*)(void* out, void* mask, void* index, void* clip, float t, const void* frame0,
                              const void* frame1, float alpha, void* context);

// The scratch allocator 0x3132ba0 reads: base, capacity +8, mark +0xc, +0x10, minimum alignment +0x14, flags +0x18.
struct Arena {
  uint8_t* base;
  uint32_t capacity, mark, reserved, align, flags;
};
struct Context {
  void* unused;
  Arena* arena;
};

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
};

MSABI void* MemSet(void* d, int c, size_t n) { return std::memset(d, c, n); }

const uint8_t* Dat1Start(const std::vector<uint8_t>& a) {
  uint32_t m;
  std::memcpy(&m, a.data(), 4);
  if (m == 0x44415431) return a.data();
  uint16_t extra;
  std::memcpy(&extra, a.data() + 6, 2);
  return a.data() + 8 + a[5] * 8 + extra;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&MemSet);
  const auto init = o.fn<Init>(0x28b6a50);
  using PortSample = void (msm2::assets::AnimClip::*)(float, std::vector<msm2::assets::JointPose>&,
                                                      std::vector<uint8_t>&) const;
  const std::tuple<uint32_t, Sample, PortSample> samplers[] = {
      {0x28c5b40, o.fn<Sample>(0x28c5b40), &msm2::assets::AnimClip::Sample},
      {0x28c4450, o.fn<Sample>(0x28c4450), &msm2::assets::AnimClip::SampleSimd}};
  const std::string game = std::string(std::getenv("HOME")) + "/Games/MSM2";
  const msm2::assets::Archives archives(game);
  const msm2::assets::Dag dag(game);
  ts::Checker k{"animclip_oracle"};

  static std::vector<uint8_t> scratch(64 << 20);
  Arena arena{scratch.data(), uint32_t(scratch.size()), 0, 0, 16, 0};
  Context ctx{nullptr, &arena};
  const uint64_t limit = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : UINT64_MAX;
  Rng r(1);
  uint64_t clips = 0, samples = 0, jointSamples = 0, sampleId = 0;
  for (const char* animset : {"characters\\hero\\hma_master\\spiderman_traversal.animset",
                              "characters\\hero\\hero_spiderman_milesmorales\\miles_spiderman_traversal.animset"}) {
    uint64_t taken = 0;
    for (const std::string& path : dag.Dependencies(animset)) {
      if (!path.ends_with(".animclip")) continue;
      if (taken++ == limit) break;
      std::vector<uint8_t> asset = archives.Extract(path);
      const msm2::assets::AnimClip port(asset, msm2::assets::AnimClip::Frames::kBulk);

      std::vector<uint8_t> exeAsset = asset;
      uint8_t* dat1 = const_cast<uint8_t*>(Dat1Start(exeAsset));
      uint32_t dat1Size;
      std::memcpy(&dat1Size, dat1 + 8, 4);
      uint8_t* bulk = dat1 + dat1Size < exeAsset.data() + exeAsset.size() ? dat1 + dat1Size : nullptr;
      const msm2::assets::Dat1 d(exeAsset);
      alignas(16) uint8_t header[0x60];
      std::memcpy(header, d.Section(0x9DF23F77).data(), sizeof header);
      alignas(16) uint8_t clip[0xe0] = {};
      if ((init(clip, header, dat1, bulk) & 0xff) == 0) {
        std::printf("FAIL %s: 0x28b6a50 rejected the clip\n", path.c_str());
        ++k.failed;
        continue;
      }
      ++clips;

      const uint32_t n = port.joints, padded = (n + 3) & ~3u;
      std::vector<float> times;
      const bool loops = port.flags & 0x20;
      for (uint32_t f = 0; f <= port.frames; ++f) {
        times.push_back(float(f) / port.fps);
        times.push_back((float(f) + 0.5f) / port.fps);
      }
      for (int i = 0; i < 24; ++i)
        times.push_back(loops ? r.uni(0.0f, 3.0f * port.duration) : r.uni(-0.2f, port.duration + 0.2f));
      times.push_back(port.duration);
      if (!loops) times.insert(times.end(), {-1.0f, -0.0f, 1e9f, NAN});

      std::vector<msm2::assets::JointPose> got;
      std::vector<uint8_t> gotMask;
      std::vector<uint8_t> want(padded * 48 + 256), wantMask(padded + 16);
      std::vector<uint32_t> wantIndex(padded + 8);
      for (float t : times) {
        std::vector<uint32_t> index(port.JointHashes().begin(), port.JointHashes().end());
        index.push_back(0xffffffffu);
        for (const auto& [rva, sample, portSample] : samplers) {
          (port.*portSample)(t, got, gotMask);
          std::memset(want.data(), 0xcd, want.size());
          std::memset(wantMask.data(), 0xcd, wantMask.size());
          sample(want.data(), wantMask.data(), wantIndex.data(), clip, t, nullptr, nullptr, 0.0f, &ctx);
          ++sampleId;
          k.eq_bytes({reinterpret_cast<const uint8_t*>(got.data()), got.size() * 48}, {want.data(), padded * 48}, path.c_str(),
                     sampleId);
          k.eq_bytes(gotMask, {wantMask.data(), padded}, path.c_str(), sampleId);
          k.eq_bytes({reinterpret_cast<const uint8_t*>(index.data()), index.size() * 4},
                     {reinterpret_cast<const uint8_t*>(wantIndex.data()), (n + 1) * 4}, path.c_str(), sampleId);
          if (arena.mark != 0) {
            std::printf("FAIL %s: %#x left the arena mark at %u\n", path.c_str(), rva, arena.mark);
            ++k.failed;
            arena.mark = 0;
          }
        }
        ++samples;
        jointSamples += n;
      }
    }
  }
  std::printf("animclip_oracle: %llu clips, %llu samples, %llu joint samples\n", (unsigned long long)clips,
              (unsigned long long)samples, (unsigned long long)jointSamples);
  return k.report();
}

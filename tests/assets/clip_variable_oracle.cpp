// Oracle test of the clip variable curves (port/assets/animclip.cpp ClipVariable / SampleClipVariable / AnimClip::Variables): the exe's variable sampler 0x28bbc80
// (-> 0x28bc1a0, the Catmull-Rom curve over uniformly spaced keys) beside the port.
//  A. every camera clip of the install (the dag paths with `_cam`): the exe's AnimClip_Init 0x28b6a50 rewrites the clip's variable records in place; the port's records
//     (hash, flags, components, key count, key data offset and keys) are compared with them, then each record is sampled at every key time, every half key, past both ends,
//     random times and the edge values (NaN, infinities, -0, a huge time), both by the exe and by the port;
//  B. random synthetic records and clips (loop flag, frame rate and duration with edge values, 0 .. 70 keys of 0 .. 4 components with non-finite floats, flag bytes 0 / 1 / 3 / 5)
//     sampled at random and edge times (domain: a looping clip has a finite non-negative duration and rate with duration * rate below 2^31). The 16 result bytes are compared bit for bit.
// Needs the game files. Usage: clip_variable_oracle [synthetic cases, default 1000000]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/animclip.h"
#include "msm2/assets.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace {

using Init = MSABI uint64_t (*)(void* clip, const void* header, void* dat1, void* bulk);
using SampleVar = MSABI void* (*)(float* out, const void* clip, const void* record, float t);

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
  bool chance(int pct) { return int(next() % 100) < pct; }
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

template <class T>
T Get(const void* p, size_t o) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + o, sizeof v);
  return v;
}

float EdgeTime(Rng& r, float fps, float duration) {
  switch (r.next() % 14) {
    case 0: return NAN;
    case 1: return INFINITY;
    case 2: return -INFINITY;
    case 3: return -0.0f;
    case 4: return 1e9f;
    case 5: return -1.0f;
    case 6: return duration;
    case 7: return std::nextafter(duration, 0.0f);
    case 8: return std::nextafter(duration, INFINITY);
    case 9: return 0.0f;
    case 10: return fps != 0.0f ? 1.0f / fps : 0.0f;
    default: return r.uni(-0.5f, 2.0f * duration + 0.5f);
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&MemSet);
  const auto init = o.fn<Init>(0x28b6a50);
  const auto sample = o.fn<SampleVar>(0x28bbc80);
  const std::string game = std::string(std::getenv("HOME")) + "/Games/MSM2";
  const msm2::assets::Archives archives(game);
  const msm2::assets::Dag dag(game);
  ts::Checker k{"clip_variable_oracle"};
  const uint64_t synthetic = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1000000;
  Rng r(7);
  uint64_t id = 0, cases = 0, clips = 0, records = 0, skipped = 0;
  auto compare = [&](const char* what, const void* clip, const void* rec, const msm2::assets::ClipVariable& v, float t) {
    alignas(16) float want[4], got[4];
    std::memset(want, 0xcd, sizeof want);
    sample(want, clip, rec, t);
    msm2::assets::SampleClipVariable(got, Get<uint32_t>(clip, 0x30), Get<float>(clip, 0x40), Get<float>(clip, 0x44), v, t);
    ++id, ++cases;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(got), 16}, {reinterpret_cast<const uint8_t*>(want), 16}, what, id);
  };

  // A. the install's camera clips
  for (const std::string& path : dag.WithPrefix("characters/hero")) {
    if (!path.ends_with(".animclip") || path.find("_cam") == std::string::npos) continue;
    std::vector<uint8_t> asset = archives.Extract(path);
    const msm2::assets::Dat1 pd(asset);
    const auto hdr = pd.Section(0x9DF23F77);
    const uint32_t cflags = Get<uint32_t>(hdr.data(), 8);
    if (!(cflags & 1) || cflags & 0x8000 || cflags & 0x80000 || cflags & 0x10000 || Get<uint32_t>(hdr.data(), 0x44) != 0) {
      ++skipped;  // the clip codec the port's AnimClip does not take (the variables of such a clip are not needed)
      continue;
    }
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
    const uint16_t exeCount = Get<uint16_t>(clip, 0x36);
    const uint8_t* exeRecords = reinterpret_cast<const uint8_t*>(Get<uint64_t>(clip, 0x70));
    ++id;
    k.eq_u32(uint32_t(port.Variables().size()), exeCount, (path + ": variable count").c_str(), id);
    if (port.Variables().size() != exeCount) continue;
    const auto keys = d.Find(0x116eb684);
    for (size_t i = 0; i < exeCount; ++i) {
      const msm2::assets::ClipVariable& v = port.Variables()[i];
      const uint8_t* rec = exeRecords + 40 * i;
      ++records;
      ++id;
      k.eq_u32(v.hash, Get<uint32_t>(rec, 0), (path + ": hash").c_str(), id);
      k.eq_u32(v.flags, Get<uint8_t>(rec, 0x10), (path + ": flags").c_str(), id);
      k.eq_u32(v.components, Get<uint8_t>(rec, 0x11), (path + ": components").c_str(), id);
      k.eq_u32(v.keys, Get<uint16_t>(rec, 0x18), (path + ": keys").c_str(), id);
      const uint8_t* exeData = reinterpret_cast<const uint8_t*>(Get<uint64_t>(rec, 0x20));
      k.eq_u32(uint32_t(exeData - keys.data()), uint32_t(reinterpret_cast<const uint8_t*>(v.data) - msm2::assets::Dat1(port.Asset()).Find(0x116eb684).data()), (path + ": key data offset").c_str(), id);
      const float fps = Get<float>(clip, 0x40), dur = Get<float>(clip, 0x44);
      k.eq_f32(port.fps, fps, (path + ": fps").c_str(), id);
      k.eq_f32(port.duration, dur, (path + ": duration").c_str(), id);
      std::vector<float> times;
      for (uint32_t f = 0; f <= uint32_t(v.keys) + 2; ++f) {
        times.push_back(float(f) / fps);
        times.push_back((float(f) + 0.5f) / fps);
      }
      for (int j = 0; j < 40; ++j) times.push_back(EdgeTime(r, fps, dur));
      for (float t : times) compare(path.c_str(), clip, rec, v, t);
    }
  }
  std::printf("A: %llu camera clips (%llu skipped for their codec), %llu variable records\n", (unsigned long long)clips, (unsigned long long)skipped, (unsigned long long)records);

  // B. synthetic
  const uint64_t realCases = cases;
  std::vector<float> keys(70 * 4);
  for (uint64_t n = 0; n < synthetic; ++n) {
    alignas(16) uint8_t clip[0xe0] = {};
    const float fpsPick[] = {30.0f, 60.0f, 24.0f, 0.0f, -30.0f, 1e-3f, 1e6f, NAN, INFINITY};
    const float fps = r.chance(70) ? 30.0f : fpsPick[r.next() % 9];
    const float dur = r.chance(80) ? r.uni(0.0f, 5.0f) : (r.chance(50) ? 0.0f : (r.chance(50) ? NAN : r.uni(-1.0f, 1e5f)));
    uint32_t cflags = uint32_t(r.next()) & ~0x20u;
    // A looping clip takes the key index modulo the key count; the original indexes with a negative remainder (and crashes) when the clamped time times the rate is not a
    // non-negative int, which no clip has: the loop flag is only drawn where it is (the non-looping path clamps any index).
    if (r.chance(35) && std::isfinite(dur) && std::isfinite(fps) && dur >= 0.0f && fps >= 0.0f && double(dur) * double(fps) < 2e9) cflags |= 0x20;
    std::memcpy(clip + 0x30, &cflags, 4);
    std::memcpy(clip + 0x40, &fps, 4);
    std::memcpy(clip + 0x44, &dur, 4);
    const int nk = r.chance(5) ? int(r.next() % 71) : int(r.next() % 10);
    const int comps = r.chance(5) ? 0 : 1 + int(r.next() % 4);
    for (float& f : keys) {
      const uint64_t kind = r.next() % 60;
      f = kind == 0 ? NAN : kind == 1 ? INFINITY : kind == 2 ? -INFINITY : kind == 3 ? -0.0f : kind == 4 ? 1e30f : r.uni(-4.0f, 4.0f);
    }
    alignas(16) uint8_t rec[40] = {};
    const uint8_t flagPick[] = {1, 1, 1, 1, 3, 5, 0, 4, 9, 0x11};
    rec[0x10] = flagPick[r.next() % 10];
    rec[0x11] = uint8_t(comps);
    const uint16_t nk16 = uint16_t(nk);
    std::memcpy(rec + 0x18, &nk16, 2);
    const uint64_t ptr = reinterpret_cast<uint64_t>(keys.data());
    std::memcpy(rec + 0x20, &ptr, 8);
    uint32_t hash = uint32_t(r.next());
    std::memcpy(rec, &hash, 4);
    const msm2::assets::ClipVariable v{hash, rec[0x10], rec[0x11], nk16, keys.data()};
    const float t = r.chance(30) ? EdgeTime(r, fps, dur) : r.uni(-0.2f, std::isfinite(dur) && dur > 0 ? dur + 0.2f : 1.0f);
    compare("synthetic", clip, rec, v, t);
  }
  std::printf("clip_variable_oracle: %llu camera-clip cases, %llu synthetic cases, %llu cases in all\n", (unsigned long long)realCases, (unsigned long long)(cases - realCases),
              (unsigned long long)cases);
  return k.report();
}

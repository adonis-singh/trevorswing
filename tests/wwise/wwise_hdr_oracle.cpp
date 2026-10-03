// CAkHdrBus exponential update 0x4dd3f90 vs the port, on random states and recorded pre/post bus states.
// External parameter lookups use their captured cached values; notification/monitoring calls are inert.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#include "msm2/wwise_hdr.h"
#include "oracle.h"
#include "recording.h"

#define MSABI __attribute__((ms_abi))

namespace {

using msm2::wwise::HdrWindow;
float threshold;
float release;
bool releaseChanged;
MSABI bool Threshold(void*, float* out, float*) { *out = threshold; return false; }
MSABI bool Release(void*, float* seconds, bool* exponential) {
  *exponential = true;
  *seconds = release;
  return releaseChanged;
}
MSABI void* Object(void*) { return nullptr; }
MSABI uint32_t Notify(void*) { return 0; }

template <class T> void Put(uint8_t* p, size_t at, T value) { std::memcpy(p + at, &value, sizeof value); }

HdrWindow Read(std::span<const uint8_t> b) {
  return {ts::at<float>(b, 0x1c8), ts::at<float>(b, 0x1cc), ts::at<float>(b, 0x1d0),
          ts::at<float>(b, 0x1d8), ts::at<float>(b, 0x1dc), ts::at<float>(b, 0x1d4), b[0x1c4]};
}

void Write(std::span<uint8_t> b, const HdrWindow& h, float level) {
  Put(b.data(), 0x14, level);
  Put(b.data(), 0x1c8, h.peak);
  Put(b.data(), 0x1cc, h.top);
  Put(b.data(), 0x1d0, h.window);
  Put(b.data(), 0x1d8, h.threshold);
  Put(b.data(), 0x1dc, h.ratioCoef);
  Put(b.data(), 0x1d4, h.releaseCoef);
  b[0x1c4] = h.flags;
}

bool Same(float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b); }
bool Same(const HdrWindow& a, const HdrWindow& b) {
  return Same(a.peak, b.peak) && Same(a.top, b.top) && Same(a.window, b.window) && a.flags == b.flags;
}

struct Test {
  ts::Oracle& o = ts::Oracle::get();
  const decltype(o.fn<MSABI void (*)(void*)>(0)) update = o.fn<MSABI void (*)(void*)>(0x4dd3f90);
  size_t checks = 0, bad = 0, recorded = 0, missing = 0;

  Test() {
    o.exe.patch_jump(0x4dd6330, (const void*)&Threshold);
    o.exe.patch_jump(0x4dd6230, (const void*)&Release);
    o.exe.patch_jump(0x4e26d90, (const void*)&Object);
    o.exe.patch_jump(0x4da86e0, (const void*)&Notify);
  }

  void Check(HdrWindow before, float level, const HdrWindow* expected = nullptr, uint64_t frame = 0,
             float releaseSeconds = -1.f) {
    std::array<uint8_t, 0x1e0> bus{};
    Write(bus, before, level);
    threshold = before.threshold;
    releaseChanged = releaseSeconds >= 0;
    release = releaseSeconds;
    update(bus.data());
    const HdrWindow original = Read(bus);
    if (releaseChanged) before.releaseCoef = msm2::wwise::HdrReleaseCoefficient(releaseSeconds, 512, 48000);
    before.Update(level);
    checks += 5;
    bool same = Same(before, original) && Same(before.releaseCoef, original.releaseCoef);
    if (expected) { checks += 4; same &= Same(before, *expected); }
    if (!same && ++bad <= 10)
      std::printf("frame %llu: port top/window %a/%a flags %x; exe %a/%a %x; recorded %a/%a %x\n",
                  (unsigned long long)frame, before.top, before.window, before.flags, original.top,
                  original.window, original.flags, expected ? expected->top : 0,
                  expected ? expected->window : 0, expected ? expected->flags : 0);
  }

  void Session(const char* path) {
    const ts::Recording rec = ts::Recording::load(path, {"hdr_window"});
    const auto calls = rec.calls("hdr_window");
    for (const auto& c : calls) {
      const auto pre = c.pre_dump("hdr"), post = c.post_dump("hdr");
      if (pre.size() != 0x1e0 || post.size() != 0x1e0) { ++missing; ++bad; continue; }
      HdrWindow h = Read(pre), expected = Read(post);
      // These are the external lookup results cached by this call, including RTPC changes.
      h.threshold = expected.threshold;
      h.ratioCoef = expected.ratioCoef;
      h.releaseCoef = expected.releaseCoef;
      Check(h, ts::at<float>(pre, 0x14), &expected, c.frame);
      ++recorded;
    }
    if (calls.empty()) { ++missing; ++bad; }
  }
};

}  // namespace

int main(int argc, char** argv) {
  Test t;
  std::mt19937_64 random{1};
  const auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(random); };
  for (size_t k = 0; k < 200000; ++k) {
    HdrWindow h{real(-100.f, 50.f), real(-100.f, 50.f), 0, real(-40.f, 40.f),
                real(0.f, 1.f), real(0.f, 1.f), uint8_t(random())};
    const float level = real(-60.f, 12.f);
    if (k % 4 == 0) h.peak = -4096;
    if (k % 7 == 0) h.top = h.threshold;  // equality attack clears the changing flag
    if (k % 11 == 0) h.releaseCoef = 0;
    if (k % 13 == 0) h.releaseCoef = 1;
    t.Check(h, level, nullptr, 0, k % 3 == 0 ? (k % 6 == 0 ? 0.f : real(0.001f, 3.f)) : -1.f);
  }
  for (int k = 1; k < argc; ++k) t.Session(argv[k]);
  std::printf("wwise_hdr_oracle: 200000 random updates, %zu recorded, %zu checks, %zu mismatches (%zu missing)\n",
              t.recorded, t.checks, t.bad, t.missing);
  return t.bad ? 1 : 0;
}

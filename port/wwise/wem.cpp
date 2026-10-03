#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "wem.h"

namespace msm2::wwise {

float Analysis::Gain(bool normalizeLoudness) const {
  return normalizeLoudness ? downmixGain * loudnessGain : downmixGain;
}

namespace {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 wwise: %s\n", what);
  std::abort();
}

}  // namespace

Analysis ReadAnalysis(std::span<const uint8_t> akd) {
  Analysis a;
  if (akd.empty()) return a;
  if (akd.size() < 16) Fail("short akd header");
  std::memcpy(&a.loudnessGain, akd.data(), 4);
  std::memcpy(&a.downmixGain, akd.data() + 4, 4);
  uint32_t n;
  std::memcpy(&n, akd.data() + 8, 4);
  std::memcpy(&a.peak, akd.data() + 12, 4);
  if (n > (akd.size() - 16) / 6) Fail("akd points past the end");
  a.points.resize(n);
  for (uint32_t i = 0; i < n; ++i) {
    std::memcpy(&a.points[i].sample, akd.data() + 16 + size_t(i) * 6, 4);
    std::memcpy(&a.points[i].attenuation, akd.data() + 20 + size_t(i) * 6, 2);
    if ((!i && a.points[i].sample) || (i && a.points[i].sample < a.points[i - 1].sample))
      Fail("akd envelope points out of order or not starting at zero");
  }
  return a;
}

float Analysis::Envelope(uint32_t sample, uint32_t& cursor) const {
  if (points.empty()) return 0;
  uint32_t from = cursor;
  for (;;) {
    for (uint32_t to = from + 1; to < points.size(); ++to, ++from) {
      if (sample >= points[from].sample && sample < points[to].sample) {
        cursor = from;
        float value = float(points[to].attenuation) - float(points[from].attenuation);
        value = value * float(sample - points[from].sample);
        value = value / float(points[to].sample - points[from].sample);
        value = value + float(points[from].attenuation);
        return -value - peak;
      }
    }
    if (sample >= points[from].sample) {
      cursor = from;
      return -float(points[from].attenuation) - peak;
    }
    from = 0;
  }
}

Pcm DecodeWem(std::span<const uint8_t> wem, const Codebooks& books) {
  if (wem.size() < 12 || std::memcmp(wem.data(), "RIFF", 4) || std::memcmp(wem.data() + 8, "WAVE", 4))
    Fail("not a RIFF WAVE");
  WemChunks c;
  std::span<const uint8_t> akd;
  for (size_t at = 12; at + 8 <= wem.size();) {
    uint32_t size;
    std::memcpy(&size, &wem[at + 4], 4);
    if (size > wem.size() - at - 8) {
      if (!std::memcmp(&wem[at], "data", 4)) Fail("prefetch wem: its data chunk is cut short");
      Fail("RIFF chunk past the end");
    }
    const auto body = wem.subspan(at + 8, size);
    if (!std::memcmp(&wem[at], "fmt ", 4)) c.fmt = body;
    if (!std::memcmp(&wem[at], "data", 4)) c.data = body;
    if (!std::memcmp(&wem[at], "seek", 4)) c.seek = body;
    if (!std::memcmp(&wem[at], "akd ", 4)) akd = body;
    at += 8 + size + (size & 1);
  }
  if (c.fmt.size() < 0x18 || c.data.empty()) Fail("no fmt or data chunk");
  uint16_t format;
  std::memcpy(&format, c.fmt.data(), 2);
  Pcm pcm;
  if (format == 0xFFFF) pcm = DecodeVorbis(c, books);
  else if (format == 0x3041) pcm = DecodeOpus(c);
  else Fail("codec other than Wwise Vorbis and Opus");
  pcm.analysis = ReadAnalysis(akd);
  return pcm;
}

}  // namespace msm2::wwise

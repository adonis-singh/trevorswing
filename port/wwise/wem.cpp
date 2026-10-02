#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "wem.h"

namespace msm2::wwise {

namespace {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 wwise: %s\n", what);
  std::abort();
}

}  // namespace

Pcm DecodeWem(std::span<const uint8_t> wem, const Codebooks& books) {
  if (wem.size() < 12 || std::memcmp(wem.data(), "RIFF", 4) || std::memcmp(wem.data() + 8, "WAVE", 4))
    Fail("not a RIFF WAVE");
  WemChunks c;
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
    at += 8 + size + (size & 1);
  }
  if (c.fmt.size() < 0x18 || c.data.empty()) Fail("no fmt or data chunk");
  uint16_t format;
  std::memcpy(&format, c.fmt.data(), 2);
  if (format == 0xFFFF) return DecodeVorbis(c, books);
  if (format == 0x3041) return DecodeOpus(c);
  Fail("codec other than Wwise Vorbis and Opus");
}

}  // namespace msm2::wwise

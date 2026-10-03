// Wwise Opus (fmt 0x3041, Wwise 2019.2.3 and later): raw Opus packets back to back in data, their sizes in the seek
// chunk; decoded at 48 kHz by libopus 1.2.1 built as MSM2's is (ENABLE_UPDATE_DRAFT, the RFC 8251 hybrid folding).
// Layout as in vgmstream's wwise.c (OPUSWW).
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../third_party/opus/include/opus.h"
#include "wem.h"

namespace msm2::wwise {

namespace {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 wwise opus: %s\n", what);
  std::abort();
}

template <class T>
T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

}  // namespace

// fmt {u16 0x3041, u16 channels, ..., at 0x18 u32 samples, u32 packets, u16 pre-skip, u8 version 1, u8 channel mapping
// 0 (mono or stereo, no mapping table)}; seek: u16 size per packet.
Pcm DecodeOpus(const WemChunks& c) {
  if (c.fmt.size() < 0x24) Fail("fmt chunk too short");
  const uint32_t channels = Get<uint16_t>(&c.fmt[2]), samples = Get<uint32_t>(&c.fmt[0x18]);
  const uint32_t packets = Get<uint32_t>(&c.fmt[0x1c]), skip = Get<uint16_t>(&c.fmt[0x20]);
  if (c.fmt[0x22] != 1 || c.fmt[0x23] != 0 || channels > 2) Fail("not version 1 mono or stereo");
  if (c.seek.size() != size_t(packets) * 2) Fail("seek table does not hold one size per packet");
  int err = 0;
  OpusDecoder* d = opus_decoder_create(48000, int(channels), &err);
  if (!d) Fail("opus_decoder_create failed");
  std::vector<float> pcm, frame(5760 * channels);  // 5760: 120 ms, the longest Opus packet
  size_t at = 0;
  for (uint32_t i = 0; i < packets; i++) {
    const uint16_t size = Get<uint16_t>(&c.seek[i * 2]);
    if (at + size > c.data.size()) Fail("packet past the end of data");
    const int n = opus_decode_float(d, c.data.data() + at, size, frame.data(), 5760, 0);
    if (n < 0) Fail("opus_decode_float failed");
    pcm.insert(pcm.end(), frame.begin(), frame.begin() + size_t(n) * channels);
    at += size;
  }
  opus_decoder_destroy(d);
  if (pcm.size() < size_t(skip + samples) * channels) Fail("fewer samples than the header's");
  return {48000, channels, {pcm.begin() + size_t(skip) * channels, pcm.begin() + size_t(skip + samples) * channels}, {}};
}

}  // namespace msm2::wwise

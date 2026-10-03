// MSM2's Wwise 2022.1 audio (soundbank version 145): .wem media in Wwise Vorbis and Wwise Opus. Formats as in
// vgmstream (src/meta/wwise.c, src/coding/vorbis_custom_utils_wwise.c, from hcs's ww2ogg); see docs/re/wwise.md.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace msm2::wwise {

// The aoTuV6.03 Vorbis library in ww2ogg's packed-codebook format (books followed by LE u32 offsets).
// tools/wwise_codebooks.py imports the user's library into ignored data/audio; no executable image is read.
class Codebooks {
 public:
  explicit Codebooks(std::span<const uint8_t> packed);
  std::span<const uint8_t> Get(uint32_t id) const;

 private:
  std::vector<uint8_t> data_;
  std::vector<uint32_t> offsets_;
};

// Media analysis from the akd chunk (source +0x10, 0x4dae400): two linear normalization gains, envelope
// peak in dB and packed {u32 sample, u16 attenuation} points. Envelope reads match 0x4db0110 / 0x4db2e10.
struct Analysis {
  struct Point {
    uint32_t sample;
    uint16_t attenuation;
  };
  float loudnessGain = 1, downmixGain = 1, peak = 0;
  std::vector<Point> points;

  // dB relative to the media's peak. The cursor survives forward playback, seeks and loops; no points yields 0.
  float Envelope(uint32_t sample, uint32_t& cursor) const;
  // The media factor in VPL gain update 0x4ded740: downmix gain, times loudness gain when enabled.
  float Gain(bool normalizeLoudness) const;
};

Analysis ReadAnalysis(std::span<const uint8_t> akd);

struct Pcm {
  uint32_t rate, channels;
  std::vector<float> samples;  // interleaved, in the wem's channel order
  Analysis analysis;
};

// Decodes a whole .wem: Wwise Vorbis (fmt 0xFFFF with 0x30 bytes of extradata, as Wwise v62+ writes it) or Wwise
// Opus (0x3041, 48 kHz); fatal on a prefetch (a data chunk cut short; the full stream is its own asset).
Pcm DecodeWem(std::span<const uint8_t> wem, const Codebooks& books);

}  // namespace msm2::wwise

// MSM2's Wwise 2022.1 audio (soundbank version 145): .wem media in Wwise Vorbis and Wwise Opus. Formats as in
// vgmstream (src/meta/wwise.c, src/coding/vorbis_custom_utils_wwise.c, from hcs's ww2ogg); see docs/re/wwise.md.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace msm2::wwise {

// The aoTuV 6.03 codebook library Wwise's Vorbis setups name by 10-bit id, from the loaded exe image
// (msm2::loadImage): 598 packed codebooks; RVA 0xaab5960 holds a pointer to each and one past the last.
class Codebooks {
 public:
  explicit Codebooks(uint64_t imageBase);
  std::span<const uint8_t> Get(uint32_t id) const;

 private:
  const uint8_t* const* table_;
};

struct Pcm {
  uint32_t rate, channels;
  std::vector<float> samples;  // interleaved, in the wem's channel order
};

// Decodes a whole .wem: Wwise Vorbis (fmt 0xFFFF with 0x30 bytes of extradata, as Wwise v62+ writes it) or Wwise
// Opus (0x3041, 48 kHz); fatal on a prefetch (a data chunk cut short; the full stream is its own asset).
Pcm DecodeWem(std::span<const uint8_t> wem, const Codebooks& books);

}  // namespace msm2::wwise

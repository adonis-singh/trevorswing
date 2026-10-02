// The chunks of a .wem the codecs read, and the codecs DecodeWem dispatches to by fmt format tag.
#pragma once
#include <span>

#include "msm2/wwise.h"

namespace msm2::wwise {

struct WemChunks {
  std::span<const uint8_t> fmt, data, seek;
};

Pcm DecodeVorbis(const WemChunks& c, const Codebooks& books);  // 0xFFFF
Pcm DecodeOpus(const WemChunks& c);                            // 0x3041

}  // namespace msm2::wwise

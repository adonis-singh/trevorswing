#pragma once

#include <cstddef>
#include <cstdint>

namespace msm2::assets {

// A GDeflate tile stream (DirectStorage, DSAR block type 2): decodes exactly outSize bytes.
void GDeflate(const uint8_t* in, size_t n, uint8_t* out, size_t outSize);

}  // namespace msm2::assets

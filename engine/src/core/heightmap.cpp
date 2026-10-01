#include "tse/heightmap.h"

#include <cmath>

namespace tse {

Heightmap::Heightmap(const CacheFile& file)
    : grid_(file.get<fmt::HeightmapGrid>("grid")[0]), minHeights_(file.bytes("minheights")) {
    if (minHeights_.size() != static_cast<size_t>(grid_.width) * grid_.height)
        fatal(file.path() + ": minheights is not width x height bytes");
    invCell_[0] = static_cast<float>(grid_.width) / (grid_.bbMax[0] - grid_.bbMin[0]);
    invCell_[1] = static_cast<float>(grid_.height) / (grid_.bbMax[1] - grid_.bbMin[1]);
}

float Heightmap::height(float x, float y) const {
    // roundps floor, cvttps2dq, then 0 <= cell < width / height: NaN and out-of-range cells fail the float compares
    // as they fail the game's integer ones
    const float fx = std::floor((x - grid_.bbMin[0]) * invCell_[0]);
    const float fy = std::floor((y - grid_.bbMin[1]) * invCell_[1]);
    float b = 0.0f;
    if (fx >= 0.0f && fy >= 0.0f && fx < static_cast<float>(grid_.width) && fy < static_cast<float>(grid_.height))
        b = static_cast<float>(minHeights_[static_cast<size_t>(fy) * grid_.width + static_cast<size_t>(fx)]);
    return b / 255.0f * (grid_.bbMax[2] - grid_.bbMin[2]) + grid_.bbMin[2];
}

}  // namespace tse

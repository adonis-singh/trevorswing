// GTA's world height map (heightmap.tsc, common:/data/levels/gta5/heightmap.dat) and its height lookup 0xc86240.
// The game also loads heightmapheistisland.dat, into a second map (0x42ebe80) whose enable byte +0x98 is 0 outside
// the island (peeked live), so 0xc85fa0 picks the main map (0x42ebd88) everywhere and the island is not imported.
#pragma once
#include <cstdint>
#include <span>

#include "tse/cache.h"

namespace tse {

class Heightmap {
public:
    explicit Heightmap(const CacheFile& file);
    // 0xc86240: the cell's min-height byte (the file's second half) scaled into the map's z bounds; the min z outside
    // the grid and outside a row's run.
    float height(float x, float y) const;

private:
    fmt::HeightmapGrid grid_;
    float invCell_[2];  // map +0x9c: float(width, height) / (bbMax.xy - bbMin.xy), from the loader 0xc85d60
    std::span<const uint8_t> minHeights_;
};

}  // namespace tse

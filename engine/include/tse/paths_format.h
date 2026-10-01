// paths.tsc, written by engine/importer/Paths.cs (tsimport --paths): every nodes<area>.ynd of the install, its arrays
// verbatim in the layout CPathFind holds in memory. Sections: "regions" (PathRegionEntry), "nodes" (0x28 bytes each),
// "links" (8), "junctions" (12), "heightmap" (bytes), "junctionrefs" (8), "strings".
#pragma once
#include <cstdint>

namespace tse::fmt {

struct PathRegionEntry {
    uint32_t area;        // y * 32 + x of the 512 m cell from (-8192, -8192); 1024+ are the island cells
    uint32_t source;      // string: rpf path of the chosen file
    uint32_t candidates;  // number of files with this name (base, update, DLC)
    uint32_t nodes, vehicleNodes, pedNodes, links, junctions, heightmapBytes, junctionRefs, unk48;
    uint32_t nodeStart, linkStart, junctionStart, heightmapStart, junctionRefStart;
};
static_assert(sizeof(PathRegionEntry) == 64);

}  // namespace tse::fmt

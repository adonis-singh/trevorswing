// GTA's path node graph (CPathFind, GTA5_Enhanced global 0x4426e10: regions at +0x1640) built from paths.tsc, the
// player's nodes*.ynd as the importer packs them. Docs: docs/re-gta/paths.md.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "tse/cache.h"
#include "tse/paths_format.h"

namespace tse::paths {

// A path region as CPathFind holds it: the nodes<area>.ynd resource (NodeDictionary) with live pointers.
struct Region {
    uint64_t vft, pagesInfo;
    uint8_t* nodes;  // 0x28 bytes per node, vehicle nodes first, each kind sorted by y; +0x18 is route-search state
    uint32_t nodeCount, vehicleNodeCount, pedNodeCount, unk24;
    const uint8_t* links;  // 8 bytes per link
    uint32_t linkCount, unk34;
    const uint8_t* junctions;
    const uint8_t* heightmap;
    uint32_t unk48, unk4c;
    const uint8_t* junctionRefs;
    uint16_t junctionRefCount0, junctionRefCount1;
    uint32_t unk5c, junctionCount, heightmapCount, unk68, unk6c;
};
static_assert(sizeof(Region) == 0x70);

constexpr uint32_t kRegionSlots = 2048;  // 1024 map cells, then 1024 island cells (CPathFind +0x4be6 selects them)

// Native f4ff60 expires the 32 junction-use slots in the caller's live CPathFind; phase/timer stay in image state.
void UpdateJunctions(uint64_t pathFind);

// The regions of paths.tsc in CPathFind's slot order.
struct PathFind {
    explicit PathFind(const std::string& pathsTsc);
    PathFind(const PathFind&) = delete;
    PathFind& operator=(const PathFind&) = delete;

    const Region* regions[kRegionSlots] = {};  // CPathFind +0x1640

private:
    CacheFile file_;
    std::vector<uint8_t> nodes_;  // file nodes with +0x18 set to 0x7ffe, as the game holds them after load
    std::vector<std::unique_ptr<Region>> owned_;
};

}  // namespace tse::paths

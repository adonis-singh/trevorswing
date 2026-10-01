// GTA's path node graph (CPathFind, GTA5_Enhanced global 0x4426e10) over paths.tsc, and its queries, ported from
// the exe. Docs: docs/re-gta/paths.md.
#pragma once
#include <cstdint>
#include <cstring>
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

// Node fields at the offsets the exe reads them (u32 words at +0x20 and +0x24 hold the flag bytes and z).
template <class T>
inline T rd(const uint8_t* p, uint32_t off) {
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}
inline uint16_t nodeArea(const uint8_t* n) { return rd<uint16_t>(n, 0x10); }
inline int16_t nodeLinkStart(const uint8_t* n) { return rd<int16_t>(n, 0x1a); }
inline int16_t nodeX(const uint8_t* n) { return rd<int16_t>(n, 0x1c); }
inline int16_t nodeY(const uint8_t* n) { return rd<int16_t>(n, 0x1e); }
inline int16_t nodeZ(const uint8_t* n) { return rd<int16_t>(n, 0x22); }
inline uint32_t nodeW20(const uint8_t* n) { return rd<uint32_t>(n, 0x20); }
inline uint32_t nodeW24(const uint8_t* n) { return rd<uint32_t>(n, 0x24); }
inline uint32_t nodeLinkCount(const uint8_t* n) { return nodeW24(n) >> 11 & 0x1f; }

// Node address: region (area) in the low 16 bits, node index in the high 16; 0xffff area = none.
constexpr uint32_t kNoNode = 0xffffffffu;

constexpr uint32_t kRegionSlots = 2048;  // 1024 map cells, then 1024 island cells (CPathFind +0x4be6 selects them)

// The CPathFind state the ported queries read.
struct PathFind {
    explicit PathFind(const std::string& pathsTsc);
    PathFind(const PathFind&) = delete;
    PathFind& operator=(const PathFind&) = delete;

    const Region* regions[kRegionSlots] = {};  // CPathFind +0x1640
    bool flag4be5 = false, flag4be6 = false, flag4d28 = false;
    bool lanes4m = false;  // global 0x43e10b0: every lane is 4 m wide when picking a lane (link +4 bit 9 otherwise)

    const uint8_t* node(uint32_t id) const { return regions[id & 0xffff]->nodes + (id >> 16) * 0x28; }

private:
    CacheFile file_;
    std::vector<uint8_t> nodes_;  // file nodes with +0x18 set to 0x7ffe, as the game holds them after load
    std::vector<std::unique_ptr<Region>> owned_;
};

// 0xf60d20: world position of a node (x, y / 4, z / 32); false (and zero) when its region is not loaded.
bool NodePosition(const PathFind& pf, uint32_t id, float out[3]);

// Options of the closest-node search, in the exe's argument order (0xf4df20 args 5-20, 0xf58920 args 6-22).
struct ClosestNodeQuery {
    int32_t mode = 0;               // 0: skip switched-off nodes (+0x24 bit 7); 1: prefer switched-on ones; else: any
    bool skipW24Bit3 = false;       // reject nodes with +0x24 bit 3
    bool w24Bit5Wanted = false;     // accept only nodes whose +0x24 bit 5 equals this
    bool specialType7Wanted = false;  // accept only nodes whose special type (+0x21 >> 3) == 7 equals this
    bool useHeading = false;        // score += (|dot(dir, neighbour axis)| - 1) * -50 on 2-link nodes (0xf59330)
    float dirX = 0, dirY = 0;
    float zWeight = 0;              // |dz| above zTolerance counts zWeight times
    float zTolerance = 0;
    int32_t zone = -1;              // >= 0: node position must lie in this zone (0x12d5070; not ported, must be -1)
    bool densityOnly = false;       // full scan; reject density 0 (+0x27 low nibble) and +0x24 bit 0 unless flag4d28
    bool skipOneWayPairs = false;   // reject 2-link nodes whose both links carry lanes in one direction only
    const uint32_t* preferred = nullptr;  // 14 node ids (u32 at stride 8); other nodes score +25
    bool skipW20Bit8OrW24Bit2 = false;
    bool skipSwitchedOffWithW24Top = false;  // reject +0x24 bit 7 with any of bits 28-30
};

// CPathFind::FindNodeClosestToCoors 0xf4df20: the node with the lowest score within maxDist of pos, searching the
// position's region and then up to four rings of neighbouring regions. kNoNode if none.
uint32_t FindNodeClosestToCoors(const PathFind& pf, const float pos[3], float maxDist, const ClosestNodeQuery& q);

// 0xf58920: scans one region. best is the score to beat (in/out); *out is replaced by every accepted node.
// yWindow > 0 limits the scan to nodes within yWindow of pos in y (binary search on the y-sorted nodes).
void FindNodeClosestInRegion(const PathFind& pf, uint32_t* out, uint32_t region, const float pos[3], float* best,
                             const ClosestNodeQuery& q, float yWindow);

// 0xf58730: distance from p to a node, or to the nearest of its link segments when it has links.
float DistanceToNodeOrLinks(const PathFind& pf, const uint8_t* node, const float p[3]);
// 0xccffd0: squared distance from p to the segment a-b.
float SegmentDistSq(const float a[3], const float b[3], const float p[3]);
// 0xf59330: |dot((dirX, dirY), normalised axis between a 2-link node's neighbours)|, else def.
float NodeAxisAlignment(const PathFind& pf, const uint8_t* node, float dirX, float dirY, float def);

// A link a -> b, the link's index in a's region, and a lane on it.
struct NodePair {
    uint32_t a = kNoNode, b = kNoNode;
    int16_t link = -1;
    int8_t lane = -1;
};

// CPathFind::FindNodePairToMatchVehicle 0xf55220: the vehicle link (a -> b) within radius of pos whose score
// (distance, heading against dir, lateral offset outside the lanes, height, one-way and switched-off penalties) is
// lowest, and the lane pos is in. Nodes must have +0x24 bit 5 == w24Bit5. noBackPenalty drops the +10 for links
// pointing away from dir. hint/hintTarget: a link (hint -> hintTarget) scored first. pos and dir are xyz(w).
bool FindNodePairToMatchVehicle(const PathFind& pf, const float pos[4], const float dir[4], NodePair& out, bool w24Bit5,
                                float radius, bool noBackPenalty, uint32_t hint, uint32_t hintTarget);
// 0xf5e5e0: one region of it. best is the score to beat (in/out). nodeIndex >= 0 (with linkIndex >= 0) scores one
// node's links (or one link); otherwise the nodes within radius of pos in y.
void FindNodePairInRegion(const PathFind& pf, int32_t region, const float pos[4], const float dir[4], bool w24Bit5,
                          float radius, bool noBackPenalty, float* best, NodePair& out, int32_t nodeIndex,
                          int32_t linkIndex);

}  // namespace tse::paths

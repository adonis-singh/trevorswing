#include "tse/paths.h"

#include <cstring>
#include <span>

namespace tse::paths {

PathFind::PathFind(const std::string& pathsTsc) : file_(pathsTsc) {
    auto regs = file_.get<fmt::PathRegionEntry>("regions");
    auto fileNodes = file_.bytes("nodes"), links = file_.bytes("links"), juncs = file_.bytes("junctions");
    auto hmap = file_.bytes("heightmap"), jrefs = file_.bytes("junctionrefs");
    nodes_.assign(fileNodes.begin(), fileNodes.end());
    for (size_t i = 0; i < nodes_.size(); i += 0x28) {
        const int16_t far = 0x7ffe;
        std::memcpy(&nodes_[i + 0x18], &far, 2);
    }
    std::span<uint8_t> nodes(nodes_);
    for (const fmt::PathRegionEntry& e : regs) {
        if (e.area >= kRegionSlots) fatal(pathsTsc + ": region area " + std::to_string(e.area) + " out of range");
        auto r = std::make_unique<Region>();
        r->nodes = e.nodes ? nodes.data() + size_t(e.nodeStart) * 0x28 : nullptr;
        r->nodeCount = e.nodes, r->vehicleNodeCount = e.vehicleNodes, r->pedNodeCount = e.pedNodes;
        r->links = e.links ? links.data() + size_t(e.linkStart) * 8 : nullptr;
        r->linkCount = e.links;
        r->junctions = e.junctions ? juncs.data() + size_t(e.junctionStart) * 12 : nullptr;
        r->heightmap = e.heightmapBytes ? hmap.data() + e.heightmapStart : nullptr;
        r->unk48 = e.unk48;
        r->junctionRefs = e.junctionRefs ? jrefs.data() + size_t(e.junctionRefStart) * 8 : nullptr;
        r->junctionRefCount0 = r->junctionRefCount1 = static_cast<uint16_t>(e.junctionRefs);
        r->junctionCount = e.junctions, r->heightmapCount = e.heightmapBytes;
        regions[e.area] = r.get();
        owned_.push_back(std::move(r));
    }
}

}  // namespace tse::paths

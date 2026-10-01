// paths.tsc against the regions CPathFind holds in a running game (engine/tools/gta_paths_probe.py dumps them).
// Node +0x18 is excluded: it is route-search state that the loader sets to 0x7ffe.
//   tse_paths_live <paths.tsc> <probe_dir>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "tse/paths.h"

using namespace tse::paths;

int main(int argc, char** argv) {
    if (argc != 3) tse::fatal("usage: tse_paths_live <paths.tsc> <probe_dir>");
    PathFind pf(argv[1]);
    int same = 0, diff = 0, liveOnly = 0, tscOnly = 0;
    unsigned long long nodeBits[6][32] = {}, linkBits[2][32] = {}, nodes = 0, links = 0;
    for (uint32_t s = 0; s < 1024; s++) {
        std::ifstream f(std::string(argv[2]) + "/region_" + std::to_string(s) + ".bin", std::ios::binary);
        const Region* r = pf.regions[s];
        if (!f) {
            tscOnly += r != nullptr;
            continue;
        }
        std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
        const Region* live = reinterpret_cast<const Region*>(b.data());
        if (!r) {
            std::printf("slot %u: %u live nodes, not in paths.tsc\n", s, live->nodeCount);
            liveOnly++;
            continue;
        }
        if (r->nodeCount != live->nodeCount || r->vehicleNodeCount != live->vehicleNodeCount ||
            r->linkCount != live->linkCount) {
            std::printf("slot %u: live %u/%u nodes %u links, paths.tsc %u/%u nodes %u links\n", s, live->nodeCount,
                        live->vehicleNodeCount, live->linkCount, r->nodeCount, r->vehicleNodeCount, r->linkCount);
            diff++;
            continue;
        }
        const uint8_t* ln = b.data() + sizeof(Region);
        const uint8_t* ll = ln + size_t(live->nodeCount) * 0x28;
        bool ok = true;
        for (uint32_t i = 0; i < r->nodeCount; i++)
            for (int w = 0; w < 6; w++) {
                uint32_t a, c;
                std::memcpy(&a, ln + i * 0x28 + 0x10 + w * 4, 4), std::memcpy(&c, r->nodes + i * 0x28 + 0x10 + w * 4, 4);
                uint32_t x = (a ^ c) & (w == 2 ? 0xffff0000u : ~0u);
                for (int k = 0; k < 32; k++) nodeBits[w][k] += x >> k & 1;
                ok &= x == 0;
            }
        for (uint32_t i = 0; i < r->linkCount; i++)
            for (int w = 0; w < 2; w++) {
                uint32_t a, c;
                std::memcpy(&a, ll + i * 8 + w * 4, 4), std::memcpy(&c, r->links + i * 8 + w * 4, 4);
                for (int k = 0; k < 32; k++) linkBits[w][k] += (a ^ c) >> k & 1;
                ok &= a == c;
            }
        nodes += r->nodeCount, links += r->linkCount;
        if (ok)
            same++;
        else {
            std::printf("slot %u: same counts, different bits\n", s);
            diff++;
        }
    }
    for (int w = 0; w < 6; w++)
        for (int k = 0; k < 32; k++)
            if (nodeBits[w][k]) std::printf("node +%#x bit %d differs in %llu nodes\n", 0x10 + w * 4, k, nodeBits[w][k]);
    for (int w = 0; w < 2; w++)
        for (int k = 0; k < 32; k++)
            if (linkBits[w][k]) std::printf("link +%d bit %d differs in %llu links\n", w * 4, k, linkBits[w][k]);
    std::printf("%d regions identical, %d differ, %d only live, %d only in paths.tsc (%llu nodes, %llu links compared)\n",
                same, diff, liveOnly, tscOnly, nodes, links);
    return diff || liveOnly || tscOnly;
}

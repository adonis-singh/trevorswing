// Differential test of the engine's path node queries (engine/src/traffic/paths.cpp) against GTA5_Enhanced's own code,
// mapped from the runtime dump and called in-process (tests/math/pe.h). The dump's CPathFind (0x4426e10) gets the
// engine's region images in its region table (+0x1640), so both sides read the same nodes.
//   FindNodeClosestToCoors 0xf4df20, FindNodeClosestInRegion 0xf58920, DistanceToNodeOrLinks 0xf58730,
//   SegmentDistSq 0xccffd0, NodeAxisAlignment 0xf59330, NodePosition 0xf60d20; random query options and positions
//   (near random nodes and anywhere on the map).
//   tse_paths_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [queries]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "../../tests/math/pe.h"
#include "tse/paths.h"

using namespace tse;
using namespace tse::paths;

namespace {

#define MS __attribute__((ms_abi))
using ClosestFn = uint32_t*(MS*)(void* pf, uint32_t* out, const float* pos, float maxDist, int32_t mode, bool a6,
                                 bool a7, bool a8, uint64_t a9, bool heading, float dirX, float dirY, float zW, float zTol,
                                 int32_t zone, bool density, bool oneway, const uint32_t* pref, bool a19, bool a20);
using RegionFn = void(MS*)(void* pf, uint32_t* out, uint32_t region, const float* pos, float* best, int32_t mode, bool a7,
                           bool a8, bool a9, bool a10, bool heading, float dirX, float dirY, float zW, float zTol,
                           int32_t zone, bool density, bool oneway, float yWindow, const uint32_t* pref, bool a21, bool a22);
using DistFn = float(MS*)(void* pf, const uint8_t* node, const float* p);
using SegFn = float(MS*)(const float* a, const float* b, const float* p);
using AxisFn = float(MS*)(void* pf, const uint8_t* node, float dirX, float dirY, float def);
using PosFn = void(MS*)(void* pf, float* out, uint32_t id, bool* ok);
using PairFn = bool(MS*)(void* pf, const float* pos, const float* dir, uint32_t* a, uint32_t* b, bool w24Bit5,
                         int16_t* link, int8_t* lane, float radius, bool noBack, uint32_t hint, uint32_t hintTarget);
using PairRegionFn = void(MS*)(void* pf, int32_t region, const float* pos, const float* dir, bool w24Bit5, float radius,
                               bool noBack, float* best, uint32_t* a, uint32_t* b, int16_t* link, int8_t* lane,
                               int32_t node, int32_t linkIndex);

uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

struct Count {
    const char* name;
    uint64_t checks = 0, mismatches = 0;
    bool check(bool eq) {
        checks++;
        if (!eq) mismatches++;
        return eq || mismatches > 10;
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_paths_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [queries]");
    uint64_t queries = argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 200000;
    PathFind pf(argv[1]);
    pe::Image exe = pe::map(argv[2]);
    uint8_t* gpf = reinterpret_cast<uint8_t*>(exe.va(0x4426e10));
    std::memcpy(gpf + 0x1640, pf.regions, sizeof pf.regions);
    gpf[0x4d28] = pf.flag4d28;
    auto closest = reinterpret_cast<ClosestFn>(exe.va(0xf4df20));
    auto inRegion = reinterpret_cast<RegionFn>(exe.va(0xf58920));
    auto dist = reinterpret_cast<DistFn>(exe.va(0xf58730));
    auto seg = reinterpret_cast<SegFn>(exe.va(0xccffd0));
    auto axis = reinterpret_cast<AxisFn>(exe.va(0xf59330));
    auto npos = reinterpret_cast<PosFn>(exe.va(0xf60d20));
    auto pair = reinterpret_cast<PairFn>(exe.va(0xf55220));
    auto pairRegion = reinterpret_cast<PairRegionFn>(exe.va(0xf5e5e0));
    uint8_t* lanes4m = reinterpret_cast<uint8_t*>(exe.va(0x43e10b0));

    std::vector<uint32_t> ids;
    for (uint32_t a = 0; a < 0x400; a++)
        if (pf.regions[a])
            for (uint32_t i = 0; i < pf.regions[a]->nodeCount; i++) ids.push_back(i << 16 | a);
    std::printf("%zu nodes in %u regions\n", ids.size(), 0x400u);

    Count cPos{"node_position"}, cSeg{"segment_dist"}, cDist{"node_link_dist"}, cAxis{"axis_alignment"},
        cRegion{"closest_in_region"}, cClosest{"closest_to_coors"}, cPair{"node_pair"},
        cPairRegion{"node_pair_in_region"};
    uint64_t found = 0, pairsFound = 0, hinted = 0;
    std::mt19937_64 rng(12345);
    auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    auto coin = [&](int n) { return rng() % n == 0; };

    for (uint32_t id : ids) {
        alignas(16) float a[4], b[4] = {};
        bool okA = NodePosition(pf, id, a), okB = false;
        npos(gpf, b, id, &okB);
        cPos.check(okA == okB && std::memcmp(a, b, 12) == 0);
        const uint8_t* n = pf.node(id);
        alignas(16) float p[4] = {a[0] + uni(-30, 30), a[1] + uni(-30, 30), a[2] + uni(-10, 10), 0};
        float d1 = DistanceToNodeOrLinks(pf, n, p), d2 = dist(gpf, n, p);
        if (!cDist.check(bits(d1) == bits(d2))) std::printf("node_link_dist %08x: %a vs %a\n", id, d1, d2);
        float dx = uni(-1, 1), dy = uni(-1, 1);
        float x1 = NodeAxisAlignment(pf, n, dx, dy, 7.0f), x2 = axis(gpf, n, dx, dy, 7.0f);
        if (!cAxis.check(bits(x1) == bits(x2))) std::printf("axis %08x: %a vs %a\n", id, x1, x2);
    }
    for (int i = 0; i < 2000000; i++) {
        alignas(16) float a[4], b[4], p[4];
        for (int k = 0; k < 3; k++) a[k] = uni(-100, 100), b[k] = coin(50) ? a[k] : uni(-100, 100), p[k] = uni(-150, 150);
        float s1 = SegmentDistSq(a, b, p), s2 = seg(a, b, p);
        cSeg.check(bits(s1) == bits(s2));
    }

    for (uint64_t qi = 0; qi < queries; qi++) {
        ClosestNodeQuery q;
        int m = int(rng() % 4);
        q.mode = m == 3 ? 2 : m;
        q.skipW24Bit3 = coin(3);
        q.w24Bit5Wanted = coin(8);
        q.specialType7Wanted = coin(10);
        q.useHeading = coin(2);
        float ang = uni(-3.14159f, 3.14159f);
        q.dirX = std::cos(ang), q.dirY = std::sin(ang);
        q.zWeight = coin(2) ? 3.0f : uni(0, 5);
        q.zTolerance = coin(2) ? 0.0f : uni(0, 10);
        q.densityOnly = coin(6);
        q.skipOneWayPairs = coin(3);
        q.skipW20Bit8OrW24Bit2 = coin(3);
        q.skipSwitchedOffWithW24Top = coin(3);
        alignas(16) uint32_t pref[28] = {};
        if (coin(4)) {
            uint32_t base = ids[rng() % ids.size()];
            for (int k = 0; k < 14; k++) pref[k * 2] = coin(2) ? (base + (uint32_t(k) << 16)) : ids[rng() % ids.size()];
            q.preferred = pref;
        }
        alignas(16) float pos[4] = {};
        if (coin(3)) {
            pos[0] = uni(-4000, 4500), pos[1] = uni(-4000, 8000), pos[2] = uni(-50, 300);
        } else {
            float np[3];
            NodePosition(pf, ids[rng() % ids.size()], np);
            float r = coin(2) ? 5.0f : 80.0f;
            pos[0] = np[0] + uni(-r, r), pos[1] = np[1] + uni(-r, r), pos[2] = np[2] + uni(-r, r) * 0.3f;
        }
        const float dists[] = {2.0f, 10.0f, 30.0f, 100.0f, 400.0f, 999999.9f};
        float maxDist = coin(5) ? uni(0, 300) : dists[rng() % 6];

        // One region, with and without the y window.
        uint32_t region = uint32_t(std::clamp(int((pos[1] + 8192) / 512), 0, 31) * 32 + std::clamp(int((pos[0] + 8192) / 512), 0, 31));
        uint32_t start = coin(3) ? ids[rng() % ids.size()] : kNoNode;
        uint32_t o1 = start, o2 = start;
        float b1 = maxDist, b2 = maxDist, yw = coin(2) ? maxDist : 0.0f;
        FindNodeClosestInRegion(pf, &o1, region, pos, &b1, q, yw);
        inRegion(gpf, &o2, region, pos, &b2, q.mode, q.skipW24Bit3, q.w24Bit5Wanted, q.specialType7Wanted, false,
                 q.useHeading, q.dirX, q.dirY, q.zWeight, q.zTolerance, -1, q.densityOnly, q.skipOneWayPairs, yw,
                 q.preferred, q.skipW20Bit8OrW24Bit2, q.skipSwitchedOffWithW24Top);
        if (!cRegion.check(o1 == o2 && bits(b1) == bits(b2))) {
            std::printf("closest_in_region q%llu region %u pos %a %a %a yw %g: %08x %a vs %08x %a\n", (unsigned long long)qi,
                        region, pos[0], pos[1], pos[2], yw, o1, b1, o2, b2);
            std::printf("  mode %d b3 %d b5 %d t7 %d head %d zw %g ztol %g dens %d oneway %d pref %d s8 %d stop %d\n", q.mode,
                        q.skipW24Bit3, q.w24Bit5Wanted, q.specialType7Wanted, q.useHeading, q.zWeight, q.zTolerance,
                        q.densityOnly, q.skipOneWayPairs, q.preferred != nullptr, q.skipW20Bit8OrW24Bit2,
                        q.skipSwitchedOffWithW24Top);
            const uint8_t* n = pf.node(o2);
            std::printf("  their node w20 %08x w24 %08x y %d\n", nodeW20(n), nodeW24(n), nodeY(n));
        }

        uint32_t r1 = FindNodeClosestToCoors(pf, pos, maxDist, q), r2 = 0xdeadbeef;
        closest(gpf, &r2, pos, maxDist, q.mode, q.skipW24Bit3, q.w24Bit5Wanted, q.specialType7Wanted, 0, q.useHeading,
                q.dirX, q.dirY, q.zWeight, q.zTolerance, -1, q.densityOnly, q.skipOneWayPairs, q.preferred,
                q.skipW20Bit8OrW24Bit2, q.skipSwitchedOffWithW24Top);
        found += r1 != kNoNode;
        if (!cClosest.check(r1 == r2))
            std::printf("closest_to_coors q%llu pos %a %a %a max %a mode %d: %08x vs %08x\n", (unsigned long long)qi,
                        pos[0], pos[1], pos[2], maxDist, q.mode, r1, r2);

        // Node pair: a heading, a radius, the filters, the 4 m lane global and sometimes a real hint link.
        pf.lanes4m = coin(8);
        *lanes4m = pf.lanes4m;
        alignas(16) float dir[4] = {std::cos(ang), std::sin(ang), uni(-0.3f, 0.3f), 0};
        if (coin(5)) dir[0] *= uni(0, 2), dir[1] *= uni(0, 2);
        const float radii[] = {5.0f, 20.0f, 60.0f, 100.0f};
        float radius = coin(4) ? uni(0, 200) : radii[rng() % 4];
        bool bit5 = coin(10), noBack = coin(2);
        uint32_t hint = coin(2) ? 0xffffffffu : ids[rng() % ids.size()], target = coin(2) ? hint : 0xffffffffu;
        if (hint != 0xffffffffu && coin(2)) {
            const uint8_t* hn = pf.node(hint);
            uint32_t lc = nodeLinkCount(hn);
            if (lc) {
                const Region* hr = pf.regions[hint & 0xffff];
                target = rd<uint32_t>(hr->links, uint32_t((nodeLinkStart(hn) + int32_t(rng() % lc)) * 8));
                hinted++;
            }
        }
        NodePair p1;
        uint32_t pa = 0x11111111, pb = 0x22222222;
        int16_t l2 = 0x3333;
        int8_t n2 = 0x44;
        bool ok1 = FindNodePairToMatchVehicle(pf, pos, dir, p1, bit5, radius, noBack, hint, target);
        bool ok2 = pair(gpf, pos, dir, &pa, &pb, bit5, &l2, &n2, radius, noBack, hint, target);
        pairsFound += ok1;
        if (!cPair.check(ok1 == ok2 && p1.a == pa && p1.b == pb && p1.link == l2 && p1.lane == n2))
            std::printf("node_pair q%llu pos %a %a %a dir %a %a r %a b5 %d nb %d hint %08x %08x: %d %08x %08x %d %d vs "
                        "%d %08x %08x %d %d\n",
                        (unsigned long long)qi, pos[0], pos[1], pos[2], dir[0], dir[1], radius, bit5, noBack, hint,
                        target, ok1, p1.a, p1.b, p1.link, p1.lane, ok2, pa, pb, l2, n2);
        int32_t node = -1, link = -1;
        if (coin(3)) {
            uint32_t id = ids[rng() % ids.size()];
            region = id & 0xffff, node = int32_t(id >> 16);
            uint32_t lc = nodeLinkCount(pf.node(id));
            link = lc && coin(2) ? int32_t(rng() % lc) : -1;
            if (link < 0) node = -1;
        }
        NodePair p3{0x55555555, 0x66666666, 0x7777, 0x08};
        uint32_t a4 = p3.a, b4 = p3.b;
        int16_t l4 = p3.link;
        int8_t n4 = p3.lane;
        float s3 = coin(2) ? 1e9f : uni(0, 300), s4 = s3;
        FindNodePairInRegion(pf, int32_t(region), pos, dir, bit5, radius, noBack, &s3, p3, node, link);
        pairRegion(gpf, int32_t(region), pos, dir, bit5, radius, noBack, &s4, &a4, &b4, &l4, &n4, node, link);
        if (!cPairRegion.check(bits(s3) == bits(s4) && p3.a == a4 && p3.b == b4 && p3.link == l4 && p3.lane == n4))
            std::printf("node_pair_in_region q%llu region %u node %d link %d: %a %08x %08x %d %d vs %a %08x %08x %d %d\n",
                        (unsigned long long)qi, region, node, link, s3, p3.a, p3.b, p3.link, p3.lane, s4, a4, b4, l4,
                        n4);
    }
    std::printf("node_pair found a link in %llu of %llu queries (%llu with a real hint link)\n",
                (unsigned long long)pairsFound, (unsigned long long)queries, (unsigned long long)hinted);
    std::printf("closest_to_coors found a node in %llu of %llu queries\n", (unsigned long long)found,
                (unsigned long long)queries);
    bool fail = false;
    for (Count* c : {&cPos, &cSeg, &cDist, &cAxis, &cRegion, &cClosest, &cPair, &cPairRegion}) {
        std::printf("%s %llu checks %llu mismatches\n", c->name, (unsigned long long)c->checks,
                    (unsigned long long)c->mismatches);
        fail |= c->mismatches || !c->checks;
    }
    return fail;
}

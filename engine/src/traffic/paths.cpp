#include "tse/simd.h"
#include "tse/paths.h"


#include <cmath>
#include <span>

namespace tse::paths {
namespace {

// SSE scalar semantics: maxss/minss return the second operand unless the first compares greater/less.
float maxss(float a, float b) { return a > b ? a : b; }
float minss(float a, float b) { return a < b ? a : b; }
float absMax(float v) { return maxss(-v, v); }  // xorps -0.0 then maxss, as the exe does
int32_t cvtt(float v) { return simd::cvttss_si32(simd::set_ss(v)); }
float sqrtss(float v) { return simd::cvtss_f32(simd::sqrt_ss(simd::set_ss(v))); }
int16_t clampY(float v) { return static_cast<int16_t>(cvtt(minss(32767.0f, maxss(-32768.0f, v)))); }

const uint8_t* regionNodes(const PathFind& pf, uint32_t area) {
    if (area > 0x3ff || !pf.regions[area]) return nullptr;
    return pf.regions[area]->nodes;
}

void nodePos(const uint8_t* n, float out[3]) {
    out[0] = static_cast<float>(nodeX(n)) * 0.25f;
    out[1] = static_cast<float>(nodeY(n)) * 0.25f;
    out[2] = static_cast<float>(nodeZ(n)) * 0.03125f;
}

// Index of the first node in [lo, lo + count) whose y is not less than y (upper: greater than y).
int64_t lowerY(const uint8_t* nodes, int64_t lo, int64_t count, int16_t y, bool upper) {
    while (count > 0) {
        int64_t half = count >> 1;
        int16_t ny = nodeY(nodes + (lo + half) * 0x28);
        if (upper ? !(ny > y) : ny < y) {
            lo += half + 1;
            count = count - half - 1;
        } else {
            count = half;
        }
    }
    return lo;
}

}  // namespace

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

bool NodePosition(const PathFind& pf, uint32_t id, float out[3]) {
    if (regionNodes(pf, id & 0xffff)) {
        nodePos(pf.node(id), out);
        return true;
    }
    out[0] = out[1] = out[2] = 0.0f;
    return false;
}

float SegmentDistSq(const float a[3], const float b[3], const float p[3]) {
    float abz = b[2] - a[2], aby = b[1] - a[1], abx = b[0] - a[0];
    float apz = p[2] - a[2], apy = p[1] - a[1], apx = p[0] - a[0];
    float t = apz * abz + (apx * abx + aby * apy);
    if (0.0f >= t) return apz * apz + (apx * apx + apy * apy);
    float len2 = abz * abz + (abx * abx + aby * aby);
    if (t >= len2) {
        float dz = p[2] - b[2], dy = p[1] - b[1], dx = p[0] - b[0];
        return dz * dz + (dx * dx + dy * dy);
    }
    float d = apz * apz + (apx * apx + apy * apy) - t * t / len2;
    return d <= 0.0f ? 0.0f : d;
}

float DistanceToNodeOrLinks(const PathFind& pf, const uint8_t* node, const float p[3]) {
    float a[3];
    nodePos(node, a);
    uint32_t w24 = nodeW24(node);
    if ((w24 & 0xf800) == 0) {
        float dz = p[2] - a[2], dx = p[0] - a[0], dy = p[1] - a[1];
        return sqrtss(dz * dz + (dx * dx + dy * dy));
    }
    float best = 1e12f;
    for (uint32_t i = 0;;) {
        const uint8_t* links = pf.regions[nodeArea(node)]->links;
        uint32_t to = rd<uint32_t>(links, uint32_t((nodeLinkStart(node) + int64_t(i)) * 8));
        if (const uint8_t* tn = regionNodes(pf, to & 0xffff)) {
            float b[3];
            nodePos(tn + (to >> 16) * 0x28, b);
            best = minss(best, SegmentDistSq(a, b, p));
            w24 = nodeW24(node);
        }
        if (++i >= (w24 >> 11 & 0x1f)) break;
    }
    return sqrtss(best);
}

float NodeAxisAlignment(const PathFind& pf, const uint8_t* node, float dirX, float dirY, float def) {
    if ((nodeW24(node) & 0xf800) != 0x1000) return def;
    uint32_t self = rd<uint32_t>(node, 0x10);
    const uint8_t* links = pf.regions[self & 0xffff]->links;
    int64_t li = nodeLinkStart(node);
    uint32_t toA = rd<uint32_t>(links, uint32_t(li * 8)), toB = rd<uint32_t>(links, uint32_t((li + 1) * 8));
    const uint8_t* nodesA = regionNodes(pf, toA & 0xffff);
    if (!nodesA) return def;
    const uint8_t* nodesB = regionNodes(pf, toB & 0xffff);
    if (!nodesB) return def;
    const uint8_t* na = nodesA + (toA >> 16) * 0x28;
    const uint8_t* nb = nodesB + (toB >> 16) * 0x28;
    // The link from the node to a neighbour, and the neighbour's link back.
    auto linkTo = [&](const uint8_t* nbr) -> const uint8_t* {
        uint32_t id = rd<uint32_t>(nbr, 0x10);
        if (rd<uint32_t>(links, uint32_t(li * 8)) == id) return links + li * 8;
        if (rd<uint32_t>(links, uint32_t((li + 1) * 8)) == id) return links + (li + 1) * 8;
        return nullptr;
    };
    auto linkBack = [&](const uint8_t* nbr) -> const uint8_t* {
        uint32_t cnt = nodeW24(nbr) >> 11 & 0x1f;
        if (!cnt) return nullptr;
        const uint8_t* nl = pf.regions[rd<uint32_t>(nbr, 0x10) & 0xffff]->links;
        int64_t s = nodeLinkStart(nbr);
        for (int32_t k = 0; uint32_t(k) < cnt; k = int16_t(k + 1))
            if (rd<uint32_t>(nl, uint32_t((s + k) * 8)) == self) return nl + (s + k) * 8;
        return nullptr;
    };
    const uint8_t* la = linkTo(na);
    const uint8_t* lab = linkBack(na);
    const uint8_t* lb = linkTo(nb);
    const uint8_t* lbb = linkBack(nb);
    if (!la || !lab || !lb || !lbb) return def;
    uint32_t fa = rd<uint32_t>(la, 4), fab = rd<uint32_t>(lab, 4), fb = rd<uint32_t>(lb, 4), fbb = rd<uint32_t>(lbb, 4);
    if ((fa & 0x20000) || (fab & 0x20000) || (fb & 0x20000)) return def;
    if ((fa & 0x10000) || (fbb & 0x20000) || (fab & 0x10000) || (fb & 0x10000)) return def;
    if (fbb & 0x10000) return def;
    float dx = static_cast<float>(nodeX(na)) * 0.25f - static_cast<float>(nodeX(nb)) * 0.25f;
    float dy = static_cast<float>(nodeY(na)) * 0.25f - static_cast<float>(nodeY(nb)) * 0.25f;
    float dz = static_cast<float>(int32_t(nodeW20(na)) >> 16) * 0.03125f - static_cast<float>(int32_t(nodeW20(nb)) >> 16) * 0.03125f;
    float len2 = dz * dz + (dx * dx + dy * dy);
    float inv = 0.0f;
    if (len2 != 0.0f) inv = 1.0f / sqrtss(len2);
    dx = dx * inv;
    dy = dy * inv * dirY;
    return absMax(dirX * dx + dy);
}

void FindNodeClosestInRegion(const PathFind& pf, uint32_t* out, uint32_t region, const float pos[3], float* best,
                             const ClosestNodeQuery& q, float yWindow) {
    const Region* reg = pf.regions[region];
    if (!reg || !reg->nodes) return;
    const uint8_t* nodes = reg->nodes;
    int64_t lo, hi;
    if (yWindow > 0.0f && !q.densityOnly) {
        int64_t n = int32_t(reg->vehicleNodeCount);
        int64_t a = 0;
        if (n > 0) a = lowerY(nodes, 0, n, clampY((pos[1] - yWindow) * 4.0f), false);
        lo = uint32_t(a);
        if (n - a > 0) hi = uint32_t(lowerY(nodes, a, n - a, clampY((yWindow + pos[1]) * 4.0f), true));
        else hi = lo;
        lo = int32_t(lo), hi = int32_t(hi);
    } else {
        lo = 0;
        hi = int32_t(reg->vehicleNodeCount);
    }
    int16_t cy = clampY(pos[1] * 4.0f);
    int64_t mid = hi - lo > 0 ? lowerY(nodes, lo, hi - lo, cy, false) : lo;
    int32_t midI = int32_t(mid);
    const float initial = *best;
    float cur = initial;
    bool foundOn = false;  // a node without +0x24 bit 7 has been accepted
    for (int pass = 1; pass >= 0; pass--) {
        int32_t count = pass ? midI - int32_t(lo) : int32_t(hi) - midI;
        if (count <= 0) continue;
        int32_t step = pass ? -1 : 1;
        int32_t idx = midI - pass;
        for (; count; count--, idx += step) {
            const uint8_t* n = reg->nodes + int64_t(idx) * 0x28;
            uint32_t w20 = nodeW20(n);
            uint32_t special = w20 >> 11 & 0x1f;
            if (special <= 0x12 && (0x44400u >> special & 1)) continue;
            bool modeOne = false;
            if (q.mode == 1) {
                modeOne = true;
                if ((n[0x24] & 0x80) && foundOn) continue;
            } else if (q.mode == 0) {
                if (n[0x24] & 0x80) continue;
            }
            if (q.densityOnly && (n[0x27] & 0xf) == 0) continue;
            uint32_t w24 = nodeW24(n);
            if (!((w24 & 8) == 0 || !q.skipW24Bit3)) continue;
            if (((w24 & 0x20) == 0) == q.w24Bit5Wanted) continue;
            if (((w20 & 0xf800) != 0x3800) == q.specialType7Wanted) continue;
            if (q.densityOnly && (w24 & 1) && !pf.flag4d28) continue;
            if (q.skipOneWayPairs && (w24 & 0xf800) == 0x1000) {
                const uint8_t* links = pf.regions[nodeArea(n)]->links;
                int64_t li = nodeLinkStart(n);
                uint32_t f0 = rd<uint32_t>(links, uint32_t(li * 8 + 4));
                if (((f0 & 0xe00000) != 0) != ((f0 & 0x1c0000) != 0)) {
                    uint32_t f1 = rd<uint32_t>(links, uint32_t(li * 8 + 12));
                    if (((f1 & 0xe00000) != 0) != ((f1 & 0x1c0000) != 0)) continue;
                }
            }
            if (q.skipW20Bit8OrW24Bit2 && ((w20 & 0x100) | (w24 & 4))) continue;
            if (q.skipSwitchedOffWithW24Top && (w24 & 0x80) && (w24 & 0x70000000)) continue;
            float np[3];
            nodePos(n, np);
            float limit = initial;
            if (int16_t(*out) != -1) {
                if (!modeOne || (n[0x24] & 0x80) || foundOn) limit = cur;
            }
            float ady = absMax(np[1] - pos[1]);
            if (int32_t(cy) != int32_t(nodeY(n))) {
                if ((!modeOne || foundOn) && ady * 0.3f > limit) break;
            }
            float adz = absMax(np[2] - pos[2]);
            float zterm = q.zTolerance < adz ? adz : 0.0f;
            float adx = absMax(np[0] - pos[0]);
            float score = (zterm * q.zWeight + (ady + adx)) * 0.3f;
            if (q.useHeading) score = score + (NodeAxisAlignment(pf, n, q.dirX, q.dirY, 0.0f) + -1.0f) * -50.0f;
            if (q.preferred) {
                uint32_t self = rd<uint32_t>(n, 0x10);
                if (int16_t(self) == -1) {
                    score = score + 25.0f;
                } else {
                    bool in = false;
                    for (int k = 0; k < 14; k++) in |= q.preferred[k * 2] == self;
                    if (!in) score = score + 25.0f;
                }
            }
            float next = cur;
            if (!(score > limit)) {
                float d = DistanceToNodeOrLinks(pf, n, pos) * 0.2f + score;
                if (!(d > limit)) {
                    if (q.zone >= 0) fatal("FindNodeClosestInRegion: zone filter (0x12d5070) is not ported");
                    *out = uint32_t(idx) << 16 | (region & 0xffff);
                    if (!(n[0x24] & 0x80)) foundOn = true;
                    next = d;
                }
            }
            cur = next;
        }
    }
    *best = cur;
}

uint32_t FindNodeClosestToCoors(const PathFind& pf, const float pos[3], float maxDist, const ClosestNodeQuery& q) {
    uint32_t out = kNoNode;
    simd::f32x4 c = simd::mul_ps(simd::add_ps(simd::set_ps(0, 0, 8192.0f, 8192.0f), simd::set_ps(0, 0, pos[1], pos[0])),
                          simd::set_ps(0, 0, 0.001953125f, 0.001953125f));
    simd::i32x4 ci = simd::min_epi32(simd::max_epi32(simd::setzero_si128(), simd::cvttps_epi32(c)), simd::set_epi32(0, 0, 31, 31));
    int32_t cx = simd::cvtsi128_si32(ci), cy = simd::extract_epi32<1>(ci);
    float edge = pos[0] - (static_cast<float>(cx) * 512.0f + -8192.0f);
    edge = minss(edge, (static_cast<float>(cx + 1) * 512.0f + -8192.0f) - pos[0]);
    float y0 = static_cast<float>(cy) * 512.0f + -8192.0f;
    float y1 = (static_cast<float>(cy + 1) * 512.0f + -8192.0f) - pos[1];
    edge = minss(edge, pos[1] - y0);
    edge = minss(edge, y1);
    float best = maxDist;
    auto scan = [&](uint32_t region) { FindNodeClosestInRegion(pf, &out, region & 0xffff, pos, &best, q, maxDist); };
    scan(uint32_t(cy * 32 + cx));
    if (!(best > edge)) return out;
    for (int32_t r = 1; r != 5; r++) {
        if (uint32_t(cx - r) <= 31)
            for (int32_t y = cy - r; y <= cy + r; y++)
                if (uint32_t(y) <= 31) scan(uint32_t((cx - r) + y * 32));
        if (uint32_t(cx + r) <= 31)
            for (int32_t y = cy - r; y != cy + r + 1; y++)
                if (uint32_t(y) <= 31) scan(uint32_t(y * 32 + (cx + r)));
        if (uint32_t(cy - r) <= 31 && cx - r + 1 < cx + r)
            for (int32_t x = cx - r + 1, k = 2 * r - 1; k; x++, k--)
                if (uint32_t(x) <= 31) scan(uint32_t((cy - r) * 32 + x));
        if (uint32_t(cy + r) <= 31 && cx - r + 1 < cx + r)
            for (int32_t k = 0; k != 2 * r - 1; k++)
                if (uint32_t(cx - r + 1 + k) <= 31) scan(uint32_t((cx - r + 1) + (cy + r) * 32 + k));
        edge = edge + 512.0f;
        if (edge > best) return out;
    }
    return out;
}

}  // namespace tse::paths

namespace tse::paths {
namespace {

float rcpNewton(float v) {
    float r = simd::cvtss_f32(simd::rcp_ps(simd::set1_ps(v)));
    return (1.0f - v * r) * r + r;
}
float laneWidth(const PathFind& pf, uint32_t linkFlags) {
    return pf.lanes4m ? 4.0f : ((linkFlags & 0x200) == 0 ? 5.4f : 4.0f);
}

}  // namespace

void FindNodePairInRegion(const PathFind& pf, int32_t region, const float pos[4], const float dir[4], bool w24Bit5,
                          float radius, bool noBackPenalty, float* best, NodePair& out, int32_t nodeIndex,
                          int32_t linkIndex) {
    const Region* r = pf.regions[region];
    if (!r || !r->nodes) return;
    int32_t q = region < 0 ? region + 31 : region;
    float minX = static_cast<float>(region - (q & ~31)) * 512.0f + -8192.0f;
    float minY = static_cast<float>(q >> 5) * 512.0f + -8192.0f;
    float ex = maxss(pos[0] - (512.0f + minX), minX - pos[0]);
    float ey = maxss(pos[1] - (512.0f + minY), minY - pos[1]);
    ex = 0.0f < ex ? ex : 0.0f;
    ey = 0.0f < ey ? ey : 0.0f;
    float r2 = radius * radius;
    if (ex * ex + ey * ey > r2) return;

    int64_t begin, end;
    if (nodeIndex < 0) {
        int64_t count = static_cast<int32_t>(r->vehicleNodeCount);
        if (count <= 0) return;
        begin = lowerY(r->nodes, 0, count, clampY((pos[1] - radius) * 4.0f), false);
        if (count - begin <= 0) return;
        end = lowerY(r->nodes, begin, count - begin, clampY((pos[1] + radius) * 4.0f), true);
        if (!(static_cast<int32_t>(begin) < static_cast<int32_t>(end))) return;
    } else {
        begin = nodeIndex, end = nodeIndex + 1;
    }
    int32_t xLo = cvtt((pos[0] - radius) * 4.0f), xHi = cvtt((pos[0] + radius) * 4.0f);
    uint32_t linkBegin = linkIndex >= 0 ? uint32_t(linkIndex) : 0u;

    float score = *best, scoreSq = score * score, bestSide = 0.0f;
    const uint8_t *bestA = nullptr, *bestB = nullptr, *bestLink = nullptr;
    uint32_t bestOff = 0;
    for (int64_t i = begin; i != end; i++) {
        const uint8_t* n = r->nodes + i * 0x28;
        int32_t x = nodeX(n);
        if (x < xLo || x > xHi) continue;
        uint32_t w20 = nodeW20(n), type = w20 >> 11 & 0x1f;
        if (type > 0x15 || !(0x3b8001u >> type & 1)) continue;
        uint32_t w24 = nodeW24(n);
        if (((w24 & 0x20) == 0) == w24Bit5) continue;
        float N[3] = {static_cast<float>(x) * 0.25f, static_cast<float>(nodeY(n)) * 0.25f,
                      static_cast<float>(static_cast<int32_t>(w20) >> 16) * 0.03125f};
        float D[3] = {pos[0] - N[0], pos[1] - N[1], pos[2] - N[2]};
        if (r2 <= (D[0] * D[0] + D[1] * D[1]) + D[2] * D[2]) continue;
        uint32_t linkEnd = linkIndex >= 0 ? uint32_t(linkIndex) + 1 : (w24 >> 11 & 0x1f);
        if (linkBegin >= linkEnd) continue;
        float negD1 = 0.0f - D[1];
        for (uint32_t l = linkBegin; l != linkEnd; l++) {
            const uint8_t* link = r->links + (int64_t(nodeLinkStart(n)) + l) * 8;
            uint32_t addr = rd<uint32_t>(link, 0), area = addr & 0xffff;
            if (area > 0x3ff || !pf.regions[area] || !pf.regions[area]->nodes) continue;
            const uint8_t* nb = pf.regions[area]->nodes + (addr >> 16) * 0x28;
            float E[3] = {static_cast<float>(nodeX(nb)) * 0.25f - N[0], static_cast<float>(nodeY(nb)) * 0.25f - N[1],
                          static_cast<float>(nodeZ(nb)) * 0.03125f - N[2]};
            float h2 = E[0] * E[0] + E[1] * E[1], l2 = h2 + E[2] * E[2];
            float t = ((D[0] * E[0] + D[1] * E[1]) + D[2] * E[2]) * rcpNewton(l2);
            t = t > 0.0f ? t : 0.0f;
            t = t < 1.0f ? t : 1.0f;
            float C[3] = {(t * E[0] + N[0]) - pos[0], (t * E[1] + N[1]) - pos[1], (t * E[2] + N[2]) - pos[2]};
            float dc = (C[0] * C[0] + C[1] * C[1]) + C[2] * C[2];
            if (scoreSq < dc) continue;

            uint32_t f = rd<uint32_t>(link, 4), width = f >> 12 & 0xf, back = f >> 18 & 7, fwd = f >> 21 & 7;
            float lw = (f & 0x200) == 0 ? 5.4f : 4.0f, halfW;
            if (width == 15)
                halfW = maxss(static_cast<float>(back) * lw, static_cast<float>(fwd) * lw) * 0.5f;
            else if (fwd == 0)
                halfW = lw * static_cast<float>(back) * 0.5f;
            else if (back == 0)
                halfW = lw * static_cast<float>(fwd) * 0.5f;
            else
                halfW = static_cast<float>(fwd) * lw + static_cast<float>(width) * 0.5f;
            float dist = sqrtss(dc), len2 = sqrtss(h2), len3 = sqrtss(l2), inv = rcpNewton(len2);
            float eh0 = inv * E[0], eh1 = inv * E[1];
            float along = eh0 * D[0] + eh1 * D[1];
            float beyond = 0.0f <= along ? (0.0f > along - len3 ? 0.0f : along - len3) : 0.0f - along;
            float wf = width != 15 ? static_cast<float>(width) : 0.0f;
            float dirDot = eh0 * dir[0] + eh1 * dir[1];
            float s = (1.0f - dirDot) * 20.0f + dist;
            if ((f & 0xe00000) == 0) s = s + 20.0f;
            float pen = noBackPenalty ? -0.0f : (dirDot <= 0.0f ? 10.0f : 0.0f);
            float side = eh1 * D[0] + eh0 * negD1, aside = std::fabs(side);
            float inner = wf - aside, outer = aside - halfW;
            float sum = (0.0f > inner ? 0.0f : inner) + (0.0f > outer ? 0.0f : outer);
            s = s + (beyond + sum) * 10.0f;
            s = s + pen;
            float az = std::fabs(C[2]);
            float sc = (5.0f < az ? (az + az) + 250.0f : 0.0f) + s;
            if (f & 0x20000) sc = sc + sc;
            if ((nodeW24(nb) | w24) & 0x80) sc = sc + 40.0f;
            if (score < sc) continue;
            score = sc, scoreSq = sc * sc, bestSide = side;
            bestA = n, bestB = nb, bestLink = link, bestOff = l;
        }
    }
    *best = score;
    if (!bestLink) return;

    uint32_t f = rd<uint32_t>(bestLink, 4), width = f >> 12 & 0xf, back = f >> 18 & 7, fwd = f >> 21 & 7;
    float off = 0.0f;
    if (width != 15) {
        float lw = laneWidth(pf, f);
        if (fwd == 0)
            off = (0.5f - static_cast<float>(back) * 0.5f) * lw;
        else if (back == 0)
            off = (0.5f - static_cast<float>(fwd) * 0.5f) * lw;
        else
            off = lw * 0.5f + static_cast<float>(width) * 0.5f;
    }
    float v = (bestSide - off) / laneWidth(pf, f);
    v = v + (0.0f > v ? -0.5f : 0.5f);
    int8_t lane = static_cast<int8_t>(cvtt(v)), top = static_cast<int8_t>(fwd - 1);
    if (lane < top) top = lane;
    out.b = rd<uint32_t>(bestB, 0x10);
    out.a = rd<uint32_t>(bestA, 0x10);
    out.link = static_cast<int16_t>(bestOff + uint32_t(nodeLinkStart(bestA)));
    out.lane = top > 0 ? top : 0;
}

bool FindNodePairToMatchVehicle(const PathFind& pf, const float pos[4], const float dir[4], NodePair& out, bool w24Bit5,
                                float radius, bool noBackPenalty, uint32_t hint, uint32_t hintTarget) {
    out = NodePair{};
    float best = 1e9f;
    uint32_t area = hint & 0xffff, index = hint >> 16;
    if (area <= 0x3ff && pf.regions[area] && pf.regions[area]->nodes && index < pf.regions[area]->nodeCount) {
        const Region* r = pf.regions[area];
        const uint8_t* n = r->nodes + index * 0x28;
        uint32_t count = nodeLinkCount(n);
        if (nodeArea(n) == area && count)
            for (int32_t i = 0; count > uint32_t(i); i = int16_t(i + 1))
                if (rd<uint32_t>(r->links, uint32_t((int64_t(i) + nodeLinkStart(n)) * 8)) == hintTarget) {
                    FindNodePairInRegion(pf, int32_t(area), pos, dir, w24Bit5, radius, noBackPenalty, &best, out,
                                         int32_t(index), i);
                    break;
                }
    }
    auto cell = [](float v) {
        int32_t c = cvtt(v * 0.001953125f);
        return c <= 0 ? 0 : c >= 31 ? 31 : c;
    };
    int32_t xLo = cell((pos[0] - radius) + 8192.0f), yLo = cell((pos[1] - radius) + 8192.0f);
    int32_t yHi = cell((pos[1] + radius) + 8192.0f);
    if (uint32_t(yLo) > uint32_t(yHi)) return out.link != -1;
    int32_t xHi = cell((pos[0] + radius) + 8192.0f);
    for (int32_t y = yLo;; y++) {
        if (uint32_t(xLo) <= uint32_t(xHi))
            for (int32_t x = xLo; x <= xHi; x++)
                FindNodePairInRegion(pf, y * 32 + x, pos, dir, w24Bit5, radius, noBackPenalty, &best, out, -1, -1);
        if (y == yHi) break;
    }
    return out.link != -1;
}

}  // namespace tse::paths

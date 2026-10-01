#include "tse/paths.h"

#include <immintrin.h>

#include <cmath>

namespace tse::paths {
namespace {

// SSE scalar semantics: maxss/minss return the second operand unless the first compares greater/less.
float maxss(float a, float b) { return a > b ? a : b; }
float minss(float a, float b) { return a < b ? a : b; }
float absMax(float v) { return maxss(-v, v); }  // xorps -0.0 then maxss, as the exe does
int32_t cvtt(float v) { return _mm_cvttss_si32(_mm_set_ss(v)); }
float sqrtss(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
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
    auto nodes = file_.bytes("nodes"), links = file_.bytes("links"), juncs = file_.bytes("junctions");
    auto hmap = file_.bytes("heightmap"), jrefs = file_.bytes("junctionrefs");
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
    __m128 c = _mm_mul_ps(_mm_add_ps(_mm_set_ps(0, 0, 8192.0f, 8192.0f), _mm_set_ps(0, 0, pos[1], pos[0])),
                          _mm_set_ps(0, 0, 0.001953125f, 0.001953125f));
    __m128i ci = _mm_min_epi32(_mm_max_epi32(_mm_setzero_si128(), _mm_cvttps_epi32(c)), _mm_set_epi32(0, 0, 31, 31));
    int32_t cx = _mm_cvtsi128_si32(ci), cy = _mm_extract_epi32(ci, 1);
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

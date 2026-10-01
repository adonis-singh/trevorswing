#include "tse/simd.h"
#include "tse/route_search.h"


namespace tse::paths {
namespace {

constexpr float kQuarter = 0.25f, kZScale = 0.03125f;

float sqrtss(float v) { return simd::cvtss_f32(simd::sqrt_ss(simd::set_ss(v))); }
float absMax(float v) { return -v > v ? -v : v; }  // xorps -0.0 then maxss
float minss(float a, float b) { return a < b ? a : b; }
int32_t cvtt(float v) { return simd::cvttss_si32(simd::set_ss(v)); }

const Region* loadedRegion(const PathFind& pf, uint32_t addr) {
    uint32_t a = addr & 0xffff;
    if (a > 0x3ff || !pf.regions[a] || !pf.regions[a]->nodes) return nullptr;
    return pf.regions[a];
}
// The exe's full node test: region loaded, index in range, node's own area field matches.
const uint8_t* nodeOf(const PathFind& pf, uint32_t addr) {
    const Region* r = loadedRegion(pf, addr);
    if (!r || (addr >> 16) >= r->nodeCount) return nullptr;
    const uint8_t* n = r->nodes + (addr >> 16) * 0x28;
    return nodeArea(n) == (addr & 0xffff) ? n : nullptr;
}
uint32_t nodeAddr(const uint8_t* n) { return rd<uint32_t>(n, 0x10); }
// Link rel of node n (in n's region link array).
const uint8_t* linkOf(const PathFind& pf, const uint8_t* n, int64_t rel) {
    return pf.regions[nodeArea(n)]->links + (rel + nodeLinkStart(n)) * 8;
}
uint32_t linkTarget(const uint8_t* l) { return rd<uint32_t>(l, 0); }
uint32_t linkFlags(const uint8_t* l) { return rd<uint32_t>(l, 4); }
uint32_t fwdLanes(uint32_t f) { return f >> 21 & 7; }
float px(const uint8_t* n) { return float(nodeX(n)) * kQuarter; }
float py(const uint8_t* n) { return float(nodeY(n)) * kQuarter; }
float pz(const uint8_t* n) { return float(nodeZ(n)) * kZScale; }

int8_t laneOr0(const RouteEntry& e) { return int16_t(e.node) == -1 ? 0 : e.lane; }

uint32_t crtRand(RouteWorld& w) {
    *w.crtRand = *w.crtRand * 214013u + 2531011u;
    return *w.crtRand >> 16 & 0x7fff;
}
float mwcNext(RouteWorld& w) {
    *w.mwc = (*w.mwc >> 32) + (*w.mwc & 0xffffffffull) * 0x5cdcfaa7ull;
    return float(int32_t(uint32_t(*w.mwc) & 0x7fffff)) * 1.1920929e-07f;
}

void setState(RouteSearch& h, int32_t s) {
    if (h.state != s) h.flags0c |= 8;
    h.state = s;
}

// 0xf57210
void resetList(NodeList& l) {
    l.target = 1, l.dirty = 0, l.pad73 = 0;
    for (RouteEntry& e : l.e) e.node = kNoNode, e.link = -1, e.lane = 0;
}
// 0xf77d80 / 0xf77e40
void clearNodes(NodeList& l) {
    for (RouteEntry& e : l.e) e.node = kNoNode;
    l.dirty = 1;
}
void clearLanes(NodeList& l) {
    for (RouteEntry& e : l.e) e.lane = 0;
    l.dirty = 1;
}
// 0xf4ee30: highest entry index from 13 down to 2 with a node, else 1 when entry 1 has one, else 0.
int32_t lastEntry(const NodeList& l) {
    for (int32_t i = 13; i >= 2; i--)
        if (int16_t(l.e[i].node) != -1) return i;
    return int16_t(l.e[1].node) != -1;
}
// 0xf77e80: entries with a node before the first empty one.
int32_t leadingEntries(const NodeList& l) {
    int32_t i = 0;
    while (i < 14 && int16_t(l.e[i].node) != -1) i++;
    return i;
}

// 0xf57780 (by node pointers), 0xf4e7f0 (by addresses, from a validated node), 0xf5bf30 (absolute index).
int16_t relLinkTo(const PathFind& pf, const uint8_t* from, const uint8_t* to) {
    uint32_t n = nodeLinkCount(from);
    for (uint32_t i = 0; i < n; i = uint32_t(int16_t(i + 1)))
        if (linkTarget(linkOf(pf, from, int32_t(i))) == nodeAddr(to)) return int16_t(i);
    return -1;
}
bool relLinkToAddr(const PathFind& pf, uint32_t from, uint32_t to, int16_t* out) {
    *out = -1;
    const uint8_t* n = nodeOf(pf, from);
    if (!n) return false;
    uint32_t c = nodeLinkCount(n);
    for (uint32_t i = 0; i < c; i = uint32_t(int16_t(i + 1)))
        if (linkTarget(pf.regions[from & 0xffff]->links + (int64_t(int32_t(i)) + nodeLinkStart(n)) * 8) == to) {
            *out = int16_t(i);
            return true;
        }
    return false;
}
int16_t absLinkTo(const PathFind& pf, uint32_t from, uint32_t to) {
    const uint8_t* n = pf.regions[from & 0xffff]->nodes + (from >> 16) * 0x28;
    uint32_t c = nodeLinkCount(n);
    for (uint32_t i = 0; i < c; i = uint32_t(int16_t(i + 1))) {
        int32_t abs = int32_t(i) + nodeLinkStart(n);
        if (linkTarget(pf.regions[nodeArea(n)]->links + int64_t(abs) * 8) == to) return int16_t(abs);
    }
    return -1;
}

// 0x165310 (default (1, 0, 0)) and 0x161b10 (default given): v / |v| when 1e-6 < |v|^2.
void normalizeSafe(float v[3], const float def[3]) {
    float l = v[2] * v[2] + (v[0] * v[0] + v[1] * v[1]);
    if (1e-6f < l) {
        float inv = 1.0f / sqrtss(l);
        v[0] = inv * v[0], v[1] = inv * v[1], v[2] = inv * v[2];
    } else
        v[0] = def[0], v[1] = def[1], v[2] = def[2];
}
constexpr float kZero3[3] = {0, 0, 0}, kX3[3] = {1, 0, 0};

// Normalised 2D turn P -> C -> N: cross and dot of the unit directions (0x161f810 and 0x161b940 inline).
void turnGeometry(float d1x, float d1y, float d2x, float d2y, float* cross, float* dot) {
    float l1 = d1x * d1x + d1y * d1y, i1 = 0.0f;
    if (l1 != 0.0f) i1 = 1.0f / sqrtss(l1);
    float l2 = d2x * d2x + d2y * d2y, i2 = 0.0f;
    if (l2 != 0.0f) i2 = 1.0f / sqrtss(l2);
    d1x *= i1, d1y *= i1, d2x *= i2, d2y *= i2;
    *cross = d1x * d2y - d2x * d1y;
    *dot = d2x * d1x + d2y * d1y;
}

// 0x161e0d0: the link's two ends moved sideways to the lane centre line (same offset as FindNodePair's lane pick).
void laneEnds(const PathFind& pf, const uint8_t* a, const uint8_t* b, const uint8_t* link, float outA[3],
              float outB[3]) {
    float ax = px(a), ay = py(a), bx = px(b), by = py(b);
    float dx = bx - ax, dy = by - ay;
    float perpX = dy, perpY = -dx, perpZ = 0.0f;
    float l = dx * dx + dy * dy + 0.0f;
    if (1e-6f < l) {
        float inv = l == 0.0f ? 0.0f : 1.0f / sqrtss(l);
        perpX *= inv, perpY *= inv, perpZ *= inv;
    }
    float az = float(nodeZ(a)) * kZScale, bz = float(nodeZ(b)) * kZScale;
    uint32_t f = linkFlags(link);
    float off = 0.0f;
    if ((~f & 0xf000) != 0) {
        float lw = pf.lanes4m ? 4.0f : ((f & 0x200) == 0 ? 5.4f : 4.0f);
        uint32_t fwd = fwdLanes(f);
        if (fwd == 0)
            off = (0.5f - float(int32_t(f >> 18 & 7)) * 0.5f) * lw;
        else if ((f & 0x1c0000) == 0)
            off = (0.5f - float(int32_t(fwd)) * 0.5f) * lw;
        else
            off = lw * 0.5f + float(int32_t(f >> 12 & 0xf)) * 0.5f;
    }
    perpZ *= off;
    perpX *= off, perpY *= off;
    outA[0] = ax + perpX, outA[1] = ay + perpY, outA[2] = az + perpZ;
    outB[0] = bx + perpX, outB[1] = by + perpY, outB[2] = bz + perpZ;
}

// 0xf77f40 from entry 0: each entry's link (absolute index) to the next entry, -1 when none.
void relinkList(const PathFind& pf, NodeList& l) {
    l.dirty = 1;
    for (int i = 0; i < 13; i++) {
        uint32_t a = l.e[i].node;
        int16_t link = -1;
        if ((a & 0xffff) != 0xffff && int16_t(l.e[i + 1].node) != -1 && loadedRegion(pf, a)) {
            const uint8_t* n = pf.regions[a & 0xffff]->nodes + (a >> 16) * 0x28;
            uint32_t c = nodeLinkCount(n);
            for (uint32_t k = 0; k < c; k = uint32_t(int16_t(k + 1))) {
                int32_t abs = int32_t(k) + nodeLinkStart(n);
                if (linkTarget(pf.regions[nodeArea(n)]->links + int64_t(abs) * 8) == l.e[i + 1].node) {
                    link = int16_t(abs);
                    break;
                }
            }
        }
        l.e[i].link = link;
    }
}

// The lane change on a link that gains lanes (0x161a390, 0xf57310): cur + U(0, 1) over the old lane count,
// clamped to [0, 1] (minss keeps a NaN), scaled to the new lane count.
int8_t widenLane(int8_t cur, float r, uint32_t oldLanes, uint32_t newLanes) {
    int32_t div = int32_t(oldLanes) < 2 ? 1 : int32_t(oldLanes);
    float t = (float(cur) + (r / 32767.0f + 0.0f)) / float(div);
    float c = t < 0.0f ? 0.0f : minss(1.0f, t);
    return int8_t(cvtt(float(int32_t(newLanes)) * c));
}

// 0xf57310(list, 0, null, true): lanes from entry 0 on, after a failed wander step.
void reassignLanes(const PathFind& pf, NodeList& l, RouteWorld& w) {
    l.dirty = 1;
    for (int i = 0; i < 14; i++) {
        if (i == 0 || !loadedRegion(pf, l.e[i - 1].node)) {
            l.e[i].lane = 0;
            continue;
        }
        RouteEntry &prev = l.e[i - 1], &cur = l.e[i];
        if (prev.link < 0) return;
        int8_t lane = prev.lane;
        l.dirty = 1;
        cur.lane = lane;
        const Region* r = pf.regions[prev.node & 0xffff];
        const uint8_t* pn = nullptr;
        if ((prev.node >> 16) < r->nodeCount) {
            pn = r->nodes + (prev.node >> 16) * 0x28;
            if (nodeArea(pn) != (prev.node & 0xffff)) pn = nullptr;
        }
        if (!r->links || int32_t(r->linkCount) <= int32_t(uint16_t(prev.link)) || !pn) return;
        uint8_t nl = uint8_t(fwdLanes(rd<uint32_t>(r->links, uint32_t(uint16_t(prev.link)) * 8 + 4)));
        if (i > 1 && loadedRegion(pf, l.e[i - 2].node)) {
            RouteEntry& pp = l.e[i - 2];
            const Region* r2 = pf.regions[pp.node & 0xffff];
            if (pp.link < 0 || !r2->links || int32_t(r2->linkCount) <= pp.link) return;
            uint32_t ol = fwdLanes(rd<uint32_t>(r2->links, uint32_t(pp.link) * 8 + 4));
            if (ol < nl) {
                float r01 = float(crtRand(w));
                int8_t c = laneOr0(prev);
                int32_t div = ol > 1 ? int32_t(ol) : 1;
                float t = (float(c) + (r01 / 32767.0f + 0.0f)) / float(div);
                float cl = t < 0.0f ? 0.0f : minss(1.0f, t);
                l.dirty = 1;
                cur.lane = int8_t(cvtt(float(int32_t(nl)) * cl));
            }
            if ((nodeW24(pn) & 0xf800) > 0x1000) {
                bool sharp = false;
                float cross, dot;
                int t = TurnClass(pf, pp.node, prev.node, cur.node, &sharp, &cross, 0.92f, &dot);
                if (t == 2 && int32_t(ol) - 1 == laneOr0(prev)) {
                    int8_t c = int8_t(nl) < 2 ? 1 : int8_t(nl);
                    l.dirty = 1;
                    cur.lane = int8_t(c - 1);
                }
                if (t == 4 && laneOr0(prev) == 0) l.dirty = 1, cur.lane = 0;
                int8_t c = laneOr0(cur), m = int8_t(nl - 1);
                if (c < m) m = c;
                if (m < 1) m = 0;
                l.dirty = 1;
                cur.lane = m;
                if (int16_t(cur.node) == -1) m = 0;
                l.dirty = 1;
                prev.lane = m;
            }
            continue;
        }
        if (int16_t(cur.node) == -1) lane = 0;
        if (int8_t(nl - 1) <= lane) lane = int8_t(nl - 1);
        if (lane < 1) lane = 0;
        l.dirty = 1;
        cur.lane = lane;
    }
}

// 0xf78010 for entries 0 and 1: the start link nearest the vehicle.
bool findStart(const PathFind& pf, NodeList& l, const float pos[4], const float dir[4], bool w24Bit5, float radius,
               bool noBackPenalty, uint32_t hint) {
    for (RouteEntry& e : l.e) e.node = kNoNode, e.lane = 0;
    l.dirty = 1;
    NodePair p;
    if (!FindNodePairToMatchVehicle(pf, pos, dir, p, w24Bit5, radius, noBackPenalty, hint, hint)) return false;
    l.e[0].node = p.a, l.e[1].node = p.b, l.e[0].link = p.link, l.e[0].lane = p.lane;
    l.dirty = 1;
    l.e[1].lane = p.lane;
    return int16_t(l.e[0].node) != -1;
}

// 0xf86130: when the vehicle is behind the start link heading away from a far target, start on the reverse link.
void reverseStartIfBehind(const PathFind& pf, NodeList& l, const float start[4], const float vel[4],
                          const float target[4], bool enabled) {
    if (!enabled) return;
    if (30.0f < absMax(start[2] - target[2])) return;
    float dx = start[0] - target[0], dy = start[1] - target[1];
    float d2 = dx * dx + dy * dy;
    if (625.0f > d2) return;
    if (2500.0f > d2 && vel[2] * vel[2] + (vel[0] * vel[0] + vel[1] * vel[1]) > 16.0f) return;
    int16_t n = l.target;
    if (n < -1) fatal("route search: node list target index below -1");
    if (n > 1) {
        for (int k = 0; k < n - 1; k++) l.e[k].node = kNoNode;
        if (n > 12) {
            l.dirty = 1;
        } else {
            for (int k = n + 1; k < 14; k++) l.e[k].node = kNoNode;
            l.dirty = 1;
        }
    } else {
        for (int k = n + 1; k < 14; k++) l.e[k].node = kNoNode;
        l.dirty = 1;
        if (n < 1) return;
    }
    uint32_t a = l.e[n - 1].node;
    if ((a & 0xffff) == 0xffff) return;
    uint32_t b = l.e[n].node;
    if ((b & 0xffff) == 0xffff || !loadedRegion(pf, a) || !loadedRegion(pf, b)) return;
    int16_t link = absLinkTo(pf, b, a);
    if (link < 0) return;
    const uint8_t* an = pf.regions[a & 0xffff]->nodes + (a >> 16) * 0x28;
    const uint8_t* bn = pf.regions[b & 0xffff]->nodes + (b >> 16) * 0x28;
    if ((nodeW24(an) & 0x60) == 0x40 || (nodeW24(bn) & 0x60) == 0x40) return;
    float d[3] = {px(bn) - px(an), py(bn) - py(an), pz(bn) - pz(an)};
    float u[3] = {target[0] - start[0], target[1] - start[1], target[2] - start[2]};
    normalizeSafe(u, kX3);
    normalizeSafe(d, kX3);
    if (!((u[0] * d[0] + d[1] * u[1]) + u[2] * d[2] > 0.8f)) return;
    clearLanes(l);
    l.e[n - 1].node = nodeAddr(bn);
    l.e[n].node = nodeAddr(an);
    l.e[n - 1].link = link;
}

// 0x161f6c0: on a merge node (w24 0x60 == 0x40) with three links without bit 17 (0xf577e0), the first link other
// than back to `from` that is a plain one-lane forward link (flags & 0xfef000 == 0x200000) to a valid node, while
// some other link (not back to from, no bit 17) carries forward lanes and is not itself a plain one-lane link.
uint32_t mergeLink(const PathFind& pf, const uint8_t* n, uint32_t from) {
    if ((nodeW24(n) & 0x60) != 0x40) return 0xffffffffu;
    uint32_t count = nodeLinkCount(n), plain = 0;
    for (uint32_t i = 0; i < count; i++) plain += !(linkFlags(linkOf(pf, n, i)) & 0x20000);
    if (plain != 3) return 0xffffffffu;
    for (uint32_t k = 0; k < count; k++) {
        const uint8_t* lk = linkOf(pf, n, k);
        if (linkTarget(lk) == from || (linkFlags(lk) & 0xfef000) != 0x200000 || !nodeOf(pf, linkTarget(lk))) continue;
        for (uint32_t q = 0; q < count; q++) {
            const uint8_t* lq = linkOf(pf, n, q);
            uint32_t f = linkFlags(lq), fwd = fwdLanes(f);
            if (q != k && linkTarget(lq) != from && !(f & 0x20000) && fwd &&
                ((f & 0xf000) || fwd != 1 || (f & 0x1c0000)))
                return k;
        }
    }
    return 0xffffffffu;
}

// 0x161da80: whether the route may go on from c to t (coming from p): not back to p, t loaded, same +0x24 bit 5,
// t not a special node of types 1-6, t not of a higher class (bits 28-30), t not switched off or bit 4 unless c is,
// and t's bit 0 only from a node with bit 0. noFwdLanes rejects.
bool canContinue(const PathFind& pf, uint32_t p, uint32_t c, uint32_t t, bool noFwdLanes) {
    if ((t & 0xffff) > 0x3ff || !pf.regions[t & 0xffff]) return false;
    const uint8_t* tNodes = pf.regions[t & 0xffff]->nodes;
    if (!tNodes || p == t) return false;
    const uint8_t* tn = tNodes + (t >> 16) * 0x28;
    uint32_t cw = nodeW24(pf.regions[c & 0xffff]->nodes + (c >> 16 & 0xffff) * 0x28), tw = nodeW24(tn);
    if ((tw ^ cw) & 0x20) return false;
    if ((nodeW20(tn) >> 11 & 0x1f) - 1 < 6) return false;
    if ((cw >> 28 & 7) < (tw >> 28 & 7)) return false;
    if ((tw & 0x80) && !(cw & 0x80)) return false;
    if ((tw & 0x10) && !(cw & 0x10)) return false;
    return !noFwdLanes && ((cw & 1) || !(tw & 1));
}

// Second-pass and fallback order of 0x161b940: start + k, or start + count - k, modulo count.
struct Order {
    int32_t start, count;
    bool up;
    int32_t at(int32_t k) const { return (up ? start + k : start + count - k) % count; }
};

}  // namespace

int TurnClass(const PathFind& pf, uint32_t p, uint32_t c, uint32_t n, bool* sharp, float* cross, float threshold,
              float* dot) {
    const uint8_t *pn = nodeOf(pf, p), *cn = pn ? nodeOf(pf, c) : nullptr, *nn = cn ? nodeOf(pf, n) : nullptr;
    if (!nn) return 0;
    float cxp = px(cn), cyp = py(cn);
    *sharp = false;
    turnGeometry(cxp - px(pn), cyp - py(pn), px(nn) - cxp, py(nn) - cyp, cross, dot);
    if (*dot > threshold) return 1;
    if (*dot < -0.3f) *sharp = true;
    return *cross > 0.0f ? 4 : 2;
}

bool StoppedVehicleOnLink(const PathFind& pf, const uint8_t* n, uint32_t from, std::span<const PoolVehicle> vehicles) {
    uint32_t count = nodeLinkCount(n);
    if (!count) return false;
    uint32_t other = kNoNode;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* l = linkOf(pf, n, int64_t(i));
        if (linkTarget(l) != from && (l[6] & 2) == 0) other = linkTarget(l);
    }
    const uint8_t* o = nodeOf(pf, other);
    if (!o || vehicles.empty()) return false;
    simd::f32x4 s = simd::set_ps(0.0f, pz(n), py(n), px(n));
    float dx = px(o) - px(n), dy = py(o) - py(n), dz = pz(o) - pz(n);
    simd::f32x4 vdx = simd::set1_ps(dx), vdy = simd::set1_ps(dy), vdz = simd::set1_ps(dz);
    const simd::f32x4 half = simd::set1_ps(0.5f), absMask = simd::castsi128_ps(simd::set1_epi32(0x7fffffff));
    for (const PoolVehicle& v : vehicles) {
        if (!(0.25f > v.speedB6c)) continue;
        simd::f32x4 mn = simd::set_ps(v.bbMin[3], v.bbMin[2] + -0.5f, v.bbMin[1] + -0.5f, v.bbMin[0] + -0.5f);
        simd::f32x4 mx = simd::set_ps(v.bbMax[3], v.bbMax[2] + 0.5f, v.bbMax[1] + 0.5f, v.bbMax[0] + 0.5f);
        simd::f32x4 a = simd::loadu_ps(v.matrix), b = simd::loadu_ps(v.matrix + 4), c = simd::loadu_ps(v.matrix + 8);
        simd::f32x4 rel = simd::sub_ps(s, simd::loadu_ps(v.matrix + 12));
        simd::f32x4 zero = simd::setzero_ps();
        simd::f32x4 ac0 = simd::unpacklo_ps(a, c), b0 = simd::unpacklo_ps(b, zero);
        simd::f32x4 col2 = simd::unpacklo_ps(simd::unpackhi_ps(a, c), simd::unpackhi_ps(b, zero));
        simd::f32x4 col0 = simd::unpacklo_ps(ac0, b0), col1 = simd::unpackhi_ps(ac0, b0);
        simd::f32x4 rx = simd::shuffle_ps<0x00>(rel, rel), ry = simd::shuffle_ps<0x55>(rel, rel), rz = simd::shuffle_ps<0xaa>(rel, rel);
        simd::f32x4 ls = simd::add_ps(simd::mul_ps(rz, col2), simd::add_ps(simd::mul_ps(ry, col1), simd::mul_ps(rx, col0)));
        simd::f32x4 ld = simd::add_ps(simd::mul_ps(col2, vdz), simd::add_ps(simd::mul_ps(col1, vdy), simd::mul_ps(col0, vdx)));
        simd::f32x4 e = simd::add_ps(ld, ls);
        simd::f32x4 mxh = simd::mul_ps(mx, half), mnh = simd::mul_ps(mn, half);
        simd::f32x4 ctr = simd::add_ps(mnh, mxh), ext = simd::sub_ps(mxh, mnh);
        simd::f32x4 eh = simd::mul_ps(e, half), sh = simd::mul_ps(ls, half);
        simd::f32x4 m = simd::sub_ps(simd::add_ps(sh, eh), ctr), d = simd::sub_ps(eh, sh);
        simd::f32x4 am = simd::and_ps(m, absMask), ad = simd::and_ps(d, absMask);
        simd::f32x4 sep = simd::cmplt_ps(simd::add_ps(ext, ad), am);
        simd::f32x4 ra = simd::mul_ps(simd::shuffle_ps<0xc9>(ad, ad), simd::shuffle_ps<0xd2>(ext, ext));
        simd::f32x4 rb = simd::mul_ps(simd::shuffle_ps<0xd2>(ad, ad), simd::shuffle_ps<0xc9>(ext, ext));
        simd::f32x4 r = simd::add_ps(rb, ra);
        simd::f32x4 p1 = simd::mul_ps(simd::shuffle_ps<0xd2>(d, d), simd::shuffle_ps<0xc9>(m, m));
        simd::f32x4 p2 = simd::mul_ps(simd::shuffle_ps<0xc9>(d, d), simd::shuffle_ps<0xd2>(m, m));
        simd::f32x4 q = simd::and_ps(simd::sub_ps(p1, p2), absMask);
        simd::f32x4 any = simd::or_ps(simd::cmplt_ps(r, q), sep);
        if ((simd::movemask_ps(any) & 7) == 0) return true;
    }
    return false;
}

void NextNode(const PathFind& pf, RouteSearch& h, uint32_t idx, uint32_t lanes, int16_t* outLink, bool* found,
              uint32_t mustTurn, bool pW24Bit31, bool pW20Bit7, bool pW20Bit6, bool notVisible, const float biasDir[3],
              RouteWorld& w) {
    RouteEntry* E = h.route.e;
    const uint32_t P = E[idx - 2].node, C = E[idx - 1].node;
    const uint8_t* cn = nodeOf(pf, C);
    if (!cn) return;
    const uint8_t* pn = nodeOf(pf, P);
    const uint32_t cW24 = nodeW24(cn), cW20 = nodeW20(cn);
    const bool cTurnLanes = (cW24 & 0x100) && (cW20 & 0xf800) != 0xa000;  // bStack_404
    const int32_t count = int32_t(cW24 >> 11 & 0x1f);
    const int32_t r1 = int32_t(crtRand(w));
    if (count == 0) fatal("route search: next node from a node without links (the exe divides by zero)");
    const Order ord{r1 % count, count, ((uint8_t(crtRand(w)) >> 4) & 1) != 0};

    uint32_t type[32] = {}, type2[32] = {};
    float cross[32] = {}, dot[32] = {};
    bool sharp[32] = {};

    const int8_t laneP = laneOr0(E[idx - 2]);
    const uint32_t keepOut = laneP == 0 ? uint32_t(!pW20Bit7) << 2 : 0;
    const bool pBit31 = laneP == 0 && pW24Bit31;
    uint32_t allow = keepOut + 2;  // uStack_408: turn classes the search prefers (1 straight, 2 right, 4 left)
    if (pW20Bit6 || int32_t(lanes) - 1 != laneP || pBit31) allow = keepOut;
    bool turnOnly;  // uStack_3b4
    if (mustTurn == 0 || (cW24 & 0xf800) < 0x1001) {
        allow |= uint32_t(!pBit31 && (allow == 0 || int32_t(lanes) < 3 || !cTurnLanes));
        turnOnly = true;
        if (!pBit31) {
            if (h.flags & 0x100) allow = 1;
            turnOnly = false;
        }
    } else {
        turnOnly = mustTurn == 4 || pBit31;
        allow = mustTurn;
    }
    const uint32_t merge = mergeLink(pf, cn, P);

    float bestBias = -1.0f;
    int32_t biasPick = -1, straight = -1, straightAlt = -1;  // uStack_3ec, uStack_428, uStack_45c
    uint32_t straightLanes = 0;                              // uStack_3e8
    bool turnMarked = false, leftOk = false, anyOk = false, unloaded = false, straightOk = false;  // 7, 8, 9, 10, 13
    bool sawType13 = false, sawOther = false;                                                     // 3b0, 3ac
    for (int32_t k = 0; k < count; k++) {
        const int32_t j = ord.up ? (ord.start + k) % count : (ord.start + count - k) % count;
        type[j] = 8, type2[j] = 8;
        const uint8_t* L = linkOf(pf, cn, j);
        const uint32_t T = linkTarget(L), Lf = linkFlags(L);
        const Region* tr = (T & 0xffff) < 0x400 ? pf.regions[T & 0xffff] : nullptr;
        if (!tr) {
            if (T != P) unloaded = true;
            continue;
        }
        const uint8_t* nn = nullptr;
        if (tr->nodes && (T >> 16) < tr->nodeCount) {
            const uint8_t* c = tr->nodes + (T >> 16) * 0x28;
            if (nodeArea(c) == (T & 0xffff)) {
                nn = c;
                if ((nodeW20(c) & 0xf800) == 0x9800)
                    sawType13 = true;
                else
                    sawOther = true;
            }
        }
        if (T == P) continue;
        if (!tr->nodes) {
            unloaded = true;
            continue;
        }
        if (L[6] & 2) continue;
        if (nn && (nodeW20(nn) & 0x100)) {
            if (!(allow & 4)) continue;
            if (pn && (cW24 & 0x60) == 0x40 && (nodeW24(pn) & 0x60) == 0x40 && !(mwcNext(w) <= 0.25f)) continue;
        }
        if ((h.flags & 0x200) == 0) {
            if (nn && !(cW20 & 8) && (nodeW20(nn) & 8)) continue;
        } else if (nn && (cW20 & 8) && !(nodeW20(nn) & 8))
            continue;
        if ((h.flags & 0x40000) && nn && (cW20 & 0xf800) != 0x9800 && (nodeW20(nn) & 0xf800) == 0x9800) continue;
        if (uint32_t(j) == merge && (h.flags & 0x1100)) continue;
        if (mustTurn != 0 && (cW24 & 0xf800) >= 0x1001 && (Lf & 0xfc0000) == 0x40000) continue;

        uint32_t t;
        bool isStraight;
        bool viaClassifier = !nn || !pn;
        if (nn && pn) {
            if ((nodeW20(nn) & 0x100) && !(cW20 & 0x100) && StoppedVehicleOnLink(pf, nn, C, w.vehicles)) continue;
            float pxv = px(pn), pyv = py(pn), cx = px(cn), cy = py(cn);
            float d1x = cx - pxv, d1y = cy - pyv;
            int16_t pl = relLinkTo(pf, pn, cn);
            if (pl >= 0 && (linkOf(pf, pn, pl)[6] & 1) && cTurnLanes && idx > 2)
                if (const uint8_t* pp = nodeOf(pf, E[idx - 3].node))
                    d1x = pxv + float(nodeX(pp)) * -0.25f, d1y = pyv + float(nodeY(pp)) * -0.25f;
            float nx = px(nn), ny = py(nn);
            float d2x = nx - cx, d2y = ny - cy;
            uint32_t nCount = nodeLinkCount(nn);
            if (cTurnLanes && (L[6] & 1) && !(nodeW24(nn) & 4) && nCount) {
                uint64_t lk = 0;
                for (uint32_t q = 0; q < nCount; q++) {
                    lk = rd<uint64_t>(linkOf(pf, nn, q), 0);
                    if (uint32_t(lk) != C && !(lk >> 49 & 1)) break;
                }
                if (const uint8_t* nn2 = nodeOf(pf, uint32_t(lk))) d2x = px(nn2) - nx, d2y = py(nn2) - ny;
            }
            sharp[j] = false;
            turnGeometry(d1x, d1y, d2x, d2y, &cross[j], &dot[j]);
            bool sh = false;
            if (dot[j] > 0.62f)
                t = 1;
            else {
                sh = -0.3f > dot[j];
                if (sh) sharp[j] = true;
                t = cross[j] > 0.0f ? 4 : 2;
            }
            type[j] = t;
            if ((notVisible && cTurnLanes) && !sh && (t & allow) && (L[6] & 0xe0)) {
                float a3[3], b3[3];
                laneEnds(pf, cn, nn, L, a3, b3);
                float v[3] = {b3[0] - a3[0], b3[1] - a3[1], 0.0f};
                normalizeSafe(v, kZero3);
                float s = (v[0] * biasDir[0] + biasDir[1] * v[1]) + v[2] * biasDir[2];
                if (s > bestBias) biasPick = j;
                bestBias = s > bestBias ? s : bestBias;
            }
        }
        if (viaClassifier) {
            if (!nn) fatal("route search: link to a node outside its loaded region (the exe reads a null node)");
            bool sh = false;
            t = uint32_t(TurnClass(pf, P, C, T, &sh, &cross[j], 0.62f, &dot[j]));
            sharp[j] = sh;
            type[j] = t;
            if (t == 0) {
                type[j] = 1, type2[j] = 1;
                if (!sharp[j]) anyOk = true;
                if (!(nodeW20(nn) & 0x20)) straightOk = true;
                isStraight = true;
                goto classified;
            }
        }
        type2[j] = t;
        if (t == 4) {
            if (!sharp[j]) leftOk = true, anyOk = true;
            isStraight = false;
        } else {
            if (!sharp[j]) anyOk = true;
            if (t == 1) {
                if (!(nodeW20(nn) & 0x20)) straightOk = true;
                isStraight = true;
            } else
                isStraight = false;
        }
    classified:
        if (!isStraight) continue;
        {
            auto targetNode = [&](int32_t rel) -> const uint8_t* {
                if (rel < 0) return nullptr;
                uint32_t a = linkTarget(linkOf(pf, cn, rel));
                const Region* r = pf.regions[a & 0xffff];
                return r ? r->nodes + (a >> 16) * 0x28 : nullptr;
            };
            const uint8_t *s1 = targetNode(straight), *s2 = targetNode(straightAlt);
            if ((s1 && (nodeW20(s1) & 0x100)) || (s2 && (nodeW20(s2) & 0x100)) || (nodeW20(nn) & 0x100) ||
                fwdLanes(Lf) == 0 || (!(cW24 & 0x80) && (nodeW24(nn) & 0x80)))
                continue;
            if (straight < 0) {
                straightLanes = fwdLanes(Lf), straightAlt = j, straight = j;
                continue;
            }
            float cn2 = cross[j], cb = cross[straight];
            if (cb < cn2) straightLanes = fwdLanes(Lf), straightAlt = j;
            turnMarked = true;
            if (!(absMax(cb) > absMax(cn2)))
                type[j] = cn2 > 0.0f ? 4 : 2;
            else {
                type[straight] = cb > 0.0f ? 4 : 2;
                straight = j;
            }
        }
    }
    if (straight < 0 && pW20Bit6)
        allow |= 4;
    else if (straight < 0 && pW20Bit7)
        allow |= 2;

    const bool lanesDiffer = straightLanes != lanes, notOuterLane = int32_t(lanes) - 1 != laneP;
    // Compatible links that were not taken at once: the last straight or preferred one (taken first), else the
    // last non-straight one outside the preferred classes.
    uint32_t pickSoon = kNoNode, pickLater = kNoNode;
    int32_t pickSoonLink = 0, pickLaterLink = 0;
    bool haveSoon = false, haveLater = false;
    for (int32_t k = 0; k < count; k++) {
        const int32_t j = ord.up ? (ord.start + k) % count : (ord.start + count - k) % count;
        if ((type[j] & ~8u) == 0) continue;
        const uint8_t* L = linkOf(pf, cn, j);
        const uint32_t T = linkTarget(L);
        h.route.dirty = 1;
        E[idx].node = T;
        if (T == P) continue;
        const Region* tr = (T & 0xffff) < 0x400 ? pf.regions[T & 0xffff] : nullptr;
        if (!tr || !tr->nodes) continue;
        const uint8_t* nn = nullptr;
        if ((T >> 16) < tr->nodeCount && nodeArea(tr->nodes + (T >> 16) * 0x28) == (T & 0xffff)) {
            nn = tr->nodes + (T >> 16) * 0x28;
            if (laneP != 0 && (nodeW20(nn) & 0x100)) continue;
        }
        const uint32_t t = (cTurnLanes || !turnMarked) ? type[j] : type2[j];
        if ((cW24 & 0x100) && pn && (cW24 & 0x60) == 0x40 && nn && t != 1 && (nodeW24(pn) & 0x60) == 0x40 &&
            (nodeW24(nn) & 0x60) != 0x40 && !(mwcNext(w) <= 0.25f))
            continue;
        if ((h.flags & 0x100) && straightOk) {
            if (!nn) fatal("route search: link to a node outside its loaded region (the exe reads a null node)");
            if (nodeW20(nn) & 0x20) continue;
        }
        bool sharpOk;
        if ((t != mustTurn && !(t == 4 && turnOnly)) || (cW24 & 0xf800) < 0x1001 || dot[j] <= -0.77f)
            sharpOk = sharp[j];
        else
            sharpOk = false;
        *outLink = int16_t(j);
        if (!canContinue(pf, P, C, T, fwdLanes(linkFlags(L)) == 0)) continue;
        if (!(allow & t) || sharpOk) {
            if (!(t & 1)) {
                if (!sharpOk && anyOk) haveLater = true, pickLater = T, pickLaterLink = j;
                continue;
            }
            haveSoon = true, pickSoon = T, pickSoonLink = j;
            continue;
        }
        bool tryTake;
        if (leftOk && turnOnly)
            tryTake = type2[j] == 4 && (biasPick < 0 || biasPick == j);
        else
            tryTake = biasPick < 0 || biasPick == j;
        if (tryTake && (cTurnLanes || !turnMarked || int32_t(lanes) < 2 || !(t & 1) ||
                        ((lanesDiffer || notOuterLane) &&
                         (laneP < int32_t(straightLanes)) == (j == straightAlt)))) {
            *found = true;
            return;
        }
        haveSoon = true, pickSoon = T, pickSoonLink = j;
    }
    if (haveSoon) {
        *found = true;
        *outLink = int16_t(pickSoonLink);
        h.route.dirty = 1;
        E[idx].node = pickSoon;
        return;
    }
    if (haveLater) {
        *found = true;
        *outLink = int16_t(pickLaterLink);
        h.route.dirty = 1;
        E[idx].node = pickLater;
        return;
    }

    auto loaded = [&](uint32_t a) { return loadedRegion(pf, a) != nullptr; };
    auto w24 = [&](uint32_t a) { return nodeW24(pf.regions[a & 0xffff]->nodes + (a >> 16 & 0xffff) * 0x28); };
    auto w20 = [&](uint32_t a) { return nodeW20(pf.regions[a & 0xffff]->nodes + (a >> 16 & 0xffff) * 0x28); };
    if ((h.flags & 0x40000) && sawOther && sawType13)
        for (int32_t k = 0; k < count; k++) {
            uint32_t T = linkTarget(linkOf(pf, cn, ord.at(k)));
            h.route.dirty = 1;
            E[idx].node = T;
            if (loaded(T) && (w20(T) & 0xf800) != 0x9800) {
                *found = true;
                return;
            }
        }
    const uint32_t pw24 = w24(P);
    if ((~pw24 & 0x90) == 0)
        for (int32_t k = 0; k < count; k++) {
            const uint8_t* L = linkOf(pf, cn, ord.at(k));
            uint32_t T = linkTarget(L);
            h.route.dirty = 1;
            E[idx].node = T;
            if (!loaded(T)) continue;
            *outLink = int16_t(ord.at(k));
            if (P != T && fwdLanes(linkFlags(L)) && (w24(T) & 0x90) == 0) {
                *found = true;
                return;
            }
        }
    for (int pass = 0; pass < 4; pass++)
        for (int32_t k = 0; k < count; k++) {
            const uint8_t* L = linkOf(pf, cn, ord.at(k));
            uint32_t T = linkTarget(L), f = linkFlags(L);
            h.route.dirty = 1;
            E[idx].node = T;
            if (!loaded(T)) continue;
            *outLink = int16_t(ord.at(k));
            if (P == T || !fwdLanes(f)) continue;
            bool ok = pass == 0   ? (!(w24(T) & 0x80) || (pw24 & 0x80)) && (w24(T) >> 28 & 7) <= (pw24 >> 28 & 7)
                      : pass == 1 ? !(w24(T) & 0x80) || (pw24 & 0x80)
                      : pass == 2 ? !(f & 0x20000)
                                  : true;
            if (ok) {
                *found = true;
                return;
            }
        }
    if (unloaded)
        for (int32_t k = 0; k < count; k++) {
            uint32_t T = linkTarget(linkOf(pf, cn, ord.at(k)));
            h.route.dirty = 1;
            E[idx].node = T;
            if (!loaded(T) && P != T) {
                *found = false;
                return;
            }
        }
}

namespace {

// State 3, 0x161a390: fills entries 2..13 from the start pair.
void wander(const PathFind& pf, RecentJunctions& rj, RouteSearch& h, RouteWorld& w) {
    NodeList& R = h.route;
    if (h.result - 2 < 0) return setState(h, 6);
    if (uint32_t(h.keep) < 2 && (!loadedRegion(pf, R.e[0].node) || !loadedRegion(pf, R.e[1].node))) {
        clearNodes(R);
        clearLanes(R);
        return setState(h, 6);
    }
    float dir[4] = {1, 0, 0, 0};
    bool bias = false;
    if (const float* ped = w.playerPos) {
        bool near = false;
        if (!w.alwaysBias) {
            float dx = 1783.0f - ped[0], dy = 3773.0f - ped[1], dz = 32.0f - ped[2];
            near = 250000.0f > dz * dz + (dx * dx + dy * dy);
        }
        if (!near) {
            float tx = ped[0], ty = ped[1];
            if (w.biasNodeCount > 0)
                if (const uint8_t* bn = nodeOf(pf, w.biasNode)) tx = px(bn), ty = py(bn);
            float dy = ty - h.start[1], dx = tx - h.start[0];
            float l = dx * dx + dy * dy + 0.0f;
            if (1e-6f < l) {
                float inv = 1.0f / sqrtss(l);
                dir[0] = dx * inv, dir[1] = inv * dy, dir[2] = inv * 0.0f;
            } else
                dir[0] = dir[1] = dir[2] = 0.0f;
            float u = mwcNext(w);
            bias = u > 0.5f && w.cameraFrame1c == 0;
        }
    }
    int32_t n = lastEntry(h.preferred);
    if (n > 0) {
        resetList(R);
        for (int32_t i = 0; i != n + 1; i++) {
            const RouteEntry& p = h.preferred.e[i];
            if (int16_t(p.node) == -1) continue;
            R.dirty = 1;
            R.e[i].node = p.node;
            if (p.link >= 0) {
                R.e[i].link = p.link;
                R.e[i].lane = p.lane;
            }
        }
    }
    for (int i = 0; i < 12; i++) {
        RouteEntry* e = R.e + i;
        const uint32_t P = e[0].node, C = e[1].node;
        const uint8_t* pn = nodeOf(pf, P);
        const Region* cr = loadedRegion(pf, C);
        if (!cr || (C >> 16) >= cr->nodeCount) continue;
        const uint8_t* cn = cr->nodes + (C >> 16) * 0x28;
        if (nodeArea(cn) != (C & 0xffff)) cn = nullptr;
        if (!pn || !cn || int16_t(e[2].node) != -1) continue;
        uint32_t lanes;
        if (e[0].link < 0)
            lanes = 0;
        else {
            const Region* pr = pf.regions[P & 0xffff];
            if (!pr->links || int32_t(pr->linkCount) <= int32_t(uint16_t(e[0].link))) return setState(h, 6);
            lanes = fwdLanes(rd<uint32_t>(pr->links, uint32_t(uint16_t(e[0].link)) * 8 + 4));
        }
        bool found = false;
        int16_t link = 0;
        if (h.flags & 0x200080) fatal("route search: flags 0x200080 (next node 0x161faf0) not ported");
        float cpos[3] = {px(cn), py(cn), pz(cn)};
        bool notVisible = bias && !w.sphereVisible(cpos, 1.0f);
        NextNode(pf, h, uint32_t(i + 2), lanes, &link, &found, 0, nodeW24(pn) >> 31, (nodeW20(pn) & 0xff) >> 7,
                 (nodeW20(pn) & 0x40) >> 6, notVisible, dir, w);
        if (!found) {
            uint16_t na = uint16_t(e[2].node);
            if (na != 0xffff && !loadedRegion(pf, e[2].node)) {
                relinkList(pf, R);
                reassignLanes(pf, R, w);
                return setState(h, 6);
            }
            R.dirty = 1;
            e[2].node = P;
            if (!relLinkToAddr(pf, C, P, &link)) {
                clearNodes(R);
                clearLanes(R);
                return setState(h, 6);
            }
        }
        int8_t lane = laneOr0(e[0]);
        R.dirty = 1;
        e[1].lane = lane;
        const uint32_t N = e[2].node;
        if (!nodeOf(pf, N)) {
            clearNodes(R);
            clearLanes(R);
            return setState(h, 6);
        }
        const uint32_t nl = fwdLanes(linkFlags(linkOf(pf, cn, link)));
        if (lanes < nl && !(nodeW24(cn) & 0x100)) {
            float r = float(crtRand(w));
            R.dirty = 1;
            e[1].lane = widenLane(laneOr0(e[1]), r, lanes, nl);
        }
        const uint8_t nlb = uint8_t(nl);
        int8_t c = e[1].lane;
        if ((nodeW24(cn) & 0xf800) > 0x1000) {
            bool sharp = false;
            float cross, dot;
            int t = TurnClass(pf, P, C, N, &sharp, &cross, 0.92f, &dot);
            if (t == 2 && int32_t(lanes) - 1 == laneOr0(e[0])) {
                uint8_t m = nlb < 2 ? 1 : nlb;
                R.dirty = 1;
                e[1].lane = int8_t(m - 1);
            }
            if (t == 4 && laneOr0(e[0]) == 0) R.dirty = 1, e[1].lane = 0;
            c = laneOr0(e[1]);
            if (int8_t(nlb - 1) <= c) c = int8_t(nlb - 1);
            if (c < 1) c = 0;
            R.dirty = 1;
        }
        if (int16_t(e[1].node) == -1) c = 0;
        if (int8_t(nlb - 1) <= c) c = int8_t(nlb - 1);
        if (c < 1) c = 0;
        e[1].lane = c;
        R.dirty = 1;
        e[2].lane = c;
        e[1].link = int16_t(link + nodeLinkStart(cn));
        // 0xf633d0: junction nodes (special types 1 and 2) the route passes.
        const uint8_t* nNode = pf.regions[N & 0xffff]->nodes + (N >> 16) * 0x28;
        if ((nodeW20(nNode) >> 11 & 0x1f) - 1 < 2) {
            int slot = -1;
            for (int s = 0; s < 32 && slot < 0; s++)
                if (rj.node[s] == N) slot = s;
            if (slot < 0) {
                for (int s = 0; s < 32 && slot < 0; s++)
                    if (int16_t(rj.node[s]) == -1) slot = s;
                if (slot < 0) {
                    uint32_t oldest = 0xffffffffu;
                    slot = 0;
                    for (int s = 0; s < 32; s++)
                        if (rj.time[s] < oldest) oldest = rj.time[s], slot = s;
                }
                rj.node[slot] = N;
            }
            rj.time[slot] = w.timeMs;
        }
    }
    if (lastEntry(R) > 0) return setState(h, 5);
    resetList(R);
    setState(h, 6);
}

// State 0, 0x161a0d0.
void begin(RouteSearch& h) {
    uint32_t f = h.flags;
    if (f & 0x20) fatal("route search: flags 0x20 (keep the route ahead) not ported");
    if (!(f & 0x8000)) resetList(h.route);
    setState(h, (f & 2) ? 1 : 2);
    if (h.route.target != 1) h.route.dirty = 1;
    h.route.target = 1;
    h.keep = 1;
}

// States 1 and 2 (byte 0x28d2d68 is 1), 0x161a290.
void findStartState(const PathFind& pf, RouteSearch& h) {
    uint32_t f = h.flags;
    if (!(f & 0x8000)) {
        // The hint link is CPathFind +0x4f64 (0x442bd74), no node in the dump; its writer is not located.
        if (!findStart(pf, h.route, h.start, h.dir, f & 1, h.radius, (f & 2) == 0, kNoNode)) {
            float r = h.radius * h.radiusMult;
            h.radius = 1e8f <= r ? 1e8f : r;
            return setState(h, 6);
        }
        f = h.flags;
    }
    h.radius = 60.0f;
    if ((f & 0x180) == 0x80) {
        reverseStartIfBehind(pf, h.route, h.start, h.vel, h.target, (f >> 14) & 1);
        f = h.flags;
    }
    h.result = 2;
    setState(h, (f & 8) ? 3 : 4);
}

// 0x1619fd0 for event 1 (OnUpdate; the other events do nothing for states 0-6): true = finished.
bool update(const PathFind& pf, RecentJunctions& rj, RouteSearch& h, RouteWorld& w, int32_t state) {
    switch (state) {
        case 0: begin(h); return false;
        case 1:
        case 2: findStartState(pf, h); return false;
        case 3: wander(pf, rj, h, w); return false;
        case 4: fatal("route search: route to a target (state 4, 0x161ae70) not ported");
        case 5: h.result = leadingEntries(h.route); return true;
        case 6: return true;
    }
    fatal("route search: state out of range");
}

}  // namespace

void RouteSearchConstruct(RouteSearch& h) {
    h.vft = 0x1426a9550ull;
    h.state = 0, h.flags0c = 8, h.pad0d = 0, h.flags0e = 0, h.pad0f = 0;
    for (int k = 0; k < 4; k++) h.start[k] = h.target[k] = h.dir[k] = h.vel[k] = 0.0f;
    h.radiusMult = 2.0f, h.flags = 0;
    h.i70 = 999999;
    resetList(h.preferred);
    resetList(h.route);
    h.b15c = 0;
    h.radius = 60.0f;
}

void RouteSearchStart(RouteSearch& h, const float start[4], const float target[4], const float dir[4],
                      const float vel[4], uint32_t flags, const NodeList* preferred) {
    resetList(h.route);
    setState(h, 0);
    h.flags = 0, h.keep = 0, h.result = 0;
    resetList(h.preferred);
    h.i70 = 999999;
    h.b15c = 0;
    for (int k = 0; k < 4; k++) h.start[k] = start[k], h.target[k] = target[k], h.dir[k] = dir[k], h.vel[k] = vel[k];
    h.flags = flags;
    h.keep = 1;
    if (preferred) h.preferred = *preferred;
}

bool RouteSearchRun(const PathFind& pf, RecentJunctions& rj, RouteSearch& h, RouteWorld& w) {
    bool done = false, more = true;
    for (int n = 30; n && more; n--) {
        int32_t s = h.state;
        if (h.flags0c & 8) {  // OnEnter (event 0) does nothing in states 0-6
            h.flags0c &= ~8;
            continue;
        }
        h.flags0e &= ~1;
        if (update(pf, rj, h, w, s)) {
            done = true;
            more = false;
        } else if (s == h.state && !(h.flags0e & 1)) {
            more = false;
        } else {
            h.flags0c &= ~8;
            more = true;
        }
        h.flags0e &= ~1;
    }
    return done;
}

}  // namespace tse::paths

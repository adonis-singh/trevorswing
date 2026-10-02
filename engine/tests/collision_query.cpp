// CollisionWorld::capsule and ::overlap on downtown Los Santos, checked against CollisionWorld::segment and against
// sampling. Places come from downward rays at random points of downtown; around each:
// - overlap: every contact lies at its reported distance along its normal (to 5e-4: float world coordinates), and
//   a ray from the centre that hits within the radius has a contact at most that far;
// - capsule: before the reported t no sphere of the capsule's radius on its axis (17 along it) meets the world;
//   at t one comes within 1e-3 of it; without a hit no sphere meets the world anywhere on the path (33 steps);
//   a capsule of radius 1e-4 hits no later than the ray along its path.
//
//   tse_collision_query <cache> <ipl_active.txt> [places]
#include <cmath>
#include <cstdio>
#include <random>

#include "tse/physics.h"

using namespace tse;

namespace {

Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(Vec3 a) { return std::sqrt(dot(a, a)); }

const Probe kProbe = losProbe(1 | 16, 7);

// The smallest distance from the world to any of the capsule's axis spheres (17 along a-b), looking within r + pad.
float capsuleGap(const CollisionWorld& cw, Vec3 a, Vec3 b, float r, float pad, std::vector<CollisionHit>& tmp) {
    float best = INFINITY;
    for (int i = 0; i <= 16; i++) {
        cw.overlap(add(a, mul(sub(b, a), i / 16.0f)), r + pad, kProbe, tmp);
        for (const CollisionHit& h : tmp) best = std::min(best, h.t);
    }
    return best - r;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_collision_query <cache> <ipl_active.txt> [places]");
    const int places = argc > 3 ? std::atoi(argv[3]) : 1500;
    Cache c(argv[1]);
    auto groups = readIplGroups(argv[2]);
    WorldView w(c, groups);
    CollisionWorld cw(c, w, groups);
    std::mt19937 rng(1);
    auto uni = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    auto dir = [&] {
        Vec3 d;
        do d = {uni(-1, 1), uni(-1, 1), uni(-1, 1)};
        while (dot(d, d) > 1 || dot(d, d) < 1e-4f);
        return mul(d, 1 / len(d));
    };
    std::vector<CollisionHit> tmp, ov;
    long contacts = 0, rayChecks = 0, casts = 0, hits = 0, startTouch = 0, thinChecks = 0, bad = 0;
    auto fail = [&](const char* what, Vec3 p, float x, float y) {
        if (++bad <= 20) std::fprintf(stderr, "%s at %.3f,%.3f,%.3f: %g vs %g\n", what, p.x, p.y, p.z, x, y);
    };
    for (int place = 0; place < places; place++) {
        CollisionHit g;
        const float x = uni(-300, 600), y = uni(-1300, -600);
        if (!cw.segment({x, y, 400}, {x, y, -50}, kProbe, g)) continue;
        const Vec3 base = add(g.pos, {uni(-2, 2), uni(-2, 2), uni(0.2f, 2.5f)});

        const float R = uni(0.3f, 2.0f);
        cw.overlap(base, R, kProbe, ov);
        for (const CollisionHit& h : ov) {
            ++contacts;
            const Vec3 d = sub(base, h.pos);
            if (h.t > 1e-4f && (std::fabs(len(d) - h.t) > 5e-4f || len(sub(mul(h.normal, h.t), d)) > 1e-3f))
                fail("overlap contact off its distance/normal", base, len(d), h.t);
        }
        for (int k = 0; k < 16; k++) {
            CollisionHit rh;
            if (!cw.segment(base, add(base, mul(dir(), R)), kProbe, rh)) continue;
            ++rayChecks;
            float best = INFINITY;
            for (const CollisionHit& h : ov) best = std::min(best, h.t);
            if (best > rh.t * R + 1e-4f) fail("overlap misses a ray hit", base, best, rh.t * R);
        }

        const float r = uni(0.2f, 0.5f), half = uni(0.0f, 0.6f);
        const Vec3 a = add(base, {0, 0, r}), b = add(a, {0, 0, 2 * half});
        if (capsuleGap(cw, a, b, r, 0, tmp) < 0) continue;  // starts inside
        const Vec3 move = mul(dir(), uni(0.05f, 4.0f));
        CollisionHit ch;
        ++casts;
        if (cw.capsule(a, b, r, move, kProbe, ch)) {
            ++hits;
            startTouch += ch.t == 0;
            const float back = std::max(0.0f, ch.t - 1e-3f / len(move));
            if (ch.t > 0 && capsuleGap(cw, add(a, mul(move, back)), add(b, mul(move, back)), r, 0, tmp) < -1e-4f)
                fail("capsule penetrates before t", a, ch.t, back);
            const float at = capsuleGap(cw, add(a, mul(move, ch.t)), add(b, mul(move, ch.t)), r, 2e-3f, tmp);
            if (std::fabs(at) > 1e-3f) fail("capsule not touching at t", a, at, ch.t);
        } else {
            for (int s = 1; s <= 32; s++) {
                const float t = s / 32.0f;
                if (capsuleGap(cw, add(a, mul(move, t)), add(b, mul(move, t)), r, 0, tmp) < -1e-3f) {
                    fail("capsule misses a contact", a, t, 0);
                    break;
                }
            }
        }

        CollisionHit rh, th;
        const Vec3 rayMove = mul(dir(), uni(1, 8));
        if (cw.segment(base, add(base, rayMove), kProbe, rh)) {
            ++thinChecks;
            if (!cw.capsule(base, base, 1e-4f, rayMove, kProbe, th) || th.t > rh.t + 1e-4f)
                fail("thin capsule later than the ray", base, th.t, rh.t);
        }
    }
    std::printf("collision_query: %d places, %ld overlap contacts, %ld ray checks, %ld capsule casts (%ld hits, %ld at t=0), "
                "%ld thin casts, %ld failures\n",
                places, contacts, rayChecks, casts, hits, startTouch, thinChecks, bad);
    return bad ? 1 : 0;
}

// The standalone's collision query service (engine/src/msm2/world_queries.cpp) against the Phase 1 host's adapters on
// GTA scenes: the same query on the same EngineWorld (the engine collision both hosts map), every hit field compared
// bit for bit. Both answer through msm2host/coll_answer.h; this checks that each adapter keeps the native record
// (fraction, flags, body, normal, position, part, material) the service writes.
// Places come from downward rays at random points of downtown (as tse_collision_query); around each, rays, sphere
// sweeps, capsule casts and overlaps in random directions, sync and async (issued, submitted, completed through the
// service's slot lists).
// Adapters: HostBody (msm2host/mover.h: sync ray 0x2c00720, sweeps, capsule casts, overlap with the standard
// request's limit 1, async sweep and capsule) and WallProbeWorld (msm2host/wallprobe.h: async ray, sweep, capsule,
// sync sweep, with hit limits 1 and the wall corner hunter's 8; its hits are the 0x40-byte records). And
// CollisionWorld's hit limits (1, 8, 64) against all its hits of the segment or capsule cast: the nearest kept, limit
// 1 the single query.
//
//   tse_world_queries_host_test <cache> <ipl_active.txt> <volumes.tsvol> [places]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <deque>
#include <map>
#include <random>
#include <string>

#include "coords.h"
#include "engine_world.h"
#include "mover.h"
#include "wallprobe.h"
#include "world_queries.h"

namespace coll = msm2::coll;
using msm2::Vec3;

namespace {

// The module side the service calls: sync result lists (0x2bf2570), the exclusion commit (0x2beb080), the debug flags.
struct TestModule final : tse::Msm2WorldQueries::Module {
    std::deque<std::vector<coll::Hit>> hits;
    std::deque<coll::HitList> lists;
    uint8_t data[0x10] = {};
    uint8_t* at(uint64_t rva) override {
        if (rva == coll::kDebugFlags || rva == 0xbec6fd8) return data;
        std::fprintf(stderr, "module memory 0x%llx\n", (unsigned long long)rva);
        std::abort();
    }
    uint64_t call(uint32_t rva, uint64_t, uint64_t rdx) override {
        if (rva == 0x2beb080) return 0;
        if (rva != 0x2bf2570) std::abort();
        hits.emplace_back(rdx);
        lists.push_back({hits.back().data(), uint16_t(rdx), uint16_t(rdx), 0});
        return reinterpret_cast<uint64_t>(&lists.back());
    }
    void lock(uint64_t) override {}
    void unlock(uint64_t) override {}
};

// A query service image: slots and the lifetime kind 1 list, as the module's 0x2bf2700 leaves an issued slot.
struct Service {
    std::vector<uint8_t> mem = std::vector<uint8_t>(0x1ea00);
    uint64_t base() { return reinterpret_cast<uint64_t>(mem.data()); }
    coll::Slot& slot(int i) { return *reinterpret_cast<coll::Slot*>(mem.data() + coll::kSlots + i * 0x10); }
    coll::SlotList& list() { return *reinterpret_cast<coll::SlotList*>(mem.data() + coll::kListKind1); }
};

struct Tally {
    long n = 0, bad = 0;
};
std::map<std::string, Tally> tallies;
long shown = 0;

bool same(float a, float b) { return std::memcmp(&a, &b, 4) == 0; }
bool same(const Vec3& a, const Vec3& b) { return same(a.x, b.x) && same(a.y, b.y) && same(a.z, b.z); }

void check(const std::string& what, bool ok, const Vec3& at) {
    Tally& t = tallies[what];
    ++t.n;
    if (!ok && ++t.bad && ++shown <= 30)
        std::fprintf(stderr, "%s differs at %.3f,%.3f,%.3f\n", what.c_str(), at.x, at.y, at.z);
}

// Hit i of a HostBody result against the service's record.
void compare(const std::string& kind, const coll::Hit& s, msm2host::HostBody& b, uint64_t r, int i, const Vec3& at) {
    check(kind + " fraction", same(s.fraction, b.HitFraction(r, i)), at);
    check(kind + " normal", same(s.normal, b.HitNormal(r, i)), at);
    check(kind + " flags", s.flags == b.HitFlags(r, i), at);
    check(kind + " position", same(s.pos, b.HitPos(r, i)), at);
    check(kind + " body", s.body == b.HitValue(r, i) && msm2host::coll::entityId(s.body) == b.HitEntity(r, i), at);
    check(kind + " part / material", s.part == b.Hit38(r, i) && s.material == b.HitMaterial(r, i), at);
}

// A WallProbeWorld result against the service's: the same 0x40-byte records.
void compareProbe(const std::string& kind, const msm2::wallprobe::HitList* p, const coll::HitList* s, const Vec3& at) {
    const int n = p ? p->count : 0, ns = s ? s->count : 0;
    check(kind + " count", n == ns, at);
    if (n && n == ns) check(kind + " records", std::memcmp(p->hits, s->hits, n * sizeof(coll::Hit)) == 0, at);
}

const coll::HitList* list(uint64_t r) { return reinterpret_cast<const coll::HitList*>(r); }

// `kept` holds min(limit, all) hits of `all` (by primitive) and none of the hits it left out is nearer than its
// farthest, but for ties within float rounding: the traversal skips a node whose slab entry rounds past the kept
// bound, so of two triangles hit on their shared edge (t 0.200767726 and 0.200767741) the one found first stays, in
// the single query as with a limit.
bool nearest(const std::vector<tse::CollisionHit>& all, const std::vector<tse::CollisionHit>& kept, size_t limit) {
    if (kept.size() != std::min(limit, all.size())) return false;
    auto same = [](const tse::CollisionHit& a, const tse::CollisionHit& b) {
        return a.instance == b.instance && a.part == b.part && a.poly == b.poly && a.t == b.t;
    };
    // Casts that start inside a box or another convex primitive hit at minus the depth (castPrim): t may be negative.
    float far = -INFINITY;
    for (const auto& k : kept) {
        bool found = false;
        for (const auto& h : all) found |= same(h, k);
        if (!found) return false;
        far = std::max(far, k.t);
    }
    for (const auto& h : all) {
        bool in = false;
        for (const auto& k : kept) in |= same(h, k);
        if (!in && h.t < far - 1e-6f * std::fabs(far)) return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) tse::fatal("usage: tse_world_queries_host_test <cache> <ipl_active.txt> <volumes.tsvol> [places]");
    const int places = argc > 4 ? std::atoi(argv[4]) : 400;
    tse::Cache cache(argv[1]);
    auto groups = tse::readIplGroups(argv[2]);
    tse::WorldView view(cache, groups);
    tse::CollisionWorld cw(cache, view, groups);
    tse::EngineWorld world(cw, argv[3]);

    TestModule module;
    tse::Msm2WorldQueries service(world, module);
    Service svc;
    msm2host::HostBody body;
    body.world = &world;
    msm2host::WallProbeWorld probe;
    probe.world = &world;
    coll::Request req{};
    req.exclusion = -1;
    req.maxHits = 1;
    req._8 = 1;  // every preset's query layer (0x35a6a80)

    // Async: build, then the module's issue (slot 0 state 1 in the issued list), submit, complete.
    auto async = [&](uint64_t command) -> const coll::HitList& {
        svc.slot(0) = {1, 1, {}, command};
        svc.list().issued[0] = 0;
        svc.list().issuedCount = 1;
        service.submit(svc.base(), svc.base() + coll::kListKind1);
        if (svc.slot(0).state != 2 || svc.list().submittedCount != 1) std::abort();
        service.complete(svc.base(), svc.base() + coll::kListKind1);
        if (svc.slot(0).state != 3 || svc.list().completedCount != 1) std::abort();
        svc.list().completedCount = 0;
        return *reinterpret_cast<const coll::HitList*>(command + coll::kCommandResult);
    };

    std::mt19937 rng(7);
    auto uni = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    auto dir = [&] {
        Vec3 d;
        do d = {uni(-1, 1), uni(-1, 1), uni(-1, 1)};
        while (msm2host::dot(d, d) > 1 || msm2host::dot(d, d) < 1e-4f);
        return d * (1 / msm2host::length(d));
    };
    const tse::Probe down = tse::losProbe(1 | 16, 0);
    long queries = 0, props = 0, multi = 0;
    for (int place = 0; place < places; place++) {
        tse::CollisionHit g;
        const float x = uni(-300, 600), y = uni(-1300, -600);
        if (!cw.segment({x, y, 400}, {x, y, -50}, down, g)) continue;
        const Vec3 base = msm2host::toMsm2({g.pos.x + uni(-2, 2), g.pos.y + uni(-2, 2), g.pos.z + uni(0.2f, 2.5f)});
        for (int k = 0; k < 8; k++, queries++) {
            // One preset's request on every side: the service's request, HostBody's (BodyRequest), WallProbeWorld's
            // filter; limit 8 as the wall corner hunter's rays, sweeps and capsules.
            const uint32_t preset = uint32_t(rng() % 20);
            req.mask = msm2host::coll::presetMask(preset);
            coll::Request req8 = req;
            req8.maxHits = 8;
            body.BodyRequest(preset, 0);
            const msm2::wallprobe::Filter filter{uint8_t(preset), 0, 1, 0}, filter8{uint8_t(preset), 0, 8, 0};
            const Vec3 to = base + dir() * uni(0.5f, 25.0f);
            const float r = uni(0.05f, 0.6f);
            const Vec3 b = base + Vec3{0, uni(0.0f, 1.2f), 0}, move = dir() * uni(0.05f, 4.0f);
            msm2host::RayHit gta{};
            props += world.ray(base, to, gta) && gta.entity != 0;

            // Sync ray (0x2c00720) and HostBody::Ray.
            uint64_t s = service.rayNow(svc.base(), req, base, to);
            uint64_t p = body.Ray(base, to);
            check("ray-now count", (s ? list(s)->count : 0) == body.HitCount(p), base);
            if (s && p) compare("ray-now", list(s)->hits[0], body, p, 0, base);
            // Async ray (0x2c006d0) and WallProbeWorld::ray.
            const coll::HitList& ar = async(service.buildRay(req, base, to, 0));
            uint32_t handle = probe.ray(base, to, filter, 0);
            compareProbe("ray", probe.result(handle), &ar, base);

            // Sphere sweeps (0x2c00950 sync, 0x2c00900 async): HostBody::Sweep / IssueSweep, WallProbeWorld.
            s = service.sweepNow(svc.base(), req, base, to, r);
            p = body.Sweep(base, to, r);
            check("sweep-now count", (s ? list(s)->count : 0) == body.HitCount(p), base);
            if (s && p) compare("sweep-now", list(s)->hits[0], body, p, 0, base);
            compareProbe("sweep-now (wall probe)", probe.sweepNow(base, to, r, filter), list(s), base);
            uint32_t bh = body.IssueSweep(base, to, r);
            p = body.Result(bh);
            const coll::HitList& as = async(service.buildSweep(req, base, to, r));
            check("sweep count", as.count == body.HitCount(p), base);
            if (as.count && p) compare("sweep", as.hits[0], body, p, 0, base);
            handle = probe.sweep(base, to, r, filter);
            compareProbe("sweep (wall probe)", probe.result(handle), &as, base);

            // Capsule casts (0x2c00830 sync, 0x2c007d0 async): HostBody::CapsuleCast / IssueCapsuleCast, WallProbeWorld.
            s = service.capsuleNow(svc.base(), req, base, b, r, move);
            p = body.CapsuleCast(base, b, r, move);
            check("capsule-now count", (s ? list(s)->count : 0) == body.HitCount(p), base);
            if (s && p) compare("capsule-now", list(s)->hits[0], body, p, 0, base);
            bh = body.IssueCapsuleCast(base, b, r, move);
            p = body.Result(bh);
            const coll::HitList& ac = async(service.buildCapsule(req, base, b, r, move));
            check("capsule count", ac.count == body.HitCount(p), base);
            if (ac.count && p) compare("capsule", ac.hits[0], body, p, 0, base);
            handle = probe.capsule(base, b, r, move, filter);
            compareProbe("capsule (wall probe)", probe.result(handle), &ac, base);

            // Overlaps with the standard request's limit 1 (0x2c006c0 sync, 0x2c00680 async) and HostBody::Overlap.
            const float R = uni(0.3f, 2.0f);
            s = service.overlapNow(svc.base(), req, base, R);
            p = body.Overlap(base, R);
            const int n = s ? list(s)->count : 0;
            check("overlap-now count", n == body.HitCount(p), base);
            for (int i = 0; i < n && i < body.HitCount(p); i++) compare("overlap-now", list(s)->hits[i], body, p, i, base);
            const coll::HitList& ao = async(service.buildOverlap(req, base, R));
            check("overlap count", ao.count == n, base);
            for (int i = 0; i < ao.count && i < n; i++)
                check("overlap = overlap-now", std::memcmp(&ao.hits[i], &list(s)->hits[i], sizeof(coll::Hit)) == 0,
                      base);

            // Hit limit 8: WallProbeWorld with the wall corner filter, the service with the same request.
            const coll::HitList& ar8 = async(service.buildRay(req8, base, to, 0));
            handle = probe.ray(base, to, filter8, 0);
            compareProbe("ray, 8 hits", probe.result(handle), &ar8, base);
            const coll::HitList& as8 = async(service.buildSweep(req8, base, to, r));
            handle = probe.sweep(base, to, r, filter8);
            compareProbe("sweep, 8 hits", probe.result(handle), &as8, base);
            const coll::HitList& ac8 = async(service.buildCapsule(req8, base, b, r, move));
            handle = probe.capsule(base, b, r, move, filter8);
            compareProbe("capsule, 8 hits", probe.result(handle), &ac8, base);
            multi += ar8.count > 1 || as8.count > 1 || ac8.count > 1;

            // CollisionWorld's hit limits against all its hits: the kept set is the nearest ones; limit 1 is the
            // single query.
            {
                const msm2host::GVec ga = msm2host::toGta(base), gb = msm2host::toGta(to);
                const tse::Vec3 a3{ga.x, ga.y, ga.z}, b3{gb.x, gb.y, gb.z};
                const tse::Probe pr = tse::losProbe(1 | 2 | 16, 0);
                std::vector<tse::CollisionHit> all, kept;
                cw.segment(a3, b3, pr, 0xffff, all);
                for (uint16_t lim : {1, 8, 64}) {
                    cw.segment(a3, b3, pr, lim, kept);
                    check("CollisionWorld segment keeps the nearest", nearest(all, kept, lim), base);
                }
                tse::CollisionHit one;
                const bool any = cw.segment(a3, b3, pr, one);
                cw.segment(a3, b3, pr, 1, kept);
                check("CollisionWorld segment limit 1 = single",
                      any == !kept.empty() && (!any || std::memcmp(&one, &kept[0], sizeof one) == 0), base);
                const msm2host::GVec gm = msm2host::toGta(move);
                const tse::Vec3 m3{gm.x, gm.y, gm.z};
                cw.capsule(a3, a3, r, m3, pr, 0xffff, all);
                for (uint16_t lim : {1, 8, 64}) {
                    cw.capsule(a3, a3, r, m3, pr, lim, kept);
                    check("CollisionWorld capsule keeps the nearest", nearest(all, kept, lim), base);
                }
            }
            // The surface filter: the masked query's hits are the unmasked query's hits the mask meets.
            {
                std::vector<tse::CollisionHit> scratch;
                std::vector<msm2host::RayHit> masked, every;
                auto key = [](std::vector<msm2host::RayHit> v) {
                    std::vector<std::pair<float, uint16_t>> k;
                    for (const msm2host::RayHit& h : v) k.push_back({h.dist, h.flags});
                    std::sort(k.begin(), k.end());
                    return k;
                };
                tse::hostRays(cw, base, to, 0xffff, req.mask, scratch, masked);
                tse::hostRays(cw, base, to, 0xffff, 0, scratch, every);
                std::erase_if(every, [&](const msm2host::RayHit& h) { return !msm2host::World::meets(h, req.mask); });
                check("masked rays = rays the mask meets", key(masked) == key(every), base);
                tse::hostCapsuleCasts(cw, base, b, r, move, 0xffff, req.mask, scratch, masked);
                tse::hostCapsuleCasts(cw, base, b, r, move, 0xffff, 0, scratch, every);
                std::erase_if(every, [&](const msm2host::RayHit& h) { return !msm2host::World::meets(h, req.mask); });
                check("masked capsules = capsules the mask meets", key(masked) == key(every), base);
            }

            for (const coll::HitList* l : {&ar, &as, &ac, &ao, &ar8, &as8, &ac8})
                service.release(reinterpret_cast<uint64_t>(l) - coll::kCommandResult);
            module.hits.clear();
            module.lists.clear();
        }
    }
    long failed = 0;
    for (auto& [what, t] : tallies) {
        std::printf("%-40s %8ld %8ld differ\n", what.c_str(), t.n, t.bad);
        failed += t.bad;
    }
    std::printf("%ld queries at %d places (%ld rays hit a prop, %ld 8-hit queries kept several): %s (%ld differences)\n",
                queries, places, props, multi, failed ? "FAIL" : "PASS", failed);
    return failed ? 1 : 0;
}

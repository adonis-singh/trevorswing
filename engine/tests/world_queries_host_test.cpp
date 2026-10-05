// The standalone's collision query service (engine/src/msm2/world_queries.cpp) against the Phase 1 host's answers on
// GTA scenes: the same query, the same EngineWorld (the engine collision both hosts map), every hit field compared.
// Places come from downward rays at random points of downtown (as tse_collision_query); around each, rays, sphere
// sweeps, capsule casts and overlaps in random directions, sync and async (issued, submitted, completed through
// the service's slot lists).
// Reference: HostBody (msm2host/mover.h), the hero mover body's adapter, which answers every query kind. Checked
// equal: hit count, fraction, normal, flags and position, except the sync ray's position, which the exe's 0x2befb30
// derives from the fraction (counted separately), and the body of prop hits (Phase 1 gives GTA handles, the
// service no body: counted separately), the overlap's fraction (Phase 1 stores 0; hknp's closest points give the
// distance, which the service keeps; the hero body reads only the position) and overlaps with more contacts than
// the hit limit (Phase 1 keeps all; the collector keeps the nearest). Reported, not checked: WallProbeWorld (msm2host/wallprobe.h), whose capsule
// is three sphere sweeps.
//
//   tse_world_queries_host_test <cache> <ipl_active.txt> <volumes.tsvol> [places]
#include <cmath>
#include <cstdio>
#include <cstring>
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

// Phase 1 divergences the service does not share (see the header): counted and printed, not failed.
bool reported(const std::string& what) {
    return what.rfind("[wallprobe]", 0) == 0 || what.find("prop hits") != std::string::npos ||
           what.find("(sync ray") != std::string::npos || what.find("(Phase 1") != std::string::npos;
}

bool same(float a, float b) { return std::memcmp(&a, &b, 4) == 0; }
bool same(const Vec3& a, const Vec3& b) { return same(a.x, b.x) && same(a.y, b.y) && same(a.z, b.z); }

void check(const std::string& what, bool ok, const Vec3& at) {
    Tally& t = tallies[what];
    ++t.n;
    if (!ok && ++t.bad && !reported(what) && ++shown <= 30)
        std::fprintf(stderr, "%s differs at %.3f,%.3f,%.3f\n", what.c_str(), at.x, at.y, at.z);
}

// One hit of the service against Phase 1's (fraction, normal, flags, position).
void compare(const std::string& kind, const coll::Hit& s, float fraction, const Vec3& normal, uint32_t flags,
             const Vec3& pos, uint32_t entity, const Vec3& at, bool lerpPos) {
    check(kind + " fraction", same(s.fraction, fraction), at);
    check(kind + " normal", same(s.normal, normal), at);
    check(kind + " flags", s.flags == flags, at);
    check(kind + (lerpPos ? " position (sync ray: from + (to - from) * fraction)" : " position"), same(s.pos, pos), at);
    check(kind + " body", s.body == 0, at);
    check(kind + " prop hits (Phase 1 entity id, service no body)", entity == 0, at);
}

struct RayHitView {
    float fraction;
};

const coll::HitList* list(uint64_t r) { return reinterpret_cast<const coll::HitList*>(r); }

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
    const msm2::wallprobe::Filter filter{3, 0, 1, 0};

    coll::Request req{};
    req.exclusion = -1;
    req.maxHits = 1;
    coll::Request many = req;
    many.maxHits = 0x40;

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
    long queries = 0;
    for (int place = 0; place < places; place++) {
        tse::CollisionHit g;
        const float x = uni(-300, 600), y = uni(-1300, -600);
        if (!cw.segment({x, y, 400}, {x, y, -50}, down, g)) continue;
        const Vec3 base = msm2host::toMsm2({g.pos.x + uni(-2, 2), g.pos.y + uni(-2, 2), g.pos.z + uni(0.2f, 2.5f)});
        for (int k = 0; k < 8; k++, queries++) {
            const Vec3 to = base + dir() * uni(0.5f, 25.0f);
            const float r = uni(0.05f, 0.6f);
            const Vec3 b = base + Vec3{0, uni(0.0f, 1.2f), 0}, move = dir() * uni(0.05f, 4.0f);

            // Sync ray (0x2c00720) and HostBody::Ray.
            uint64_t s = service.rayNow(svc.base(), req, base, to);
            uint64_t p = body.Ray(base, to);
            check("ray-now count", (s ? list(s)->count : 0) == body.HitCount(p), base);
            if (s && p) {
                const coll::Hit& h = list(s)->hits[0];
                const float f = body.HitFraction(p, 0);
                const Vec3 lerp{(to.x - base.x) * f + base.x, (to.y - base.y) * f + base.y, (to.z - base.z) * f + base.z};
                check("ray-now position = from + (to - from) * fraction", same(h.pos, lerp), base);
                compare("ray-now", h, f, body.HitNormal(p, 0), body.HitFlags(p, 0), body.HitPos(p, 0),
                        body.HitEntity(p, 0), base, true);
            }
            // Async ray (0x2c006d0) against HostBody::Ray's contact.
            const coll::HitList& ar = async(service.buildRay(req, base, to, 0));
            check("ray count", ar.count == body.HitCount(p), base);
            if (ar.count && p)
                compare("ray", ar.hits[0], body.HitFraction(p, 0), body.HitNormal(p, 0), body.HitFlags(p, 0),
                        body.HitPos(p, 0), body.HitEntity(p, 0), base, false);

            // Sphere sweeps (0x2c00950 sync, 0x2c00900 async) and HostBody::Sweep / IssueSweep.
            s = service.sweepNow(svc.base(), req, base, to, r);
            p = body.Sweep(base, to, r);
            check("sweep-now count", (s ? list(s)->count : 0) == body.HitCount(p), base);
            if (s && p)
                compare("sweep-now", list(s)->hits[0], body.HitFraction(p, 0), body.HitNormal(p, 0),
                        body.HitFlags(p, 0), body.HitPos(p, 0), body.HitEntity(p, 0), base, false);
            uint32_t handle = body.IssueSweep(base, to, r);
            p = body.Result(handle);
            const coll::HitList& as = async(service.buildSweep(req, base, to, r));
            check("sweep count", as.count == body.HitCount(p), base);
            if (as.count && p)
                compare("sweep", as.hits[0], body.HitFraction(p, 0), body.HitNormal(p, 0), body.HitFlags(p, 0),
                        body.HitPos(p, 0), body.HitEntity(p, 0), base, false);

            // Capsule casts (0x2c00830 sync, 0x2c007d0 async) and HostBody::CapsuleCast / IssueCapsuleCast.
            s = service.capsuleNow(svc.base(), req, base, b, r, move);
            p = body.CapsuleCast(base, b, r, move);
            check("capsule-now count", (s ? list(s)->count : 0) == body.HitCount(p), base);
            if (s && p)
                compare("capsule-now", list(s)->hits[0], body.HitFraction(p, 0), body.HitNormal(p, 0),
                        body.HitFlags(p, 0), body.HitPos(p, 0), body.HitEntity(p, 0), base, false);
            handle = body.IssueCapsuleCast(base, b, r, move);
            p = body.Result(handle);
            const coll::HitList& ac = async(service.buildCapsule(req, base, b, r, move));
            check("capsule count", ac.count == body.HitCount(p), base);
            if (ac.count && p)
                compare("capsule", ac.hits[0], body.HitFraction(p, 0), body.HitNormal(p, 0), body.HitFlags(p, 0),
                        body.HitPos(p, 0), body.HitEntity(p, 0), base, false);

            // Overlaps (0x2c006c0 sync, 0x2c00680 async), hit limit 0x40, and HostBody::Overlap (every contact).
            const float R = uni(0.3f, 2.0f);
            s = service.overlapNow(svc.base(), many, base, R);
            p = body.Overlap(base, R);
            const int n = s ? list(s)->count : 0;
            if (body.HitCount(p) > many.maxHits) {
                check("overlap-now over the hit limit (Phase 1 keeps every contact)", false, base);
            } else {
                check("overlap-now count", n == body.HitCount(p), base);
                for (int i = 0; i < n && i < body.HitCount(p); i++) {
                    const coll::Hit& h = list(s)->hits[i];
                    const RayHitView v{body.HitFraction(p, i)};
                    check("overlap-now fraction (Phase 1: 0, service: distance)", same(h.fraction, v.fraction), base);
                    coll::Hit z = h;
                    z.fraction = v.fraction;
                    compare("overlap-now", z, v.fraction, body.HitNormal(p, i), body.HitFlags(p, i),
                            body.HitPos(p, i), body.HitEntity(p, i), base, false);
                }
            }
            const coll::HitList& ao = async(service.buildOverlap(many, base, R));
            check("overlap count", ao.count == n, base);
            for (int i = 0; i < ao.count && i < n; i++)
                check("overlap = overlap-now", std::memcmp(&ao.hits[i], &list(s)->hits[i], sizeof(coll::Hit)) == 0,
                      base);

            // WallProbeWorld (reported): ray, sweep, sweepNow, capsule.
            auto wp = [&](const char* kind, msm2::wallprobe::HitList* l, const coll::HitList* sl) {
                const int c = l ? l->count : 0, cs = sl ? sl->count : 0;
                tallies[std::string("[wallprobe] ") + kind + " count"].n++;
                if (c != cs) tallies[std::string("[wallprobe] ") + kind + " count"].bad++;
                if (!c || !cs) return;
                const auto& w = l->hits[0];
                const coll::Hit& e = sl->hits[0];
                for (auto [f, ok] : {std::pair{"fraction", same(w.t, e.fraction)}, {"normal", same(w.normal, e.normal)},
                                     {"flags", w.flags == e.flags}, {"position", same(w.pos, e.pos)},
                                     {"body", w.entity == e.body}}) {
                    Tally& t = tallies[std::string("[wallprobe] ") + kind + " " + f];
                    ++t.n;
                    t.bad += !ok;
                }
            };
            handle = probe.ray(base, to, filter, 0);
            wp("ray", probe.result(handle), &ar);
            handle = probe.sweep(base, to, r, filter);
            wp("sweep", probe.result(handle), &as);
            wp("sweep-now", probe.sweepNow(base, to, r, filter), list(service.sweepNow(svc.base(), req, base, to, r)));
            handle = probe.capsule(base, b, r, move, filter);
            wp("capsule", probe.result(handle), &ac);
            service.release(reinterpret_cast<uint64_t>(&ar) - coll::kCommandResult);
            service.release(reinterpret_cast<uint64_t>(&as) - coll::kCommandResult);
            service.release(reinterpret_cast<uint64_t>(&ac) - coll::kCommandResult);
            service.release(reinterpret_cast<uint64_t>(&ao) - coll::kCommandResult);
            module.hits.clear();
            module.lists.clear();
        }
    }
    long failed = 0;
    for (auto& [what, t] : tallies) {
        std::printf("%-62s %8ld %8ld differ%s\n", what.c_str(), t.n, t.bad, reported(what) ? "  (reported)" : "");
        if (!reported(what)) failed += t.bad;
    }
    std::printf("%ld queries at %d places: %s (%ld differences against HostBody)\n", queries, places,
                failed ? "FAIL" : "PASS", failed);
    return failed ? 1 : 0;
}

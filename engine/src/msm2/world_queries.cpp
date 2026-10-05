#include "world_queries.h"

#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

#include "coll_answer.h"

namespace tse {

namespace coll = msm2::coll;
using msm2::Vec3;

// An async command as the module sees it: only the result at +0x30 is read (GetResult 0x2beea10, Peek 0x2beea90).
struct Msm2WorldQueries::Command {
    uint8_t head[coll::kCommandResult];
    coll::HitList result;
    std::vector<coll::Hit> hits;  // the GTA answer, computed when the query is built
};

namespace {

[[noreturn]] void stop(const std::string& what) { throw std::logic_error("MSM2 world query: " + what); }

std::string hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(v));
    return b;
}

// The sync bodies' input test: no component with an all-ones exponent (vpand / vpcmpeqd against 0x52f8530).
bool finite(float f) { return (__builtin_bit_cast(uint32_t, f) & 0x7f800000u) != 0x7f800000u; }
bool finite(const Vec3& v) { return finite(v.x) && finite(v.y) && finite(v.z); }

template <class T>
T& in(uint8_t* base, uint64_t offset) {
    return *reinterpret_cast<T*>(base + offset);
}

}  // namespace

// The surfaces a request meets, by InsomniacCollisionFilter 0x2bd83c0 on the filter word 0x2bf69e0 builds:
// - mask (+6 & 0x7ff): any common bit with the surface's flags; 0 skips the test.
// - query layer (+8 & 0xf): the body layers it meets, .rdata 0x5d4e358 [0xfffffdff, 0xfffffdcf, 0xfffffd4f, 0xfffffdfe,
//   0xc, ...]. MSM2's static world is met by layer 1 (every preset's, 0x35a6a80; every recorded static-world hit), so
//   its body layer is none of 4, 5, 9, and layer 0 (excluding only 9) meets it too. Layers 2-4 stop until the static
//   world's body layer is established.
// - exclusion set (+0xc, +0x10 entity layers, +0x10.. ids): GTA's surfaces carry no MSM2 collision id, so they are in
//   no set; a request with +0x14 bit 0 (the set is an include set, filter bit 0x10000) meets none of them. Such a
//   request gets 0x800, a bit no surface's flags have.
static uint16_t mask(const coll::Request& r) {
    if ((r._8 & 0xf) > 1) stop("request query layer " + std::to_string(r._8 & 0xf) + " (only layers 0 and 1 are established)");
    if (r.flags & 1) return 0x800;
    return r.mask & 0x7ff;
}

const std::vector<uint32_t>& Msm2WorldQueries::cut() {
    static const std::vector<uint32_t> rvas = {
        kOverlapNow, kRayNow, kCapsuleNow, kSweepNow, kBuildOverlap, kBuildRay, kBuildCapsule, kBuildSweep,
        kSubmit, kComplete, kRelease, kRayAnyNow, kBodyCastNow, kPairNow, kCrawlNow, kBuildBodyCast, kBuildPair,
        kBuildCrawl, kBatchRays, kBatchSweeps, kBatchLink};
    return rvas;
}

// A GTA vehicle is no MSM2 collidable yet (no body table 0xc0bdbc8 entry): its hit stops.
static void collidable(const std::vector<coll::Hit>& hits) {
    for (const coll::Hit& h : hits)
        if (h.body) stop("a hit on a GTA vehicle: GTA entities are not MSM2 collidables yet");
}

uint64_t Msm2WorldQueries::result(uint64_t service, const std::vector<coll::Hit>& hits) {
    collidable(hits);
    if (hits.empty()) return 0;
    // 0x2bf2570(service, count): a HitList with `count` hits from the service's heap, freed at its next frame.
    const uint64_t list = module_.call(0x2bf2570, service, hits.size());
    if (!list) return 0;
    auto* l = reinterpret_cast<coll::HitList*>(list);
    std::memcpy(l->hits, hits.data(), hits.size() * sizeof(coll::Hit));
    return list;
}

uint64_t Msm2WorldQueries::rayNow(uint64_t service, const coll::Request& r, const Vec3& from, const Vec3& to) {
    if (!finite(from) || !finite(to)) return 0;
    return result(service, msm2host::coll::raysNow(world_, from, to, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::sweepNow(uint64_t service, const coll::Request& r, const Vec3& from, const Vec3& to,
                                    float radius) {
    if (!finite(from) || !finite(to)) return 0;
    return result(service, msm2host::coll::sweeps(world_, from, to, radius, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::capsuleNow(uint64_t service, const coll::Request& r, const Vec3& a, const Vec3& b,
                                      float radius, const Vec3& move) {
    if (!finite(a) || !finite(b) || !finite(move) || !finite(radius)) return 0;
    return result(service, msm2host::coll::capsules(world_, a, b, radius, move, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::crawlNow(uint64_t service, const coll::Request& r, const Vec3& a, const Vec3& b,
                                    float radius, const Vec3& move) {
    if (!finite(a) || !finite(b) || !finite(radius) || !finite(move)) return 0;
    return result(service, msm2host::coll::cylinders(world_, a, b, radius, move, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::overlapNow(uint64_t service, const coll::Request& r, const Vec3& c, float radius) {
    if (!finite(c) || !finite(radius)) return 0;
    return result(service, msm2host::coll::overlap(world_, c, radius, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::command(const coll::Request&, std::vector<coll::Hit> hits) {
    collidable(hits);
    auto* c = new Command{};
    c->hits = std::move(hits);
    return reinterpret_cast<uint64_t>(c);
}

uint64_t Msm2WorldQueries::buildRay(const coll::Request& r, const Vec3& from, const Vec3& to, uint8_t flag) {
    // NRayCastQuery +0xe8; every recorded hero ray passes 0 and its meaning for hknp is not located.
    if (flag) stop("ray command flag " + std::to_string(flag) + " (NRayCastQuery +0xe8) is not located");
    return command(r, msm2host::coll::rays(world_, from, to, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::buildSweep(const coll::Request& r, const Vec3& from, const Vec3& to, float radius) {
    return command(r, msm2host::coll::sweeps(world_, from, to, radius, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::buildCapsule(const coll::Request& r, const Vec3& a, const Vec3& b, float radius,
                                        const Vec3& move) {
    return command(r, msm2host::coll::capsules(world_, a, b, radius, move, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::buildCrawl(const coll::Request& r, const Vec3& a, const Vec3& b, float radius,
                                      const Vec3& move) {
    return command(r, msm2host::coll::cylinders(world_, a, b, radius, move, r.maxHits, mask(r), scratch_));
}

uint64_t Msm2WorldQueries::buildOverlap(const coll::Request& r, const Vec3& c, float radius) {
    return command(r, msm2host::coll::overlap(world_, c, radius, r.maxHits, mask(r), scratch_));
}

// 0x2bf38b0 without the hknp job: under the service lock, when slots are issued, the exclusion table's commit
// 0x2beb080, then every issued slot (last first) moves to the submitted list in state 2. The job wait 0x2bf4780
// finds no job group (none is ever started) and the scratch the job array came from is not taken.
void Msm2WorldQueries::submit(uint64_t service, uint64_t listAddr) {
    uint8_t* svc = reinterpret_cast<uint8_t*>(service);
    auto& list = *reinterpret_cast<coll::SlotList*>(listAddr);
    module_.lock(service + coll::kLock);
    if (list.issuedCount > 0) {
        module_.call(0x2beb080, reinterpret_cast<uint64_t>(module_.at(0xbec6fd8)), 0);
        while (list.issuedCount > 0) {
            const uint16_t slot = list.issued[--list.issuedCount];
            if (list.submittedCount >= 0x1000) stop("submitted list overflow");
            list.submitted[list.submittedCount++] = slot;
            in<coll::Slot>(svc, coll::kSlots + slot * sizeof(coll::Slot)).state = 2;
        }
    }
    module_.unlock(service + coll::kLock);
}

// 0x2bf4820 with the GTA hits in place of hknp's: under the service lock, every submitted slot (last first) moves to
// the completed list in state 3 and its command's result gets its hits (count 0 without).
void Msm2WorldQueries::complete(uint64_t service, uint64_t listAddr) {
    uint8_t* svc = reinterpret_cast<uint8_t*>(service);
    auto& list = *reinterpret_cast<coll::SlotList*>(listAddr);
    module_.lock(service + coll::kLock);
    while (list.submittedCount > 0) {
        const uint16_t slot = list.submitted[--list.submittedCount];
        if (list.completedCount >= 0x1000) stop("completed list overflow");
        list.completed[list.completedCount++] = slot;
        auto& s = in<coll::Slot>(svc, coll::kSlots + slot * sizeof(coll::Slot));
        s.state = 3;
        auto* c = reinterpret_cast<Command*>(s.command);
        if (c->hits.empty()) {
            c->result.count = 0;
        } else {
            c->result.hits = c->hits.data();
            c->result.stored = static_cast<uint16_t>(c->hits.size());
            c->result.count = static_cast<uint16_t>(c->hits.size());
        }
        if (*reinterpret_cast<uint32_t*>(module_.at(coll::kDebugFlags))) stop("debug draw of a command (0xbe27aa4 set)");
    }
    module_.unlock(service + coll::kLock);
}

void Msm2WorldQueries::release(uint64_t command) {
    delete reinterpret_cast<Command*>(command);
}

void Msm2WorldQueries::dispatch(msm2::lifted::Cpu& c, uint32_t rva, uint64_t entryRsp) {
    auto vec = [](uint64_t p) { return *reinterpret_cast<const Vec3*>(p); };
    auto req = [](uint64_t p) -> const coll::Request& { return *reinterpret_cast<const coll::Request*>(p); };
    auto stack = [&](uint32_t off) { return *reinterpret_cast<const uint64_t*>(entryRsp + off); };
    auto stackF = [&](uint32_t off) { return *reinterpret_cast<const float*>(entryRsp + off); };
    auto xmm = [&](int i) { return msm2::lifted::code::lane0(c.x[i]); };
    // Builders get {request*, -1} in rcx.
    auto ctxReq = [&]() -> const coll::Request& { return req(*reinterpret_cast<const uint64_t*>(c.g[1])); };
    uint64_t& rax = c.g[0];
    switch (rva) {
    case kRayNow: rax = rayNow(c.g[1], req(c.g[2]), vec(c.g[8]), vec(c.g[9])); return;
    case kSweepNow: rax = sweepNow(c.g[1], req(c.g[2]), vec(c.g[8]), vec(c.g[9]), stackF(0x28)); return;
    case kCapsuleNow:
        rax = capsuleNow(c.g[1], req(c.g[2]), vec(c.g[8]), vec(c.g[9]), stackF(0x28), vec(stack(0x30)));
        return;
    case kOverlapNow: rax = overlapNow(c.g[1], req(c.g[2]), vec(c.g[8]), xmm(3)); return;
    case kBuildRay: rax = buildRay(ctxReq(), vec(c.g[2]), vec(c.g[8]), uint8_t(c.g[9])); return;
    case kBuildSweep: rax = buildSweep(ctxReq(), vec(c.g[2]), vec(c.g[8]), xmm(3)); return;
    case kBuildCapsule: rax = buildCapsule(ctxReq(), vec(c.g[2]), vec(c.g[8]), xmm(3), vec(stack(0x28))); return;
    case kBuildOverlap: rax = buildOverlap(ctxReq(), vec(c.g[2]), xmm(2)); return;
    case kSubmit: submit(c.g[1], c.g[2]); return;
    case kComplete: complete(c.g[1], c.g[2]); return;
    case kRelease: release(c.g[1]); return;
    case kRayAnyNow: stop("0x2c00730 -> 0x2bf00d0 (a second sync ray) is not located");
    case kBodyCastNow:
    case kBuildBodyCast: stop("cast of an actor's hknp shape (0x2bf04d0 / 0x2bee5b0) needs MSM2 shapes as GTA casts");
    case kPairNow:
    case kBuildPair: stop("0x2c00840 / 0x2c00880 (0x2bee750 / 0x2bf08e0) are not located");
    case kCrawlNow: rax = crawlNow(c.g[1], req(c.g[2]), vec(c.g[8]), vec(c.g[9]), stackF(0x28), vec(stack(0x30))); return;
    case kBuildCrawl: rax = buildCrawl(ctxReq(), vec(c.g[2]), vec(c.g[8]), xmm(3), vec(stack(0x28))); return;
    case kBatchRays:
    case kBatchSweeps:
    case kBatchLink: stop("batched queries with a completion callback (0x2c00740 / 0x2c00960) are not hosted yet");
    }
    stop("not a cut function: " + hex(rva));
}

}  // namespace tse

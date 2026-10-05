// MSM2's collision query service answered from GTA's world (docs/re/world-queries.md). The translated program keeps
// the service's own bookkeeping (handles 0x2bf2700, results 0x2beea10 / 0x2beea90 / 0x2beead0 / 0x2beeac0, the
// accessors 0x2bf1xxx, the frame recycle 0x2bf4010 / 0x2bf3830 / 0x2bf3870, the sync result lists 0x2bf2570); the
// functions that reach hknp are cut (platform hooks, world_queries_program.h) and land here:
// - sync queries return a result the module allocates (0x2bf2570) with the GTA hits in it;
// - async builders return a command (host memory; the module reads only its result at +0x30) holding the GTA hits,
//   published by the completion port at the point where the exe converts hknp's hits;
// - submission and completion keep the exe's slot list bookkeeping without the hknp jobs.
// The answers are msm2host::coll's (Phase 1's semantics over msm2host::World).
#pragma once
#include <cstdint>
#include <vector>

#include "msm2/coll.h"
#include "msm2/lifted.h"
#include "traversal.h"

namespace tse {

class Msm2WorldQueries final {
public:
    // The module the service lives in: its memory and calls of its own functions (the translation in the program,
    // the exe's machine code in the oracle).
    struct Module {
        virtual ~Module() = default;
        virtual uint8_t* at(uint64_t rva) = 0;
        virtual uint64_t call(uint32_t rva, uint64_t rcx, uint64_t rdx) = 0;
        virtual void lock(uint64_t srwLock) = 0;    // AcquireSRWLockExclusive
        virtual void unlock(uint64_t srwLock) = 0;  // ReleaseSRWLockExclusive
    };

    // The cut functions: rva, what it is.
    enum : uint32_t {
        kOverlapNow = 0x2bef5f0, kRayNow = 0x2befb30, kCapsuleNow = 0x2bf0670, kSweepNow = 0x2bf1070,
        kBuildOverlap = 0x2bee430, kBuildRay = 0x2bee4f0, kBuildCapsule = 0x2bee680, kBuildSweep = 0x2bee8f0,
        kSubmit = 0x2bf38b0, kComplete = 0x2bf4820, kRelease = 0x2bee9c0,
        // Cut and stopped until a session reaches them (each names what it needs).
        kRayAnyNow = 0x2bf00d0, kBodyCastNow = 0x2bf04d0, kPairNow = 0x2bf08e0, kCrawlNow = 0x2bf0df0,
        kBuildBodyCast = 0x2bee5b0, kBuildPair = 0x2bee750, kBuildCrawl = 0x2bee810,
        kBatchRays = 0x2bee310, kBatchSweeps = 0x2bee3a0, kBatchLink = 0x2beeb10,
    };
    static const std::vector<uint32_t>& cut();

    Msm2WorldQueries(msm2host::World& world, Module& module) : world_(world), module_(module) {}

    // Sync queries (service, request, ...): the module's HitList (module address) or 0 without hits.
    uint64_t rayNow(uint64_t service, const msm2::coll::Request& r, const msm2::Vec3& from, const msm2::Vec3& to);
    uint64_t sweepNow(uint64_t service, const msm2::coll::Request& r, const msm2::Vec3& from, const msm2::Vec3& to,
                      float radius);
    uint64_t capsuleNow(uint64_t service, const msm2::coll::Request& r, const msm2::Vec3& a, const msm2::Vec3& b,
                        float radius, const msm2::Vec3& move);
    uint64_t overlapNow(uint64_t service, const msm2::coll::Request& r, const msm2::Vec3& c, float radius);
    // The crawl cast 0x2bf0df0: capsuleNow's arguments, an hknpCylinderShape a-b in place of the capsule.
    uint64_t crawlNow(uint64_t service, const msm2::coll::Request& r, const msm2::Vec3& a, const msm2::Vec3& b,
                      float radius, const msm2::Vec3& move);
    // Async builders: the command (its result at +0x30 fills at completion).
    uint64_t buildRay(const msm2::coll::Request& r, const msm2::Vec3& from, const msm2::Vec3& to, uint8_t flag);
    uint64_t buildSweep(const msm2::coll::Request& r, const msm2::Vec3& from, const msm2::Vec3& to, float radius);
    uint64_t buildCapsule(const msm2::coll::Request& r, const msm2::Vec3& a, const msm2::Vec3& b, float radius,
                          const msm2::Vec3& move);
    uint64_t buildOverlap(const msm2::coll::Request& r, const msm2::Vec3& c, float radius);
    uint64_t buildCrawl(const msm2::coll::Request& r, const msm2::Vec3& a, const msm2::Vec3& b, float radius,
                        const msm2::Vec3& move);
    // 0x2bf38b0 / 0x2bf4820 on one slot list, 0x2bee9c0.
    void submit(uint64_t service, uint64_t list);
    void complete(uint64_t service, uint64_t list);
    void release(uint64_t command);

    // A cut function called by the translation: its arguments from the register file (Microsoft x64) and the stack
    // at entryRsp (its return address slot), its result into rax.
    void dispatch(msm2::lifted::Cpu& c, uint32_t rva, uint64_t entryRsp);

private:
    struct Command;
    uint64_t command(const msm2::coll::Request& r, std::vector<msm2::coll::Hit> hits);
    uint64_t result(uint64_t service, const std::vector<msm2::coll::Hit>& hits);

    msm2host::World& world_;
    Module& module_;
    std::vector<msm2host::RayHit> scratch_;
};

}  // namespace tse

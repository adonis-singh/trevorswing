#include "coll_answer.h"
#include "mover.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>

#include "coords.h"
#include "wallprobe.h"

namespace msm2host {

namespace mv = msm2::mover;

void loadHeroMover(const std::string& path, mv::MoverStandard& out) {
    std::ifstream in(path, std::ios::binary);
    char magic[8];
    in.read(magic, 8);
    in.read(reinterpret_cast<char*>(&out), sizeof out);
    if (!in || std::memcmp(magic, "TSMV0001", 8) != 0 || in.peek() != EOF) {
        std::fprintf(stderr, "mover: bad hero mover file %s\n", path.c_str());
        std::abort();
    }
}

namespace {

uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

// The crawl mover settings, the bits of each word in `mask`: capsule heights and radius, 5 rounds with the body offset
// in world space (+0x89), probe radius, second offset and the world-space probe offset, the probe box, +0x100, and
// +0x154 bits 0x10 and 0x1000000 clear (0x2060000 in every frame against the standing 0x3060010).
struct Setting {
    uint32_t offset, crawl, mask;
};
const Setting kCrawlSettings[] = {
    {0x70, bits(0.3f), ~0u},    {0x74, bits(0.775f), ~0u},  {0x78, bits(0.025f), ~0u}, {0x88, 0x105, 0xffff},
    {0xa4, bits(0.0125f), ~0u}, {0xa8, bits(0.3f), ~0u},    {0xb8, 1, 0xff},           {0xc8, bits(0.0125f), ~0u},
    {0xec, bits(0.0125f), ~0u}, {0xf4, bits(-0.775f), ~0u}, {0x100, 1, ~0u},           {0x154, 0, 0x1000010},
};

}  // namespace

// A new result slot.
uint32_t HostBody::put(std::vector<coll::Hit> hits) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    results_[slot] = std::move(hits);
    return slot;
}

uint64_t HostBody::Overlap(const Vec3& p, float radius) {
    world->overlap(p, radius, contacts_);
    const uint32_t slot = put(coll::collect(contacts_, maxHits_, mask_));
    return results_[slot].empty() ? 0 : slot + 1;
}

uint64_t HostBody::CapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) {
    uint32_t slot = IssueCapsuleCast(a, b, radius, move);
    return Result(slot);
}

uint32_t HostBody::IssueCapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) {
    return put(coll::capsules(*world, a, b, radius, move, maxHits_, mask_, contacts_));
}

uint64_t HostBody::Ray(const Vec3& from, const Vec3& to) {
    uint32_t slot = put(coll::raysNow(*world, from, to, maxHits_, mask_, contacts_));
    return Result(slot);
}

uint64_t HostBody::Sweep(const Vec3& from, const Vec3& to, float radius) {
    uint32_t slot = IssueSweep(from, to, radius);
    return Result(slot);
}

uint32_t HostBody::IssueSweep(const Vec3& from, const Vec3& to, float radius) {
    return put(coll::sweeps(*world, from, to, radius, maxHits_, mask_, contacts_));
}

uint64_t HostBody::Result(uint32_t& handle) {
    const uint32_t slot = handle;
    handle = 0xffff;
    return slot < kSlots && !results_[slot].empty() ? slot + 1 : 0;
}

void HostBody::MoveClosestFirst(uint64_t r) {
    std::vector<coll::Hit>& hits = result(r);
    auto best = hits.begin();
    for (auto it = hits.begin(); it != hits.end(); ++it)
        if (it->fraction < best->fraction) best = it;
    std::swap(*hits.begin(), *best);
}

bool HostBody::ActorForward(Vec3* row, float* scale) {
    *row = {actor->r[2].x, actor->r[2].y, actor->r[2].z};
    *scale = 1.0f;
    return true;
}

uint32_t HostMover::cast(const Vec3& from, const Vec3& to, float radius, bool now) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    coll::Hit h{};
    Hit& out = hits_[slot];
    out.any = radius > 0.0f ? coll::sweep(*world, from, to, radius, mask_, h)
                            : now ? coll::rayNow(*world, from, to, mask_, h) : coll::ray(*world, from, to, mask_, h);
    out.pos = h.pos;
    out.normal = h.normal;
    out.flags = h.flags;
    out.entity = coll::entityId(h.body);
    return slot;
}

bool HostMover::Query(uint32_t filter, uint32_t, const Vec3& from, const Vec3& to, float radius, mv::WaterHit& hit) {
    coll::Hit h{};
    const uint16_t mask = coll::presetMask(filter);
    if (!(radius > 0.0f ? coll::sweep(*world, from, to, radius, mask, h) : coll::ray(*world, from, to, mask, h))) return false;
    hit = {h.pos, h.normal, h.flags, h.material};
    return true;
}

uint64_t HostMover::Sweep(const Vec3& from, const Vec3& to, float radius) {
    const uint32_t slot = cast(from, to, radius, true);
    return hits_[slot].any ? slot + 1 : 0;
}

uint64_t HostMover::Ray(const Vec3& from, const Vec3& to) {
    const uint32_t slot = cast(from, to, 0.0f, true);
    return hits_[slot].any ? slot + 1 : 0;
}

uint32_t HostMover::IssueSweep(const Vec3& from, const Vec3& to, float radius) { return cast(from, to, radius, false); }

uint32_t HostMover::IssueRay(const Vec3& from, const Vec3& to) { return cast(from, to, 0.0f, false); }

uint64_t HostMover::Result(uint32_t& handle) {
    const uint32_t slot = handle;
    handle = 0xffff;
    return slot < kSlots && hits_[slot].any ? slot + 1 : 0;
}

// Paths the hero's mover flags (+0x154 0x2060010 / 0x3060010 in every recorded frame) never take: 0x352b550 needs
// ActorFlag false, materials a material component, path and platform lookups flag 0x10000000.
void HostMover::IssueSet(const Vec3&, const Vec3&, const Vec3&, bool) { throw std::logic_error("HostMover::IssueSet not hosted"); }
void HostMover::SetMaterialEntry(int) { throw std::logic_error("HostMover::SetMaterialEntry not hosted"); }
bool HostMover::PathEntity(int16_t, uint8_t*, uint32_t*) { throw std::logic_error("HostMover::PathEntity not hosted"); }
void HostMover::PathRelease() { throw std::logic_error("HostMover::PathRelease not hosted"); }
bool HostMover::Platform(uint32_t) { throw std::logic_error("HostMover::Platform not hosted"); }
bool HostMover::PlatformFind(uint64_t, const Vec3&, const Vec3&, uint8_t*, int16_t*, uint32_t*) { throw std::logic_error("HostMover::PlatformFind not hosted"); }

bool HostMover::RiderTurn(bool any, msm2::Quat* q) {
    const msm2::surface::Rider& r = surfaces->rider();
    const msm2::surface::MovingSurface* s = surfaces->Resolve(r.surface);
    if (!s || !(s->updateRiderGravity || any)) return false;
    *q = msm2::surface::QuatMul(r.orient, r.rotDelta);
    return true;
}

// The crawl's and the perch states' fixed ground (+0x154 flag 4) takes the actor's up; the hero actor is not scaled.
bool HostMover::ActorBody(Vec3* row1, float* scale) {
    *row1 = {actor.r[1].x, actor.r[1].y, actor.r[1].z};
    *scale = 1.0f;
    return true;
}

void HostMover::SetActorRotation(const msm2::Mat3& r) {
    for (int i = 0; i < 3; ++i) actor.r[i] = {r.r[i].x, r.r[i].y, r.r[i].z, actor.r[i].w};
}

void HostMover::liftReset() {
    lifts = mv::InitialLifts();
    mv::SetRadius(lifts, mover->capsule.radius, 0.0f);
    std::memcpy(&lifts.pushSpeed, &mover->capsule.pushSpeed, 4);
}

void HostMover::stateChangeReset() {
    const float rate = liftResetRate >= 0.0f ? liftResetRate : 1.0f;
    mv::MoverStandard& s = *mover;
    mv::SetCapsuleLift(lifts, s, {0, 0, 0}, lifts.capsuleWorld, rate, lifts.capsuleB1, lifts.capsuleCeiling);
    mv::SetLift(lifts.probe, s.offset, s.worldOffset, {0, 0, 0}, lifts.probe.world, rate, lifts.probe.b1);
    mv::SetLift(lifts.lift3, s.offsetBC, s.worldBC, {0, 0, 0}, lifts.lift3.world, rate, lifts.lift3.b1);
    mv::SetLift(lifts.lift4, s.offsetE0, s.worldE0, {0, 0, 0}, lifts.lift4.world, rate, lifts.lift4.b1);
    liftResetRate = -1.0f;
}

// The ceiling clamp reads the actor's scales; the hero entity's scale is 1 (SetActorRotation).
void HostMover::liftUpdate(float dt) {
    const mv::LiftActor a{actor, {1.0f, 1.0f, 1.0f}};
    mv::UpdateLifts(lifts, *mover, &a, dt);
}

void HostMover::place(const Vec3& pos) {
    mv::MoverStandard& m = *mover;
    m.position = m.queued = m.smoothTarget = pos;
    m.active = 0;
    body.world = world;
    body.mover = mover;
    body.actor = &actor;
    seat(pos);
}

void HostMover::seat(const Vec3& pos) {
    mv::MoverStandard& m = *mover;
    m.target = pos;
    mv::BodyProc& p = crawling ? body.crawl : body.proc;
    p = mv::BodyProc{};
    p.offset = m.capsule.offset;
    p.worldOffset = m.capsule.worldOffset;
    mv::BodyTargetEnds(p, body);
    mv::BodySave(p, body);
}

void HostMover::crawlStart(CrawlCorners& corners) {
    static_assert(std::size(kCrawlSettings) <= sizeof standing_ / sizeof standing_[0]);
    uint8_t* m = reinterpret_cast<uint8_t*>(mover);
    for (size_t i = 0; i < std::size(kCrawlSettings); ++i) {
        const Setting& s = kCrawlSettings[i];
        uint32_t w;
        std::memcpy(&w, m + s.offset, 4);
        standing_[i] = w;
        w = (w & ~s.mask) | (s.crawl & s.mask);
        std::memcpy(m + s.offset, &w, 4);
    }
    // 0x10bb120 creates the crawl body: its vf0 0x1530980 runs the standard vf0 first.
    mv::BodyCrawl& b = body.crawl;
    b = {};
    mv::BodyInit(b, body);
    // vf0 0x1530980 with the hero config record 0x107c610(_, 6): r8 = 0.3 (wall-probe.md); r12 only reaches shapes 0, 3
    // and 4, which need 0x14541f0(actor) or the script setters of +0x170 bit 2.
    const float r8 = 0.3f, nan = std::numeric_limits<float>::quiet_NaN();
    const float shapes[5][4] = {{r8, nan, 0.75f, 0}, {r8, 0.8f, 0.75f, 0}, {r8, 1.8f, 0.75f, 0},
                                {r8, nan, 0.75f, 0}, {r8, nan, 0.75f, 0}};
    std::memcpy(b.shapes, shapes, sizeof shapes);
    const float from[4] = {r8, r8 + 0.2f, 0.1f, 0};
    std::memcpy(b.from, from, sizeof from);
    std::memcpy(b.blend, from, sizeof from);
    b.timer = 0.5f;
    b.crawlFlags = 1;
    b.crawlHandle[0] = b.crawlHandle[1] = 0xffff;
    body.corners = &corners;
    msm2::wallcrawl::SurfaceReset(surface);
    rays_.hits.clear();
    rays_.any.clear();
    crawling = true;
}

void HostMover::crawlEnd() {
    uint8_t* m = reinterpret_cast<uint8_t*>(mover);
    for (size_t i = 0; i < std::size(kCrawlSettings); ++i) {
        const Setting& s = kCrawlSettings[i];
        uint32_t w;
        std::memcpy(&w, m + s.offset, 4);
        w = (w & ~s.mask) | (standing_[i] & s.mask);
        std::memcpy(m + s.offset, &w, 4);
    }
    // 0x10baf90 creates a new standard body.
    mv::BodyInit(body.proc, body);
    crawling = false;
}

uint32_t HostMover::SurfaceRays::Ray(const Vec3& from, const Vec3& to) {
    coll::Hit h{};
    const bool hit = coll::ray(*m.world, from, to, coll::presetMask(16), h);
    hits.push_back({h.pos, h.normal, h.flags});
    any.push_back(hit);
    return uint32_t(hits.size());
}

const msm2::wallcrawl::RayHit* HostMover::SurfaceRays::Result(uint32_t handle) {
    return handle && handle <= hits.size() && any[handle - 1] ? &hits[handle - 1] : nullptr;
}

void HostMover::step(float dt) {
    queue(dt);
    if (posed)
        seat(ActorPosition());
    else
        collide();
    job();
}

void HostMover::queue(float dt) {
    mv::MoverStandard& m = *mover;
    dt_ = dt;
    ++frame_;
    if (!m.active) {
        m.queued = ActorPosition();
        m.active = 1;
    }
    mv::Submit(m, *this);
    mv::RiderMotion(m, *this);
    mv::ClearRecords(m);
}

void HostMover::collide() {
    body.dt = dt_;
    if (crawling) {
        mv::BodyBegin(body.crawl, true, body);
        mv::BodyCollect(body.crawl, dt_, body);
    } else {
        mv::BodyBegin(body.proc, true, body);
        mv::BodyCollect(body.proc, dt_, body);
    }
}

void HostMover::job() {
    mv::MoverStandard& m = *mover;
    mv::GroundAim(proc, *this);
    mv::GroundCollect(proc, *this);
    if (crawling) {
        // vf13 0x152d750 issues the surface probes after the standard ones, from the probe base; vf11 0x152d770
        // collects the ones issued a frame earlier after the standard collect.
        msm2::wallcrawl::SurfaceCollect(surface, rays_);
        rays_.hits.clear();
        rays_.any.clear();
        msm2::wallcrawl::SurfaceIssue(surface, proc.base, rays_);
    }
    // The water processor's vf13 issues after the ground's in the collect batch; its vf11 reads them in the job.
    mv::WaterUpdate(water, *this);
    mv::WaterProcess(water, *this);
    m.flags &= ~0x80u;
    m.moveQueued = m.active;
    m.active = 0;
    const Vec3 base = {m.groundOffset.x + m.groundLift.x + m.queued.x,
                       m.groundOffset.y + m.groundLift.y + m.queued.y,
                       m.groundOffset.z + m.groundLift.z + m.queued.z};
    m.targetDelta = {m.target.x - base.x, m.target.y - base.y, m.target.z - base.z};
    mv::GroundState(m, *this);
    const Vec3 placed = mv::Placement(m);
    actor.r[3] = {placed.x, placed.y, placed.z, 1.0f};
    mv::Orient(m, *this);
    mv::EndMove(m);
    mv::Publish(m, *this);
    m.flags2 &= ~3u;
    m.f745 = 0;
    m.position = ActorPosition();
    std::memcpy(m.saved, &m.contactValue, sizeof m.saved);
}

}  // namespace msm2host

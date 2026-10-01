#include "wallprobe.h"

#include <cmath>
#include <cstring>

namespace msm2host {

namespace wp = msm2::wallprobe;

namespace {

// Hero config [[[cache+0x80]+0x48]+0x6c0] +0xa0..+0xcc as recorded (identical in every recorded frame); the
// probe reads +0xb0 heightBase, +0xb4 height, +0xb8/+0xbc reach, +0xc0 reach angle.
struct HeroConfig {
    uint8_t bytes[0x100] = {};
    HeroConfig() {
        const float v[12] = {30.0f, 70.0f, 0.25f, 0.66f, 0.5f, 0.55f, 2.25f, 4.25f, 20.0f, 0.7f, 4.4f, 0.2f};
        std::memcpy(bytes + 0xa0, v, sizeof v);
    }
};
const HeroConfig kHeroConfig;

float length(const Vec3& a, const Vec3& b) {
    const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
    return std::sqrt(x * x + y * y + z * z);
}

}  // namespace

const uint8_t* WallProbeWorld::heroConfig() { return kHeroConfig.bytes; }

void WallProbeWorld::cast(Test& t, const Vec3& from, const Vec3& to, float r) {
    RayHit h{};
    t.hit = r > 0.0f ? world->sweep(from, to, r, h) : world->ray(from, to, h);
    t.h = {};
    if (!t.hit) return;
    const float len = length(from, to);
    t.h.t = len > 0.0f ? h.dist / len : 0.0f;
    t.h.flags = h.vehicleBox ? kVehicleHitFlags : kMapHitFlags;
    t.h.entity = h.entity ? (1u << 24 | (uint32_t(h.entity) & 0xffffff)) : 0;
    t.h.normal = h.normal;
    t.h.pos = h.pos;
    t.l = {&t.h, 0, 1};
}

uint32_t WallProbeWorld::store(const Test& t) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    gen_[slot] = static_cast<uint16_t>(gen_[slot] == 0xffff ? 1 : gen_[slot] + 1);
    test_[slot] = t;
    test_[slot].l.hits = &test_[slot].h;
    return uint32_t{gen_[slot]} << 16 | slot;
}

uint32_t WallProbeWorld::ray(const Vec3& from, const Vec3& to, const wp::Filter&, uint8_t) {
    Test t;
    cast(t, from, to, 0.0f);
    return store(t);
}

uint32_t WallProbeWorld::sweep(const Vec3& from, const Vec3& to, float r, const wp::Filter&) {
    Test t;
    cast(t, from, to, r);
    return store(t);
}

uint32_t WallProbeWorld::capsule(const Vec3& a, const Vec3& b, float r, const Vec3& move, const wp::Filter&) {
    const Vec3 starts[3] = {a, {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f}, b};
    Test best{};
    for (const Vec3& s : starts) {
        Test t;
        cast(t, s, {s.x + move.x, s.y + move.y, s.z + move.z}, r);
        if (t.hit && (!best.hit || t.h.t < best.h.t)) best = t;
    }
    return store(best);
}

bool WallProbeWorld::live(uint32_t h) {
    const uint32_t slot = h & 0xffff;
    return slot < kSlots && (h >> 16) != 0 && gen_[slot] == h >> 16;
}

wp::HitList* WallProbeWorld::result(uint32_t& h) {
    const uint32_t handle = h;
    h = wp::kNoProbe;
    if (!live(handle) || !test_[handle & 0xffff].hit) return nullptr;
    return &test_[handle & 0xffff].l;
}

wp::HitList* WallProbeWorld::sweepNow(const Vec3& from, const Vec3& to, float r, const wp::Filter&) {
    Test& t = now_[nextNow_];
    nextNow_ = (nextNow_ + 1) % kNow;
    cast(t, from, to, r);
    t.l.hits = &t.h;
    return t.hit ? &t.l : nullptr;
}

HostWallProbe::HostWallProbe() : p_(std::make_unique<wp::WallContourProbe>()) { reset(); }

void HostWallProbe::reset() {
    *p_ = {};
    wp::activate(*p_);
}

void HostWallProbe::frame(const wp::WallBasis& b, float dt, WallProbeWorld& w) { wp::frame(*p_, w, b, dt); }

void HostWallProbe::setWall(const Vec3& normal, const Vec3& offset, bool timed) {
    wp::set_wall_normal(*p_, normal, offset, timed);
}

void HostWallProbe::collect(WallProbeWorld& w) { wp::collect_all(*p_, w); }

bool HostWallProbe::ledgePoint(WallProbeWorld& w, Vec3* out) { return wp::ledge_point(*p_, w, *out); }

HostWallHunter::HostWallHunter() : h_(std::make_unique<wp::WallHunter>()) { reset(); }

void HostWallHunter::reset() {
    *h_ = {};
    wp::init_hunter(*h_);
    wp::activate_hunter(*h_);
}

void HostWallHunter::frame(const wp::HunterInput& in, const wp::HunterPose& pose, WallProbeWorld& w) {
    wp::collect_frame(*h_, w, in);
    wp::issue_frame(*h_, w, pose);
}

bool HostWallHunter::attach(const Vec3& dir, const Vec3& vel, float range, bool force, wp::AttachHit* out,
                            WallProbeWorld& w) {
    return wp::attach_test(*h_, w, *out, dir, vel, range, force);
}

bool HostWallHunter::crawlAttach(const Vec3& origin, const Vec3& dir, float range, Vec3* point, uint32_t* entity,
                                 WallProbeWorld& w) {
    return wp::crawl_attach_test(*h_, w, *point, *entity, origin, dir, range);
}

bool HostWallHunter::validCrawlPoint(const Vec3& pos, const Vec3& off, WallProbeWorld& w) {
    return wp::validate_crawl_point(*h_, w, pos, off);
}

}  // namespace msm2host

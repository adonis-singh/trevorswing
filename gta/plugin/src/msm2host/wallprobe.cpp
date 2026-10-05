#include "coll_answer.h"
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

}  // namespace

const uint8_t* WallProbeWorld::heroConfig() { return kHeroConfig.bytes; }

// The hits as the service records them (msm2::wallprobe::Hit is its 0x40-byte record).
void WallProbeWorld::put(Test& t, const std::vector<coll::Hit>& hits) {
    static_assert(sizeof(wp::Hit) == sizeof(coll::Hit));
    t.hit = !hits.empty();
    t.h.resize(hits.size());
    std::memcpy(t.h.data(), hits.data(), hits.size() * sizeof(coll::Hit));
    t.l = {t.h.data(), uint16_t(hits.size()), uint16_t(hits.size())};
}

// The request's mask (+6): the preset's, with a nonzero addMask ORed in (0xffff taken as 0).
static uint16_t mask(const wp::Filter& f) {
    const uint16_t m = coll::presetMask(f.preset);
    return f.addMask ? uint16_t((m == 0xffff ? 0 : m) | f.addMask) : m;
}

void WallProbeWorld::cast(Test& t, const Vec3& from, const Vec3& to, float r, const wp::Filter& f) {
    put(t, r > 0.0f ? coll::sweeps(*world, from, to, r, f.maxHits, mask(f), scratch_)
                    : coll::rays(*world, from, to, f.maxHits, mask(f), scratch_));
}

uint32_t WallProbeWorld::store(const Test& t) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    gen_[slot] = static_cast<uint16_t>(gen_[slot] == 0xffff ? 1 : gen_[slot] + 1);
    test_[slot] = t;
    test_[slot].l.hits = test_[slot].h.data();
    return uint32_t{gen_[slot]} << 16 | slot;
}

uint32_t WallProbeWorld::ray(const Vec3& from, const Vec3& to, const wp::Filter& f, uint8_t) {
    Test t;
    cast(t, from, to, 0.0f, f);
    return store(t);
}

uint32_t WallProbeWorld::sweep(const Vec3& from, const Vec3& to, float r, const wp::Filter& f) {
    Test t;
    cast(t, from, to, r, f);
    return store(t);
}

uint32_t WallProbeWorld::capsule(const Vec3& a, const Vec3& b, float r, const Vec3& move, const wp::Filter& f) {
    Test t;
    put(t, coll::capsules(*world, a, b, r, move, f.maxHits, mask(f), scratch_));
    return store(t);
}

uint32_t WallProbeWorld::createShape(const Vec3& scale) {
    hasShape_ = true;
    shapeScale_ = scale;
    return kShape;
}

uint32_t WallProbeWorld::shapeCast(uint32_t shape, const Mat4& xf, const wp::Filter& f) {
    if (shape != kShape || !hasShape_) throw std::logic_error("WallProbeWorld: shape cast without the clearance shape");
    const Vec3 x = {xf.r[0].x, xf.r[0].y, xf.r[0].z}, y = {xf.r[1].x, xf.r[1].y, xf.r[1].z},
               z = {xf.r[2].x, xf.r[2].y, xf.r[2].z}, p = {xf.r[3].x, xf.r[3].y, xf.r[3].z};
    const float r = shapeScale_.x, h = shapeScale_.y;
    const auto at = [&](float a, float b, float c) {
        return Vec3{p.x + x.x * a + y.x * b + z.x * c, p.y + x.y * a + y.y * b + z.y * c,
                    p.z + x.z * a + y.z * b + z.z * c};
    };
    const Vec3 lines[7][2] = {{at(0, 0, 0), at(0, h, 0)},          {at(r, 0, 0), at(r, h, 0)},
                              {at(-r, 0, 0), at(-r, h, 0)},        {at(0, 0, r), at(0, h, r)},
                              {at(0, 0, -r), at(0, h, -r)},        {at(-r, h * 0.5f, 0), at(r, h * 0.5f, 0)},
                              {at(0, h * 0.5f, -r), at(0, h * 0.5f, r)}};
    Test t{};
    for (const auto& l : lines) {
        cast(t, l[0], l[1], 0.0f, {f.preset, f.addMask, 1, f.exclude});
        if (t.hit) break;
    }
    return store(t);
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

wp::HitList* WallProbeWorld::sweepNow(const Vec3& from, const Vec3& to, float r, const wp::Filter& f) {
    Test& t = now_[nextNow_];
    nextNow_ = (nextNow_ + 1) % kNow;
    cast(t, from, to, r, f);
    return t.hit ? &t.l : nullptr;
}

HostWallProbe::HostWallProbe() : p_(std::make_unique<wp::WallContourProbe>()) { reset(); }

void HostWallProbe::reset() {
    *p_ = {};
    wp::activate(*p_);
}

void HostWallProbe::macroEnter() { wp::macro_enter(*p_); }

void HostWallProbe::frame(const wp::WallBasis& b, float dt, WallProbeWorld& w) { wp::frame(*p_, w, b, dt); }

void HostWallProbe::contours(WallProbeWorld& w, wp::ContourWorld& c) { wp::issue_contours(*p_, w, c); }

void HostWallProbe::setWall(const Vec3& normal, const Vec3& offset, bool timed) {
    wp::set_wall_normal(*p_, normal, offset, timed);
}

void HostWallProbe::collect(WallProbeWorld& w) { wp::collect_all(*p_, w); }

bool HostWallProbe::ledgePoint(WallProbeWorld& w, Vec3* out) { return wp::ledge_point(*p_, w, *out); }
bool HostWallProbe::leapTarget(WallProbeWorld& w, Vec3* point, Vec3* normal, uint32_t* entity) {
    return wp::leap_target(*p_, w, *point, *normal, *entity);
}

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

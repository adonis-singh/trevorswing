#include "predict.h"

#include <cmath>
#include <cstring>

namespace msm2host {

namespace mp = msm2::predict;

namespace {
// Hit flags (0x2bf1880) for map geometry: dev/landing-1 records only 0x43f and 0x6bf. The up rays ignore hits with
// flags 0 or bit 0x100.
constexpr uint32_t kHitFlags = 0x43f;
}  // namespace

bool HostPredict::predict(World& world, const uint8_t* mover, const mp::PredictArgs& a) {
    world_ = &world;
    std::memcpy(&clamp_.f380, mover + 0x380, 4);
    std::memcpy(&clamp_.point, mover + 0x394, 12);
    clamp_.f45f = mover[0x45f];
    clamp_.active = mover[0x460];
    return mp::PredictTrajectory(r_, a, *this);
}

bool HostPredict::cast(const Vec3& a, const Vec3& b, float radius, mp::Hit& out) {
    RayHit h;
    if (!(radius > 0.0f ? world_->sweep(a, b, radius, h) : world_->ray(a, b, h))) return false;
    const Vec3 d = b - a;
    out = {h.dist / std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), kHitFlags, h.normal, h.pos, 0};
    return true;
}

uint32_t HostPredict::store(bool hit, const mp::Hit& h) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    gen_[slot] = static_cast<uint16_t>(gen_[slot] == 0xffff ? 1 : gen_[slot] + 1);
    hit_[slot] = hit;
    hits_[slot] = h;
    return uint32_t{gen_[slot]} << 16 | slot;
}

const mp::Hit* HostPredict::Result(uint32_t handle) {
    const uint32_t slot = handle & 0xffff;
    if (slot >= kSlots || gen_[slot] != handle >> 16 || !hit_[slot]) return nullptr;
    return &hits_[slot];
}

const mp::Hit* HostPredict::RayNow(const Vec3& from, const Vec3& to, uint32_t) {
    return cast(from, to, 0.0f, now_) ? &now_ : nullptr;
}

uint32_t HostPredict::Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t) {
    mp::Hit h{};
    const bool hit = cast(from, to, radius, h);
    return store(hit, h);
}

uint32_t HostPredict::Ray(const Vec3& from, const Vec3& to, uint32_t) {
    mp::Hit h{};
    const bool hit = cast(from, to, 0.0f, h);
    return store(hit, h);
}

}  // namespace msm2host

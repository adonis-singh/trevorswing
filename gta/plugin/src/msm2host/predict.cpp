#include "coll_answer.h"
#include "predict.h"

#include <cmath>
#include <cstddef>
#include <cstring>

namespace msm2host {

namespace mp = msm2::predict;

namespace {
// Hits are coll_answer.h's (dev/landing-1 records only 0x43f and 0x6bf as flags). The up rays ignore hits with
// flags 0 or bit 0x100.
static_assert(offsetof(msm2::state::FallProc, timeToLand) == 0x108 + offsetof(mp::TrajectoryResult, timeToLand) &&
              offsetof(msm2::state::FallProc, f3a8) == 0x108 + offsetof(mp::TrajectoryResult, clampTime) &&
              0x108 + sizeof(mp::TrajectoryResult) <= offsetof(msm2::state::FallProc, f3b8));
}  // namespace

bool HostPredict::predict(World& world, const uint8_t* mover, const mp::PredictArgs& a) {
    return predict(world, mover, r_, a);
}

bool HostPredict::predict(World& world, const uint8_t* mover, mp::TrajectoryResult& r, const mp::PredictArgs& a) {
    world_ = &world;
    std::memcpy(&clamp_.f380, mover + 0x380, 4);
    std::memcpy(&clamp_.point, mover + 0x394, 12);
    clamp_.f45f = mover[0x45f];
    clamp_.active = mover[0x460];
    return mp::PredictTrajectory(r, a, *this);
}

void HostPredict::velocity(msm2::state::FallProc& p, const Vec3& disp, double frameDt) {
    const float dt = static_cast<float>(frameDt) * p.dtScale;
    const float k = 1.0f / dt;
    const float vy = k * disp.y;
    p.vy = vy - dt * p.f3b8 * 0.5f;
    p.vel = {k * disp.x, vy, k * disp.z};
}

void HostPredict::air(World& world, const uint8_t* mover, msm2::state::FallProc& p, const Vec3& feet, const Vec3& disp,
                      double frameDt) {
    velocity(p, disp, frameDt);
    const auto& m = *reinterpret_cast<const msm2::state::FallMover*>(mover);
    Vec3 v = p.vel;
    if (m.onGround) {
        const Vec3 n = m.groundNormal;
        const float d = (n.y * v.y + v.x * n.x) + n.z * v.z;
        v = {v.x - d * n.x, v.y - n.y * d, v.z - n.z * d};
    }
    predict(world, mover, {{feet.x, feet.y + 0.05f, feet.z}, v, -p.f3b8, 1e30f, 0.3f, nullptr, 0.0f, 1});
    std::memcpy(reinterpret_cast<uint8_t*>(&p) + 0x108, &r_, sizeof r_);
}

// 0x2c00720 (now), 0x2c006d0 / 0x2c00900 (issued) on the request of preset `profile`. A GTA hit has no entity record
// (key 0).
bool HostPredict::cast(const Vec3& a, const Vec3& b, float radius, bool now, uint32_t profile, mp::Hit& out) {
    coll::Hit h;
    if (!(radius > 0.0f ? coll::sweep(*world_, a, b, radius, coll::presetMask(profile), h)
                        : now ? coll::rayNow(*world_, a, b, coll::presetMask(profile), h) : coll::ray(*world_, a, b, coll::presetMask(profile), h)))
        return false;
    out = {h.fraction, h.flags, h.normal, h.pos, 0};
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

const mp::Hit* HostPredict::RayNow(const Vec3& from, const Vec3& to, uint32_t profile) {
    return cast(from, to, 0.0f, true, profile, now_) ? &now_ : nullptr;
}

uint32_t HostPredict::Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t profile) {
    mp::Hit h{};
    const bool hit = cast(from, to, radius, false, profile, h);
    return store(hit, h);
}

uint32_t HostPredict::Ray(const Vec3& from, const Vec3& to, uint32_t profile) {
    mp::Hit h{};
    const bool hit = cast(from, to, 0.0f, false, profile, h);
    return store(hit, h);
}

}  // namespace msm2host

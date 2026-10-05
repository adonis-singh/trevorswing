#include "coll_answer.h"
#include "dropoff.h"

#include <cstring>

namespace msm2host {

namespace dropoff = msm2::dropoff;

uint32_t DropoffProbes::store(bool hit, const Vec3& pos) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    gen_[slot] = static_cast<uint16_t>(gen_[slot] == 0xffff ? 1 : gen_[slot] + 1);
    hit_[slot] = hit;
    pos_[slot] = pos;
    return uint32_t{gen_[slot]} << 16 | slot;
}

uint32_t DropoffProbes::sweep(const float from[3], const float to[3], float radius) {
    coll::Hit h;
    const bool hit = coll::sweep(*world, {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, radius, coll::presetMask(3), h);
    return store(hit, h.pos);
}

uint32_t DropoffProbes::ray(const float from[3], const float to[3]) {
    coll::Hit h;
    const bool hit = coll::ray(*world, {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, coll::presetMask(3), h);
    return store(hit, h.pos);
}

bool DropoffProbes::ready(uint32_t handle) const {
    const uint32_t slot = handle & 0xffff;
    return slot < kSlots && gen_[slot] == handle >> 16;
}

bool DropoffProbes::hit(uint32_t handle, float pos[3]) const {
    const uint32_t slot = handle & 0xffff;
    if (!ready(handle) || !hit_[slot]) return false;
    pos[0] = pos_[slot].x;
    pos[1] = pos_[slot].y;
    pos[2] = pos_[slot].z;
    return true;
}

namespace {

class FrameHost final : public dropoff::DropoffHost {
public:
    explicit FrameHost(const DropoffFrame& f) : f_(f) {}
    void transform(float out[4][4]) override { std::memcpy(out, &f_.hero, sizeof f_.hero); }
    bool suspended() override { return f_.suspended; }
    bool swinging() override { return f_.swinging; }
    msm2::Vec3 velocity() override { return f_.velocity; }

private:
    const DropoffFrame& f_;
};

}  // namespace

HostDropoff::HostDropoff() { dropoff::init_dropoff(d_); }

void HostDropoff::reset(const Mat4& hero) {
    float m[4][4];
    std::memcpy(m, &hero, sizeof m);
    dropoff::init_dropoff(d_);
    dropoff::activate_dropoff(d_, m);
}

void HostDropoff::issue(const DropoffFrame& in, World& world) {
    FrameHost host(in);
    probes_.world = &world;
    dropoff::issue_probes(d_, host, probes_);
}

void HostDropoff::collect(const Mat4& hero) {
    dropoff::snapshot_starts(d_);
    float m[4][4];
    std::memcpy(m, &hero, sizeof m);
    dropoff::collect_probes(d_, m, probes_);
}

Vec3 HostDropoff::highest(const Vec3& hero, float maxDist, float minDistSq) const {
    return dropoff::highest_point(d_, hero, maxDist, minDistSq);
}

bool HostDropoff::nearest(const Vec3& a, Vec3* out) const { return dropoff::nearest_point(d_, a, out); }

}  // namespace msm2host

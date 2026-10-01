#include "contour.h"

#include <cstring>

#include "ledgeworld.h"
#include "msm2/ledge.h"

namespace msm2host {

namespace lg = msm2::ledge;
namespace L = msm2::launch;
namespace wp = msm2::wallprobe;

constexpr float kPi = 3.14159274f;  // the walkers' maxAngle argument

HostContourWorld::HostContourWorld(tslp::LedgeWorld& ledges, float moverHeight)
    : ledges_(ledges), moverHeight_(moverHeight), snap_(*this) {
    const tslp::View& v = ledges_.view();
    comps_.resize(v.header->path_count);
    for (uint32_t i = 0; i < v.header->path_count; i++) {
        const tslp::Path& p = v.paths[i];
        L::LedgeWalkComp& c = comps_[i];
        std::memset(&c, 0, sizeof c);
        c.Flags = p.flags;
        c.Flags2 = p.flags2 | 0x80;
        c.Kind = p.perch_type;
    }
}

const lg::Entry* HostContourWorld::list(int l, int* n) {
    *n = hunter_->count[l];
    return hunter_->lists[l];
}

const lg::CurveXform* HostContourWorld::xform(uint64_t entity) { return &ledges_.xform(uint32_t(entity - 1)); }

const uint8_t* HostContourWorld::ledgePath(uint64_t entity) {
    return reinterpret_cast<const uint8_t*>(&comps_[entity - 1]);
}

void HostContourWorld::assign(lg::Entry& dst, const lg::Entry& src) { lg::AssignRef(dst, src, ledges_); }

void HostContourWorld::refresh(lg::Entry& e) { lg::UpdateRef(e, ledges_); }

void HostContourWorld::from_hit(lg::Entry& e, const wp::LedgeHit& h) {
    lg::SetRef(e, h.entity, h.t, h.flag, nullptr, ledges_);
    reinterpret_cast<uint8_t*>(&e)[0] = 0;
}

bool HostContourWorld::walk(lg::Entry& e, int dir, float dist, float* walked) {
    return L::AvailableLength(e, dir, 1, dist, true, walked, nullptr, kPi, nullptr, false, snap_);
}

void HostContourWorld::walk_on(lg::Entry& e, float dist) { L::MoveRef(e, 1, dist, true, nullptr, kPi, snap_); }

HostContourWorld::Snap::Snap(HostContourWorld& c) : m(c) { walk = &c.walk_; }

const lg::CurveXform* HostContourWorld::Snap::resolve(uint64_t h, msm2::Vec3* jointOffset) {
    return m.ledges_.resolve(h, jointOffset);
}

L::LedgeWalkComp* HostContourWorld::Snap::Component(uint64_t h) { return m.valid(h) ? &m.comps_[h - 1] : nullptr; }

int HostContourWorld::Snap::Candidates(const lg::Sphere& s, const lg::CurveXform** out, int cap) {
    return m.ledges_.query(s, 4, out, cap);
}

}  // namespace msm2host

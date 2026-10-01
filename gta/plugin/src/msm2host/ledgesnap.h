// The LedgeRef walkers' world (msm2::launch::SnapWorld, launch_snap.h) over LS LedgePaths (tslp::LedgeWorld):
// entity = handle = path index + 1, no joint offset or platform, the LedgePath component fields the walkers read
// (+0x48 visit, +0x78 flags, +0x86 flags2 with the loader's 0x80, +0x87 perch type) and the walk counter .data
// 0xb215cd4. MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

#include "ledgeworld.h"
#include "msm2/launch_snap.h"

namespace msm2host {

class LedgeSnapWorld final : public msm2::launch::SnapWorld {
public:
    explicit LedgeSnapWorld(tslp::LedgeWorld& ledges) : ledges_(ledges) {
        const tslp::View& v = ledges_.view();
        comps_.resize(v.header->path_count);
        for (uint32_t i = 0; i < v.header->path_count; i++) {
            const tslp::Path& p = v.paths[i];
            msm2::launch::LedgeWalkComp& c = comps_[i];
            std::memset(&c, 0, sizeof c);
            c.Flags = p.flags;
            c.Flags2 = p.flags2 | 0x80;
            c.Kind = p.perch_type;
        }
        walk = &walk_;
    }

    tslp::LedgeWorld& ledges() const { return ledges_; }
    bool valid(uint64_t h) const { return h != 0 && h <= comps_.size(); }

    const msm2::ledge::CurveXform* resolve(uint64_t h, msm2::Vec3* jointOffset) override {
        return ledges_.resolve(h, jointOffset);
    }
    msm2::launch::LedgeWalkComp* Component(uint64_t h) override { return valid(h) ? &comps_[h - 1] : nullptr; }
    int Candidates(const msm2::ledge::Sphere& s, const msm2::ledge::CurveXform** out, int cap) override {
        return ledges_.query(s, 4, out, cap);
    }
    uint64_t Entity(const msm2::ledge::CurveXform& x) override { return x.entity; }

private:
    tslp::LedgeWorld& ledges_;
    std::vector<msm2::launch::LedgeWalkComp> comps_;
    int32_t walk_ = 0;
};

}  // namespace msm2host

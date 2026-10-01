// LedgePath runtime objects for a host, built from the MSM2 LedgePaths body embedded in a .tslp file: one
// msm2::ledge::CurveObject per path (the loader's curve init, port/ledge/build.cpp), the candidate query that
// stands in for the LedgePathHunter's spatial query, and the entity lookup its filler uses
// (docs/re/ledgepaths.md). Entity handles are path index + 1; list entries carry the same value as `handle`,
// so a consumer finds the path's component values in tslp::View::paths[handle - 1]. Needs msm2port.
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "msm2/ledge.h"
#include "tslp.h"

namespace tslp {

class LedgeWorld final : public msm2::ledge::CandidateQuery, public msm2::ledge::EntityLookup {
public:
    // `file`: a whole .tslp file. The objects copy what they need; the file may be freed afterwards.
    explicit LedgeWorld(const void* file) : view_(file) {
        const Header& h = *view_.header;
        const uint8_t* e = static_cast<const uint8_t*>(file) + h.dat1_offset + 0x50;
        objs_.reserve(h.path_count);
        for (uint32_t i = 0; i < h.path_count; ++i) {
            const uint8_t* S = e + 0x60;
            uint32_t size, flags;
            std::memcpy(&size, S + 0x7c, 4);
            std::memcpy(&flags, e + 0x50, 4);
            auto o = std::make_unique<msm2::ledge::CurveObject>();
            o->x.f5c = 0x04000000;
            o->x.entity = i + 1;
            msm2::ledge::InitFromBaked(*o, S, 0.0f);
            const msm2::ledge::CurveXform& x = o->x;
            const msm2::Mat4& m = x.m;
            float sc = x.scale.x > x.scale.y ? x.scale.x : x.scale.y;
            sc = sc > x.scale.z ? sc : x.scale.z;
            bounds_.push_back({{m.r[0].x * x.center.x + m.r[1].x * x.center.y + m.r[2].x * x.center.z + m.r[3].x,
                                m.r[0].y * x.center.x + m.r[1].y * x.center.y + m.r[2].y * x.center.z + m.r[3].y,
                                m.r[0].z * x.center.x + m.r[1].z * x.center.y + m.r[2].z * x.center.z + m.r[3].z},
                               sc * x.radius});
            objs_.push_back(std::move(o));
            e = S + (size & 0x7fffffff) + ((flags >> 25) & 1 ? 0x78 : 0) + ((flags >> 24) & 1 ? 4 : 0);
        }
    }

    const View& view() const { return view_; }
    const msm2::ledge::CurveXform& xform(uint32_t index) const { return objs_[index]->x; }

    // Paths whose world bounding sphere (the filler's bounds precheck centre and radius) touches the sphere, in
    // path order.
    int query(const msm2::ledge::Sphere& s, uint8_t type, const msm2::ledge::CurveXform** out, int cap) override {
        int n = 0;
        if (type != 4) return 0;
        for (size_t i = 0; i < bounds_.size() && n < cap; ++i) {
            const Bound& b = bounds_[i];
            const float dx = b.c[0] - s.center.x, dy = b.c[1] - s.center.y, dz = b.c[2] - s.center.z;
            const float reach = s.radius + b.r;
            if (dx * dx + dy * dy + dz * dz <= reach * reach) out[n++] = &objs_[i]->x;
        }
        return n;
    }

    bool find(uint32_t entityHandle, msm2::ledge::CandidateEntity* out) override {
        if (entityHandle == 0 || entityHandle > objs_.size()) return false;
        out->xform = &objs_[entityHandle - 1]->x;
        out->ledgePath = true;
        out->handle = entityHandle;
        return true;
    }

private:
    struct Bound {
        float c[3], r;
    };
    View view_;
    std::vector<std::unique_ptr<msm2::ledge::CurveObject>> objs_;
    std::vector<Bound> bounds_;
};

}  // namespace tslp

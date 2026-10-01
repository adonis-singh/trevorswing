// Engine side of the wall probe's ledge contour searches (msm2::wallprobe::issue_contours, port/wallprobe/contour.cpp)
// on the host: LS LedgePaths (tslp::LedgeWorld) as the ledge entities (entity = handle = path index + 1), the
// LedgePathHunter lists of the hero's hunter, LedgeRef refresh / assignment through the port (msm2::ledge) and the
// LedgeRef walkers 0xfa9000 / 0xfa90f0 / 0xfa54e0 through the port (msm2::launch, launch_snap.h). LS paths have
// no LedgeTargetingGuide and no platform (LedgePath +0x1c is 0).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <vector>

#include "msm2/launch_snap.h"
#include "msm2/wallprobe_contour.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class HostContourWorld final : public msm2::wallprobe::ContourWorld {
public:
    // moverHeight: MoverStandard +0x70 (0.86 in the wall run snapshot).
    HostContourWorld(tslp::LedgeWorld& ledges, float moverHeight);
    // The hero's LedgePathHunter (one buffer of lists), read at each issue; null: the hero has none.
    void setHunter(const msm2::ledge::Hunter* h) { hunter_ = h; }

    const msm2::ledge::Entry* list(int list, int* n) override;
    bool hasHunter() override { return hunter_ != nullptr; }
    uint64_t resolve(uint64_t handle) override { return valid(handle) ? handle : 0; }
    const msm2::ledge::CurveXform* xform(uint64_t entity) override;
    const uint8_t* ledgePath(uint64_t entity) override;
    bool guide(uint64_t) override { return false; }
    void assign(msm2::ledge::Entry& dst, const msm2::ledge::Entry& src) override;
    void refresh(msm2::ledge::Entry& e) override;
    void from_hit(msm2::ledge::Entry& e, const msm2::wallprobe::LedgeHit& h) override;
    bool walk(msm2::ledge::Entry& e, int dir, float dist, float* walked) override;
    void walk_on(msm2::ledge::Entry& e, float dist) override;
    uint32_t entity_id(uint64_t handle) override { return valid(handle) ? uint32_t(handle) : 0; }
    float mover_height() override { return moverHeight_; }
    float wall_top_dy() override { return 8.0f; }  // the global at 0x99c1904 (its image value)

private:
    struct Snap final : msm2::launch::SnapWorld {
        HostContourWorld& m;
        explicit Snap(HostContourWorld& c);
        const msm2::ledge::CurveXform* resolve(uint64_t h, msm2::Vec3* jointOffset) override;
        msm2::launch::LedgeWalkComp* Component(uint64_t h) override;
        int Candidates(const msm2::ledge::Sphere& s, const msm2::ledge::CurveXform** out, int cap) override;
        uint64_t Entity(const msm2::ledge::CurveXform& x) override { return x.entity; }
    };
    bool valid(uint64_t handle) const { return handle != 0 && handle <= comps_.size(); }

    tslp::LedgeWorld& ledges_;
    float moverHeight_;
    const msm2::ledge::Hunter* hunter_ = nullptr;
    std::vector<msm2::launch::LedgeWalkComp> comps_;  // per path: the LedgePath fields the query and walkers read
    int32_t walk_ = 0;                                // .data 0xb215cd4
    Snap snap_;
};

}  // namespace msm2host

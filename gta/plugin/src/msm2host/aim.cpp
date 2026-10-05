#include "aim.h"

#include <cstring>
#include <utility>

#include "aimmanager.h"
#include "ported.h"
#include "tminput.h"

namespace msm2host {

namespace {

using msm2::FloatFromBits;
using msm2::Mat4;
using msm2::Vec3;

// Joints by the hash 0xf699f0 asks for: head (0xd3491188 first, which neither hero's skeleton has) and aimTarget.
constexpr uint32_t kHead = 0x37519912, kAimTarget = 0x78d9813a;

struct AimW final : msm2::anim::AimWorld {
    const AimIn& in;
    const SwingAnim& anim;
    const HostAimManager& manager;
    const std::function<uint32_t()>& macro;
    AimW(const AimIn& i, const SwingAnim& a, const HostAimManager& m, const std::function<uint32_t()>& mc)
        : in(i), anim(a), manager(m), macro(mc) {}
    float Dt() override { return in.dt; }
    float FrameTime() override { return in.dt; }
    Mat4 ActorTransform() override { return in.hero; }
    Mat4 Camera() override { return in.camera; }
    bool HeadPoint(Vec3* p) override {
        const std::optional<Mat4> j = anim.posedJoint(kHead);
        if (j) *p = {j->r[3].x, j->r[3].y, j->r[3].z};
        return j.has_value();
    }
    // STAND-IN: Entity_WorldBounds +0 as the hero origin; read only on frames whose layer-0 pose was empty.
    Vec3 BoundsPoint() override { return {in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z}; }
    bool LookJoint(Vec3* p) override {
        const std::optional<Mat4> j = anim.posedJoint(kAimTarget);
        if (!j) return false;
        const Mat4 m = msm2::Mul(*j, in.hero);
        *p = {m.r[3].x, m.r[3].y, m.r[3].z};
        return true;
    }
    float YawLimit() override { return FloatFromBits(0x40278d36); }       // .data 0x99c9898 (150 deg)
    float StickMin() override { return FloatFromBits(0x3d23d70a); }       // .data 0x99c181c (0.04)
    float StickDeadZone() override { return FloatFromBits(0x3df5c28f); }  // .data 0x99c1824 (0.12)
    // STAND-IN: the look-at, component +0x2b8, combat, 0x80, 2 and 4 sources decline.
    bool LookAt(Vec3*) override { return false; }
    bool Component2b8(Vec3*) override { return false; }
    bool Combat(Vec3*) override { return false; }
    bool F67e50(Vec3*, float) override { return false; }
    // 0xf68eb0's source 0x40 (aim.h): no aim target (0x10481a0), so 0x1048750(m, &p, 0).
    bool CameraTarget(Vec3* p) override {
        const int32_t type = manager.type();
        if (uint32_t(type - 1) > 1) return false;
        *p = manager.viewPoint(0);
        return true;
    }
    bool F686e0(Vec3*) override { return false; }
    bool F682b0(Vec3*) override { return false; }
    bool Macro100000() override { return (macro() & 0x100000) != 0; }
    int32_t CameraTargetMode() override { return manager.type(); }
    Vec3 StickWorld(const msm2::stick::Args& a, float* mag) override {
        float ang;
        return in.input->stickWorld(a, mag, &ang, *in.inputHost);
    }
};

}  // namespace

// AimAngleGeneratorLocal vf0 0xf67330: source 8, all sources allowed, flags bit 3, origin (0, 1.5, 0) in actor space,
// springs (-1.35, -35, 360 deg/s), +0x174 = -1, +0x1ac / +0x1b0 = 0x7149f2ca, the rest 0.
HostAim::HostAim(const SwingAnim& anim, const HostAimManager& manager, std::function<uint32_t()> macro)
    : anim_(anim), manager_(manager), macro_(std::move(macro)), g_{} {
    g_.source = 8;
    g_.flags = 8;
    g_.originLocal = {0.0f, 1.5f, 0.0f};
    g_.c1 = FloatFromBits(0xbfaccccd);
    g_.c2 = -35.0f;
    g_.rate = 360.0f;
    const uint32_t none = 0xffffffff, big = 0x7149f2ca;
    std::memcpy(g_.pad164 + 0x10, &none, 4);
    std::memcpy(g_.pad1ac, &big, 4);
    std::memcpy(g_.pad1ac + 4, &big, 4);
}

void HostAim::update(const AimIn& in) {
    AimW w(in, anim_, manager_, macro_);
    msm2::anim::AimUpdate(g_, 0, w);
}

}  // namespace msm2host

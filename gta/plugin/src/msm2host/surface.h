// MSM2's moving surfaces over GTA vehicles (docs/re/moving-surface.md). Every vehicle the world sees gets a
// MovingSurface built from its transform last frame and this frame; the hero's MovingSurfaceRider (MoverStandard
// +0x740) rides them through the port's msm2::surface.
#pragma once
#include <vector>

#include "msm2/moving_surface.h"

namespace msm2host {

using msm2::Vec3;

class HostSurfaces final : public msm2::surface::RiderWorld {
public:
    // MovingSurface +0x218 of MSM2's traffic vehicles: kParentMode, kApplyFirstContact, kCameraAdjustAll
    // (dev/surface-street-2: the 5 cars of a lane 16-45 m from the hero, all 0xc0).
    static constexpr uint8_t kVehicleFlags = 0xc0;

    HostSurfaces();
    // Once per frame before the states run, then vehicle() for each vehicle the world sees this frame
    // (GtaWorld::vehicles(), entityTransform()). A vehicle seen for the first time has not moved.
    void beginFrame(float dt);
    void vehicle(int handle, const msm2::Mat4& m);
    // The rider step of MoverStandard vf25 0x350fb60: Update 0x3534930 with this frame's contact (`vehicle` the
    // GTA handle under the hero, or 0). True while the hero rides a surface.
    bool update(Vec3 point, int vehicle, bool grounded, bool near);

    Vec3 point(const Vec3& p) { return msm2::surface::RiderPoint(rider_, p, *this); }
    Vec3 dir(const Vec3& d) { return msm2::surface::RiderDir(rider_, d, *this); }
    msm2::Quat yaw() const { return msm2::surface::RiderYaw(rider_); }
    Vec3 displacement() const { return msm2::surface::RiderDisplacement(rider_); }
    Vec3 velocity() const { return msm2::surface::RiderVelocity(rider_); }
    const msm2::surface::Rider& rider() const { return rider_; }

    const void* Entity(uint32_t handle) override;
    msm2::surface::MovingSurface* Surface(const void* entity) override;
    bool Active(const msm2::surface::MovingSurface&) override { return true; }
    uint32_t Id(const void* entity) override;
    Vec3 Up(const void* entity) override;
    float Dt(const msm2::surface::Rider&) override { return dt_; }
    uint32_t LinkHandle(const msm2::surface::MovingSurface& s) override { return s.handle; }
    // GTA has no actor links: the hero is not parented to the vehicle it rides.
    void Link(const void*, uint32_t) override {}
    void Unlink(const void*) override {}
    const msm2::surface::MovingSurface* Resolve(uint32_t handle) override;

private:
    struct Vehicle {
        uint32_t id;  // the GTA handle
        Vec3 up;
        msm2::surface::MovingSurface ms;
    };
    Vehicle* find(uint32_t id);

    std::vector<Vehicle> vehicles_, last_;
    Vehicle hero_{};  // the rider's owner
    msm2::surface::Rider rider_{};
    float dt_ = 0;
};

}  // namespace msm2host

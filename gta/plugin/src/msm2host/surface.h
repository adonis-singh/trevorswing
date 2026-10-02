// MSM2's moving surfaces over GTA vehicles (docs/re/moving-surface.md). Every vehicle near the hero gets a
// MovingSurface built from its transform last frame and this frame; the hero's MovingSurfaceRider (MoverStandard
// +0x740) rides them through the port's msm2::surface.
#pragma once
#include <vector>

#include "msm2/mover.h"
#include "msm2/moving_surface.h"
#include "traversal.h"

namespace msm2host {

class HostSurfaces final : public msm2::surface::RiderWorld {
public:
    // MovingSurface +0x218 of MSM2's traffic vehicles: kParentMode, kApplyFirstContact, kCameraAdjustAll
    // (dev/surface-street-2: the 5 cars of a lane 16-45 m from the hero, all 0xc0).
    static constexpr uint8_t kVehicleFlags = 0xc0;
    // MSM2 traffic keeps its MovingSurfaces within DisableRange of the hero (system_land_vehicle_perfspec).
    static constexpr float kRange = 30.0f;

    HostSurfaces();
    HostSurfaces(const HostSurfaces&) = delete;  // the rider points at hero_
    // Mode entry: no vehicles, the rider reset (vf0 0x35339c0).
    void reset();
    // Once per frame before the rider step: the vehicle volumes World::gather finds within kRange of `hero` move
    // to World::entityTransform (Move 0x352f7a0). A vehicle not seen the frame before is placed there first, on the
    // first frame after reset() one frame back along World::entityVelocity.
    void frame(World& w, const Vec3& hero, float dt);
    // The rider step of MoverStandard vf25 0x350fb60, its +0x744: Update 0x3534930 with the contact point +0x110,
    // the ground entity +0x1b0 when +0x24d, grounded +0x5e4 < +0x6dc, near +0x460 && +0x444 < 0, part +0x248.
    // Without +0x24d and without an attach there is no update and the rider keeps its surface.
    bool step(const msm2::mover::MoverStandard& m);
    void release(bool keep) { msm2::surface::Release(rider_, keep, *this); }  // 0x3533ce0
    void drop() { msm2::surface::Drop(rider_, *this); }                         // 0x3533c80 + 0x3533cd0

    Vec3 point(const Vec3& p) { return msm2::surface::RiderPoint(rider_, p, *this); }
    Vec3 dir(const Vec3& d) { return msm2::surface::RiderDir(rider_, d, *this); }
    msm2::Quat yaw() const { return msm2::surface::RiderYaw(rider_); }
    Vec3 displacement() const { return msm2::surface::RiderDisplacement(rider_); }
    Vec3 velocity() const { return msm2::surface::RiderVelocity(rider_); }
    const msm2::surface::Rider& rider() const { return rider_; }
    // 0x35135e0: the entity the rider is linked to (+0x88), or null.
    const void* platform() { return Entity(rider_.link); }
    // 0x28a8970(mover +0x1b0) among the vehicles; HostMover::cast's entity id is the GTA handle | 1 << 20.
    const void* groundEntity(const msm2::mover::MoverStandard& m) {
        return m.ground.entity ? Entity(m.ground.entity & 0xfffff) : nullptr;
    }

    const void* Entity(uint32_t handle) override;
    msm2::surface::MovingSurface* Surface(const void* entity) override;
    bool Active(const msm2::surface::MovingSurface&) override { return true; }
    uint32_t Id(const void* entity) override;
    Vec3 Up(const void* entity) override;
    float Dt(const msm2::surface::Rider&) override { return dt_; }
    uint32_t LinkHandle(const msm2::surface::MovingSurface& s) override { return s.handle; }
    // The actor link 0x28a6300 / unlink 0x28a4a50: the hero is parented to the surface's entity. GTA has no actor
    // links, so carry() moves the hero with it.
    void Link(const void*, uint32_t link) override { parent_ = link; }
    void Unlink(const void*) override { parent_ = 0; }
    // After frame(): the hero's position carried by the linked surface's last Move (vf10), as its parent carries a
    // linked actor. The states turn the facing themselves (PlatformYaw).
    Vec3 carry(const Vec3& hero);
    const msm2::surface::MovingSurface* Resolve(uint32_t handle) override;

private:
    struct Vehicle {
        uint32_t id;  // the GTA handle
        Vec3 up;
        msm2::surface::MovingSurface ms;
    };
    Vehicle* find(uint32_t id);
    void vehicle(World& w, int handle);

    std::vector<Vehicle> vehicles_, last_;
    std::vector<Volume> volumes_;
    Vehicle hero_{};  // the rider's owner
    msm2::surface::Rider rider_{};
    uint32_t parent_ = 0;  // the linked surface's handle
    float dt_ = 0;
    uint32_t frame_ = 0;  // Move's frame counter (.data 0xc10e6f4)
};

}  // namespace msm2host

#include "surface.h"

#include <algorithm>

namespace msm2host {

namespace sfc = msm2::surface;
using msm2::Quat;

HostSurfaces::HostSurfaces() { reset(); }

void HostSurfaces::reset() {
    vehicles_.clear();
    last_.clear();
    frame_ = 0;
    rider_ = {};
    rider_.owner = &hero_;
    sfc::Reset(rider_, *this);
}

HostSurfaces::Vehicle* HostSurfaces::find(uint32_t id) {
    for (auto& v : vehicles_)
        if (v.id == id) return &v;
    return nullptr;
}

void HostSurfaces::frame(World& w, const Vec3& hero, float dt) {
    dt_ = dt;
    ++frame_;
    last_.swap(vehicles_);
    vehicles_.clear();
    w.gather(hero, kRange, volumes_);
    for (const Volume& v : volumes_)
        if (v.entity) vehicle(w, v.entity);
}

void HostSurfaces::vehicle(World& w, int handle) {
    const Mat4 m = w.entityTransform(handle);
    const Vec3 r0{m.r[0].x, m.r[0].y, m.r[0].z}, r1{m.r[1].x, m.r[1].y, m.r[1].z}, r2{m.r[2].x, m.r[2].y, m.r[2].z},
        t{m.r[3].x, m.r[3].y, m.r[3].z};
    const Quat q = msm2::MatToQuat(r0, r1, r2);
    const uint32_t id = uint32_t(handle);
    auto seen = std::find_if(last_.begin(), last_.end(), [&](const Vehicle& l) { return l.id == id; });
    Vehicle v{};
    if (seen != last_.end()) {
        v = *seen;
    } else {
        v.id = id;
        v.ms.handle = id;
        v.ms.flags = kVehicleFlags;
        // A reset enters MSM2 mid-motion, where the surfaces of the vehicles in range already exist: on its first
        // frame a vehicle starts where its velocity had it the frame before (its turn is not known).
        const Vec3 back = frame_ == 1 ? w.entityVelocity(handle) * dt_ : Vec3{};
        sfc::Place(v.ms, t - back, q, dt_);
    }
    v.up = r1;
    // Batch 0x352eb00 for one surface: +0x1c0 = dt * +0x18 (1 on the recorded traffic), the riders cleared, Move,
    // the moved bit cleared.
    v.ms.dt = dt_;
    v.ms.nRiders = 0;
    sfc::Move(v.ms, t, q, frame_);
    v.ms.flags &= 0xfe;
    vehicles_.push_back(v);
}

Vec3 HostSurfaces::carry(const Vec3& hero) {
    const sfc::MovingSurface* s = Resolve(parent_);
    return s ? sfc::CarryPoint(*s, hero) : hero;
}

bool HostSurfaces::step(const msm2::mover::MoverStandard& m) {
    const bool ground = m.ground.sweepValid;
    if (!ground && !Entity(rider_.attach)) return false;
    sfc::Contact c{};
    c.point = m.position;
    c.entity = ground ? groundEntity(m) : nullptr;
    c.grounded = m.f5e4 < m.contactTime;
    c.near = m.pubValidB && 0.0f > m.heightB;
    c.part = m.ground.f9c;
    return sfc::Update(rider_, c, *this);
}

const void* HostSurfaces::Entity(uint32_t handle) { return find(handle); }

sfc::MovingSurface* HostSurfaces::Surface(const void* entity) {
    return entity ? &static_cast<Vehicle*>(const_cast<void*>(entity))->ms : nullptr;
}

uint32_t HostSurfaces::Id(const void* entity) { return static_cast<const Vehicle*>(entity)->id; }

Vec3 HostSurfaces::Up(const void* entity) { return static_cast<const Vehicle*>(entity)->up; }

const sfc::MovingSurface* HostSurfaces::Resolve(uint32_t handle) {
    Vehicle* v = find(handle);
    return v ? &v->ms : nullptr;
}

}  // namespace msm2host

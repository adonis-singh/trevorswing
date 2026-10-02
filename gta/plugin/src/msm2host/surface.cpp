#include "surface.h"

namespace msm2host {

namespace sfc = msm2::surface;
using msm2::Quat;

HostSurfaces::HostSurfaces() { reset(); }

void HostSurfaces::reset() {
    vehicles_.clear();
    last_.clear();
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
    last_.swap(vehicles_);
    vehicles_.clear();
    w.gather(hero, kRange, volumes_);
    for (const Volume& v : volumes_)
        if (v.entity) vehicle(v.entity, w.entityTransform(v.entity));
}

void HostSurfaces::vehicle(int handle, const Mat4& m) {
    const Vec3 r0{m.r[0].x, m.r[0].y, m.r[0].z}, r1{m.r[1].x, m.r[1].y, m.r[1].z}, r2{m.r[2].x, m.r[2].y, m.r[2].z},
        t{m.r[3].x, m.r[3].y, m.r[3].z};
    Vehicle v{};
    v.id = uint32_t(handle);
    v.up = r1;
    v.ms.handle = v.id;
    v.ms.flags = kVehicleFlags;
    v.ms.centre = t;
    v.ms.rot = msm2::MatToQuat(r0, r1, r2);
    v.ms.followRot = {0, 0, 0, 1};
    v.ms.prevCentre = t;
    Quat prev = v.ms.rot;
    for (const auto& l : last_)
        if (l.id == v.id) prev = l.ms.rot, v.ms.prevCentre = l.ms.centre;
    v.ms.prevInv = {-prev.x, -prev.y, -prev.z, prev.w};
    vehicles_.push_back(v);
}

bool HostSurfaces::step(const msm2::mover::MoverStandard& m) {
    const bool ground = m.ground.sweepValid;
    if (!ground && !Entity(rider_.attach)) return false;
    sfc::Contact c{};
    c.point = m.position;
    // HostMover::cast's entity id: GTA handle | generation 1 << 20.
    c.entity = ground && m.ground.entity ? Entity(m.ground.entity & 0xfffff) : nullptr;
    c.grounded = m.f5e4 < m.contactTime;
    c.near = m.pubValidB && 0.0f > m.heightB;
    c.part = m.ground.f9c;
    return sfc::Update(rider_, c, *this);
}

const void* HostSurfaces::Entity(uint32_t handle) { return find(handle); }

sfc::MovingSurface* HostSurfaces::Surface(const void* entity) {
    return &static_cast<Vehicle*>(const_cast<void*>(entity))->ms;
}

uint32_t HostSurfaces::Id(const void* entity) { return static_cast<const Vehicle*>(entity)->id; }

Vec3 HostSurfaces::Up(const void* entity) { return static_cast<const Vehicle*>(entity)->up; }

const sfc::MovingSurface* HostSurfaces::Resolve(uint32_t handle) {
    Vehicle* v = find(handle);
    return v ? &v->ms : nullptr;
}

}  // namespace msm2host

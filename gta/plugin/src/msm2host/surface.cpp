#include "surface.h"

namespace msm2host {

namespace sfc = msm2::surface;
using msm2::Quat;

HostSurfaces::HostSurfaces() {
    rider_.owner = &hero_;
    sfc::Reset(rider_, *this);
}

HostSurfaces::Vehicle* HostSurfaces::find(uint32_t id) {
    for (auto& v : vehicles_)
        if (v.id == id) return &v;
    return nullptr;
}

void HostSurfaces::beginFrame(float dt) {
    dt_ = dt;
    last_.swap(vehicles_);
    vehicles_.clear();
}

void HostSurfaces::vehicle(int handle, const msm2::Mat4& m) {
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

bool HostSurfaces::update(Vec3 point, int vehicle, bool grounded, bool near) {
    sfc::Contact c{};
    c.point = point;
    c.entity = vehicle ? Entity(uint32_t(vehicle)) : nullptr;
    c.grounded = grounded;
    c.near = near;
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

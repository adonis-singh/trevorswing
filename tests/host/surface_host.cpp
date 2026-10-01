// HostSurfaces (gta/plugin/src/msm2host/surface.cpp) on a vehicle driving and turning: while the hero stands on
// it, the rider's displacement, carried point, velocity and yaw must be the vehicle's own motion of the hero's
// point; after the hero leaves it (no contact, not grounded) the rider holds nothing.
#include <cmath>
#include <cstdio>

#include "surface.h"

using msm2::Mat4;
using msm2::Quat;
using msm2::Vec3;

namespace {

constexpr int kHandle = 0x2b05;
constexpr float kDt = 1.0f / 30.0f, kSpeed = 10.0f, kTurn = 0.5f;

Mat4 at(int frame) {
    const float a = kTurn * kDt * float(frame), x = kSpeed * kDt * float(frame);
    const float c = std::cos(a), s = std::sin(a);
    return {{{c, 0, -s, 0}, {0, 1, 0, 0}, {s, 0, c, 0}, {100.0f + x, 3.0f, -40.0f, 1}}};
}
Vec3 apply(const Vec3& l, const Mat4& m) {
    return {l.x * m.r[0].x + l.y * m.r[1].x + l.z * m.r[2].x + m.r[3].x,
            l.x * m.r[0].y + l.y * m.r[1].y + l.z * m.r[2].y + m.r[3].y,
            l.x * m.r[0].z + l.y * m.r[1].z + l.z * m.r[2].z + m.r[3].z};
}
float dist(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

}  // namespace

int main() {
    msm2host::HostSurfaces hs;
    const Vec3 local{1.0f, 1.5f, 2.0f};
    int checks = 0, bad = 0;
    auto check = [&](bool ok, int frame, const char* what) {
        ++checks;
        if (!ok && bad++ < 10) std::printf("frame %d: %s\n", frame, what);
    };
    for (int k = 0; k <= 60; ++k) {
        hs.beginFrame(kDt);
        hs.vehicle(kHandle, at(k));
        hs.vehicle(kHandle + 1, at(k + 100));
        const bool onIt = k < 60;
        const Vec3 p = apply(local, at(k == 0 ? 0 : k - 1));
        const bool held = hs.update(p, onIt ? kHandle : 0, onIt, false);
        check(held == onIt, k, "held");
        const Vec3 want = onIt ? apply(local, at(k)) : p;
        const Vec3 d = hs.displacement();
        check(dist({p.x + d.x, p.y + d.y, p.z + d.z}, want) < 1e-4f, k, "displacement");
        check(dist(hs.point(p), onIt ? want : p) < 1e-4f, k, "point");
        const Vec3 v = hs.velocity();
        check(dist({v.x * kDt, v.y * kDt, v.z * kDt}, {want.x - p.x, want.y - p.y, want.z - p.z}) < 1e-4f, k,
              "velocity");
        const Quat q = hs.yaw();
        const float yaw = 2.0f * std::atan2(q.y, q.w);
        check(std::fabs(yaw - (onIt && k > 0 ? kTurn * kDt : 0.0f)) < 1e-5f, k, "yaw");
    }
    std::printf("surface_host: %d checks, %d mismatches -> %s\n", checks, bad, bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}

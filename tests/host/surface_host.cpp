// HostSurfaces (gta/plugin/src/msm2host/surface.cpp) on a vehicle driving and turning: while the hero stands on
// it, the rider's displacement, carried point, velocity and yaw and the hero's carry must be the vehicle's own
// motion of the hero's point (on the first frame its velocity over a frame, without the turn); in the air after
// leaving it (no ground entity, no attach) the rider is not updated and keeps the last frame's motion; on map
// ground it holds nothing.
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

// Two vehicles: kHandle at at(frame), kHandle + 1 at at(frame + 100), no static volumes.
struct Traffic final : msm2host::World {
    int frame = 0;
    tsvol::Record box{};
    void gather(Vec3, float, std::vector<msm2host::Volume>& out) override {
        out = {{&box, kHandle}, {&box, kHandle + 1}};
    }
    bool ray(Vec3, Vec3, msm2host::RayHit&) override { __builtin_trap(); }
    bool sweep(Vec3, Vec3, float, msm2host::RayHit&) override { __builtin_trap(); }
    bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
    void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
    Mat4 entityTransform(int entity) override { return at(entity == kHandle ? frame : frame + 100); }
    Vec3 entityVelocity(int) override { return {kSpeed, 0, 0}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { __builtin_trap(); }
};

}  // namespace

int main() {
    msm2host::HostSurfaces hs;
    Traffic world;
    const Vec3 local{1.0f, 1.5f, 2.0f};
    int checks = 0, bad = 0;
    auto check = [&](bool ok, int frame, const char* what) {
        ++checks;
        if (!ok && bad++ < 10) std::printf("frame %d: %s\n", frame, what);
    };
    msm2::mover::MoverStandard m{};
    Vec3 lastMove{};
    for (int k = 0; k <= 61; ++k) {
        const bool onIt = k < 60, air = k == 60;
        const Vec3 p = apply(local, at(k == 0 ? 0 : k - 1));
        world.frame = k;
        hs.frame(world, p, kDt);
        m.position = p;
        m.ground.sweepValid = !air;
        m.ground.entity = onIt ? (1u << 20 | kHandle) : 0;
        m.contactTime = air ? -kDt : kDt;
        const bool held = hs.step(m);
        check(held == onIt, k, "held");
        const Vec3 want = k == 0 ? Vec3{p.x + kSpeed * kDt, p.y, p.z} : onIt ? apply(local, at(k)) : p;
        const Vec3 move = air ? lastMove : Vec3{want.x - p.x, want.y - p.y, want.z - p.z};
        const Vec3 d = hs.displacement();
        check(dist(d, move) < 1e-4f, k, "displacement");
        check(dist(hs.point(p), k == 0 ? want : k <= 60 ? apply(local, at(k)) : p) < 1e-4f, k, "point");
        if (onIt) check(dist(hs.carry(p), want) < 1e-4f, k, "carry");
        const Vec3 v = hs.velocity();
        check(dist({v.x * kDt, v.y * kDt, v.z * kDt}, move) < 1e-4f, k, "velocity");
        const Quat q = hs.yaw();
        const float yaw = 2.0f * std::atan2(q.y, q.w);
        check(std::fabs(yaw - (k > 0 && k <= 60 ? kTurn * kDt : 0.0f)) < 1e-5f, k, "yaw");
        lastMove = move;
    }
    std::printf("surface_host: %d checks, %d mismatches -> %s\n", checks, bad, bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}

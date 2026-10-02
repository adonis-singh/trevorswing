// HostSurfaces (gta/plugin/src/msm2host/surface.cpp) on a vehicle driving and turning: while the hero stands on
// it, the rider's displacement, carried point, velocity and yaw must be the vehicle's own
// motion of the hero's point (on the first frame its velocity over a frame, without the turn); in the air after
// leaving it (no ground entity, no attach) the rider is not updated and keeps the last frame's motion; on map
// ground it holds nothing.
// Then the hero mover (mover.cpp HostMover, the hero snapshot argv[1]) held still in the air above the vehicle's
// deck at uneven frame times, the hero output moved by vf27's ground offset and lift as ported.cpp's moverFrame
// moves it: its velocity without the platform (MoverVelocity, what the air states read) must stay 0 across the plane.
#include <cmath>
#include <cstdio>

#include "mover.h"
#include "surface.h"

using msm2::Mat4;
using msm2::Quat;
using msm2::Vec3;

namespace {

constexpr int kHandle = 0x2b05;
constexpr float kDt = 1.0f / 30.0f, kSpeed = 10.0f, kTurn = 0.5f, kDeck = 1.0f;

Mat4 at(float t) {
    const float a = kTurn * t, x = kSpeed * t;
    const float c = std::cos(a), s = std::sin(a);
    return {{{c, 0, -s, 0}, {0, 1, 0, 0}, {s, 0, c, 0}, {100.0f + x, 3.0f, -40.0f, 1}}};
}
Vec3 apply(const Vec3& l, const Mat4& m) {
    return {l.x * m.r[0].x + l.y * m.r[1].x + l.z * m.r[2].x + m.r[3].x,
            l.x * m.r[0].y + l.y * m.r[1].y + l.z * m.r[2].y + m.r[3].y,
            l.x * m.r[0].z + l.y * m.r[1].z + l.z * m.r[2].z + m.r[3].z};
}
float dist(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// Two vehicles: kHandle at at(time), kHandle + 1 100 frames ahead, no static volumes. Rays and sweeps going down
// through kHandle's deck height (kDeck above its origin) hit the deck.
struct Traffic final : msm2host::World {
    float time = 0;
    tsvol::Record box{};
    void gather(Vec3, float, std::vector<msm2host::Volume>& out) override {
        out = {{&box, kHandle}, {&box, kHandle + 1}};
    }
    bool deck(Vec3 a, Vec3 b, msm2host::RayHit& hit) {
        const float y = at(time).r[3].y + kDeck;
        if (!(a.y >= y && b.y < y)) return false;
        const float f = (a.y - y) / (a.y - b.y);
        hit = {};
        hit.pos = {a.x + (b.x - a.x) * f, y, a.z + (b.z - a.z) * f};
        hit.normal = {0, 1, 0};
        hit.dist = dist(a, b) * f;
        hit.entity = kHandle;
        hit.vehicle = true;
        return true;
    }
    bool ray(Vec3 a, Vec3 b, msm2host::RayHit& hit) override { return deck(a, b, hit); }
    bool sweep(Vec3 a, Vec3 b, float, msm2host::RayHit& hit) override { return deck(a, b, hit); }
    bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { return false; }
    void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int entity) override { return at(entity == kHandle ? time : time + 100 * kDt); }
    Vec3 entityVelocity(int) override { return {kSpeed, 0, 0}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { __builtin_trap(); }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    int checks = 0, bad = 0;
    auto check = [&](bool ok, int frame, const char* what) {
        ++checks;
        if (!ok && bad++ < 10) std::printf("frame %d: %s\n", frame, what);
    };
    {
        msm2host::HostSurfaces hs;
        Traffic world;
        const Vec3 local{1.0f, 1.5f, 2.0f};
        msm2::mover::MoverStandard m{};
        Vec3 lastMove{};
        for (int k = 0; k <= 61; ++k) {
            const bool onIt = k < 60, air = k == 60;
            const Vec3 p = apply(local, at(kDt * float(k == 0 ? 0 : k - 1)));
            world.time = kDt * float(k);
            hs.frame(world, p, kDt);
            m.position = p;
            m.ground.sweepValid = !air;
            m.ground.entity = onIt ? (1u << 20 | kHandle) : 0;
            m.contactTime = air ? -kDt : kDt;
            const bool held = hs.step(m);
            check(held == onIt, k, "held");
            const Vec3 want = k == 0 ? Vec3{p.x + kSpeed * kDt, p.y, p.z} : onIt ? apply(local, at(kDt * float(k))) : p;
            const Vec3 move = air ? lastMove : Vec3{want.x - p.x, want.y - p.y, want.z - p.z};
            const Vec3 d = hs.displacement();
            check(dist(d, move) < 1e-4f, k, "displacement");
            check(dist(hs.point(p), k == 0 ? want : k <= 60 ? apply(local, at(kDt * float(k))) : p) < 1e-4f, k, "point");
            const Vec3 v = hs.velocity();
            check(dist({v.x * kDt, v.y * kDt, v.z * kDt}, move) < 1e-4f, k, "velocity");
            const Quat q = hs.yaw();
            const float yaw = 2.0f * std::atan2(q.y, q.w);
            check(std::fabs(yaw - (k > 0 && k <= 60 ? kTurn * kDt : 0.0f)) < 1e-5f, k, "yaw");
            lastMove = move;
        }
    }
    {
        msm2host::HostSurfaces hs;
        Traffic world;
        msm2::mover::MoverStandard m{};
        msm2host::loadHeroMover(argv[1], m);
        msm2host::HostMover host;
        host.world = &world;
        host.mover = &m;
        host.surfaces = &hs;
        Vec3 pos = apply({0.5f, 6.0f, -1.0f}, at(0));
        host.actor.r[0] = {1, 0, 0, 0};
        host.actor.r[1] = {0, 1, 0, 0};
        host.actor.r[2] = {0, 0, 1, 0};
        host.actor.r[3] = {pos.x, pos.y, pos.z, 1};
        host.place(pos);
        const float dts[] = {1 / 60.0f, 1 / 43.0f, 1 / 75.0f, 1 / 52.0f, 1 / 68.0f, 1 / 47.0f};
        float worst = 0;
        for (int k = 1; k <= 60; ++k) {
            const float dt = dts[k % 6];
            world.time += dt;
            hs.frame(world, m.position, dt);
            host.actor.r[3] = {pos.x, pos.y, pos.z, 1};
            host.step(dt);
            pos = {pos.x + m.groundOffset.x + m.groundLift.x, pos.y + m.groundOffset.y + m.groundLift.y,
                   pos.z + m.groundOffset.z + m.groundLift.z};
            if (k < 2) continue;
            const float inv = 1.0f / m.pubMoveTime;
            const float vx = (m.actorDelta.x - m.pub178.x - m.velocity.x) * inv,
                        vz = (m.actorDelta.z - m.pub178.z - m.velocity.z) * inv;
            worst = std::fmax(worst, std::hypot(vx, vz));
            check(m.riding && std::hypot(vx, vz) < 0.05f, k, "riding mover velocity without the platform");
        }
        std::printf("surface_host: riding mover, largest planar velocity without the platform %.4f m/s\n", worst);
    }
    std::printf("surface_host: %d checks, %d mismatches -> %s\n", checks, bad, bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}

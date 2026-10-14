// Where the web throw sends its thing (webwhip.h): OURS, MSM2 has no original (its whip throws the weapon at the ped it came from; a person or a vehicle on the web is ours).
// The user, playing with a pad (2026-10-14): "the target doesn't get thrown where I am looking". The rule:
//   1. The aim point: the first thing the ray from the camera through the screen's centre hits beyond the hero (World::ray: the map and the vehicle boxes; a ped is not in it),
//      when that is at least kMinDistance from him horizontally; otherwise the point kDefaultDistance ahead along the camera's heading at the height of his chest.
//      Recomputed each frame from the state's yank on; the release uses the last frame's.
//      kMinDistance 15 m: in the usual view the camera looks down 10 .. 17 degrees from 1.3 m above his feet, so the centre ray meets the street 6 .. 9 m ahead of the camera, 2 .. 5 m
//      ahead of him (live, docs/log/claude-webthrow.md round two): an aim there would be a lob at his feet, not a throw. Half of kDefaultDistance.
//      kDefaultDistance 30 m: a person's launch (30 m/s, losing 0.47 of its speed a second in the air) arrives at 30 m at chest height on a 15 degree arc and at 40 m only on a
//      26 .. 31 degree lob that is out of reach at 41 m; a thrown vehicle (84 m/s) is flat at either.
//      A person or a vehicle in the middle of the picture is an aim (the lead's brief, round three; OURS): among the peds and vehicles the World lists, the one nearest the centre
//      ray within kPickAngle in the horizontal (4 degrees: a standing person at 25 m is 1.8 / 25 = 4 degrees tall, so the ray is on him or within a body's height of him; a vehicle
//      adds its box's angular half size) and inside the picture vertically (kPickVerticalDeg 25: the camera looks 10 .. 17 degrees down, so a person standing 25 m away is 13
//      degrees above the centre of the picture, on the street beyond where the centre ray lands: a strict 3D angle of 4 degrees picks nobody there [run, round three]), kPickMin .. kPickMax (6 .. 60 m) from him horizontally with a clear line, is the aim point at its chest (a vehicle: its box centre), led by its velocity
//      times the flight time (one iteration), and it wins over the ray's hit unless that is nearer to him. Not the thing on his web, not the dead, not a ragdoll.
//   2. The launch: from the thing's place at the release to the aim point, horizontally; the pitch solved for the launch speed and gravity so that it arrives at the aim point
//      (the flatter of the two ballistic solutions; out of reach: the pitch of the longest throw).
#pragma once
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "traversal.h"

namespace msm2host::throwaim {

constexpr float kSkipStep = 6.0f;  // metres past the carried vehicle's near face the ray goes on from
constexpr float kMinDistance = 15.0f, kDefaultDistance = 30.0f, kChestHeight = 1.3f, kRayLength = 250.0f;
constexpr float kKeepFactor = 2.0f;  // the entity picked the frame before is kept within twice the angle: the camera follows the hero's turn, 3.5 degrees in a person throw [run]
constexpr float kPickAngleDeg = 4.0f, kPickVerticalDeg = 25.0f, kPickMin = 6.0f, kPickMax = 60.0f;
constexpr float kPersonSpeed = 29.0f, kVehicleSpeed = 84.0f;  // horizontal launch speeds, m/s [run: ped 29.2, car 84 .. 92] for the lead's flight time
constexpr float kPersonDrag = 0.47f, kVehicleDrag = 0.0f;  // 1/s, measured live (docs/log/claude-webthrow.md round two)
constexpr float kGravity = 9.8f;  // GTA's and MSM2's (the fly back's gravity 9.8, docs/log/claude-yankport.md)

struct Point {
    Vec3 at{};
    bool hit = false;  // the ray's, not the default
    int entity = 0;    // the ped or vehicle that is the aim (a person or vehicle in the middle of the picture), else 0
};

inline Vec3 flat(const Vec3& v) {
    const float l = std::sqrt(v.x * v.x + v.z * v.z);
    return l > 1e-5f ? Vec3{v.x / l, 0.0f, v.z / l} : Vec3{0.0f, 0.0f, 1.0f};
}

// The seconds a launch of `speed` m/s (horizontal) takes to cover `dist` m under the linear drag `drag` (1/s), as heightAt: dist / speed without drag.
inline float flightTime(float speed, float dist, float drag) {
    if (drag < 1e-6f) return dist / speed;
    const float r = 1.0f - drag * dist / speed;
    return r > 0.05f ? -std::log(r) / drag : 3.0f;
}

// OURS: the ped or vehicle in the middle of the picture (header); `speed` and `drag` are the thing's launch (flight time for the lead). `skip`: the thing on the web; `keep`: the
// entity picked the frame before, which stays picked when its line is not clear any more and within twice the angle (GTA's line of sight to a ped 25 m away flickers from frame to frame [run]).
inline bool pick(World& world, const Vec3& c, const Vec3& f, const Vec3& hero, int skip, int keep, float speed, float drag, Point* out) {
    constexpr float kPi = 3.14159265f;
    const Vec3 chest{hero.x, hero.y + kChestHeight, hero.z};
    float bestAngle = 1e9f;
    Vec3 bestAt{}, bestV{};
    int bestEntity = 0;
    const auto consider = [&](int entity, const Vec3& at, const Vec3& v, float halfSize) {
        const float horizontal = std::hypot(at.x - hero.x, at.z - hero.z);
        if (horizontal < kPickMin || horizontal > kPickMax) return;
        const Vec3 d{at.x - c.x, at.y - c.y, at.z - c.z};
        const float lh = std::hypot(d.x, d.z), fh = std::hypot(f.x, f.z);
        if (!(lh > 1e-3f) || !(fh > 1e-3f)) return;
        // The horizontal angle between the camera's heading and the direction to him, and how far above or below the centre ray he is (pitch against elevation).
        const float angle = std::acos(std::fmin(std::fmax((d.x * f.x + d.z * f.z) / (lh * fh), -1.0f), 1.0f)) * 180.0f / kPi;
        const float vertical = std::fabs(std::atan2(d.y, lh) - std::atan2(f.y, fh)) * 180.0f / kPi;
        if (vertical > kPickVerticalDeg) return;
        if (angle > (kPickAngleDeg + std::atan(halfSize / lh) * 180.0f / kPi) * (entity == keep ? kKeepFactor : 1.0f) || angle >= bestAngle) return;
        bestAngle = angle, bestAt = at, bestV = v, bestEntity = entity;
    };
    std::vector<WorldPed> peds;
    world.peds(hero, kPickMax, peds);
    for (const WorldPed& p : peds) {
        if (p.entity == skip || p.dead || p.ragdoll || (!p.visible && p.entity != keep)) continue;
        consider(p.entity, {p.m.r[3].x, p.m.r[3].y + kChestHeight, p.m.r[3].z}, p.velocity, 0.0f);
    }
    std::vector<Volume> volumes;
    world.gather(hero, kPickMax, volumes);
    for (const Volume& v : volumes) {
        if (v.entity == 0 || v.entity == skip) continue;
        const Vec3 at{v.rec->center[0], v.rec->center[1], v.rec->center[2]};
        RayHit h{};
        if (v.entity != keep && world.ray(chest, at, h) && h.entity != v.entity) continue;  // something else is in the way
        Vec3 vel{};
        try {
            vel = world.entityVelocity(v.entity);
        } catch (const std::logic_error&) {
        }
        consider(v.entity, at, vel, v.rec->radius);
    }
    if (!bestEntity) return false;
    // One iteration of the lead: the flight time to where it is, then to where it will be.
    Vec3 at = bestAt;
    const Vec3 vel{bestV.x, 0.0f, bestV.z};
    for (int i = 0; i < 2; ++i) {
        const float dist = std::fmax(std::hypot(at.x - hero.x, at.z - hero.z), 1.0f), t = flightTime(speed, dist, drag);
        at = {bestAt.x + vel.x * t, bestAt.y, bestAt.z + vel.z * t};
    }
    out->at = at, out->hit = false, out->entity = bestEntity;
    return true;
}

// `camera`: the shown camera's matrix (rows X, Y, Z = forward, translation); `hero`: his feet; `skip`: an entity the ray goes through (the vehicle on his web).
inline Point point(World& world, const Mat4& camera, const Vec3& hero, int skip, float speed = kPersonSpeed, float drag = kPersonDrag, int keep = 0) {
    const Vec3 c{camera.r[3].x, camera.r[3].y, camera.r[3].z};
    Vec3 f{camera.r[2].x, camera.r[2].y, camera.r[2].z};
    const float fl = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    f = fl > 1e-5f ? Vec3{f.x / fl, f.y / fl, f.z / fl} : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 ahead = flat(f);
    Point p;
    p.at = {hero.x + ahead.x * kDefaultDistance, hero.y + kChestHeight, hero.z + ahead.z * kDefaultDistance};
    // Beyond the hero: from where the ray passes his chest's plane, not from the camera behind him.
    const float t0 = std::fmax((hero.x - c.x) * f.x + (hero.y + kChestHeight - c.y) * f.y + (hero.z - c.z) * f.z, 0.0f);
    Vec3 from{c.x + f.x * t0, c.y + f.y * t0, c.z + f.z * t0};
    const Vec3 to{c.x + f.x * kRayLength, c.y + f.y * kRayLength, c.z + f.z * kRayLength};
    for (int i = 0; i < 4; ++i) {
        RayHit h{};
        if (!world.ray(from, to, h)) break;
        if (skip && h.entity == skip) {  // the thing he carries: look through it
            from = {h.pos.x + f.x * kSkipStep, h.pos.y + f.y * kSkipStep, h.pos.z + f.z * kSkipStep};  // past its body: a ray that starts inside a box may find it again
            continue;
        }
        if (std::hypot(h.pos.x - hero.x, h.pos.z - hero.z) >= kMinDistance) p.at = h.pos, p.hit = true;
        break;
    }
    // A person or vehicle in the middle of the picture wins over the ray's hit when it is nearer than it (and over the default point).
    Point t;
    if (pick(world, c, f, hero, skip, keep, speed, drag, &t) && (!p.hit || std::hypot(t.at.x - hero.x, t.at.z - hero.z) < std::hypot(p.at.x - hero.x, p.at.z - hero.z))) return t;
    return p;
}

// Where a launch of `speed` m/s at `pitch` (rad) is, `dist` metres on horizontally, relative to its launch height, under gravity and a linear drag `drag` (1/s: v' = -drag * v - g):
// the height, or -1e9 when the drag stops it short of `dist`.
inline double heightAt(double speed, double pitch, double dist, double drag) {
    const double vx = speed * std::cos(pitch), vy = speed * std::sin(pitch), g = kGravity;
    if (drag < 1e-6) {
        const double t = dist / vx;
        return vy * t - 0.5 * g * t * t;
    }
    const double r = 1.0 - drag * dist / vx;
    if (!(r > 1e-9)) return -1e9;
    const double e = r, t = -std::log(r) / drag;  // e = exp(-drag * t)
    return (vy + g / drag) * (1.0 - e) / drag - g * t / drag;
}

// The upward angle (rad) at which a launch of `speed` m/s from a point reaches the point `dist` metres away horizontally and `rise` metres higher, under gravity and the drag
// of the thing in the air (the thrown person's ragdoll and a thrown car lose speed in GTA: a flight without it falls short): the flatter of the two arcs that arrive. Out of
// reach: the angle at which it gets nearest to the height (the longest throw's) (`reached` false).
inline float pitch(float speed, float dist, float rise, float drag, bool* reached = nullptr) {
    constexpr double lo = -1.0, hi = 1.3, step = 0.005;
    const auto miss = [&](double a) { return heightAt(speed, a, dist, drag) - rise; };
    double best = lo, bestMiss = -1e30, prev = miss(lo), prevA = lo;
    bool ok = false;
    double found = lo;
    for (double a = lo + step; a <= hi; a += step) {
        const double m = miss(a);
        if (prev < 0.0 && m >= 0.0) {  // the first crossing from below: the flatter arc
            double l = prevA, h = a;
            for (int i = 0; i < 40; ++i) {
                const double mid = 0.5 * (l + h);
                (miss(mid) < 0.0 ? l : h) = mid;
            }
            found = 0.5 * (l + h), ok = true;
            break;
        }
        if (m > bestMiss) bestMiss = m, best = a;
        prev = m, prevA = a;
    }
    if (reached) *reached = ok && dist > 1e-3f;
    return float(ok ? found : best);
}

inline Vec3 velocity(const Vec3& heading, float pitchRad, float speed) {
    const float c = std::cos(pitchRad);
    return {heading.x * speed * c, speed * std::sin(pitchRad), heading.z * speed * c};
}

}  // namespace msm2host::throwaim

// The vehicle the web throw's hold (Triangle on a vehicle) picks, OURS (MSM2 picks no vehicle: its L1 + R1 target is a throwable object). The user, playing with a pad: 2026-10-14
// "the range for grabbing and swinging is still too low", 2026-10-15 "i cant really do it on helis in the real game since they're so high up. make it easier to get helis with this".
//   - A vehicle is picked by the angle between the camera's forward and the line from the camera to its origin (an aircraft: less the angle its own radius subtends, at most
//     kAircraftBonusDeg, a big rotor disc is easier to aim at), against the cone of its class: a ground vehicle kCarConeDeg (20 degrees, as before) within kCarReach (60 m, was 45 m from the camera), an aircraft (a helicopter or a
//     plane) kAircraftConeDeg (40 degrees: the camera looks down at Trevor, so a helicopter high above him is near the top edge of the picture, 20 degrees above the view axis, or
//     off it) within kAircraftReach (170 m from the hero, in 3-D: a helicopter 100 m up and 120 m away is 156 m).
//   - In the air (the hero off the ground) a car's cone is kCarAirConeDeg (12 degrees): Triangle there is also the web wings, and a car anywhere in a 20 degree cone of a camera that
//     looks down at the street would take the wings' press.
//   - The winner is the lowest angle / cone, so an aircraft that fills the cone's edge does not beat a car near the middle, and an aircraft near the middle beats a car near its edge.
// Distances are from the hero; angles from the camera. Header only: tests/host/vehiclepick_host.cpp.
#pragma once
#include <cmath>
#include <vector>

#include "coords.h"

namespace msm2host::vehiclepick {

inline constexpr float kCarReach = 60.0f, kAircraftReach = 170.0f;
inline constexpr float kCarConeDeg = 20.0f, kCarAirConeDeg = 12.0f, kAircraftConeDeg = 40.0f, kAircraftBonusDeg = 10.0f;

struct Candidate {
    int id = 0;
    GVec pos{};            // the vehicle's origin
    bool aircraft = false; // a helicopter or a plane
    float radius = 0.0f;   // half its longer horizontal side (the model box)
};

// The id of the picked candidate, 0 for none. `hero` the hero's position, `eye` / `dir` the camera's position and forward (unit).
inline int pick(const GVec& hero, const GVec& eye, const GVec& dir, const std::vector<Candidate>& candidates, bool airborne = false) {
    constexpr float kDeg = 0.017453293f;
    int best = 0;
    float bestScore = 1.0f;
    for (const Candidate& c : candidates) {
        const float hx = c.pos.x - hero.x, hy = c.pos.y - hero.y, hz = c.pos.z - hero.z;
        const float reach = c.aircraft ? kAircraftReach : kCarReach;
        if (hx * hx + hy * hy + hz * hz > reach * reach) continue;
        const float dx = c.pos.x - eye.x, dy = c.pos.y - eye.y, dz = c.pos.z - eye.z;
        const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!(l > 1.0f)) continue;
        float cosine = (dx * dir.x + dy * dir.y + dz * dir.z) / l;
        cosine = cosine > 1.0f ? 1.0f : cosine < -1.0f ? -1.0f : cosine;
        float bonus = c.aircraft ? std::atan(c.radius / l) : 0.0f;
        bonus = bonus > kAircraftBonusDeg * kDeg ? kAircraftBonusDeg * kDeg : bonus;
        const float angle = std::acos(cosine) - bonus;
        const float score = (angle > 0.0f ? angle : 0.0f) / ((c.aircraft ? kAircraftConeDeg : airborne ? kCarAirConeDeg : kCarConeDeg) * kDeg);
        if (score < bestScore || (best == 0 && score <= 1.0f)) best = c.id, bestScore = score;
    }
    return best;
}

}  // namespace msm2host::vehiclepick

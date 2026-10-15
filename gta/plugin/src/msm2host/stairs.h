// [ours] Smooth stairs for the hosted hero on foot. MSM2's mover follows every tread of a staircase (the ported mover eases a rise to the
// ground at its settle rate and takes a drop at once, port/mover/standard.cpp GroundState): at walking speed the body climbs 0.22 m in
// 0.2 s, stands for 0.4 s, climbs again, and a descent does the same; the follow camera's target takes the same pulses. MSM2's own maps
// have ramps where GTA has real steps, so MSM2 never showed it, and GTA smooths its own peds. The user, 2026-10-13: "stairs have trevor
// snap up and down on them, it is not smooth go up or down like either game".
//
// The placement (and the camera's view of the hero) is lifted by `lift()` metres along up: the mover's own position is untouched (the
// next frame starts from it, Ported subtracts the lift from the ped it observes). While the hero stands on the mover's ground and
// moves, the height he is drawn at is the ground height smoothed over his path: the first-hit heights of rays dropped at 11 points
// within half a metre ahead of and behind him along his motion, weighted by a triangle, those that are walkable, outward from the one under him
// while neighbours differ by no more than a riser. A staircase's smoothed height is a ramp through the middle of its treads (feet within half a rise of a tread), a
// ramp or flat ground its own height (the window is symmetric, so the lift is zero), and a ledge or a drop leaves the rays beyond it out
// (a rise of more than a riser ends the window). Standing still the lift settles to nothing after the mover has finished its own ease, so a stop settles the feet on the
// tread; in the air or in any other state it decays at once, so a jump or a fall starts from the mover's height.
#pragma once

#include "traversal.h"

namespace msm2host {

class StairSmoother {
public:
    // The rays: this many points each side of the hero's, kSpacing apart, from kReachUp above his feet to kReachDown below them.
    static constexpr int kSide = 20;
    static constexpr float kSpacing = 0.03f;
    // The triangle's half width (weight 1 - |s| / kTriangle): the outermost points count a sixth.
    static constexpr float kTriangle = 0.65f;
    static constexpr float kReachUp = 0.7f, kReachDown = 0.7f;
    // A ray counts when its surface is walkable (normal y), no more than kMaxRiser from its neighbour towards him (a stair's rise, GTA's
    // are 0.15-0.25 m) and no more than kMaxStep from the ground under him (a staircase's slope over the window).
    static constexpr float kMinNormalY = 0.6f;
    static constexpr float kMaxRiser = 0.28f, kMaxStep = 0.5f;
    static constexpr int kMissed = 3;  // rays without a hit in a row that end the window
    // A staircase in the window: kMinRisers rises of one direction of at least kMinRiser each (adjacent rays closer than kFlat are level),
    // and for kHold seconds after the last frame that saw one (the window's end at a staircase's first and last tread).
    // A stair slope (World::stairs) more than kProxyGap over the tread under him counts as a staircase at once.
    static constexpr float kProxyGap = 0.004f;
    static constexpr int kMinRisers = 3;
    static constexpr float kMinRiser = 0.08f, kFlat = 0.02f, kHold = 0.3f;
    // The smoothing's weight comes in and goes out over these (s).
    static constexpr float kBlendIn = 0.25f, kBlendOut = 0.25f;
    // The lift never exceeds this: the mover hovers 0.25 .. 0.57 m over the treads going down a 34 degree slope at a run (live, 285,-300), and a cap of
    // 0.3 m left the drawn body on the mover's own 4 .. 10 cm pulses there.
    static constexpr float kMaxLift = 0.6f;
    // The drawn height follows the window's mean over this distance of travel (m; the time is that over his speed, within kFollowMin ..
    // kFollowMax s): it smooths the steps the rays' crossing of a riser makes without lagging on a slope by more than 5 cm. The lift
    // decays with kDecay (s) when it does not apply.
    static constexpr float kFollowDistance = 0.06f, kFollowMin = 0.017f, kFollowMax = 0.12f, kDecay = 0.06f;
    // Going down, the follow takes at least this long (below).
    static constexpr float kDescendFollowMin = 0.07f;
    // Standing still the lift settles at kSettle m/s once the mover's own height moves slower than kSettled m/s.
    static constexpr float kSettle = 0.35f, kSettled = 0.05f;
    // The run graph's slope variable (degrees) is held to this on stairs (Ported::stairSlopeVar).
    static constexpr float kStairSlope = 0.0f;
    // Climbing, the drawn body is raised by g_stairsRaise (m) times the grade of the mover's path (rise over run, filtered over kClimbFollow s, 0 going
    // down): the toes are ahead of the body over higher treads, and the ramp through the treads' middles with GTA's flat-ground clips (no leg IK) puts
    // the lower toe a median 8 .. 15 cm into the treads (GTA's own Trevor: 7 .. 9 cm over). Swept live on the long stairs (grade 0.5, 0.14 m brought the
    // lower toe to +4 cm median) and 285,-300 (grade 0.73, 0.10 m left -6 cm): 0.28 m per unit of grade.
    // Going down the body is raised by kDescendRaise per unit of grade: the trailing toe is over the tread above the body's ramp (the lower toe a
    // median 0 .. 2 cm over the tread, 35 % of the frames more than 5 cm into it; GTA's own Trevor 5 .. 11 cm over, never in).
    static constexpr float kClimbFollow = 0.15f, kClimbRaise = 0.28f, kDescendRaise = 0.12f;
    // The raise comes and goes no faster than this (m/s: 4 mm a frame, under the walk's own climb of 6 mm): faster it is a step at a staircase's entry.
    static constexpr float kRaiseRate = 0.25f;
    // The weight of the smoothed height by horizontal speed (m/s): none below kStill, all from kMoving.
    static constexpr float kStill = 0.1f, kMoving = 0.3f;

    struct Frame {
        float dt;
        Vec3 feet;      // the mover's position (the feet), MSM2 space
        bool standing;  // Ground state, the mover on its ground
    };
    // The lift of this frame (m along up).
    float frame(const Frame& f, World& world);
    float lift() const { return lift_; }
    // A staircase is in his window (the smoothing's blend is on).
    bool onStairs() const { return blend_ > 0.0f; }
    // The last frame's inputs to the lift, for the harness's stairs_trace (main.cpp): the window's mean height, the height under him, the
    // rises counted up and down, the blend, and the weight of his speed.
    struct Debug {
        float mean = 0.0f, under = 0.0f, blend = 0.0f, weight = 0.0f;
        int up = 0, down = 0;
        bool proxied = false;
    };
    const Debug& debug() const { return debug_; }
    void reset() { *this = StairSmoother{}; }

private:
    float decay(float dt);

    float lift_ = 0.0f;
    Debug debug_;
    Vec3 prev_{};
    bool havePrev_ = false;
    Vec3 dir_{};
    bool haveDir_ = false;
    float sinceStairs_ = 1e9f;
    float blend_ = 0.0f;  // 0 .. 1: how much of the stairs' smoothing is on
    float grade_ = 0.0f;  // the mover's rise over run, filtered over kClimbFollow
    float raise_ = 0.0f;  // the climbing raise now (m), rate limited
};

}  // namespace msm2host

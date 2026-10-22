// The thing on the web of HostWebWhip's web throw (webwhip.h, docs/re/web-yank.md "Round eleven"): a vehicle, or an unarmed ped. MSM2's hero state (HeroStateWebYankAndThrow)
// is the same for the weapon of the whip, for a throwable object and for a bot: its hit test starts the target's WebAttachedMotion (0xb21e790), which carries the target on
// the hero's web until the throw clip's release; in the whip's takes that place is the hero pose's igLoc_RT_webEnd (whipweapon.h). MSM2 has no vehicle on a web and no take
// of a bot or an object on one, so the path here is OURS, built on that one fact:
//   - Line: the web is on the target and it stays where it is (the state's line fire and its hold, phases 0 and 1);
//   - Pull: from the hit test, from where it was to the circle. A person: over the state's own yank duration (+0x344), along the bearing it was taken at (an ease of ours).
//     A vehicle: a yank (the user, 2026-10-22: "for heli, it coming closer is way too boring and same-y ... it just moves in a straight line towards trevor at like 10 meters per
//     second ... it feels bad"): a jerk on the line (the drop starts at 2.5 times its mean speed, the reel-in at 1.5), the thing falls like a pendulum on the line (faster than it is reeled in, so it bows below the chord), sweeping
//     round him as it comes (it arrives on the way the circle goes), in under a second whatever the distance (vehiclePull), reacting to the jerk (lean, tumble, tail swing:
//     `lean`, `turn`; the line's strain before it). The circle's radius and height are the pose's right web end seen from the hero (its distance and height; a vehicle's radius is pushed out until its near side is
//     kClear from him and its underside kLift over his feet: a tank or a helicopter circles at its half length plus kClear, a car at about 5 m). A ped is never
//     farther from him than where it was taken;
//   - Carry: a circle about the hero, OURS: constant radius and height, its bearing starting where the pull ended and advancing in one sense only (kSense, the sense
//     the pose's web end sweeps through the throw clip). The pose's web end is NOT followed: it wanders through the spin clip (the hero turns 47 degrees a loop on his
//     root, the arm swings the rest) and a target on it jitters and hangs on one side (the user's notes on the clip, 2026-10-13). In the spin phase (3) the bearing advances one
//     turn per loop of the spin clip, by the clip's own phase (so the speed gains with the loops as MSM2's spin rate does); in the throw phase (4) it goes on to the
//     release at the throw clip's time to +0x348, ending where the tangent of the circle is the heading from the release place to the aim point (throwaim.h; the heading depends
//     on the place, which depends on the heading: releaseHeading iterates), so the target leaves toward what the player looks at, from the hero's side;
//     The air throw's person is the exception (followEnd): MSM2's air throw clips (aggro_airattack_sling_toss*) author ONE web end for both hands, 1.4 .. 2.3 m from them
//     all through the clip, whose path is a loop in the hero's own vertical plane (behind him and over his head, as he turns over); a ring about him that is level does not
//     go with that animation (the user, 2026-10-22: "the web doesn't go with the animation, it just goes through trevor"), the line from the hand crossed his body
//     for a quarter of the throw. So the person is held on the live web end from the end of the pull to the release (the pelvis on igLoc_RT_webEnd, MSM2's own rule for the
//     ground whip's bot, web-yank.md round twelve), and the line, from the hand to the person, is the clip's own web.
//   - Thrown: the state's release (the throw clip's time past +0x348): HostWebWhip lets it go.
// The world moves a vehicle to that place by velocity (World::carryMove), so what it meets on the way is hit by the world's physics; `turn` is the place's angular
// speed about the hero, which the world gives the vehicle as its own spin (it keeps the same side to him). MSM2 space; no state beyond the stage.
#pragma once
#include <cmath>

#include "msm2/math.h"
#include "throwaim.h"
#include "traversal.h"

namespace msm2host {

struct WhipCarry {
    enum class Stage { None, Line, Pull, Carry, Thrown };

    // OURS (the header's list): metres between the hero and the target's near side, the underside's height over his feet, and the throw of a vehicle: m/s along the
    // state's throw direction at a kinetic multiplier of 1 and the angle above the horizontal (CrossGame's old spin threw at 42 m/s with 7 m/s up).
    static constexpr float kClear = 2.5f, kLift = 0.8f;
    static constexpr float kThrowSpeed = 42.0f, kThrowPitch = 0.165f;
    static constexpr float kTurnMax = 12.0f;  // rad/s: the cap of the spin handed to the vehicle
    // OURS (the user, 2026-10-15: "make it easier to get helis with this and think about how it looks when i'm on the ground and it do that to something so high above me"): the pull
    // of a far thing takes longer than the state's yank duration (+0x344, 0.5 s for a car 17 m away), or it would cross 100 m in half a second: beyond kPullNear (20 m) from the
    // circle the pull takes kPullExtra more seconds per metre ("1 / kPullSpeed" below 120 m/s of mean speed), at most kPullExtraMax (0.9 s), so a helicopter 150 m away arrives in
    // 1.4 s at a mean 110 m/s (the smoothstep's peak is 1.5 times it) and one 40 m away in 0.67 s. The state goes on with its own phases meanwhile (the spin starts while it is
    // still coming in); the circle begins when the pull ends.
    static constexpr float kPullNear = 20.0f, kPullSpeed = 120.0f, kPullExtraMax = 0.9f;
    // OURS, the vehicle's yank (the user, 2026-10-22; the header's Pull): the pull takes kYankBase + gap / kYankPerM seconds when the gap (its distance to the circle) is past kPullNear, at most kYankMax, else the state's yank duration:
    // 0.60 s from 40 m, 0.80 s from 80 m, 1.0 s from 120 m, at most 1.1 s. The jerk: the drop's slope at the start in mean speeds (kJerk), the reel-in's kReel; the thing falls faster than it is reeled in, so it bows below the chord. The sweep round him: kSweepPerM rad a metre of gap, at most kSweepMax.
    static constexpr float kYankBase = 0.40f, kYankPerM = 200.0f, kYankMax = 1.1f, kJerk = 2.5f, kReel = 1.5f, kSweepPerM = 0.011f, kSweepMax = 0.9f;
    // OURS, the thing's reaction (rad, rad/s, Hz): its top leans toward him and swings back as a damped oscillation of the line's jerk (lean kLeanAircraft / kLeanCar, kLeanDamp a
    // second, kLeanHz), a car also tumbles kCarTurns turns end over end on the way in, an aircraft's tail swings (kTailSwing rad/s at the jerk, the same damping). Before the jerk the
    // line strains: a tremor of kStrainHz growing to kStrainAmp (aircraft) / kStrainAmpCar rad over kStrainRise s of the hold.
    static constexpr float kLeanAircraft = 0.5f, kLeanCar = 0.8f, kLeanDamp = 3.0f, kLeanHz = 2.2f, kCarTurns = 1.25f, kTailSwing = 4.0f;
    static constexpr float kStrainHz = 7.0f, kStrainAmp = 0.10f, kStrainAmpCar = 0.05f, kStrainRise = 1.2f;
    // OURS: the bearing (atan2(x, z) seen from the hero) falls through the pose's sweep: from the front to the hero's left (+x to -x), as the target goes on the circle.
    static constexpr float kSense = -1.0f;
    // OURS: the air throw's person is on the web end by the time the throw clip's loop starts (the intro is 7 frames, the clip's first quarter second brings the web end to the
    // front): its pull takes at most kEndPullMax seconds, whatever the state's yank duration (0.86 s from 25 m).
    static constexpr float kEndPullMax = 0.40f;
    // OURS: the air throw's person never comes nearer the hero's middle (kBodyMid over his actor) than kBodyClear: the pull runs straight from below him to the web end behind
    // and over his head, and the clip's web end itself passes 0.3 m from his torso, which a person's body (not a hydrant's) went through (the lead's look at awroof: their legs and
    // torsos overlapped for 4 frames). Pushed straight out from his middle; the line still ends on the person.
    static constexpr float kBodyClear = 1.0f, kBodyMid = 0.9f;
    static constexpr float kOmegaMax = 24.0f;  // rad/s: the fastest the circle is run to meet the aim at the release (a spin at 3 loops a second is 18.8)
    static constexpr float kTwoPi = 6.2831853f;

    Stage stage = Stage::None;
    bool person = false;
    float half = 0.0f, halfHeight = 0.0f;  // World::Carryable's
    Vec3 start{}, pos{};                   // where the pull began, the target's place this frame
    float tPull = 0.0f;
    float pullLength = 0.0f;               // the pull's duration: the state's yank duration and the extra for a far thing
    float azimuth = 0.0f, turn = 0.0f;     // the place's angle about the hero (atan2(x, z)) and its speed, rad/s
    bool started = false;                  // the pull's polar frame about the hero is taken
    float r0 = 0.0f, y0 = 0.0f, a0 = 0.0f; // where the pull began, seen from the hero: distance, height, bearing
    float radius = 0.0f, height = 0.0f;    // the circle
    float omega = 0.0f;                    // |rad/s| of the last frame's advance
    float minTurn = 0.0f;                  // the least it goes round him in the throw phase (rad): the air throw has no spin phase before it (webwhip.cpp kAir*)
    bool followEnd = false;                // a person in the air throw: the pull ends on, and the carry stays on, the pose's right web end (see the header's Carry)
    bool aircraft = false;                 // a helicopter or plane: its reaction is a lean and a tail swing, a car's a lean and a tumble
    float sweep = 0.0f;                    // the vehicle's pull: the bearing it sweeps through on the way in (rad, in the circle's sense)
    float tLine = 0.0f;                    // the time the line has strained (stage Line)
    float lean = 0.0f;                     // the reaction this frame: rad/s its top tips toward the hero (negative: away) ..
    Vec3 toward{};                         // .. the horizontal unit vector from the thing to him
    bool jerked = false;                   // the pull's first frame: the jerk (the camera's shake)
    uint8_t prevPhase = 255;
    float prevClip = 0.0f;                 // layer 0's clip phase last frame
    bool throwing = false;                 // the throw phase's plan is made
    float remaining = 0.0f, goalPrev = 0.0f;  // the angle still to go to the release (in the sense of the circle), and the goal bearing last frame
    int aimIterations = 0;                 // releaseHeading's iterations and the angle (rad) the last one still changed the heading by, for the log
    float aimResidual = 0.0f;

    struct In {
        float dt = 0.0f;
        Mat4 hero{};                   // the hero's actor matrix
        const Mat4* webEnd = nullptr;  // igLoc_RT_webEnd on the pose times the actor matrix (world); null: the pose has none
        uint8_t phase = 0;             // the state's phase (+0x2fc)
        float pullTime = 0.0f;         // the state's yank duration (+0x344)
        float clipPhase = 0.0f;        // layer 0's clip time / its duration
        float releaseIn = -1.0f;       // phase 4: seconds of play until the clip reaches the release (+0x348), < 0 unknown
        Vec3 aim{};                    // the throw's heading (horizontal, unit; zero: the hero's facing)
        Vec3 aimPoint{};               // the throw's aim point (throwaim.h); with hasAimPoint the release heading is from the circle's release place to it, else `aim`
        bool hasAimPoint = false;
    };

    // The web is on the target (the state's request).
    void line(bool isPerson, float halfSize, float halfH, const Vec3& at, bool isAircraft = false, float turnAtLeast = 0.0f) {
        *this = {};
        minTurn = turnAtLeast;
        stage = Stage::Line;
        person = isPerson, half = halfSize, halfHeight = halfH, aircraft = isAircraft;
        start = pos = at;
    }
    // The state's hit test: the pull begins from where the target is.
    void attach(const Vec3& at) {
        if (stage != Stage::Line) return;
        stage = Stage::Pull;
        start = pos = at;
        tPull = 0.0f;
    }
    bool carried() const { return stage == Stage::Pull || stage == Stage::Carry; }

    // The circle's radius and height this frame: the pose's right web end seen from the hero (distance, height), a vehicle's pushed out and up to clear him.
    void circle(const In& in, float* r, float* y) const {
        const Vec3 fwd{in.hero.r[2].x, 0.0f, in.hero.r[2].z};
        const Vec3 o{in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z};
        const Vec3 d = in.webEnd ? Vec3{in.webEnd->r[3].x - o.x, in.webEnd->r[3].y - o.y, in.webEnd->r[3].z - o.z} : Vec3{fwd.x * 1.5f, 1.5f, fwd.z * 1.5f};
        const float lh = std::sqrt(d.x * d.x + d.z * d.z);
        *r = person ? lh : std::fmax(lh, half + kClear);
        *y = person ? d.y : std::fmax(d.y, halfHeight + kLift);
    }

    // The bearing at which the circle's tangent, in its sense, is `aim`: a target let go there flies along it.
    static float releaseBearing(const Vec3& aim) { return std::atan2(-kSense * aim.z, kSense * aim.x); }
    // OURS: the horizontal heading (unit) a target let go on the circle about `o` (radius `radius`) at the bearing whose tangent is that heading has toward the aim point.
    // The heading is from the release place to the point; the place is where the heading's tangent is: iterated from the heading seen from the hero (the circle is
    // small against the distance, so each pass shrinks the change by about radius / distance); stops when a pass changes it by less than 1e-5 rad or after 16.
    static Vec3 releaseHeading(const Vec3& o, float radius, const Vec3& point, int* iterations = nullptr, float* residual = nullptr) {
        const auto toward = [&](const Vec3& from) {
            const float dx = point.x - from.x, dz = point.z - from.z, l = std::sqrt(dx * dx + dz * dz);
            return l > 1e-3f ? Vec3{dx / l, 0.0f, dz / l} : Vec3{0.0f, 0.0f, 0.0f};
        };
        Vec3 h = toward(o);
        float change = 0.0f;
        int n = 0;
        if (h.x != 0.0f || h.z != 0.0f) {
            for (; n < 16; ++n) {
                const float a = releaseBearing(h);
                const Vec3 next = toward({o.x + radius * std::sin(a), o.y, o.z + radius * std::cos(a)});
                if (next.x == 0.0f && next.z == 0.0f) break;
                change = std::fabs(h.x * next.z - h.z * next.x);  // the sine: an acos of two unit vectors this close is only good to 3e-4 in float
                h = next;
                if (change < 1e-5f) {
                    ++n;
                    break;
                }
            }
        }
        if (iterations) *iterations = n;
        if (residual) *residual = change;
        return h;
    }
    static float wrapPi(float a) { return a - kTwoPi * std::floor((a + 3.14159265f) / kTwoPi); }
    static float wrap2Pi(float a) { return a - kTwoPi * std::floor(a / kTwoPi); }

    // The vehicle's pull (ours, the header's Pull): its duration from its distance to the circle, `stateTime` the state's yank duration for the near ones.
    static float vehiclePull(float gap, float stateTime) { return gap > kPullNear ? std::fmin(std::fmax(kYankBase + gap / kYankPerM, 0.45f), kYankMax) : stateTime; }
    // `p` pushed straight out from the hero's middle to kBodyClear (the air throw's person, followEnd).
    static Vec3 clearOf(const In& in, const Vec3& p) {
        const Vec3 c{in.hero.r[3].x, in.hero.r[3].y + kBodyMid, in.hero.r[3].z};
        const float dx = p.x - c.x, dy = p.y - c.y, dz = p.z - c.z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (l >= kBodyClear) return p;
        if (l < 1e-4f) return {c.x, c.y + kBodyClear, c.z};
        const float k = kBodyClear / l;
        return {c.x + dx * k, c.y + dy * k, c.z + dz * k};
    }
    static float smoother(float u) { return u * u * u * (u * (6.0f * u - 15.0f) + 10.0f); }
    // A cubic Hermite from 0 to 1 whose slope at 0 is `slope` and at 1 is 0 (slope 0 is the smoothstep; 2.5: a jerk at the start, a soft arrival).
    static float hermite(float u, float slope) { return u * (slope + u * (3.0f - 2.0f * slope + u * (slope - 2.0f))); }
    // The reaction of the thing to the jerk this frame (the header's Pull), on the pull's progress `u` and time `t`: `lean` and `turn` (the tail swing), the direction it leans
    // toward the hero. A damped oscillation e^-kt sin(wt) of amplitude A: its rate is the derivative.
    void react(const In& in, float u, float t) {
        const Vec3 o{in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z};
        const float dx = o.x - pos.x, dz = o.z - pos.z, l = std::sqrt(dx * dx + dz * dz);
        toward = l > 1e-3f ? Vec3{dx / l, 0.0f, dz / l} : Vec3{0.0f, 0.0f, 1.0f};
        const float w = kTwoPi * kLeanHz, e = std::exp(-kLeanDamp * t);
        const float amp = aircraft ? kLeanAircraft : kLeanCar;
        lean = amp * e * (w * std::cos(w * t) - kLeanDamp * std::sin(w * t));
        turn = 0.0f;
        if (aircraft) turn = kSense * kTailSwing * e * std::cos(w * t);
        else lean += kTwoPi * kCarTurns / (pullLength > 1e-3f ? pullLength : 1.0f) * 6.0f * u * (1.0f - u);  // its mean is kCarTurns turns over the pull
    }
    // The line's strain before the jerk (stage Line, a vehicle): a tremor of the thing, growing. Call once a frame with the hero's matrix and the thing's place.
    void strain(float dt, const Mat4& hero, const Vec3& at) {
        lean = 0.0f;
        if (stage != Stage::Line || person) return;
        tLine += dt;
        const float dx = hero.r[3].x - at.x, dz = hero.r[3].z - at.z, l = std::sqrt(dx * dx + dz * dz);
        toward = l > 1e-3f ? Vec3{dx / l, 0.0f, dz / l} : Vec3{0.0f, 0.0f, 1.0f};
        const float amp = aircraft ? kStrainAmp : kStrainAmpCar, a = (0.2f + 0.8f * std::fmin(tLine / kStrainRise, 1.0f)) * amp, w = kTwoPi * kStrainHz;
        lean = a * w * std::cos(w * tLine);
    }

    // One frame, after the state's step and the graph advance.
    void step(const In& in) {
        if (!carried()) return;
        const Vec3 o{in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z};
        Vec3 aim{in.aim.x, 0.0f, in.aim.z};
        float al = std::sqrt(aim.x * aim.x + aim.z * aim.z);
        if (!(al > 1e-4f)) aim = {in.hero.r[2].x, 0.0f, in.hero.r[2].z}, al = std::sqrt(aim.x * aim.x + aim.z * aim.z);
        aim = al > 1e-4f ? Vec3{aim.x / al, 0.0f, aim.z / al} : Vec3{0.0f, 0.0f, 1.0f};
        float adv = 0.0f;
        if (stage == Stage::Pull) {
            if (!started) {
                started = true;
                r0 = std::hypot(start.x - o.x, start.z - o.z), y0 = start.y - o.y;
                a0 = r0 > 1e-3f ? std::atan2(start.x - o.x, start.z - o.z) : std::atan2(aim.x, aim.z);
            }
            float rt, yt;
            circle(in, &rt, &yt);
            const bool onEnd = followEnd && person && in.webEnd;
            const float gap = std::hypot(r0 - rt, y0 - yt);
            if (tPull == 0.0f) {  // the duration is fixed at the first frame, from where the thing is then
                if (person) {
                    pullLength = in.pullTime + std::fmin(std::fmax(gap - kPullNear, 0.0f) / kPullSpeed, kPullExtraMax);
                    if (followEnd) pullLength = std::fmin(pullLength, kEndPullMax);
                } else {
                    pullLength = vehiclePull(gap, in.pullTime), sweep = std::fmin(gap * kSweepPerM, kSweepMax);
                }
                jerked = !person;
            } else {
                jerked = false;
            }
            tPull += in.dt;
            const float u = pullLength > 1e-4f ? std::fmin(tPull / pullLength, 1.0f) : 1.0f;
            float r, y, a = a0;
            if (person) {
                const float e = u * u * (3.0f - 2.0f * u);
                r = r0 + (rt - r0) * e, y = y0 + (yt - y0) * e;
                if (r > r0) r = r0;  // the web end of the yank clip starts farther out than a near ped: it is pulled in only
            } else {
                r = r0 + (rt - r0) * hermite(u, kReel), y = y0 + (yt - y0) * hermite(u, kJerk);
                a = a0 + kSense * sweep * smoother(u);
            }
            pos = {o.x + r * std::sin(a), o.y + y, o.z + r * std::cos(a)};
            if (onEnd) {  // the pull's end is the live web end: it goes on there, where the clip puts it, without a step
                const float e = u * u * (3.0f - 2.0f * u);
                const Vec3 end{in.webEnd->r[3].x, in.webEnd->r[3].y, in.webEnd->r[3].z};
                pos = clearOf(in, {start.x + (end.x - start.x) * e, start.y + (end.y - start.y) * e, start.z + (end.z - start.z) * e});
            }
            if (!person) react(in, u, tPull);
            if (u >= 1.0f && in.phase >= 3) {
                stage = Stage::Carry;
                radius = r, height = y;
                azimuth = a;
                omega = 0.0f;
                throwing = false;
                prevPhase = 255;
                lean = 0.0f;
            }
        } else if (followEnd && person && in.webEnd) {
            pos = clearOf(in, {in.webEnd->r[3].x, in.webEnd->r[3].y, in.webEnd->r[3].z});
            azimuth = std::atan2(pos.x - o.x, pos.z - o.z);
            omega = 0.0f;
            prevPhase = in.phase, prevClip = in.clipPhase;
        } else {
            if (in.phase == 3) {
                if (prevPhase == 3) {  // one turn per loop of the spin clip, by its phase
                    float dp = in.clipPhase - prevClip;
                    if (dp < 0.0f) dp += 1.0f;
                    adv = kTwoPi * dp;
                }
            } else if (in.phase >= 4) {
                Vec3 rel = aim;
                if (in.hasAimPoint) {
                    const Vec3 h = releaseHeading(o, radius, in.aimPoint, &aimIterations, &aimResidual);
                    if (h.x != 0.0f || h.z != 0.0f) rel = h;
                }
                const float goal = releaseBearing(rel);
                if (!throwing) {  // the plan: the turns to make so the mean speed goes on as it was
                    throwing = true;
                    const float w = omega > 0.5f ? omega : kTwoPi;
                    const float tr = in.releaseIn > in.dt ? in.releaseIn : in.dt;
                    const float d0 = wrap2Pi(kSense * (goal - azimuth));
                    remaining = d0 + kTwoPi * std::fmax(0.0f, std::round((w * tr - d0) / kTwoPi));
                    if (remaining < minTurn) remaining += kTwoPi * std::ceil((minTurn - remaining) / kTwoPi);
                } else {
                    remaining = std::fmax(0.0f, remaining + kSense * wrapPi(goal - goalPrev));
                }
                goalPrev = goal;
                adv = (in.releaseIn > in.dt) ? remaining * in.dt / in.releaseIn : remaining;
                adv = std::fmin(std::fmin(adv, remaining), kOmegaMax * in.dt);
                remaining -= adv;
            }
            prevPhase = in.phase, prevClip = in.clipPhase;
            azimuth += kSense * adv;
            azimuth = wrapPi(azimuth);
            omega = in.dt > 0.0f ? adv / in.dt : 0.0f;
            pos = {o.x + radius * std::sin(azimuth), o.y + height, o.z + radius * std::cos(azimuth)};
        }
        if (stage == Stage::Carry) turn = std::fmin(std::fmax(kSense * omega, -kTurnMax), kTurnMax);
        else if (person) turn = 0.0f;  // a vehicle's pull has its tail swing (react)
    }

    // Where the web holds a carried ped: the place, upright, the forward toward the hero.
    Mat4 holdMatrix(const Mat4& hero) const {
        Vec3 f{hero.r[3].x - pos.x, 0.0f, hero.r[3].z - pos.z};
        const float l = std::sqrt(f.x * f.x + f.z * f.z);
        f = l > 1e-4f ? Vec3{f.x / l, 0.0f, f.z / l} : Vec3{0.0f, 0.0f, 1.0f};
        Mat4 m{};
        m.r[0] = {f.z, 0.0f, -f.x, 0.0f};
        m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
        m.r[2] = {f.x, 0.0f, f.z, 0.0f};
        m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
        return m;
    }

    // A vehicle's velocity at the release: along the horizontal direction `dir` (unit), `pitch` above it (throwaim.h's for the aim point; kThrowPitch without one),
    // kThrowSpeed times the kinetic multiplier.
    static Vec3 throwVelocity(const Vec3& dir, float kinetic, float pitch = kThrowPitch) { return throwaim::velocity(dir, pitch, kThrowSpeed * kinetic); }
};

}  // namespace msm2host

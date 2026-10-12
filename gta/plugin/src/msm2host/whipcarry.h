// The thing on the web of HostWebWhip's web throw (webwhip.h, docs/re/web-yank.md "Round eleven"): a vehicle, or an unarmed ped. MSM2's hero state (HeroStateWebYankAndThrow)
// is the same for the weapon of the whip, for a throwable object and for a bot: its hit test starts the target's WebAttachedMotion (0xb21e790), which carries the target on
// the hero's web until the throw clip's release; in the whip's takes that place is the hero pose's igLoc_RT_webEnd (whipweapon.h). MSM2 has no vehicle on a web and no take
// of a bot or an object on one, so the path here is OURS, built on that one fact:
//   - Line: the web is on the target and it stays where it is (the state's line fire and its hold, phases 0 and 1);
//   - Pull: from the hit test, over the state's own yank duration (+0x344), from where it was to its place on the web (an ease of ours);
//   - Carry: its place on the web each frame: the pose's right web end seen from the hero, pushed out along that direction until the target's near side is kClear from
//     him and up until its underside is kLift over his feet. A tank or a helicopter therefore circles him at its half length plus kClear, a car at about 5 m, whatever
//     the clip's own radius is. A ped: the web end itself, where the bot host puts its pelvis (MSM2's clip pair: the hunter's WebSling_Spin_Yank / _Spin are authored
//     against the hero's clips of the same classes with the "sync" joints of a synced pair, and aligned by them the bot's pelvis lies on the hero's RT_webEnd within
//     2 cm through both clips, the bot facing him: docs/re/web-yank.md "Round twelve"). During the pull a ped is never farther from him than where it was taken;
//   - Thrown: the state's release (the throw clip's time past +0x348): HostWebWhip lets it go.
// The world moves a vehicle to that place by velocity (World::carryMove), so what it meets on the way is hit by the world's physics; `turn` is the place's angular
// speed about the hero, which the world gives the vehicle as its own spin (it keeps the same side to him). MSM2 space; no state beyond the stage.
#pragma once
#include <cmath>

#include "msm2/math.h"
#include "traversal.h"

namespace msm2host {

struct WhipCarry {
    enum class Stage { None, Line, Pull, Carry, Thrown };

    // OURS (the header's list): metres between the hero and the target's near side, the underside's height over his feet, and the throw of a vehicle: m/s along the
    // state's throw direction at a kinetic multiplier of 1 and the angle above the horizontal (CrossGame's old spin threw at 42 m/s with 7 m/s up).
    static constexpr float kClear = 2.5f, kLift = 0.8f;
    static constexpr float kThrowSpeed = 42.0f, kThrowPitch = 0.165f;
    static constexpr float kTurnMax = 12.0f;  // rad/s: the cap of the spin handed to the vehicle (a clip change can move the web end's bearing in one frame)

    Stage stage = Stage::None;
    bool person = false;
    float half = 0.0f, halfHeight = 0.0f;  // World::Carryable's
    Vec3 start{}, pos{};                   // where the pull began, the target's place this frame
    float tPull = 0.0f;
    float azimuth = 0.0f, turn = 0.0f;     // the place's angle about the hero (atan2(x, z)) and its speed, rad/s
    bool hasAzimuth = false;

    struct In {
        float dt = 0.0f;
        Mat4 hero{};                   // the hero's actor matrix
        const Mat4* webEnd = nullptr;  // igLoc_RT_webEnd on the pose times the actor matrix (world); null: the pose has none
        uint8_t phase = 0;             // the state's phase (+0x2fc)
        float pullTime = 0.0f;         // the state's yank duration (+0x344)
    };

    // The web is on the target (the state's request).
    void line(bool isPerson, float halfSize, float halfH, const Vec3& at) {
        *this = {};
        stage = Stage::Line;
        person = isPerson, half = halfSize, halfHeight = halfH;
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

    // The target's place on the web this frame.
    Vec3 place(const In& in) const {
        const Vec3 o{in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z};
        const Vec3 fwd{in.hero.r[2].x, 0.0f, in.hero.r[2].z};
        Vec3 d = in.webEnd ? Vec3{in.webEnd->r[3].x - o.x, in.webEnd->r[3].y - o.y, in.webEnd->r[3].z - o.z} : Vec3{fwd.x, 1.5f, fwd.z};
        if (person) return {o.x + d.x, o.y + d.y, o.z + d.z};
        const float lh = std::sqrt(d.x * d.x + d.z * d.z);
        const Vec3 dir = lh > 0.05f ? Vec3{d.x / lh, 0.0f, d.z / lh} : fwd;
        const float r = std::fmax(lh, half + kClear), y = std::fmax(d.y, halfHeight + kLift);
        return {o.x + dir.x * r, o.y + y, o.z + dir.z * r};
    }

    // One frame, after the state's step and the graph advance.
    void step(const In& in) {
        if (!carried()) return;
        const Vec3 to = place(in);
        if (stage == Stage::Pull) {
            tPull += in.dt;
            const float s = in.pullTime > 1e-4f ? std::fmin(tPull / in.pullTime, 1.0f) : 1.0f;
            const float e = s * s * (3.0f - 2.0f * s);
            pos = start + (to - start) * e;
            if (person) {  // the web end of the yank clip starts farther out than a near ped: it is pulled in only
                const Vec3 o{in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z};
                const float far = std::hypot(start.x - o.x, start.z - o.z), now = std::hypot(pos.x - o.x, pos.z - o.z);
                if (now > far && now > 1e-4f) pos = {o.x + (pos.x - o.x) * (far / now), pos.y, o.z + (pos.z - o.z) * (far / now)};
            }
            if (s >= 1.0f && in.phase >= 3) stage = Stage::Carry;
        } else {
            pos = to;
        }
        const float a = std::atan2(pos.x - in.hero.r[3].x, pos.z - in.hero.r[3].z);
        float da = hasAzimuth ? a - azimuth : 0.0f;
        if (da > 3.14159265f) da -= 6.2831853f;
        if (da < -3.14159265f) da += 6.2831853f;
        turn = in.dt > 0.0f ? std::fmin(std::fmax(da / in.dt, -kTurnMax), kTurnMax) : 0.0f;
        azimuth = a, hasAzimuth = true;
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

    // A vehicle's velocity at the release: along the horizontal direction `dir` (unit), kThrowPitch above it, kThrowSpeed times the kinetic multiplier.
    static Vec3 throwVelocity(const Vec3& dir, float kinetic) {
        const float s = kThrowSpeed * kinetic, c = std::cos(kThrowPitch);
        return {dir.x * s * c, s * std::sin(kThrowPitch), dir.z * s * c};
    }
};

}  // namespace msm2host

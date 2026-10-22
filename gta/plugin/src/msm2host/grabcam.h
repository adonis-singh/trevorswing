// The camera of a far or high thing's web throw (HostWebWhip::requestObject on a vehicle): OURS, MSM2 has no original.
//
// What MSM2 does (docs/log/claude-helicam.md): nothing. HeroStateWebYankAndThrow has no camera callback of its own (its OnEnter / OnExit only start and end the combat camera's hit
// effects, docs/re/web-yank.md "The camera around a yank is the combat camera"), and the combat camera (Camera2::CombatCameraMover) that frames a fight is not hosted. So the
// follow camera, whose pitch the player set with the right stick to aim at a helicopter 60 m up, stays where it was: pitched 45 degrees up with its boom cut short by the
// ground to 1.5 m behind his back, looking at the sky. Trevor was below the picture and the helicopter, once it came down to his height, beside it (agheli2-20261022: both in the
// picture on 4 % of the frames from the press to the throw).
//
// What this does (the user, 2026-10-22, clip 19: "I can't fucking see anything in 19 because the camera angle is god awful"): from the web throw's entry to its release a camera that
// stands behind the hero, on the line from the thing through him, far enough back and high enough that Trevor, the thing and the circle it will swing on round him are all inside
// the lens (the lens widens when a wall holds the camera in), blended in from the player's camera and handed back to it through the camera system's own blend (HostCamera::
// activateFrom, as the finisher's anim camera does). The throw goes where this camera looks (throwaim.h: the shown camera), so the thing flies away from the camera, in the picture.
//   - frame(): the framing of one moment: for a camera `back` metres behind the hero (horizontally, along the bearing from the thing to him), `height` over his feet, the pitch and
//     the vertical lens that hold the subjects (his feet and head, the thing's box, the orbit it will be on: the points of framing()). The back distance is the least that holds
//     them in kPreferredFov, never less than the orbit plus kOrbitClear (the thing never passes through the lens), at most kMaxBack; where the camera is held short by the
//     world, the lens widens (at most kMaxFov).
//   - The camera is a critically damped spring on its three numbers (back, pitch, lens), so a thing that falls 170 m/s does not move the camera by more than the springs allow.
// MSM2 space (y up; camera rows left, up, forward, position).
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "coords.h"
#include "msm2/camera_blend.h"

namespace msm2host::grabcam {

constexpr float kPi = 3.14159265f;
constexpr float kAspect = 16.0f / 9.0f;
// OURS. Metres and radians.
constexpr float kMinBack = 9.0f, kMaxBack = 40.0f;  // how far behind the hero (horizontally)
constexpr float kOrbitClear = 5.0f;                 // the least between the camera and the nearest the thing comes to it: back >= circle + half / 2 + this
constexpr float kNearSkip = 7.0f;                    // an orbit point nearer the camera than this is not framed (Framed)
constexpr float kHeightBase = 2.0f, kHeightPerBack = 0.10f, kMaxHeight = 6.0f;  // over the hero's feet
constexpr float kHeroHeight = 1.9f, kChestHeight = 1.3f;  // the head and the chest over the feet
constexpr float kPreferredFov = 60.0f * kPi / 180.0f, kMinFov = 38.0f * kPi / 180.0f, kMaxFov = 80.0f * kPi / 180.0f;  // vertical
constexpr float kMargin = 3.0f * kPi / 180.0f;      // between a subject and the picture's edge, each side
constexpr float kBackOmega = 2.5f, kPitchOmega = 5.0f, kFovOmega = 4.0f;  // 1/s: the springs
constexpr float kShortLift = 0.8f, kMaxLift = 10.0f, kLiftSpeed = 10.0f;  // held short of the orbit's room by a wall the camera goes up instead: 0.8 m a metre short, at most 10 m, 10 m/s, so what swings round him passes under it
constexpr float kLiftFar = 60.0f, kLiftNear = 25.0f;                    // the lift is asked for as the thing comes within kLiftFar of its circle, in full within kLiftNear (high up the far thing is out of the picture)
constexpr float kPullInSpeed = 25.0f, kReleaseSpeed = 8.0f;  // m/s: the camera held short by the world moves in this fast, and out this fast
constexpr float kTurnRate = 40.0f * kPi / 180.0f, kMaxTurn = 25.0f * kPi / 180.0f;  // the right stick turns the camera (and so the throw, throwaim.h) this fast, at most this far off the thing's bearing
constexpr float kBlendIn = 0.7f, kBlendOut = 0.9f;  // s: from the player's camera to this, and back (the camera system's blend)
constexpr float kLead = 0.35f;                      // the share of the blend in by which the aim and the lens have arrived
constexpr double kHoldAfterRelease = 0.35;           // s: the camera keeps the thing in the picture this long after it is let go

// The thing on the web and the hero, as the framing sees them.
struct Subject {
    Vec3 hero{};          // his feet
    Vec3 thing{};         // the thing's centre now
    float half = 1.0f;    // its horizontal half size
    float halfH = 1.0f;   // and its half height
    float circle = 0.0f;  // the radius of the orbit round him it will be swung on (its centre's distance); 0: none
    float orbitY = 0.0f;  // the height of its centre on the orbit over his feet
    float stick = 0.0f;   // the right stick's x this frame (-1 .. 1, right positive): turns the camera about him
};

struct Pose {
    Vec3 position{};
    float yaw = 0.0f;     // radians, atan2(x, z) of the forward direction
    float pitch = 0.0f;   // up positive
    float fov = 0.0f;     // vertical
    float back = 0.0f;
    bool ok = true;       // all subjects in front of the camera
};

inline Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float clamp01(float v) { return clampf(v, 0.0f, 1.0f); }
inline float smooth(float u) { return u * u * (3.0f - 2.0f * u); }

// The camera matrix (rows left, up, forward, position) of a position and a yaw / pitch (up positive), no roll.
inline Mat4 matrixOf(const Vec3& p, float yaw, float pitch) {
    const float cp = std::cos(pitch);
    const Vec3 f{std::sin(yaw) * cp, std::sin(pitch), std::cos(yaw) * cp};
    const Vec3 left = normalized(cross(Vec3{0.0f, 1.0f, 0.0f}, f));
    const Vec3 up = cross(f, left);
    return {{{left.x, left.y, left.z, 0.0f}, {up.x, up.y, up.z, 0.0f}, {f.x, f.y, f.z, 0.0f}, {p.x, p.y, p.z, 1.0f}}};
}

// A point the picture has to hold; an orbit point nearer the camera than kNearSkip is not held (the thing passing there is momentary, and holding it spreads the lens).
struct Framed {
    Vec3 at;
    bool orbit = false;
};
using Points = std::vector<Framed>;

// The points the picture has to hold: his feet and head, the thing's box now (6 points), and the orbit (the thing's centre at four bearings round him, top and bottom).
inline Points points(const Subject& s) {
    Points out;
    const auto box = [&](const Vec3& c) {
        const float r = s.half;
        out.push_back({{c.x + r, c.y, c.z}}), out.push_back({{c.x - r, c.y, c.z}});
        out.push_back({{c.x, c.y, c.z + r}}), out.push_back({{c.x, c.y, c.z - r}});
        out.push_back({{c.x, c.y + s.halfH, c.z}}), out.push_back({{c.x, c.y - s.halfH, c.z}});
    };
    out.push_back({{s.hero.x, s.hero.y - 0.1f, s.hero.z}});
    out.push_back({{s.hero.x, s.hero.y + kHeroHeight, s.hero.z}});
    box(s.thing);
    if (s.circle > 0.0f) {  // the orbit: the thing's centre (its height's extent too) at four bearings; its width is the clearance of backFor (a thing passing near the lens is momentary)
        const Vec3 o{s.hero.x, s.hero.y + s.orbitY, s.hero.z};
        for (const Vec3 d : {Vec3{s.circle, 0, 0}, Vec3{-s.circle, 0, 0}, Vec3{0, 0, s.circle}, Vec3{0, 0, -s.circle}})
            out.push_back({{o.x + d.x, o.y + s.halfH, o.z + d.z}, true}), out.push_back({{o.x + d.x, o.y - s.halfH, o.z + d.z}, true});
    }
    return out;
}

// The pitch and vertical lens that hold `pts` from `eye` looking along `yaw`: the pitch is the middle of the points' elevations, then the lens is what the farthest point from the
// axis needs (vertical, or horizontal as a vertical lens). ok is false when a point is behind the camera.
inline Pose aim(const Vec3& eye, float yaw, const Points& pts) {
    Pose p;
    p.position = eye, p.yaw = yaw;
    const auto held = [&](const Framed& f) { return !f.orbit || length(sub(f.at, eye)) >= kNearSkip; };
    float lo = 1e9f, hi = -1e9f;
    for (const Framed& f : pts) {
        if (!held(f)) continue;
        const Vec3 d = sub(f.at, eye);
        const float el = std::atan2(d.y, std::hypot(d.x, d.z));
        lo = std::min(lo, el), hi = std::max(hi, el);
    }
    p.pitch = 0.5f * (lo + hi);
    const Mat4 m = matrixOf(eye, yaw, p.pitch);
    const Vec3 left = row(m, 0), up = row(m, 1), fwd = row(m, 2);
    float need = 0.0f;
    for (const Framed& f : pts) {
        if (!held(f)) continue;
        const Vec3 d = sub(f.at, eye);
        const float z = dot(d, fwd);
        if (z < 0.5f) {
            p.ok = false;
            continue;
        }
        need = std::max({need, std::atan2(std::fabs(dot(d, up)), z), std::atan2(std::fabs(dot(d, left)), z * kAspect)});
    }
    p.fov = 2.0f * need + 2.0f * kMargin;
    return p;
}

// The camera `back` metres behind the hero on the bearing `yaw` (toward the thing) at height `height`.
inline Vec3 eyeAt(const Subject& s, float yaw, float back, float height) {
    return {s.hero.x - std::sin(yaw) * back, s.hero.y + height, s.hero.z - std::cos(yaw) * back};
}
inline float heightFor(float back) { return std::min(kHeightBase + kHeightPerBack * back, kMaxHeight); }

// The least back distance that holds the subjects in the preferred lens, not nearer than the orbit allows; when none does, the one that needs the narrowest lens.
inline float backFor(const Subject& s, float yaw, float maxBack) {
    const Points pts = points(s);
    const float least = std::max(kMinBack, s.circle + 0.5f * s.half + kOrbitClear);
    float best = least, bestFov = 1e9f;
    for (float back = least; back <= maxBack + 1e-3f; back += 1.0f) {
        const Pose p = aim(eyeAt(s, yaw, back, heightFor(back)), yaw, pts);
        if (p.ok && p.fov <= kPreferredFov) return back;
        if (p.ok && p.fov < bestFov) bestFov = p.fov, best = back;
    }
    return best;
}

// A critically damped spring toward `target`.
struct Spring {
    float x = 0.0f, v = 0.0f;
    void reset(float value) { x = value, v = 0.0f; }
    void step(float target, float omega, float dt) {
        const float e = std::exp(-omega * dt), a = x - target, b = v + omega * a;
        x = target + (a + b * dt) * e;
        v = (v - omega * b * dt) * e;
    }
};

// The bearing from the hero to the thing (radians, atan2(x, z)), or `fallback` when it is nearly overhead.
inline float bearing(const Vec3& hero, const Vec3& thing, float fallback) {
    const float dx = thing.x - hero.x, dz = thing.z - hero.z;
    return std::hypot(dx, dz) > 6.0f ? std::atan2(dx, dz) : fallback;
}

// Does this thing want the camera? An aircraft (the player pitches the camera up to aim at it), or a vehicle far enough that the follow camera behind the hero, which the thing
// swings round at 5 m, would lose it. `distance`: the 3-D distance from the hero.
inline bool wanted(bool aircraft, float distance) { return aircraft || distance >= 25.0f; }

// One camera: begin() at the web throw's entry, frame() each frame to the release, then hand back.
class Camera {
public:
    bool active() const { return phase_ != Phase::Off; }
    bool holding() const { return phase_ == Phase::Hold; }
    const Pose& pose() const { return pose_; }

    // `followYaw`: the player's camera yaw, the bearing when the thing is overhead.
    void begin(const Subject& s, float followYaw) {
        phase_ = Phase::Hold;
        base_ = yaw_ = bearing(s.hero, s.thing, followYaw);
        offset_ = 0.0f;
        const float back = backFor(s, yaw_, kMaxBack);
        back_.reset(back), effective_ = back, held_ = false, lift_ = 0.0f;
        const Pose p = aim(eyeAt(s, yaw_, back, heightFor(back)), yaw_, points(s));
        pitch_.reset(p.pitch), fov_.reset(clampf(p.fov, kMinFov, kMaxFov));
        pose_ = compose(s);
    }
    void end() { phase_ = Phase::Off; }

    // One frame. `clear(from, to)`: the fraction of the segment from the hero's chest to the camera's wanted place that the world leaves free (1: all of it).
    using Clear = std::function<float(const Vec3&, const Vec3&)>;
    const Pose& frame(const Subject& s, float dt, const Clear& clear) {
        // The player's camera turn: the camera goes round him (the thing is thrown where the camera looks: the aim is his).
        offset_ = clampf(offset_ - s.stick * kTurnRate * dt, -kMaxTurn, kMaxTurn);  // MSM2's yaw is atan2(x, z): the stick to the right turns it down
        yaw_ = base_ + offset_;
        const float want = backFor(s, yaw_, kMaxBack);
        back_.step(want, kBackOmega, dt);
        const Vec3 chest{s.hero.x, s.hero.y + kChestHeight, s.hero.z};
        const float cap = clear ? std::max(back_.x * clamp01(clear(chest, eyeAt(s, yaw_, back_.x, heightFor(back_.x) + lift_))), 1.0f) : kMaxBack;
        const float target = std::min(back_.x, cap);
        // The world holds the camera short at most kPullInSpeed in; once it lets go the camera goes out at kReleaseSpeed until it is where its spring is; else it is the spring's.
        if (target < effective_) effective_ = std::max(target, effective_ - kPullInSpeed * dt);
        else if (held_) effective_ = std::min(target, effective_ + kReleaseSpeed * dt);
        else effective_ = target;
        held_ = effective_ < back_.x - 0.01f;
        const float room = std::max(kMinBack, s.circle + 0.5f * s.half + kOrbitClear) - effective_;
        const float gap = std::max(length(sub(s.thing, s.hero)) - s.circle, 0.0f);
        const float near = smooth(clamp01((kLiftFar - gap) / (kLiftFar - kLiftNear)));
        lift_ += clampf(clampf(kShortLift * room, 0.0f, kMaxLift) * near - lift_, -kLiftSpeed * dt, kLiftSpeed * dt);
        pose_ = compose(s);
        const Pose need = aim(pose_.position, yaw_, points(s));
        pitch_.step(need.pitch, kPitchOmega, dt);
        fov_.step(clampf(need.fov, kMinFov, kMaxFov), kFovOmega, dt);
        pose_ = compose(s);
        return pose_;
    }

private:
    enum class Phase { Off, Hold };
    Pose compose(const Subject& s) const {
        Pose p;
        p.back = effective_;
        p.position = eyeAt(s, yaw_, effective_, heightFor(effective_) + lift_);
        p.yaw = yaw_, p.pitch = pitch_.x, p.fov = fov_.x;
        return p;
    }
    Phase phase_ = Phase::Off;
    float yaw_ = 0.0f, base_ = 0.0f, offset_ = 0.0f, effective_ = 0.0f;
    bool held_ = false;  // the world held the camera short last frame
    float lift_ = 0.0f;  // metres the camera is raised for want of room (kShortLift)
    Spring back_, pitch_, fov_;
    Pose pose_;
};

// The camera's life on the camera system: blended in from the player's camera (the system's node blend, as HostAnimCamera's), held while the throw lasts, and handed back to the
// follow camera, which the host activates from the last view (HostCamera::activateFrom: the same hand-back as the finisher's anim camera and every camera that gives the
// player's camera back, 0x105f0e0 / 0x2986790) so the player's camera is seated behind him looking where this one looked.
class Shot {
public:
    bool active() const { return active_; }
    const Mat4& view() const { return shown_.m; }
    float fov() const { return shown_.fov; }  // horizontal, radians (the camera system's)
    const Pose& pose() const { return camera_.pose(); }
    float weight() const { return weight_; }
    // The camera's own aim (its place, yaw and pitch as the springs have them): where the player looks, which the throw goes along (throwaim.h), whatever the blend shows.
    Mat4 aimMatrix() const { return matrixOf(camera_.pose().position, camera_.pose().yaw, camera_.pose().pitch); }

    void begin(const Subject& s, const Mat4& followView, float followFov, float followYaw) {
        camera_.begin(s, followYaw);
        active_ = true, out_ = handBack_ = false, full_ = false, weight_ = 0.0f;
        blend_ = {};
        blend_.m = blend_.pose = followView;
        blend_.fov = followFov;
        blend_.duration = kBlendIn;
        blend_.flags = 0x81;
        blend_.easeIn = blend_.easeOut = 1.0f;
        shown_ = blend_;
    }
    // The throw is over: the blend back starts with the next frame()'s last view.
    void startBlendOut() { out_ = true; }
    // True once, on the frame the camera ends: `node` is the view it ends on; the follow camera is to be activated from it over `blendTime` seconds. That frame still shows this camera.
    bool takeHandBack(msm2::camera::CameraNode* node, float* blendTime) {
        if (!handBack_) return false;
        handBack_ = false;
        *node = shown_;
        *blendTime = kBlendOut;
        return true;
    }
    // One frame: `clear` is the world's answer for the camera's line (Camera::frame), followView / followFov (horizontal radians) the player's camera this frame.
    void frame(const Subject& s, float dt, const Camera::Clear& clear, const Mat4& followView, float followFov) {
        if (!active_) return;
        const Pose& p = camera_.frame(s, dt, clear);
        to_ = {};
        to_.m = to_.pose = matrixOf(p.position, p.yaw, p.pitch);
        to_.fov = 2.0f * std::atan(std::tan(p.fov * 0.5f) * kAspect);
        to_.nearZ = 0.1f, to_.farZ = 5000.0f;
        if (!full_) {
            from_ = {};
            from_.m = from_.pose = followView;
            from_.fov = followFov;
            blend_.from = &from_;
            blend_.to = &to_;
            blend_.dt = dt;
            full_ = msm2::camera::CameraBlend_Update(blend_);
            weight_ = blend_.duration > 0.0f ? std::min(blend_.elapsed / blend_.duration, 1.0f) : 1.0f;
            shown_ = blend_;
            if (full_) {
                shown_ = to_, weight_ = 1.0f;
            } else {
                // The system's blend carries the position; the aim and the lens lead it: from wherever the camera is on its way, it looks where Trevor and the thing are both in the
                // picture (the pitch and lens `aim` finds there), reached by kLead of the blend, and the framing slides into the spring's by its end. A straight blend of the two
                // cameras' directions swung him out of the picture below for a third of a second.
                const Vec3 at = row(blend_.m, 3);
                const Pose a = aim(at, camera_.pose().yaw, points(s));
                const float w = weight_, lead = smooth(clamp01(blend_.elapsed / (kLead * blend_.duration)));
                const float pitch = a.pitch + (p.pitch - a.pitch) * w, fovV = clampf(a.fov, kMinFov, kMaxFov) * (1.0f - w) + p.fov * w;
                Mat4 m = msm2::camera::MatBlend4(followView, matrixOf(at, p.yaw, pitch), lead);
                m.r[3] = {at.x, at.y, at.z, 1.0f};
                shown_.m = m;
                shown_.fov = followFov + (2.0f * std::atan(std::tan(fovV * 0.5f) * kAspect) - followFov) * lead;
            }
        } else {
            shown_ = to_;
        }
        if (out_) handBack_ = true, active_ = false, camera_.end();
    }

private:
    Camera camera_;
    msm2::camera::CameraNode from_{}, to_{}, blend_{}, shown_{};
    bool active_ = false, out_ = false, handBack_ = false, full_ = false;
    float weight_ = 0.0f;
};

}  // namespace msm2host::grabcam

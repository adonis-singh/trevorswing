// The Web Whip's weapon path (HostWebWhip, docs/re/web-yank.md "Round ten"). What MSM2 does, read from the takes (dev/whip-4, three whips): the hero state never touches the
// ped's BotWeapon; the hit test (MiStart) starts the MeleeInteractable and the WebAttachedMotion of the ped's WEAPON actor (a DroppedWeapon, its own entity: the state's +0x308,
// the ped's at +0x30c), the weapon is moved by that component alone and flies off when the throw clip's release event (0xa166aa82 marker, +0x348) passes. The take's positions:
//   - the entry frame and the next: the weapon is where the ped's hand had it (the component is created in frame 1 and holds the old place);
//   - from frame 2 through the yank phase it rests at one point of the hero's own axes (hero-local x -0.40, y 1.99, z 0.60 in whips 1 and 3, the frames before the
//     throw clip), 2 m above the hero's feet, in front of the head;
//   - from the third frame of the throw phase it is at the hero pose's igLoc_RT_webEnd + 0.087 m (the test's per-frame distances: a constant 0.087 m in whips 1 and 3 up to
//     the release; whip 2, where the hero turns toward the ped in the take, meets the same 0.087 m when the turn is done);
//   - after the release (the first frame the throw clip's time passes +0.348) the MeleeInteractable is in its state 4 and the weapon strikes the ped nine to ten frames later
//     (frame 51 after the entry in whip 1, the ped 8.8 m away, the flight about 0.17 s), which starts the ped's fly back.
// Here: OURS (STAND-IN): the hold point (the take's numbers, the WebAttachedMotion's own is not ported), the two frames' blend into the web end, the 0.087 m offset left out,
// the flight (a straight line at kFlightSpeed, not the MeleeInteractable's launch) and its end at the ped's chest. MSM2's: the web end locator on the hero's pose (what the
// component follows), the release time (the state's own +0x348 read from the clip), the ped it flies back to (the one the weapon came from: the Local's exit also aims
// the launch from the target to the hero). MSM2 space; no state of its own beyond the stage.
#pragma once
#include <cmath>

#include "msm2/math.h"
#include "traversal.h"

namespace msm2host {

struct WhipWeapon {
    enum class Stage { None, Hand, Hold, Carry, Flight, Done };

    // STAND-IN numbers (the header's list): the hold point in the hero's own axes, the time the component takes to start (2 frames of the take at 60 Hz), the blend into the
    // web end (the throw phase's first two frames), the flight speed (the take: about 9.8 m in 10 frames of 1/60 s, the first of which the release itself), and the shortest flight (3 frames).
    static constexpr float kHoldX = -0.40f, kHoldY = 1.99f, kHoldZ = 0.60f;
    static constexpr float kStartTime = 0.025f, kBlendTime = 0.0333f, kFlightSpeed = 68.0f, kMinFlight = 0.05f;
    static constexpr float kSpin = 25.0f;  // rad/s about the flight direction (ours: the weapon tumbles)

    Stage stage = Stage::None;
    Vec3 pos{}, vel{};
    float roll = 0.0f;
    float tHeld = 0.0f, tCarry = 0.0f, tFlight = 0.0f;
    Vec3 start{}, aim{};  // the hand the weapon left, the target it was thrown at

    struct In {
        float dt = 0.0f;
        Mat4 hero{};          // the hero's actor matrix
        const Mat4* webEnd = nullptr;  // igLoc_RT_webEnd on the pose times the actor matrix (world); null: the pose has none
        bool throwPhase = false;  // the state's phase is the throw (4)
        bool released = false;    // the throw clip's time has passed the release (+0x348)
        Vec3 target{};        // the ped's chest
    };

    void take(const Vec3& hand) {
        stage = Stage::Hand;
        pos = start = hand;
        vel = {};
        roll = tHeld = tCarry = tFlight = 0.0f;
    }
    bool active() const { return stage != Stage::None && stage != Stage::Done; }

    // One frame (after the state's step and the graph advance). True on the frame the weapon reaches the target.
    bool step(const In& in) {
        switch (stage) {
            case Stage::None:
            case Stage::Done:
                return false;
            case Stage::Hand:
                tHeld += in.dt;
                if (tHeld < kStartTime) return false;
                stage = Stage::Hold;
                [[fallthrough]];
            case Stage::Hold:
                pos = holdPoint(in.hero);
                if (in.throwPhase) stage = Stage::Carry;
                else return false;
                [[fallthrough]];
            case Stage::Carry: {
                tCarry += in.dt;
                const Vec3 hold = holdPoint(in.hero);
                if (in.webEnd) {
                    const Vec3 end{in.webEnd->r[3].x, in.webEnd->r[3].y, in.webEnd->r[3].z};
                    const float w = std::fmin(tCarry / kBlendTime, 1.0f);
                    pos = hold + (end - hold) * w;
                } else {
                    pos = hold;
                }
                if (!in.released) return false;
                aim = in.target;
                const Vec3 d = aim - pos;
                const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                vel = l > 1e-4f ? d * (kFlightSpeed / l) : Vec3{0.0f, 0.0f, kFlightSpeed};
                stage = Stage::Flight;
                tFlight = 0.0f;
                return false;
            }
            case Stage::Flight: {
                tFlight += in.dt;
                roll += kSpin * in.dt;
                const Vec3 d = aim - pos;
                const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                const float step = kFlightSpeed * in.dt;
                if (l <= step) {  // at the target: the strike once the flight has lasted kMinFlight
                    pos = aim;
                    if (tFlight < kMinFlight) return false;
                    stage = Stage::Done;
                    return true;
                }
                pos = pos + d * (step / l);
                vel = d * (kFlightSpeed / l);
                return false;
            }
        }
        return false;
    }

    // The prop's matrix: along the flight, rolling; otherwise the hero's axes.
    Mat4 matrix(const Mat4& hero) const {
        Mat4 m = hero;
        if (stage == Stage::Flight || stage == Stage::Done) {
            const float l = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
            const Vec3 f = l > 1e-4f ? vel * (1.0f / l) : Vec3{0.0f, 0.0f, 1.0f};
            Vec3 u = std::fabs(f.y) < 0.99f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
            Vec3 r = cross(u, f);
            const float rl = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
            r = r * (1.0f / rl);
            u = cross(f, r);
            const float c = std::cos(roll), s = std::sin(roll);
            const Vec3 r2 = r * c + u * s, u2 = u * c - r * s;
            m.r[0] = {r2.x, r2.y, r2.z, 0.0f};
            m.r[1] = {u2.x, u2.y, u2.z, 0.0f};
            m.r[2] = {f.x, f.y, f.z, 0.0f};
        }
        m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
        return m;
    }

private:
    static Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    static Vec3 holdPoint(const Mat4& h) {
        return {h.r[3].x + kHoldX * h.r[0].x + kHoldY * h.r[1].x + kHoldZ * h.r[2].x, h.r[3].y + kHoldX * h.r[0].y + kHoldY * h.r[1].y + kHoldZ * h.r[2].y,
                h.r[3].z + kHoldX * h.r[0].z + kHoldY * h.r[1].z + kHoldZ * h.r[2].z};
    }
};

}  // namespace msm2host

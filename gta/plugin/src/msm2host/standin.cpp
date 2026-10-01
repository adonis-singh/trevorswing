// STAND-IN traversal motion: the plugin's own integrators and a naive attach-point pick. This is NOT MSM2 code;
// it moves the ped until the ported hero-state motion lands. The decisions that are already ported run through
// AirDriver (air.h): airborne CheckTransitions and TransitionSwing decide when a swing starts and when the hero
// lands. Behaviour:
//   enter: ground within 1.3 m below the ped origin -> HeroStateJump (SingleJumpConfig height 2.1 m at
//          StandardFallGravity 27), else HeroStateFall with the GTA velocity
//   air:   gravity 27, terminal velocity 55, left stick accelerates horizontally (stand-in)
//   pick:  closest point on a gathered volume to an ideal point ahead and above, or the hit of a ray toward it,
//          checked for line of sight (answers TransitionSwing's SwingPointHunter query)
//   swing: gravity + inextensible rope (Baumgarte, 5 frames); RT released -> SwingRelease, A -> SwingJump (+6 m/s up),
//          both airborne with jump type 0x11; a kick when the swing passes the bottom with the stick pushed
//   zip:   A in the air: 0.6 s pull at 30 m/s toward the camera aim point, then Fall
//   launch: Y in the air or on a line: pull to the attach pick, then 12 m/s forward + 14 m/s up (jump type 0x12)
//   B: cancelled
#include <algorithm>
#include <cmath>

#include "air.h"
#include "coords.h"
#include "swing/arc.h"
#include "traversal.h"

namespace msm2host {

namespace {

constexpr float kRopeGravity = 9.81f;
// The line catches over this time after the attach: the outward radial velocity removed per frame ramps from 0
// to all of it, the line pays out meanwhile and the speed is kept (MSM2's swing start changes the velocity by
// ~0.24 m/s per frame, a hard rope by the whole radial speed at once).
constexpr float kCatchTime = 0.3f;
constexpr float kFallGravity = 27.0f;      // HeroTraversalConfig StandardFallGravity
constexpr float kTerminal = 55.0f;         // StandardFallTerminalVelocity
constexpr float kJumpSpeed = 10.648f;      // sqrt(2 * 27 * 2.1): SingleJumpConfig HeightMax 2.1
constexpr float kPedOrigin = 1.0f;         // GTA ped origin above the feet (MSM2 hero origin is at the feet)
constexpr float kLandClip = 14.0f / 30.0f;  // air_toland length
constexpr float kContactDv = 4.0f;  // m/s: measured vs driven velocity above this = GTA collision
constexpr float kGatherRadius = 62.0f;
constexpr Vec3 kUp{0, 1, 0};

Vec3 flat(Vec3 v) { return {v.x, 0, v.z}; }

Vec3 boxLocal(const tsvol::Record& r, Vec3 p) {
    Vec3 d = p - Vec3{r.center[0], r.center[1], r.center[2]};
    return {dot(d, {r.transform[0][0], r.transform[0][1], r.transform[0][2]}),
            dot(d, {r.transform[1][0], r.transform[1][1], r.transform[1][2]}),
            dot(d, {r.transform[2][0], r.transform[2][1], r.transform[2][2]})};
}

Vec3 boxWorld(const Mat4& x, Vec3 l) { return row(x, 3) + row(x, 0) * l.x + row(x, 1) * l.y + row(x, 2) * l.z; }

// Closest point to p on the attachable surface of a volume, in the volume's local frame.
Vec3 closestSurface(const tsvol::Record& r, Vec3 p) {
    Vec3 l = boxLocal(r, p);
    const float* h = r.half_extents;
    Vec3 c{std::clamp(l.x, -h[0], h[0]), std::clamp(l.y, -h[1], h[1]), std::clamp(l.z, -h[2], h[2])};
    if (r.flags & tsvol::kZFaceOnly) {
        c.z = h[2];
        return c;
    }
    if (c.x == l.x && c.y == l.y && c.z == l.z) {  // inside: push out through the nearest face
        float dx = h[0] - std::fabs(c.x), dy = h[1] - std::fabs(c.y), dz = h[2] - std::fabs(c.z);
        if (dx <= dy && dx <= dz) c.x = std::copysign(h[0], c.x);
        else if (dy <= dz) c.y = std::copysign(h[1], c.y);
        else c.z = std::copysign(h[2], c.z);
    }
    return c;
}

Mat4 lookBasis(Vec3 pos, Vec3 fwd) {
    Vec3 z = normalized(fwd);
    Vec3 x = normalized(cross(kUp, z));
    Vec3 y = cross(z, x);
    Mat4 m{};
    m.r[0] = {x.x, x.y, x.z, 0};
    m.r[1] = {y.x, y.y, y.z, 0};
    m.r[2] = {z.x, z.y, z.z, 0};
    m.r[3] = {pos.x, pos.y, pos.z, 1};
    return m;
}

float sat(float x) { return std::clamp(x, 0.0f, 1.0f); }

class StandIn final : public Traversal, private AirHooks {
public:
    const char* name() const override { return "msm2air+standin"; }

    void enter(const Seed& s, World& world) override {
        world_ = &world;
        now_ = s.airTime;
        vel_ = s.vel;
        pos_ = prev_ = s.pos;
        forward_ = s.forward;
        steps_ = 0;
        line_ = false;
        buttons_ = 0;
        camYaw_ = std::atan2(row(s.camera, 2).x, row(s.camera, 2).z);
        air_.reset();
        RayHit h;
        if (world.ray(s.pos, s.pos - kUp * 1.3f, h)) {
            vel_.y = std::fmax(vel_.y, kJumpSpeed);
            beginAir(kJumpGround, false, Move::Jump, 0, 0);
        } else {
            beginAir(kJumpGround, true, Move::Fall, 0, 0, 0);
        }
    }

    Output step(float dt, const Pad& pad, const Observed& obs, World& world) override {
        world_ = &world;
        now_ += dt;
        Vec3 measured = (obs.pos - pos_) * (1.0f / dt);
        contact_ = steps_++ > 0 && length(measured - vel_) > kContactDv;
        if (contact_) vel_ = measured;
        prev_ = pos_;
        pos_ = obs.pos;
        uint32_t pressed = pad.buttons & ~buttons_;
        buttons_ = pad.buttons;
        kick_ = false;
        landed_ = false;

        camYaw_ += pad.rx * 2.0f * dt;
        Vec3 camF{std::sin(camYaw_), 0, std::cos(camYaw_)};
        Vec3 camR = cross(kUp, camF);
        Vec3 stick = camR * pad.lx + camF * pad.ly;
        float stickMag = std::fmin(length(stick), 1.0f);
        Vec3 stickDir = stickMag > 0.0001f ? normalized(stick) : forward_;

        switch (move_) {
            case Move::Swing: swingStep(dt, pad, pressed, stick); break;
            case Move::Zip: pullStep(dt, pad); break;
            case Move::LaunchPull: pullStep(dt, pad); break;
            default: airStep(dt, pad, pressed, stick, stickDir, stickMag, camF); break;
        }
        Vec3 hv = flat(vel_);
        if (length(hv) > 0.1f) forward_ = normalized(hv);

        Output o{};
        o.grounded = landed_;
        o.cancelled = (pad.buttons & Pad::B) != 0;
        o.pos = obs.pos + vel_ * dt;
        o.vel = vel_;
        o.forward = forward_;
        o.line = line_;
        o.lineAnchor = line_ ? anchor() : Vec3{};
        Vec3 camDir = normalized(camF - kUp * 0.3f);
        o.camera = lookBasis(obs.pos - camDir * 7.0f + kUp * 1.5f, camDir);
        o.cameraFov = 55.0f + std::fmin(length(vel_), 40.0f) * 0.3f;
        o.state = stateName();
        o.anim = {move_, swingTime_, rightHand_, kick_, landSoon()};
        return o;
    }

private:
    // ---- AirHooks (queried by the ported TransitionSwing and CheckTransitions)
    bool hunterPoint() override { return pick(); }
    void startSwing(const msm2::state::SwingStartData&) override {
        line_ = true;
        anchorEntity_ = pick_.entity;
        anchorLocal_ = pick_.local;
        ropeLen_ = length(pos_ - pick_.world);
        Vec3 a = pick_.world;
        rightHand_ = dot(a - pos_, cross(kUp, forward_)) >= 0;
        swingTime_ = sat(msm2::Swing_ArcAngles(a, pos_, vel_, false).arc / 180.0f);
        lastArc_ = swingTime_ * 180.0f;
        kicked_ = false;
        swingAge_ = 0;
        move_ = Move::Swing;
        air_.stateChanged(now_);
    }
    bool grounded() override {
        RayHit h;
        return vel_.y <= 0 && world_->ray(pos_, pos_ - kUp * 1.3f, h);
    }
    float groundHeight() override {
        RayHit h;
        return world_->ray(pos_, pos_ - kUp * 100.0f, h) ? h.dist - kPedOrigin : 100.0f;
    }

    AirFrame frame(float dt, float trigger, Vec3 stickDir, float stickMag, Vec3 camF) const {
        return {now_, dt, pos_, prev_, vel_, forward_, camF, stickDir, stickMag, trigger};
    }

    void beginAir(uint32_t type, bool fall, Move m, float dt, float trigger, double since) {
        move_ = m;
        line_ = false;
        air_.begin(type, fall, frame(dt, trigger, forward_, 0, forward_), since);
    }
    void beginAir(uint32_t type, bool fall, Move m, float dt, float trigger) {
        beginAir(type, fall, m, dt, trigger, now_);
    }

    void airStep(float dt, const Pad& pad, uint32_t pressed, Vec3 stick, Vec3 stickDir, float stickMag, Vec3 camF) {
        vel_.y = std::fmax(vel_.y - kFallGravity * dt, -kTerminal);
        vel_ = vel_ + stick * (8.0f * dt);
        if (pressed & Pad::A) {
            startZip(camF);
            return;
        }
        if ((pressed & Pad::Y) && pick()) {
            startLaunch();
            return;
        }
        if (air_.check(frame(dt, pad.rt, stickDir, stickMag, camF), *this) == AirDriver::Result::Land) landed_ = true;
    }

    void swingStep(float dt, const Pad& pad, uint32_t pressed, Vec3 stick) {
        vel_.y -= kRopeGravity * dt;
        vel_ = vel_ + stick * (8.0f * dt);
        if ((pressed & Pad::Y) && pick()) {
            startLaunch();
            return;
        }
        if (pressed & Pad::A) {
            vel_.y += 6.0f;
            beginAir(kJumpSwing, false, Move::SwingJump, dt, pad.rt);
            return;
        }
        if (pad.rt < 0.09f) {
            beginAir(kJumpSwing, false, Move::SwingRelease, dt, pad.rt);
            return;
        }
        Vec3 a = anchor();
        Vec3 r = pos_ - a;
        float l = length(r);
        Vec3 n = r * (1.0f / l);
        swingAge_ += dt;
        float catchK = std::fmin(1.0f, swingAge_ / kCatchTime);
        if (l >= ropeLen_) {
            float radial = dot(vel_, n);
            if (contact_) {
                ropeLen_ = l;
            } else if (catchK < 1.0f) {
                float speed = length(vel_);
                if (radial > 0) vel_ = normalized(vel_ - n * (radial * catchK)) * speed;
                ropeLen_ = l;
            } else {
                if (radial > 0) vel_ = vel_ - n * radial;
                vel_ = vel_ - n * ((l - ropeLen_) / (5.0f * dt));
            }
        }
        float arc = msm2::Swing_ArcAngles(a, pos_, vel_, false).arc;
        swingTime_ = std::fmin(1.0f, std::fmax(swingTime_ + 0.002f, sat(arc / 180.0f)));
        if (!kicked_ && lastArc_ < 90.0f && arc >= 90.0f && length(stick) > 0.5f) kick_ = kicked_ = true;
        lastArc_ = arc;
    }

    void startZip(Vec3 camF) {
        Vec3 dir = normalized(camF + kUp * 0.25f);
        RayHit h;
        target_ = world_->ray(pos_ + kUp, pos_ + kUp + dir * 50.0f, h) ? h.pos - dir * 1.5f : pos_ + dir * 30.0f;
        pullTime_ = 0;
        move_ = Move::Zip;
        air_.stateChanged(now_);
    }

    void startLaunch() {
        target_ = pick_.world - kUp * 1.5f;
        pullTime_ = 0;
        line_ = false;
        move_ = Move::LaunchPull;
        air_.stateChanged(now_);
    }

    void pullStep(float dt, const Pad& pad) {
        pullTime_ += dt;
        Vec3 d = target_ - pos_;
        float dist = length(d);
        bool zip = move_ == Move::Zip;
        if (dist < (zip ? 2.0f : 2.5f) || pullTime_ > (zip ? 0.6f : 1.0f)) {
            Vec3 f = length(flat(d)) > 0.1f ? normalized(flat(d)) : forward_;
            if (zip) {
                vel_ = vel_ * 0.5f;
                beginAir(kJumpGround, true, Move::Fall, dt, pad.rt);
            } else {
                vel_ = f * 12.0f + kUp * 14.0f;
                beginAir(kJumpLaunch, false, Move::LaunchAir, dt, pad.rt);
            }
            return;
        }
        vel_ = d * ((zip ? 30.0f : 35.0f) / dist);
    }

    bool landSoon() {
        if (move_ == Move::Swing || move_ == Move::Zip || move_ == Move::LaunchPull || vel_.y >= 0) return false;
        return groundHeight() < -vel_.y * kLandClip;
    }

    Vec3 anchor() const {
        return anchorEntity_ ? boxWorld(world_->entityTransform(anchorEntity_), anchorLocal_) : anchorLocal_;
    }

    const char* stateName() const {
        switch (move_) {
            case Move::Jump: return "jump";
            case Move::Fall: return "fall";
            case Move::Swing: return "swing";
            case Move::SwingRelease: return "swing_release";
            case Move::SwingJump: return "swing_jump";
            case Move::Zip: return "zip";
            case Move::LaunchPull: return "launch_pull";
            case Move::LaunchAir: return "launch_air";
        }
        return "?";
    }

    // Attach-point pick; the result stays in pick_.
    bool pick() {
        Vec3 hv = flat(vel_);
        Vec3 dir = length(hv) > 2.0f ? normalized(hv) : forward_;
        Vec3 ideal = pos_ + dir * 15.0f + kUp * 18.0f;
        world_->gather(pos_, kGatherRadius, vols_);
        cands_.clear();
        for (const Volume& v : vols_) {
            Vec3 l = closestSurface(*v.rec, ideal);
            Mat4 x;
            std::copy(&v.rec->transform[0][0], &v.rec->transform[0][0] + 16, &x.r[0].x);
            Vec3 w = boxWorld(x, l);
            float d = length(w - pos_);
            if (w.y < pos_.y + 3.0f || d < 8.0f || d > 60.0f) continue;
            cands_.push_back({length(w - ideal), w, v.entity ? l : w, v.entity});
        }
        RayHit h;
        Vec3 far = pos_ + normalized(ideal - pos_) * 60.0f;
        if (world_->ray(pos_ + kUp, far, h) && h.entity == 0 && h.pos.y > pos_.y + 3.0f)
            cands_.push_back({length(h.pos - ideal), h.pos, h.pos, 0});
        std::sort(cands_.begin(), cands_.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
        for (size_t i = 0; i < cands_.size() && i < 8; ++i) {
            const Cand& c = cands_[i];
            float d = length(c.world - (pos_ + kUp));
            if (world_->ray(pos_ + kUp, c.world, h) && h.dist < d - 1.0f) continue;
            pick_ = c;
            return true;
        }
        return false;
    }

    struct Cand {
        float score;
        Vec3 world;
        Vec3 local;  // entity-local for vehicle anchors, world for static
        int entity;
    };

    World* world_ = nullptr;
    AirDriver air_;
    Move move_ = Move::Fall;
    double now_ = 0;
    Vec3 vel_{}, pos_{}, prev_{}, forward_{0, 0, 1}, target_{};
    int steps_ = 0;
    uint32_t buttons_ = 0;
    bool line_ = false, landed_ = false, kick_ = false, kicked_ = false, rightHand_ = true;
    bool contact_ = false;  // GTA's collision moved the ped off the driven velocity this frame; the rope gives
    float ropeLen_ = 0, camYaw_ = 0, swingTime_ = 0, lastArc_ = 0, pullTime_ = 0, swingAge_ = 0;
    int anchorEntity_ = 0;
    Vec3 anchorLocal_{};  // entity-local for vehicle anchors, world for static
    Cand pick_{};
    std::vector<Volume> vols_;
    std::vector<Cand> cands_;
};

}  // namespace

std::unique_ptr<Traversal> makeStandIn() { return std::make_unique<StandIn>(); }

}  // namespace msm2host

// STAND-IN traversal: the plugin's own rope integrator and a naive attach-point pick. This is NOT MSM2 code and
// not a port; it exists so the host adapter (mode switch, pad, world queries, camera) runs in game until the
// ported hero states land, and is deleted when port/state drives Traversal. Behaviour:
//   enter: from the ground, a 12 m/s leap; then hunt for an attach point every frame while RT is held
//   pick:  closest point on a gathered volume to an ideal point ahead and above, or the hit of a ray toward it,
//          checked for line of sight
//   swing: gravity + inextensible rope (Baumgarte, 5 frames), left stick accelerates horizontally
//   RT released: free flight; RT again: new line; landing (falling, ground within 1.3 m below origin): grounded
//   B: cancelled
#include <algorithm>
#include <cmath>

#include "coords.h"
#include "traversal.h"

namespace msm2host {

namespace {

constexpr float kGravity = 9.81f;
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

class StandIn final : public Traversal {
public:
    const char* name() const override { return "standin_rope"; }

    void enter(const Seed& s, World& world) override {
        vel_ = s.vel;
        prev_ = s.pos;
        forward_ = s.forward;
        steps_ = 0;
        free_ = 0;
        line_ = false;
        sinceRelease_ = 1;
        camYaw_ = std::atan2(row(s.camera, 2).x, row(s.camera, 2).z);
        RayHit h;
        if (world.ray(s.pos, s.pos - kUp * 1.3f, h)) vel_.y = std::fmax(vel_.y, 12.0f);
        state_ = "standin_fall";
    }

    Output step(float dt, const Pad& pad, const Observed& obs, World& world) override {
        Vec3 measured = (obs.pos - prev_) * (1.0f / dt);
        if (steps_++ > 0 && length(measured - vel_) > kContactDv) vel_ = measured;
        prev_ = obs.pos;
        vel_.y -= kGravity * dt;
        sinceRelease_ += dt;

        camYaw_ += pad.rx * 2.0f * dt;
        Vec3 camF{std::sin(camYaw_), 0, std::cos(camYaw_)};
        Vec3 camR = cross(kUp, camF);
        vel_ = vel_ + (camR * pad.lx + camF * pad.ly) * (8.0f * dt);

        if (line_ && pad.rt < 0.09f) {
            line_ = false;
            sinceRelease_ = 0;
        }
        if (!line_ && pad.rt > 0.12f && sinceRelease_ > 0.2f) attach(obs.pos, camF, world);

        Vec3 anchor{};
        if (line_) {
            anchor = anchorEntity_ ? boxWorld(world.entityTransform(anchorEntity_), anchorLocal_) : anchorLocal_;
            Vec3 r = obs.pos - anchor;
            float l = length(r);
            Vec3 n = r * (1.0f / l);
            if (l >= ropeLen_) {
                float radial = dot(vel_, n);
                if (radial > 0) vel_ = vel_ - n * radial;
                vel_ = vel_ - n * ((l - ropeLen_) / (5.0f * dt));
            }
            free_ = 0;
            state_ = "standin_swing";
        } else {
            ++free_;
            state_ = "standin_fall";
        }
        Vec3 hv = flat(vel_);
        if (length(hv) > 0.1f) forward_ = normalized(hv);

        Output o{};
        RayHit h;
        o.grounded = !line_ && free_ > 5 && vel_.y <= 0 && world.ray(obs.pos, obs.pos - kUp * 1.3f, h);
        o.cancelled = (pad.buttons & Pad::B) != 0;
        o.pos = obs.pos + vel_ * dt;
        o.vel = vel_;
        o.forward = forward_;
        o.line = line_;
        o.lineAnchor = anchor;
        Vec3 camDir = normalized(camF - kUp * 0.3f);
        o.camera = lookBasis(obs.pos - camDir * 7.0f + kUp * 1.5f, camDir);
        o.cameraFov = 55.0f + std::fmin(length(vel_), 40.0f) * 0.3f;
        o.state = state_;
        return o;
    }

private:
    void attach(Vec3 pos, Vec3 camF, World& world) {
        Vec3 hv = flat(vel_);
        Vec3 dir = length(hv) > 2.0f ? normalized(hv) : camF;
        Vec3 ideal = pos + dir * 15.0f + kUp * 18.0f;
        world.gather(pos, kGatherRadius, vols_);
        struct Cand {
            float score;
            Vec3 world;
            Vec3 local;
            int entity;
        };
        std::vector<Cand> cands;
        for (const Volume& v : vols_) {
            Vec3 l = closestSurface(*v.rec, ideal);
            Mat4 x;
            std::copy(&v.rec->transform[0][0], &v.rec->transform[0][0] + 16, &x.r[0].x);
            Vec3 w = boxWorld(x, l);
            float d = length(w - pos);
            if (w.y < pos.y + 3.0f || d < 8.0f || d > 60.0f) continue;
            cands.push_back({length(w - ideal), w, v.entity ? l : w, v.entity});
        }
        RayHit h;
        Vec3 far = pos + normalized(ideal - pos) * 60.0f;
        if (world.ray(pos + kUp, far, h) && h.entity == 0 && h.pos.y > pos.y + 3.0f)
            cands.push_back({length(h.pos - ideal), h.pos, h.pos, 0});
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
        for (size_t i = 0; i < cands.size() && i < 8; ++i) {
            const Cand& c = cands[i];
            float d = length(c.world - (pos + kUp));
            if (world.ray(pos + kUp, c.world, h) && h.dist < d - 1.0f) continue;
            line_ = true;
            anchorEntity_ = c.entity;
            anchorLocal_ = c.local;
            ropeLen_ = length(pos - c.world);
            return;
        }
    }

    Vec3 vel_{}, prev_{}, forward_{0, 0, 1};
    int steps_ = 0, free_ = 0;
    bool line_ = false;
    float sinceRelease_ = 1, ropeLen_ = 0, camYaw_ = 0;
    int anchorEntity_ = 0;
    Vec3 anchorLocal_{};  // entity-local for vehicle anchors, world for static
    const char* state_ = "standin_fall";
    std::vector<Volume> vols_;
};

}  // namespace

std::unique_ptr<Traversal> makeStandIn() { return std::make_unique<StandIn>(); }

}  // namespace msm2host

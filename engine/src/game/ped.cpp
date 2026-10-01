#include "ped.h"

#include <cmath>

namespace tse {

namespace {
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
}  // namespace

float StandInPed::heightAboveGround(const EngineWorld& w) const {
    CollisionHit h;
    if (!w.rayGta(pos, add(pos, {0, 0, -500}), h)) return 500;
    return pos.z - h.pos.z;
}

void StandInPed::step(const EngineWorld& w, float dt, bool gravity) {
    if (gravity) vel.z -= kGravity * dt;
    Vec3 d = mul(vel, dt);
    // Walls: at knee, origin and head height, along the horizontal motion.
    float hl = std::sqrt(d.x * d.x + d.y * d.y);
    if (hl > 1e-6f) {
        Vec3 u{d.x / hl, d.y / hl, 0};
        float allowed = hl;
        Vec3 wallN{};
        bool wall = false;
        for (float hz : {-0.5f, 0.0f, 0.7f}) {
            Vec3 a = add(pos, {0, 0, hz});
            CollisionHit h;
            if (w.rayGta(a, add(a, mul(u, hl + kRadius)), h)) {
                float free = h.t * (hl + kRadius) - kRadius;
                if (free < allowed) allowed = std::fmax(0.0f, free), wallN = h.normal, wall = true;
            }
        }
        if (wall) {
            d.x = u.x * allowed, d.y = u.y * allowed;
            float vn = vel.x * wallN.x + vel.y * wallN.y;
            if (vn < 0) vel.x -= vn * wallN.x, vel.y -= vn * wallN.y;
        }
    }
    Vec3 next = add(pos, d);
    // Ceiling.
    if (d.z > 0) {
        CollisionHit h;
        Vec3 top = add(pos, {0, 0, 0.8f});
        if (w.rayGta(top, add(top, {0, 0, d.z}), h)) next.z = pos.z + h.t * d.z, vel.z = 0;
    }
    // Ground: probe from above the origin to below the feet of the new position.
    CollisionHit g;
    Vec3 from{next.x, next.y, std::fmax(pos.z, next.z) + 0.5f};
    grounded = false;
    if (w.rayGta(from, {next.x, next.y, next.z - kOriginHeight - 0.05f}, g) && g.normal.z > 0.5f && vel.z <= 0) {
        if (g.pos.z + kOriginHeight >= next.z) {
            next.z = g.pos.z + kOriginHeight;
            if (dot(vel, g.normal) < 0) vel.z = 0;
        }
        grounded = true;
    }
    pos = next;
}

}  // namespace tse

// The air throw's person against the hero's body (docs/log/claude-airbody.md; the user, 2026-10-22, "it just goes through trevor and it looks janky"). OURS: MSM2 has no
// person in its air throw (its WebSling_ThrowDown plays on throwables), so nothing in the install keeps the two bodies apart: the person's pelvis is on the clip's web end, which
// the clip authors 0.3 .. 1.5 m from the hero's torso, and a person's torso, legs and arms are wider than that.
// Each body is a set of capsules over the segments between the joints both rigs share (the hero's peter rig and the bots' hunter rig name them alike), in the world. The
// person is held where the web puts him, then moved out along the closest approach until every one of his capsules is kBodyMargin from every one of the hero's (a push, kept from frame to
// frame: it relaxes only while the bodies stay clear). MSM2 space (Y up); no state beyond the Body values.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

#include "msm2/math.h"

namespace msm2host {

using msm2::Vec3;

struct BodyCapsule {
    Vec3 a{}, b{};
    float r = 0.0f;
};

struct Body {
    static constexpr int kCapsules = 23;
    std::array<BodyCapsule, kCapsules> c{};
    bool valid = false;
};

// Metres beyond the capsules' own radii that the bodies are kept apart (the capsules are a fit to a GTA ped's mesh, a hand's width at the torso).
inline constexpr float kBodyMargin = 0.12f;

namespace bodyclear {

inline Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 mul(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float len(const Vec3& a) { return std::sqrt(dot(a, a)); }

// The capsules' joints and radii. Segments are joint to joint; "head" is extended up the neck's line by kHeadTop and a hand by kHandTip (the joints end at the wrist and the skull's base).
struct Seg {
    const char* a;
    const char* b;
    float r;
};
inline constexpr Seg kSegs[Body::kCapsules - 3] = {
    {"pelvis", "spine", 0.17f},      {"spine", "chest", 0.18f},       {"chest", "neck", 0.15f},          {"neck", "head", 0.10f},
    {"chest", "RT_clavicle", 0.08f}, {"RT_clavicle", "RT_uparm", 0.07f}, {"RT_uparm", "RT_loarm", 0.06f},  {"RT_loarm", "RT_wrist", 0.05f},
    {"chest", "LF_clavicle", 0.08f}, {"LF_clavicle", "LF_uparm", 0.07f}, {"LF_uparm", "LF_loarm", 0.06f},  {"LF_loarm", "LF_wrist", 0.05f},
    {"pelvis", "RT_upleg", 0.11f},   {"RT_upleg", "RT_loleg", 0.10f}, {"RT_loleg", "RT_foot", 0.07f},     {"RT_foot", "RT_ball", 0.06f},
    {"pelvis", "LF_upleg", 0.11f},   {"LF_upleg", "LF_loleg", 0.10f}, {"LF_loleg", "LF_foot", 0.07f},     {"LF_foot", "LF_ball", 0.06f}};
inline constexpr float kHeadTop = 0.20f, kHeadR = 0.12f, kHandTip = 0.15f, kHandR = 0.05f;

// A body from a joint lookup (the joint's world place; false when the rig lacks it: the body is not valid).
inline Body make(const std::function<bool(const char*, Vec3*)>& joint) {
    Body body;
    int n = 0;
    for (const Seg& s : kSegs) {
        Vec3 a, b;
        if (!joint(s.a, &a) || !joint(s.b, &b)) return body;
        body.c[size_t(n++)] = {a, b, s.r};
    }
    Vec3 neck, head, rl, rw, ll, lw;
    if (!joint("neck", &neck) || !joint("head", &head) || !joint("RT_loarm", &rl) || !joint("RT_wrist", &rw) || !joint("LF_loarm", &ll) || !joint("LF_wrist", &lw)) return body;
    const auto extend = [](const Vec3& from, const Vec3& to, float by) {
        const Vec3 d = sub(to, from);
        const float l = len(d);
        return l > 1e-5f ? add(to, mul(d, by / l)) : to;
    };
    body.c[size_t(n++)] = {head, extend(neck, head, kHeadTop), kHeadR};
    body.c[size_t(n++)] = {rw, extend(rl, rw, kHandTip), kHandR};
    body.c[size_t(n++)] = {lw, extend(ll, lw, kHandTip), kHandR};
    body.valid = true;
    return body;
}

inline Body shifted(Body b, const Vec3& by) {
    for (BodyCapsule& c : b.c) c.a = add(c.a, by), c.b = add(c.b, by);
    return b;
}

// The closest points of segments p0-p1 and q0-q1 (Ericson, Real-Time Collision Detection 5.1.9); returns the distance.
inline float closest(const Vec3& p0, const Vec3& p1, const Vec3& q0, const Vec3& q1, Vec3* onP, Vec3* onQ) {
    const Vec3 d1 = sub(p1, p0), d2 = sub(q1, q0), r = sub(p0, q0);
    const float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
    float s = 0.0f, t = 0.0f;
    constexpr float eps = 1e-9f;
    if (a <= eps && e <= eps) {
    } else if (a <= eps) {
        t = std::fmin(std::fmax(f / e, 0.0f), 1.0f);
    } else {
        const float c = dot(d1, r);
        if (e <= eps) {
            s = std::fmin(std::fmax(-c / a, 0.0f), 1.0f);
        } else {
            const float b = dot(d1, d2), den = a * e - b * b;
            s = den > eps ? std::fmin(std::fmax((b * f - c * e) / den, 0.0f), 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) t = 0.0f, s = std::fmin(std::fmax(-c / a, 0.0f), 1.0f);
            else if (t > 1.0f) t = 1.0f, s = std::fmin(std::fmax((b - c) / a, 0.0f), 1.0f);
        }
    }
    *onP = add(p0, mul(d1, s)), *onQ = add(q0, mul(d2, t));
    return len(sub(*onP, *onQ));
}

// The smallest gap (metres between the capsules' surfaces: negative when they overlap) between any capsule of `x` and any of `y`, and the unit direction from y's closest point to x's.
// A degenerate direction (the axes cross) is x's pelvis from y's.
inline float gap(const Body& x, const Body& y, Vec3* dir = nullptr, int* xi = nullptr, int* yi = nullptr) {
    float best = 1e9f;
    for (int i = 0; i < Body::kCapsules; ++i)
        for (int j = 0; j < Body::kCapsules; ++j) {
            Vec3 p, q;
            const float g = closest(x.c[size_t(i)].a, x.c[size_t(i)].b, y.c[size_t(j)].a, y.c[size_t(j)].b, &p, &q) - x.c[size_t(i)].r - y.c[size_t(j)].r;
            if (g >= best) continue;
            best = g;
            if (xi) *xi = i;
            if (yi) *yi = j;
            if (dir) {
                Vec3 d = sub(p, q);
                const float l = len(d);
                d = l > 1e-4f ? mul(d, 1.0f / l) : sub(x.c[0].a, y.c[0].a);
                const float m = len(d);
                *dir = m > 1e-4f ? mul(d, 1.0f / m) : Vec3{0.0f, 1.0f, 0.0f};
            }
        }
    return best;
}

// The push for this frame, from the last frame's `push` and the person's body at the web's hold (before any push): the person's body moved by the push is kept kBodyMargin from the
// hero's. First the capsules' closest approach is resolved (up to 8 passes, each moving the person out along it by the shortfall); then, with the bodies clear, the push eases back toward
// nothing by kRelax of itself a frame, but only as far as the bodies stay clear (a body that would come in again keeps its push).
inline constexpr float kRelax = 0.12f;
inline Vec3 resolve(const Body& person, const Body& hero, Vec3 push) {
    for (int pass = 0; pass < 8; ++pass) {
        Vec3 dir;
        const float g = gap(shifted(person, push), hero, &dir);
        if (g >= kBodyMargin) break;
        push = add(push, mul(dir, kBodyMargin - g + 0.002f));
    }
    if (len(push) > 1e-4f) {
        const Vec3 eased = mul(push, 1.0f - kRelax);
        if (gap(shifted(person, eased), hero) >= kBodyMargin + 0.01f) push = eased;
    }
    return push;
}

}  // namespace bodyclear
}  // namespace msm2host

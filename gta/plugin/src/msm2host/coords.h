// GTA world (x east, y north, z up, metres) <-> MSM2 world (Y up, metres).
// p_msm2 = R p_gta with R rows (1,0,0), (0,0,1), (0,-1,0): (x, y, z) -> (x, z, -y). R is a proper rotation, so
// this assumes both worlds have the same handedness; volumes/README.md uses the same R (the .tsvol header stores
// it and World::load asserts it matches). MSM2's handedness is inferred from data, not yet confirmed in code
// (docs/re/attach-points.md); if it turns out mirrored, R changes here and in volumes/runtime.py together.
#pragma once
#include <cmath>

#include "msm2/math.h"

namespace msm2host {

using msm2::Mat4;
using msm2::Vec3;

struct GVec {  // GTA world space
    float x, y, z;
};

inline constexpr float kR[3][3] = {{1, 0, 0}, {0, 0, 1}, {0, -1, 0}};

inline Vec3 toMsm2(GVec g) { return {g.x, g.z, -g.y}; }
inline GVec toGta(Vec3 m) { return {m.x, -m.z, m.y}; }

constexpr float kDeg = 3.14159265358979f / 180.0f;

// GTA heading: degrees, 0 = +Y (north), counter-clockwise seen from above.
inline float headingOf(GVec d) {
    float h = std::atan2(-d.x, d.y) / kDeg;
    return h < 0 ? h + 360.0f : h;
}
inline GVec forwardOfHeading(float h) { return {-std::sin(h * kDeg), std::cos(h * kDeg), 0}; }

// SET_CAM_ROT's 0x1bdaec0 -> 0x13d45f0, order 2 (ZXY). GTA rows are right/forward/up;
// the MSM2 camera rows are left/up/forward. Keep roll, including a camera easing out of traversal.
inline Mat4 cameraFromGta(GVec position, GVec rotation) {
    const float p = rotation.x * kDeg, r = rotation.y * kDeg, y = rotation.z * kDeg;
    const float cp = std::cos(p), sp = std::sin(p), cr = std::cos(r), sr = std::sin(r);
    const float cy = std::cos(y), sy = std::sin(y);
    const float psr = sp * sr, pcr = sp * cr;
    const Vec3 x = toMsm2({-(cr * cy + -psr * sy), -(cr * sy + psr * cy), sr * cp});
    const Vec3 u = toMsm2({sr * cy + pcr * sy, sr * sy + -pcr * cy, cp * cr});
    const Vec3 f = toMsm2({sy * -cp, cp * cy, sp});
    const Vec3 t = toMsm2(position);
    return {{{x.x, x.y, x.z, 0}, {u.x, u.y, u.z, 0}, {f.x, f.y, f.z, 0}, {t.x, t.y, t.z, 1}}};
}

// GTA camera rotation (degrees, rotation order 2: pitch x, roll y, yaw z) from a forward and an up vector in
// GTA space. Roll is the angle from the zero-roll up vector to `up` around `forward`.
inline GVec camRotation(GVec f, GVec up) {
    float pitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, f.z))) / kDeg;
    float yaw = headingOf(f);
    // Zero-roll up: world Z made orthogonal to f.
    GVec u0{-f.z * f.x, -f.z * f.y, 1.0f - f.z * f.z};
    float l = std::sqrt(u0.x * u0.x + u0.y * u0.y + u0.z * u0.z);
    u0 = {u0.x / l, u0.y / l, u0.z / l};
    GVec c{u0.y * up.z - u0.z * up.y, u0.z * up.x - u0.x * up.z, u0.x * up.y - u0.y * up.x};
    float roll = std::atan2(c.x * f.x + c.y * f.y + c.z * f.z, u0.x * up.x + u0.y * up.y + u0.z * up.z) / kDeg;
    return {pitch, roll, yaw};
}

struct GQuat {
    float x, y, z, w;
};

// GTA entity rotation from an orthonormal facing and up vector in GTA space: the entity matrix's columns are
// right = f x up, f, up (heading h gives the rotation about z by h).
inline GQuat entityQuaternion(GVec f, GVec u) {
    const GVec r{f.y * u.z - f.z * u.y, f.z * u.x - f.x * u.z, f.x * u.y - f.y * u.x};
    const float m00 = r.x, m01 = f.x, m02 = u.x, m10 = r.y, m11 = f.y, m12 = u.y, m20 = r.z, m21 = f.z, m22 = u.z;
    const float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        const float s = 2.0f * std::sqrt(tr + 1.0f);
        return {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    }
    if (m00 > m11 && m00 > m22) {
        const float s = 2.0f * std::sqrt(1.0f + m00 - m11 - m22);
        return {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    }
    if (m11 > m22) {
        const float s = 2.0f * std::sqrt(1.0f + m11 - m00 - m22);
        return {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    }
    const float s = 2.0f * std::sqrt(1.0f + m22 - m00 - m11);
    return {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
}

// Host-side helpers (not bit-exact; the port uses msm2::Len etc.).
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalized(Vec3 a) { return a * (1.0f / length(a)); }
inline Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace msm2host

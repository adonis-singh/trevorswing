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

// Host-side helpers (not bit-exact; the port uses msm2::Len etc.).
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 normalized(Vec3 a) { return a * (1.0f / length(a)); }
inline Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace msm2host

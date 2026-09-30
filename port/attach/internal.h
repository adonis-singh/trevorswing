// Internal SwingPointHunter functions (one per original function), exposed for tests.
#pragma once
#include "../math/sse.h"
#include "msm2/attach.h"

namespace msm2::attach::detail {

using msm2::detail::F;
using msm2::detail::fneg_bits;
using msm2::detail::sqrt_ss;

// ucomiss/jne zero test: NaN counts as zero.
inline bool zero3(const float n[3]) {
  auto z = [](float x) { return x == 0.0f || x != x; };
  return z(n[0]) && z(n[1]) && z(n[2]);
}
// Inline robust (x, z) length: m = max(|a|, |b|), sqrt((a/m)^2 + (b/m)^2)*m (reciprocal multiply), 0 if !(0 < m).
inline float len_ab(float a, float b) {
  float m = fmax_sse(fabs_bits(a), fabs_bits(b));
  float s = 1.0f / m;
  float x = a * s, y = b * s;
  return 0.0f < m ? sqrt_ss(x * x + y * y) * m : 0.0f;
}
// Inline horizontal direction: m = max(max(|dz|, 0), |dx|); (dx, dz)/m normalized; unchanged if !(m > 0).
inline void dir_xz(float dx, float dz, float* ox, float* oz) {
  float m = fmax_sse(fmax_sse(fabs_bits(dz), 0.0f), fabs_bits(dx));
  if (m > 0.0f) {
    float s = 1.0f / m;
    float x = dx * s, z = dz * s;
    float k = 1.0f / sqrt_ss(z * z + x * x);
    dx = k * x, dz = k * z;
  }
  *ox = dx, *oz = dz;
}
// Inline LinearStep variant that branches with jae/jb on x >= a: 0 (not Ramp's 0.5) for NaN x when
// |b-a| <= 1e-4.
inline float ramp_nan0(float x, float a, float b) {
  float d = b - a;
  if (fabs_bits(d) > F(0x38d1b717)) return Sat((x - a) / d);
  if (!(x >= a)) return 0.0f;
  return a < x ? 1.0f : 0.5f;
}

// One box face as built by BuildFaces (0x3c bytes).
struct Face {
  float n[3];   // +0x00 world normal
  float nl[3];  // +0x0c local normal
  float t[3];   // +0x18 world tangent
  float cl[3];  // +0x24 local face center
  float cw[3];  // +0x30 world face center
};
static_assert(sizeof(Face) == 0x3c);

// Per-face box context GenerateCandidates builds on its stack and passes to the face functions (0xc8).
struct Box {
  float m[4][4];    // +0x00 volume matrix
  float inv[4][4];  // +0x40 rotation part of the inverse, translation row (0,0,0,1)
  float half[3];    // +0x80
  Face f;           // +0x8c current face
};
static_assert(sizeof(Box) == 0xc8);

// 0xf45570
void build_faces(const VolumeRecord& v, Face out[6]);
// 0xf47c20: closest point on the current face to p, clamped to the face rectangle.
void clamp_to_face(const Box& b, const float p[3], Candidate& out);
// 0xf490b0
float min_slope_for_direction(Hunter& h, const Candidate& c);
// 0xf45ac0 / 0xf46370
void refine_side(Hunter& h, const Box& b, Candidate& c);
void refine_ceiling(Hunter& h, const Box& b, Candidate& c);
// 0xf41010
void blend_ray_and_closest(Hunter& h, const float eye[3], const Candidate& close, const Candidate& ray, Candidate& out);
// 0xf4b400
bool within_reach(Hunter& h, const Candidate& c);
// 0xf49570
bool point_near_other_volume(Hunter& h, const float p[3], int exclude);
// 0xf4ad80
int check_attach(Hunter& h, Candidate& c, bool ceiling);
// 0xf44c90
bool segment_hits_other_volume(Hunter& h, const float a[3], const float b[3], float* t, int exclude);
// 0xf46860: -1 if a normal faces away from the hero while the hero travels into it, else the total of
// five terms, all written to log[logCount].term.
float score(Hunter& h, Candidate& c, bool ceiling);
// 0xf48260: writes log[logCount].facingIdx.
float facing_ideal(Hunter& h, const Candidate& c, const Vec3& dirH);
// 0xf48550
float facing_side(const Hunter& h, const Candidate& c);
// 0xf492c0: push along d for points off the line from a along n.
void offset_for_normal(float out[3], const float a[3], const float b[3], const Vec3& n, const float d[3]);
// 0xf489f0
float length_fit(float Lc, float slope, const Vec3& d, float angIdeal);
// 0xf4b830
bool swing_clears_floor(Hunter& h, const Candidate& c, bool ceiling);

// Async job 0xf44c60: GatherVolumes (sphere query only when enabled), GenerateCandidates, IssueLineTests.
void hunt_job(Hunter& h, const VolumeDatabase& db, LineTestService& lines);

}  // namespace msm2::attach::detail

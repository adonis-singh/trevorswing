// Internal SwingPointHunter functions (one per original function), exposed for tests.
#pragma once
#include "../math/sse.h"
#include "msm2/attach.h"

namespace msm2::attach::detail {

using msm2::detail::F;
using msm2::detail::fneg_bits;
using msm2::detail::sqrt_ss;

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
// 0xf46860
float score(Hunter& h, Candidate& c, bool ceiling);
// 0xf4b830
bool swing_clears_floor(Hunter& h, const Candidate& c, bool ceiling);

// MSVC CRT inline sincosf (0x5067a80, SSE4.1 path 0x5069580 taken on AVX CPUs): s = sin(x), c = sin(|x| + pi/2).
void crt_sincosf(float x, float* s, float* c);

}  // namespace msm2::attach::detail

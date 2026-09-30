#include "internal.h"

namespace msm2::attach::detail {

// BuildFaces 0xf45570. Faces 0..3 are the sides (+X, +Z, -X, -Z), 4 the bottom (outward normal),
// 5 the top seen from inside (normal pointing down).
void build_faces(const VolumeRecord& v, Face f[6]) {
  const float* r0 = v.m[0];
  const float* r1 = v.m[1];
  const float* r2 = v.m[2];
  const float* T = v.m[3];
  const float hx = v.half[0], hy = v.half[1], hz = v.half[2];
  const float nz = F(0x80000000);
  for (int k = 0; k < 3; k++) {
    f[0].n[k] = r0[k];
    f[1].n[k] = r2[k];
    f[2].n[k] = fneg_bits(r0[k]);
    f[3].n[k] = fneg_bits(r2[k]);
    f[4].n[k] = fneg_bits(r1[k]);
    f[5].n[k] = fneg_bits(r1[k]);
    f[0].t[k] = fneg_bits(r2[k]);
    f[1].t[k] = r0[k];
    f[2].t[k] = r2[k];
    f[3].t[k] = fneg_bits(r0[k]);
    f[4].t[k] = r2[k];
    f[5].t[k] = r2[k];
  }
  const float nl[6][3] = {{1, 0, 0}, {0, 0, 1}, {-1.0f, nz, nz}, {nz, nz, -1.0f}, {nz, -1.0f, nz}, {nz, -1.0f, nz}};
  const float ext[6] = {hx, hz, hx, hz, hy, fneg_bits(hy)};
  for (int i = 0; i < 6; i++)
    for (int k = 0; k < 3; k++) {
      f[i].nl[k] = nl[i][k];
      f[i].cl[k] = nl[i][k] * ext[i];
    }
  const float wext[5] = {hx, hz, hx, hz, hy};
  for (int i = 0; i < 5; i++)
    for (int k = 0; k < 3; k++) f[i].cw[k] = f[i].n[k] * wext[i] + T[k];
  for (int k = 0; k < 3; k++) f[5].cw[k] = T[k] - f[4].n[k] * hy;
}

namespace {

// Row-vector rotation by the box matrix: w[k] = (e.y*m[1][k] + e.x*m[0][k]) + e.z*m[2][k].
void rotate(const Box& b, const float e[3], float w[3]) {
  for (int k = 0; k < 3; k++) w[k] = (e[1] * b.m[1][k] + e[0] * b.m[0][k]) + e[2] * b.m[2][k];
}

void set_edge(const Box& b, const float e[3], Candidate& out) {
  float w[3];
  rotate(b, e, w);
  for (int k = 0; k < 3; k++) out.n[1][k] = w[k];
  Vec3 c = Norm({out.n[1][0] + out.n[0][0], out.n[1][1] + out.n[0][1], out.n[1][2] + out.n[0][2]});
  out.n[2][0] = c.x, out.n[2][1] = c.y, out.n[2][2] = c.z;
  out.edge = 1;
}

}  // namespace

// ClampToFace 0xf47c20.
void clamp_to_face(const Box& b, const float p[3], Candidate& out) {
  const Face& f = b.f;
  float dx = p[0] - b.m[3][0], dy = p[1] - b.m[3][1], dz = p[2] - b.m[3][2];
  float L[3];
  for (int k = 0; k < 3; k++) L[k] = (dy * b.inv[1][k] + dx * b.inv[0][k]) + dz * b.inv[2][k];
  const float* nl = f.nl;
  float U[3];
  if (fabs_bits(nl[1]) > F(0x3f7fbe77)) {
    U[0] = nl[1], U[1] = fneg_bits(nl[0]), U[2] = 0.0f;
  } else {
    U[0] = nl[2], U[1] = 0.0f, U[2] = fneg_bits(nl[0]);
  }
  float V[3] = {U[2] * nl[1] - U[1] * nl[2], U[0] * nl[2] - U[2] * nl[0], U[1] * nl[0] - U[0] * nl[1]};
  float r[3] = {L[0] - f.cl[0], L[1] - f.cl[1], L[2] - f.cl[2]};
  float u = (U[1] * r[1] + U[0] * r[0]) + U[2] * r[2];
  float v = (r[1] * V[1] + V[0] * r[0]) + r[2] * V[2];
  float uExt = fabs_bits((b.half[0] * U[0] + b.half[1] * U[1]) + b.half[2] * U[2]);
  float vExt = fabs_bits((b.half[1] * V[1] + b.half[0] * V[0]) + b.half[2] * V[2]);
  for (int k = 0; k < 3; k++) out.n[0][k] = f.n[k];
  if (!(fabs_bits(fabs_bits(u) - uExt) >= fmin_sse(uExt * 0.5f, 2.0f))) {
    float o = uExt + F(0x3a83126f);
    u = 0.0f <= u ? o : fneg_bits(o);
  }
  float nuExt = fneg_bits(uExt);
  if (!(u >= nuExt)) {
    float e[3] = {fneg_bits(U[0]), fneg_bits(U[1]), fneg_bits(U[2])};
    set_edge(b, e, out);
  } else if (u > uExt) {
    set_edge(b, U, out);
  }
  float uc = fmin_sse(fmax_sse(nuExt, u), uExt);
  float vc = fmin_sse(fmax_sse(fneg_bits(vExt), v), vExt);
  float lx = (uc * U[0] + f.cl[0]) + vc * V[0];
  float ly = (uc * U[1] + f.cl[1]) + vc * V[1];
  float lz = (U[2] * uc + f.cl[2]) + vc * V[2];
  out.p[0] = (lz * b.m[2][0] + lx * b.m[0][0]) + (ly * b.m[1][0] + b.m[3][0]);
  out.p[1] = (lx * b.m[0][1] + lz * b.m[2][1]) + (ly * b.m[1][1] + b.m[3][1]);
  out.p[2] = (lz * b.m[2][2] + lx * b.m[0][2]) + (ly * b.m[1][2] + b.m[3][2]);
  out.u = uc, out.uExt = uExt, out.v = vc, out.vExt = vExt;
}

}  // namespace msm2::attach::detail

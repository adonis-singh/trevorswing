// MSM2 IK solver (msm2/ik.h).
#include "msm2/ik.h"

namespace msm2::ik {

namespace {

// |v| with the max-component prescale (0 for the zero vector), squares summed y, x, z.
sf ScaledLen(sf x, sf y, sf z, sf m) {
  const sf s = sf(1.0f) / m;
  const sf xs = x * s, ys = y * s, zs = z * s;
  return sf(0.0f) < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : sf(0.0f);
}

}  // namespace

float Setup(const Mat4& target, uint32_t flags, const IkChain& chain, const IkJoint* joints, const Mat4* mats,
            Vec3* pos) {
  const Mat4 inv = InverseAffine(mats[joints[0].matrix]);
  const Vec4& t = target.r[3];
  const sf lx = (sf(t.w) * inv.r[3].x + sf(t.z) * inv.r[2].x) + (sf(t.x) * inv.r[0].x + sf(t.y) * inv.r[1].x);
  const sf ly = (sf(t.w) * inv.r[3].y + sf(t.z) * inv.r[2].y) + (sf(t.x) * inv.r[0].y + sf(t.y) * inv.r[1].y);
  const sf lz = (sf(t.w) * inv.r[3].z + sf(t.z) * inv.r[2].z) + (sf(t.x) * inv.r[0].z + sf(t.y) * inv.r[1].z);
  const sf targetLen = ScaledLen(lx, ly, lz, fmax_sse(fmax_sse(fabs_bits(lz), fabs_bits(ly)), fabs_bits(lx)));
  const sf kt = sf(1.0f) / targetLen;
  const Vec3 to{float(lx * kt), float(ly * kt), float(lz * kt)};

  const Vec4 e = Mul(mats[joints[chain.jointCount - 1].matrix], inv).r[3];
  const sf ex = e.x, ey = e.y, ez = e.z;
  const sf endLen = ScaledLen(ex, ey, ez, fmax_sse(fmax_sse(fabs_bits(ez), fabs_bits(ey)), fabs_bits(ex)));
  const sf ke = sf(1.0f) / endLen;
  const Vec3 from{float(ex * ke), float(ke * ey), float(ez * ke)};
  const Mat3 r = QuatToMat(QuatFromTo(from, to));

  const sf scale = ke * targetLen;
  pos[0] = {0.0f, 0.0f, 0.0f};
  for (int i = 1; i < chain.jointCount; ++i) {
    const Vec4 p = Mul(mats[joints[i].matrix], inv).r[3];
    const sf px = scale * p.x, py = scale * p.y, pz = scale * p.z;
    pos[i] = {float((py * r.r[1].x + px * r.r[0].x) + pz * r.r[2].x),
              float((py * r.r[1].y + px * r.r[0].y) + pz * r.r[2].y),
              float((py * r.r[1].z + px * r.r[0].z) + pz * r.r[2].z)};
  }
  if (flags & 1) pos[chain.jointCount - 1] = {float(lx), float(ly), float(lz)};
  return float(scale);
}

void ConeLimit(Vec3& p, const IkJoint& joint, const IkChain& chain) {
  const sf x = p.x, y = p.y, z = p.z;
  const sf d = (x * chain.axis.x + y * chain.axis.y) + z * chain.axis.z;
  const sf py = d * chain.axis.y, pz = d * chain.axis.z, px = d * chain.axis.x;
  const sf qx = x - px, qy = y - py, qz = z - pz;
  const sf sq = (qy * qy + qx * qx) + qz * qz;
  if (!(sq > sf(FloatFromBits(0x371c0732)))) return;  // 9.3e-6
  const sf l = sqrt_ss(sq);
  p = {float(l * joint.bendDir.x + px), float(l * joint.bendDir.y + py), float(l * joint.bendDir.z + pz)};
}

bool Relax(Vec3* pos, float tolerance, bool limits, const IkChain& chain, const IkBone* bones, const IkJoint* joints,
           const float (*weights)[2], const float* rest, int passes, const Globals& g) {
  const int sweeps = g.iterations * passes;
  sf err = 1.0f;
  for (int n = 0; n < sweeps && err > sf(tolerance);) {
    ++n;
    err = 0.0f;
    for (int i = 0; i < chain.boneCount; ++i) {
      const IkBone& bone = bones[i];
      Vec3& pa = pos[bone.a];
      Vec3& pb = pos[bone.b];
      const sf x = sf(pa.x) - pb.x, y = sf(pa.y) - pb.y, z = sf(pa.z) - pb.z;
      const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
      const sf s = sf(1.0f) / m;
      const sf xs = s * x, ys = s * y, zs = s * z;
      const sf len = sf(0.0f) < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : sf(0.0f);
      const sf e = len - rest[i];
      const sf k = e / ((sf(weights[i][1]) + weights[i][0]) * len);
      const sf ka = k * weights[i][0], kb = k * weights[i][1];
      Vec3 a{float(sf(pa.x) - ka * x), float(sf(pa.y) - ka * y), float(sf(pa.z) - ka * z)};
      Vec3 b{float(sf(pb.x) + kb * x), float(sf(pb.y) + kb * y), float(sf(pb.z) + kb * z)};
      if (g.limits && limits) {
        if (joints[bone.a].flags & 1) ConeLimit(a, joints[bone.a], chain);
        if (joints[bone.b].flags & 1) ConeLimit(b, joints[bone.b], chain);
      }
      pa = a;
      pb = b;
      err = fmax_sse(fabs_bits(e) / len, err);
    }
  }
  return sf(tolerance) > err;
}

}  // namespace msm2::ik

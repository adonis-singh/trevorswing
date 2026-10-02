// MSM2 IK solver (msm2/ik.h).
#include "msm2/ik.h"

#include <cstring>

namespace msm2::ik {

namespace {

// |v| with the max-component prescale (0 for the zero vector), squares summed y, x, z.
sf ScaledLen(sf x, sf y, sf z, sf m) {
  const sf s = sf(1.0f) / m;
  const sf xs = x * s, ys = y * s, zs = z * s;
  return sf(0.0f) < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : sf(0.0f);
}

sf MaxAbs(sf x, sf y, sf z) { return fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x)); }

// rm's rows 0-2 times a's 3x4 part; translation t.
Mat4 Rotate(const Mat4& rm, const Mat4& a, sf tx, sf ty, sf tz) {
  Mat4 n;
  for (int r = 0; r < 3; ++r) {
    const Vec4& k = rm.r[r];
    n.r[r] = {float((sf(k.x) * a.r[0].x + sf(k.y) * a.r[1].x) + sf(k.z) * a.r[2].x),
              float((sf(k.x) * a.r[0].y + sf(k.y) * a.r[1].y) + sf(k.z) * a.r[2].y),
              float((sf(k.x) * a.r[0].z + sf(k.y) * a.r[1].z) + sf(k.z) * a.r[2].z),
              float((sf(k.x) * a.r[0].w + sf(k.y) * a.r[1].w) + (sf(k.z) * a.r[2].w + k.w))};
  }
  n.r[3] = {float(tx), float(ty), float(tz), 1.0f};
  return n;
}

constexpr Quat kIdentity{0.0f, 0.0f, 0.0f, 1.0f};

}  // namespace

float Setup(const Mat4& target, uint32_t flags, const IkChain& chain, const IkJoint* joints, const Mat4* mats,
            Vec3* pos) {
  const Mat4 inv = InverseAffine(mats[joints[0].matrix]);
  const Vec4& t = target.r[3];
  const sf lx = (sf(t.w) * inv.r[3].x + sf(t.z) * inv.r[2].x) + (sf(t.x) * inv.r[0].x + sf(t.y) * inv.r[1].x);
  const sf ly = (sf(t.w) * inv.r[3].y + sf(t.z) * inv.r[2].y) + (sf(t.x) * inv.r[0].y + sf(t.y) * inv.r[1].y);
  const sf lz = (sf(t.w) * inv.r[3].z + sf(t.z) * inv.r[2].z) + (sf(t.x) * inv.r[0].z + sf(t.y) * inv.r[1].z);
  const sf targetLen = ScaledLen(lx, ly, lz, MaxAbs(lx, ly, lz));
  const sf kt = sf(1.0f) / targetLen;
  const Vec3 to{float(lx * kt), float(ly * kt), float(lz * kt)};

  const Vec4 e = Mul(mats[joints[chain.jointCount - 1].matrix], inv).r[3];
  const sf ex = e.x, ey = e.y, ez = e.z;
  const sf endLen = ScaledLen(ex, ey, ez, MaxAbs(ex, ey, ez));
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

void WriteBack(bool orient, const Mat4& target, const IkChain& chain, const IkJoint* joints, Mat4* mats,
               const Vec3* pos, float weight) {
  const int jc = chain.jointCount;
  const IkJoint& last = joints[jc - 1];
  Mat4 m[256];
  Quat q[256];
  sf len[256];
  const Mat4 root = mats[joints[0].matrix];
  m[0] = root;
  for (int i = 1; i < jc; ++i) {
    m[i] = mats[joints[i].matrix];
    const sf px = pos[i].x, py = pos[i].y, pz = pos[i].z;
    m[i].r[3] = {float(((px * root.r[0].x + py * root.r[1].x) + pz * root.r[2].x) + root.r[3].x),
                 float(((px * root.r[0].y + py * root.r[1].y) + pz * root.r[2].y) + root.r[3].y),
                 float(((px * root.r[0].z + py * root.r[1].z) + pz * root.r[2].z) + root.r[3].z), 1.0f};
  }
  for (int i = 0; i < jc - 1; ++i) {
    const Vec4 c = Mul(m[i + 1], InverseAffine(m[i])).r[3];
    const sf cx = c.x, cy = c.y, cz = c.z;
    len[i] = ScaledLen(cx, cy, cz, MaxAbs(cx, cy, cz));
    const sf k = sf(1.0f) / len[i];
    q[i] = QuatFromTo(joints[i + 1].restDir, {float(cx * k), float(cy * k), float(cz * k)});
  }

  sf tx = root.r[3].x, ty = root.r[3].y, tz = root.r[3].z;
  for (int i = 0; i < jc - 1; ++i) {
    Mat4& out = mats[joints[i].matrix];
    const Mat4 n = Rotate(QuatToMat4(QuatSlerp(kIdentity, q[i], weight)), out, tx, ty, tz);
    out = n;
    const Vec3& d = joints[i + 1].restDir;
    const sf dx = len[i] * d.x, dy = len[i] * d.y, dz = len[i] * d.z;
    tx = (dx * n.r[0].x + dy * n.r[1].x) + (dz * n.r[2].x + tx);
    ty = (dx * n.r[0].y + dy * n.r[1].y) + (dz * n.r[2].y + ty);
    tz = (dx * n.r[0].z + dy * n.r[1].z) + (dz * n.r[2].z + tz);
  }

  Mat4& end = mats[last.matrix];
  Quat turn;
  if (orient) {
    const Mat4 k = Mul(target, InverseAffine(end));
    turn = MatToQuat({k.r[0].x, k.r[0].y, k.r[0].z}, {k.r[1].x, k.r[1].y, k.r[1].z}, {k.r[2].x, k.r[2].y, k.r[2].z});
  } else {
    const Mat4& b = m[jc - 1];
    end = b;
    const Mat4 inv = InverseAffine(b);
    const Vec4& t = target.r[3];
    const sf lx = (sf(t.w) * inv.r[3].x + sf(t.z) * inv.r[2].x) + (sf(t.x) * inv.r[0].x + sf(t.y) * inv.r[1].x);
    const sf ly = (sf(t.w) * inv.r[3].y + sf(t.z) * inv.r[2].y) + (sf(t.x) * inv.r[0].y + sf(t.y) * inv.r[1].y);
    const sf lz = (sf(t.w) * inv.r[3].z + sf(t.z) * inv.r[2].z) + (sf(t.x) * inv.r[0].z + sf(t.y) * inv.r[1].z);
    const sf k = sf(1.0f) / ScaledLen(lx, ly, lz, MaxAbs(lx, ly, lz));
    turn = QuatFromTo(chain.endDir, {float(k * lx), float(k * ly), float(k * lz)});
  }
  end = Rotate(QuatToMat4(QuatSlerp(kIdentity, turn, weight)), end, tx, ty, tz);
}

void SolveChain(Slot& slot, const Mat4& invWorld, const IkChain& chain, const IkJoint* joints, const IkBone* bones,
                Mat4* mats, const Globals& g) {
  const int jc = chain.jointCount, bc = chain.boneCount;
  const Mat4 target = Mul(slot.target, invWorld);
  Vec3 pos[256], start[256];
  float rest[256], w[256][2];
  const sf scale = Setup(target, slot.flags, chain, joints, mats, pos);
  std::memcpy(start, pos, sizeof(Vec3) * jc);
  slot.result = 0;
  const bool limits = slot.flags >> 1 & 1;
  const sf invScale = sf(1.0f) / scale;
  for (int i = 0; i < bc; ++i) {
    w[i][0] = bones[i].weightA;
    w[i][1] = bones[i].weightB;
    const sf dx = sf(pos[i + 1].x) - pos[i].x, dy = sf(pos[i + 1].y) - pos[i].y, dz = sf(pos[i + 1].z) - pos[i].z;
    rest[i] = float(ScaledLen(dx, dy, dz, MaxAbs(dx, dy, dz)) * invScale);
  }

  const bool arm = chain.hash == 0x96811de1u || chain.hash == 0x6c8e2082u;
  const sf sign = chain.hash == 0x6c8e2082u ? sf(-1.0f) : sf(1.0f);
  const sf px = sign * chain.pole.x, py = sign * chain.pole.y, pz = sign * chain.pole.z;
  const int passes = arm + 1;
  const auto endWeights = [&] {
    w[0][1] = 0.5f;
    w[bc - 1][1] = 0.0f;
    w[bc - 1][0] = 0.5f;
  };
  const auto rigWeights = [&] {
    w[0][0] = bones[0].weightA;
    w[0][1] = bones[0].weightB;
    w[bc - 1][1] = bones[bc - 1].weightB;
  };
  const auto relax = [&] { return Relax(pos, chain.tolerance, limits, chain, bones, joints, w, rest, passes, g); };

  bool ok = false, usePole = chain.flags & 2;
  if (!usePole) {
    endWeights();
    ok = relax();
    if (ok) {
      slot.result = 3;
    } else if (arm) {
      std::memcpy(pos, start, sizeof(Vec3) * jc);
      usePole = true;
    } else {
      rigWeights();
      ok = relax();
      slot.result = ok ? 2 : 1;
    }
  }
  if (usePole) {
    const sf k = sqrt_ss(fmin_sse(fmax_sse(fabs_bits(sf(1.0f) - scale * scale), sf(0.003f)), sf(1.0f)));
    const int half = (jc - 2) / 2;
    const auto push = [&](int j, sf& ax, sf& ay, sf& az) {
      ax = ax + px * rest[j] * k;
      ay = ay + py * rest[j] * k;
      az = az + pz * rest[j] * k;
      pos[j] = {float(ax + pos[j].x), float(ay + pos[j].y), float(az + pos[j].z)};
    };
    sf ax = 0.0f, ay = 0.0f, az = 0.0f;
    for (int j = 1; j <= half + 1; ++j) push(j, ax, ay, az);
    ax = ay = az = 0.0f;
    for (int j = jc - 2; j >= half + 2; --j) push(j, ax, ay, az);
    endWeights();
    ok = relax();
    if (ok) {
      slot.result = 3;
    } else {
      rigWeights();
      ok = relax();
      slot.result = ok ? 2 : 1;
    }
  }
  WriteBack((slot.flags & 1) && ok, target, chain, joints, mats, pos, slot.weight);
}

void SolveActor(const uint8_t* rig, uint32_t mask, Slot* slots, const Mat4& world, Mat4* pose,
                const uint16_t* descendants, const Globals& g) {
  const RigHeader& h = *reinterpret_cast<const RigHeader*>(rig);
  const auto* chains = reinterpret_cast<const IkChain*>(rig + h.chains);
  const auto* joints = reinterpret_cast<const IkJoint*>(rig + h.joints);
  const auto* bones = reinterpret_cast<const IkBone*>(rig + h.bones);
  const auto* list = reinterpret_cast<const uint16_t*>(rig + h.jointList);
  Mat4 buf[256];
  for (int j = 0; j < h.jointCount; ++j) buf[j] = pose[list[j]];
  const Mat4 invWorld = InverseAffine(world);
  for (int c = 0; c < h.chainCount; ++c) {
    if (!(mask & (1u << (c & 31)))) continue;
    const IkChain& chain = chains[c];
    SolveChain(slots[c], invWorld, chain, joints + chain.joint0, bones + chain.bone0, buf, g);
  }
  for (int j = 0; j < h.jointCount; ++j) {
    const int k0 = list[j];
    const Mat4& p = pose[k0];
    Mat4& b = buf[j];
    for (int r = 0; r < 3; ++r) {
      const sf s = ScaledLen(p.r[r].x, p.r[r].y, p.r[r].z, MaxAbs(p.r[r].x, p.r[r].y, p.r[r].z));
      const sf x = b.r[r].x, y = b.r[r].y, z = b.r[r].z;
      const sf l2 = (x * x + y * y) + z * z;
      const sf k = s / sqrt_ss(l2);
      const bool degenerate = l2 < sf(FloatFromBits(0x26901d7d));  // 1e-15
      b.r[r].x = float(degenerate ? s : x * k);
      b.r[r].y = float(degenerate ? sf(0.0f) : y * k);
      b.r[r].z = float(degenerate ? sf(0.0f) : z * k);
    }
    const Mat4 delta = Mul(InverseAffine(p), b);
    for (int k = k0; k <= k0 + descendants[k0]; ++k) pose[k] = Mul(pose[k], delta);
  }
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

void StoreMatrix(Slot& slot, const Mat4& endWorld, const Mat4& locWorld, const Mat4& target, float weight,
                 uint8_t flag) {
  const Mat4 t{{Normalize4(target.r[0]), Normalize4(target.r[1]), Normalize4(target.r[2]), target.r[3]}};
  slot.target = Mul(Mul(endWorld, InverseAffine(locWorld)), t);
  slot.result = 0;
  slot.flags = uint8_t(flag * 2 | 1);
  slot.weight = weight;
}

void StorePoint(Slot& slot, const Mat4& endWorld, const Mat4& locWorld, const Vec3& point, float weight,
                uint8_t flag) {
  StoreMatrix(slot, endWorld, locWorld, {{locWorld.r[0], locWorld.r[1], locWorld.r[2], {point.x, point.y, point.z, 1.0f}}},
              weight, flag);
}

}  // namespace msm2::ik

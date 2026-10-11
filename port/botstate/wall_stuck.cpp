// BotStateWallStuck (msm2/wall_stuck.h), from the disassembly.
#include "msm2/wall_stuck.h"

#include <cstring>

namespace msm2::botstate {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);
constexpr uint32_t kDirectionNorth = 0x3444af63, kDirectionUp = 0xfc9d388b;

template <class T>
T Load(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// The robust normalisation of 0x8971c0: m = max(max(|z|, |y|), |x|); 0 < m: s = 1/m, v = s * c, then v / sqrt((y^2 + x^2) + z^2); else unchanged. Operand orders as the code: first y then x.
Vec3 Normalise(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (m > sf(0.0f)) {
    const sf s = sf(kOne) / m;
    const sf ny = s * y, nz = s * z, nx = s * x;
    const sf inv = sf(kOne) / SqrtSS((ny * ny + nx * nx) + nz * nz);
    return {float(inv * nx), float(inv * ny), float(inv * nz)};
  }
  return {float(x), float(y), float(z)};
}
}  // namespace

void UpdateJointMatrix(WallStuck& s, WallEnv& env) {
  static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const uint64_t handle = s.at<uint64_t>(WallStuck::kTarget);
  const uint8_t* actor = handle != 0 ? env.ResolveEntity(&s.at<uint64_t>(WallStuck::kTarget)) : env.ResolveActor32(&s.at<uint32_t>(WallStuck::kTarget32));
  if (!actor) return;
  const uint8_t* object = Load<const uint8_t*>(actor, 0);
  const uint8_t* rigid = object && object[0x5f] == 0 ? object : nullptr;
  const int32_t joint = s.at<int16_t>(WallStuck::kJoint);
  if (joint >= 0 && rigid) {
    const uint8_t* skeleton = Load<const uint8_t*>(rigid, 0x80);
    const uint8_t* table = Load<const uint8_t*>(skeleton, 0x138);
    const int32_t count = table ? Load<uint16_t>(table, 2) : 0;
    if (joint < count) {
      const Mat4 jointMatrix = Load<Mat4>(Load<const uint8_t*>(rigid, 0xd8), size_t(joint) << 6);
      s.at<Mat4>(WallStuck::kMatrix) = Mul(jointMatrix, Load<Mat4>(rigid, 0));
      return;
    }
  }
  std::memcpy(s.b + WallStuck::kMatrix, object ? object : reinterpret_cast<const uint8_t*>(kIdentity), 64);
}

void TransformPlane(WallStuck& s) {
  const Mat4 m = s.at<Mat4>(WallStuck::kMatrix);
  const sf m00 = m.r[0].x, m01 = m.r[0].y, m02 = m.r[0].z, m10 = m.r[1].x, m11 = m.r[1].y, m12 = m.r[1].z, m20 = m.r[2].x, m21 = m.r[2].y, m22 = m.r[2].z;
  const sf t0 = m.r[3].x, t1 = m.r[3].y, t2 = m.r[3].z;
  const Vec3 p = s.at<Vec3>(WallStuck::kWallPoint), n = s.at<Vec3>(WallStuck::kNormal), u = s.at<Vec3>(WallStuck::kUp);
  // the point: x = (b4 m10 + b0 m00) + (b8 m20 + t0), and alike
  const sf px = (sf(p.y) * m10 + sf(p.x) * m00) + (sf(p.z) * m20 + t0);
  const sf py = (sf(p.y) * m11 + sf(p.x) * m01) + (sf(p.z) * m21 + t1);
  const sf pz = (sf(p.x) * m02 + sf(p.y) * m12) + (sf(p.z) * m22 + t2);
  s.at<Vec3>(WallStuck::kWorldPoint) = {float(px), float(py), float(pz)};
  const sf nx = (sf(n.y) * m10 + sf(n.x) * m00) + sf(n.z) * m20;
  const sf ny = (sf(n.y) * m11 + sf(n.x) * m01) + sf(n.z) * m21;
  const sf nz = (sf(n.x) * m02 + sf(n.y) * m12) + sf(n.z) * m22;
  s.at<Vec3>(WallStuck::kWorldNormal) = Normalise(nx, ny, nz);
  const sf ux = (sf(u.y) * m10 + sf(u.x) * m00) + sf(u.z) * m20;
  const sf uy = (sf(u.x) * m01 + sf(u.y) * m11) + sf(u.z) * m21;
  const sf uz = (sf(u.x) * m02 + sf(u.y) * m12) + sf(u.z) * m22;
  s.at<Vec3>(WallStuck::kWorldUp) = Normalise(ux, uy, uz);
}

void Directions(const WallStuck& s, Vec3& out1, Vec3& out2) {
  const Vec3 n = s.at<Vec3>(WallStuck::kWorldNormal), u = s.at<Vec3>(WallStuck::kWorldUp);
  out1 = n;
  out2 = u;
  const uint32_t tag = s.at<uint32_t>(WallStuck::kDirectionTag);
  if (tag == kDirectionNorth) {
    out1 = {float(-sf(n.x)), float(-sf(n.y)), float(-sf(n.z))};
  } else if (s.at<uint32_t>(WallStuck::kKind) == 8) {
    out1 = u;
    out2 = n;
  } else if (tag == kDirectionUp) {
    out1 = u;
    out2 = {float(-sf(n.x)), float(-sf(n.y)), float(-sf(n.z))};
  }
}

}  // namespace msm2::botstate

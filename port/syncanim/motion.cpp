// The participant's per-frame motion of SyncedAnimManagerGame (0x369f210): the offset the participant's root has to travel this
// frame to reach the anchor (a), its facing (b) and its up (c), from the clip's windows, the actor object's matrix and the
// recorded poses. Float operations are the disassembly's, in its operand and summation order; each compare is the asm's branch.
#include "msm2/moving_surface.h"
#include "msm2/synced_anim.h"
#include "rows.h"

namespace msm2::syncanim {
namespace {

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980 at run time
constexpr float kTiny = 1.0000000036274937e-15f;  // .rdata 0x52f8500
constexpr float kRatioAt = 0.001f;                // .rdata 0x52fcc00
constexpr float kRadToDeg = 57.2957763671875f;    // .rdata 0x530c2a0
constexpr float kDegLimit = 5.0f;                 // .rdata 0x52f9be8

template <class T> T Load(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}

sf Abs(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) & 0x7fffffffu); }
Vec3 Rows3(const Mat4& m, int r) { return {m.r[r].x, m.r[r].y, m.r[r].z}; }

// 0xb08f70 (a, b): a Mat4 times a rotation (Mat3): the rows' w are 0, the translation row is carried by it, its w is 1.
Mat4 MulAffine(const Mat4& a, const Mat3& b) {
  const sf b00 = b.r[0].x, b01 = b.r[0].y, b02 = b.r[0].z, b10 = b.r[1].x, b11 = b.r[1].y, b12 = b.r[1].z, b20 = b.r[2].x,
           b21 = b.r[2].y, b22 = b.r[2].z;
  Mat4 o;
  for (int r = 0; r < 3; ++r) {
    const sf x = a.r[r].x, y = a.r[r].y, z = a.r[r].z;
    o.r[r] = {float((b10 * y + b00 * x) + z * b20), float((y * b11 + b01 * x) + z * b21), float((y * b12 + x * b02) + z * b22), 0.0f};
  }
  const sf t0 = a.r[3].x, t1 = a.r[3].y, t2 = a.r[3].z;
  o.r[3] = {float((b00 * t0 + t1 * b10) + t2 * b20), float((t0 * b01 + t1 * b11) + t2 * b21), float((t0 * b02 + t1 * b12) + t2 * b22), 1.0f};
  return o;
}

Mat3 Pack(const Mat4& m) { return {{Rows3(m, 0), Rows3(m, 1), Rows3(m, 2)}}; }

}  // namespace

// 0x369f210 (the original's order of arguments: m, id, &a, &b, &c; each output may be null)
void Motion(SyncedAnimManager& m, int id, Vec3* outA, Vec3* outB, Vec3* outC, SyncedEnv& env) {
  const sf zero = 0.0f, one = 1.0f;
  const sf dt = env.StateDt(m);
  Vec3 a = {0.0f, 0.0f, 0.0f}, b = {0.0f, 0.0f, 1.0f}, c = {0.0f, 1.0f, 0.0f};
  const auto emit = [&] {
    if (outA != nullptr) *outA = a;
    if (outB != nullptr) *outB = b;
    if (outC != nullptr) *outC = c;
  };
  Participant* rec = nullptr;
  for (Participant* p = m.part; p != m.part + m.count; ++p)
    if (p->id == uint32_t(id)) {
      rec = p;
      break;
    }
  if (rec == nullptr) return emit();
  const uint32_t idArg = uint32_t(id);
  const uint8_t* const ent = env.Entity(&idArg);
  if (ent == nullptr) return emit();
  // the actor object's transform (identity without an object), then the actor matrix, then the object again
  const uint8_t* const obj = Load<const uint8_t*>(ent);
  const Mat4 M = obj != nullptr ? Load<Mat4>(obj) : kIdentity;
  const Mat4 A = env.ActorMatrix(ent);
  if (const uint8_t* const o = Load<const uint8_t*>(ent)) {
    // the object's two direction vectors scaled by the reciprocals of their lengths (a 0 scale when not above 0)
    const sf w1 = Load<float>(o + 0x78);
    const sf s1 = w1 > zero ? one / w1 : zero;
    b = {float(s1 * sf(Load<float>(o + 0x20))), float(s1 * sf(Load<float>(o + 0x24))), float(s1 * sf(Load<float>(o + 0x28)))};
    const sf w2 = Load<float>(o + 0x74);
    const sf s2 = w2 > zero ? one / w2 : zero;
    c = {float(s2 * sf(Load<float>(o + 0x10))), float(s2 * sf(Load<float>(o + 0x14))), float(s2 * sf(Load<float>(o + 0x18)))};
  }
  uint8_t fl = rec->flags;
  if ((fl & 2) == 0) return emit();
  const sf t0 = rec->times[0], t1 = rec->times[1], t2 = rec->times[2], t3 = rec->times[3], t4 = rec->times[4], t5 = rec->times[5];
  const sf L = rec->clipLimit;
  const Mat4& X = rec->xformCopy;
  const sf sx = rec->shift.x, sy = rec->shift.y, sz = rec->shift.z;
  sf px, py, pz;
  sf T = zero;  // segment C's time to the second window
  // posC through the object's rotation, plus the shift (segments A and B)
  const auto rotated = [&] {
    const sf cx = rec->posC.x, cy = rec->posC.y, cz = rec->posC.z;
    px = ((sf(M.r[1].x) * cy + sf(M.r[0].x) * cx) + sf(M.r[2].x) * cz) + sx;
    py = ((sf(M.r[1].y) * cy + sf(M.r[0].y) * cx) + sf(M.r[2].y) * cz) + sy;
    pz = ((sf(M.r[1].z) * cy + sf(M.r[0].z) * cx) + sf(M.r[2].z) * cz) + sz;
  };
  if (!(L >= t0)) {
    rotated();
    rec->rates[0] = 0.0f;
  } else if (L > t2 && (fl & 0x80) != 0) {
    rotated();
    rec->rates[0] = 1.0f;
  } else if (!(L >= t1)) {
    T = t1 - fmax_sse(L - dt, zero);
    const sf dx = sf(X.r[3].x) - (sf(M.r[3].x) + sx), dy = sf(X.r[3].y) - (sf(M.r[3].y) + sy), dz = sf(X.r[3].z) - (sf(M.r[3].z) + sz);
    const sf len1 = Len(rec->posC);
    const Vec3 d = {float(sf(rec->posB.x) - sf(rec->posePos.x)), float(sf(rec->posB.y) - sf(rec->posePos.y)),
                    float(sf(rec->posB.z) - sf(rec->posePos.z))};
    const sf len2 = Len(d);
    const sf total = len2 + len1;
    const sf l3 = Len({float(dx), float(dy), float(dz)});
    const sf raw = total > sf(kRatioAt) && (rec->flags2 & 0x10) == 0 ? len1 / total : dt / T;
    const sf alpha = fmin_sse(fmax_sse(raw, zero), one);
    const sf scaled = alpha * l3;
    const bool follow = m.kind == 0 ? rec->kind == 0 : (m.kind == 1 && int32_t(rec->kind) == m.hostIndex);
    const sf vk = follow ? fmax_sse(fmin_sse(l3, len1), scaled) : scaled;
    const sf s2 = (dx * dx + dy * dy) + dz * dz;
    const sf q = vk / sqrt_ss(s2);
    const bool tiny = s2 < sf(kTiny);
    px = (tiny ? vk : dx * q) + sx;
    py = (tiny ? zero : dy * q) + sy;
    pz = (tiny ? zero : dz * q) + sz;
    rec->rates[0] = float(alpha);
  } else {
    px = sf(X.r[3].x) - sf(M.r[3].x);
    py = sf(X.r[3].y) - sf(M.r[3].y);
    pz = sf(X.r[3].z) - sf(M.r[3].z);
    fl |= 8;
    rec->rates[0] = 1.0f;
    rec->flags = fl;
  }
  a = {float(px), float(py), float(pz)};
  sf alpha2 = zero;  // 0 until a later window sets it (the second rate)
  const Mat3 AM = Pack(A);
  const auto facing = [&](const Mat3& rot) {  // b = the third row, c = the second row, normalised
    const Mat3 P = MulRows(rot, AM);
    b = Norm(P.r[2]);
    c = Norm(P.r[1]);
  };
  if (!(L >= t3)) {
    facing(QuatToMat(rec->quatC));
  } else if (L > t5 && (fl & 0x80) != 0) {
    facing(QuatToMat(rec->quatC));
    alpha2 = one;
  } else if (L >= t4) {
    b = {X.r[2].x, X.r[2].y, X.r[2].z};
    c = {X.r[1].x, X.r[1].y, X.r[1].z};
    fl |= 0x10;
    rec->flags = fl;
    alpha2 = one;
  } else {
    const sf T2 = t4 - fmax_sse(L - dt, zero);
    // the pose rotation's inverse (conjugate over the squared length)
    const sf cx = -sf(rec->poseQuat.x), cy = -sf(rec->poseQuat.y), cz = -sf(rec->poseQuat.z), cw = rec->poseQuat.w;
    const sf k = one / ((cw * cw + cz * cz) + (cy * cy + cx * cx));
    const Quat qInv = {float(cx * k), float(cy * k), float(cz * k), float(cw * k)};
    const Quat q1 = surface::QuatMul(rec->anchorQuat, qInv);
    const Quat q2 = surface::QuatMul(q1, rec->quatC);
    const Mat3 P = MulRows(QuatToMat(q2), AM);
    const Mat3 Pt = {{{P.r[0].x, P.r[1].x, P.r[2].x}, {P.r[0].y, P.r[1].y, P.r[2].y}, {P.r[0].z, P.r[1].z, P.r[2].z}}};
    const Mat4 out = MulAffine(X, Pt);
    const float yaw = Atan2(out.r[2].x, out.r[2].z);
    const Quat qa = AxisAngle({0.0f, 1.0f, 0.0f}, yaw);
    const sf ix = -sf(qa.x), iy = -sf(qa.y), iz = -sf(qa.z), iw = qa.w;
    const sf kb = one / ((iy * iy + ix * ix) + (iz * iz + iw * iw));
    const sf jx = kb * ix, jy = kb * iy, jz = kb * iz, jw = iw * kb;
    const Quat qo = MatToQuat(Rows3(out, 0), Rows3(out, 1), Rows3(out, 2));
    const sf ox = qo.x, oy = qo.y, oz = qo.z, ow = qo.w;
    const Quat rq = {float(((ow * jx + ox * jw) - oz * jy) + oy * jz), float(((oz * jx + oy * jw) + ow * jy) - ox * jz),
                     float((oz * jw - oy * jx) + ox * jy + ow * jz), float(((ow * jw - ox * jx) - oy * jy) - oz * jz)};
    Vec3 axis;
    float ang1, ang2;
    QuatToAxisAngle(rec->quatC, &axis, &ang1);
    QuatToAxisAngle(q2, &axis, &ang2);
    const sf deg1 = Abs(sf(kRadToDeg) * ang1), deg2 = Abs(sf(kRadToDeg) * ang2);
    const sf raw = deg2 > sf(kDegLimit) && (rec->flags2 & 0x10) == 0 ? deg1 / deg2 : dt / T2;
    alpha2 = fmin_sse(fmax_sse(raw, zero), one);
    const Quat identity = {0.0f, 0.0f, 0.0f, 1.0f};  // .rdata 0x5305720
    const Quat s1 = QuatSlerp(identity, qa, float(alpha2));
    const Quat s2 = QuatSlerp(identity, rq, float(alpha2));
    const Quat q3 = surface::QuatMul(rec->quatC, s2);
    const Quat q4 = surface::QuatMul(q3, s1);
    facing(QuatToMat(q4));
  }
  rec->rates[1] = float(alpha2);
  rec->flags |= 0x80;
  rec->motion = a;
  emit();
}

}  // namespace msm2::syncanim

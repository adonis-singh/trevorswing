// ProceduralJointAlign's blend and job (msm2/prop_align.h). Float operations are the disassembly's, in its operand order.
#include "msm2/prop_align.h"

#include "msm2/synced_anim.h"

namespace msm2::propalign {
namespace {

constexpr float kUnset = 1e30f;                        // .rdata 0x52f96c0
const float kTiny = FloatFromBits(0x26901d7d);         // .rdata 0x52f8500, 1e-15
const float kSmall = FloatFromBits(0x38d1b717);        // .rdata 0x52f7dd4, 1e-4

// vucomiss + jne: equal, or unordered.
bool Same(float a, float b) { return !(a < b || a > b); }

// A basis row of 0x32664b0's result: the row scaled to `length`, or (length, 0, 0) for a row shorter than 1e-15 squared (3266b36..3266cc6).
void ScaleRow(Vec4& r, sf length) {
  const sf x = r.x, y = r.y, z = r.z;
  const sf n = (x * x + y * y) + z * z;
  const sf k = length / sqrt_ss(n);
  const bool tiny = n < sf(kTiny);
  r.x = tiny ? float(length) : float(x * k);
  r.y = tiny ? 0.0f : float(y * k);
  r.z = tiny ? 0.0f : float(z * k);
}

// 0x3128b70: the axis of the largest magnitude (an unordered compare falls to the later axis).
int LargestAxis(const Vec3& v) {
  const float x = fabs_bits(v.x), y = fabs_bits(v.y), z = fabs_bits(v.z);
  if (!(x >= y)) return !(y >= z) ? 2 : 1;
  return x >= z ? 0 : 2;
}

// 0x3127690: a vector at a right angle to v: the smallest component's axis is 0, the other two are exchanged with one sign flipped.
Vec3 Perpendicular(const Vec4& v) {
  const float x = fabs_bits(v.x), y = fabs_bits(v.y), z = fabs_bits(v.z);
  const int i = x > y ? (!(z >= y) ? 2 : 1) : (z >= x ? 0 : 2);
  const int a = (i + 2) % 3, b = (i + 1) % 3;
  const float* in = &v.x;
  float out[3];
  out[i] = 0.0f;
  out[b] = in[a];
  out[a] = float(-sf(in[b]));
  return {out[0], out[1], out[2]};
}

}  // namespace

// 0x3265ac0
Mat4 FixBasis(const Mat4& in) {
  Mat4 m = in;
  const Vec3 lengths = RowLengths(m);
  const sf limit = kSmall;
  // The cross (a0 - a1, b0 - b1, c0 - c1) of the two other rows, or for a zero cross a right angle to the longest row.
  const auto fix = [&](Vec4& row, sf a0, sf a1, sf b0, sf b1, sf c0, sf c1) {
    Vec3 v{float(a0 - a1), float(b0 - b1), float(c0 - c1)};
    if (Same(v.x, 0.0f) && Same(v.y, 0.0f) && Same(v.z, 0.0f)) v = Perpendicular(m.r[LargestAxis(lengths)]);
    row = {v.x, v.y, v.z, 0.0f};
  };
  bool fixed = false;
  Vec4 &r0 = m.r[0], &r1 = m.r[1], &r2 = m.r[2];
  if (!(sf(lengths.x) >= limit)) {  // 3265b16..3265bb5
    const sf c = sf(r2.y) * r1.x;
    fix(r0, sf(r2.z) * r1.y, sf(r2.y) * r1.z, sf(r1.z) * r2.x, sf(r2.z) * r1.x, c, sf(r1.y) * r2.x);
    fixed = true;
  }
  if (!(sf(lengths.y) >= limit)) {  // 3265bd0..3265c73
    const sf c = sf(r0.y) * r2.x;
    fix(r1, sf(r2.y) * r0.z, sf(r2.z) * r0.y, sf(r2.z) * r0.x, sf(r0.z) * r2.x, c, sf(r2.y) * r0.x);
    fixed = true;
  }
  if (!(sf(lengths.z) >= limit)) {  // 3265c8e..3265d2a
    const sf c = sf(r1.y) * r0.x;
    fix(r2, sf(r0.y) * r1.z, sf(r0.z) * r1.y, sf(r0.z) * r1.x, sf(r1.z) * r0.x, c, sf(r0.y) * r1.x);
    fixed = true;
  }
  return fixed ? syncanim::Orthonormalize(m) : m;
}

// 0x3265160: 32651a0..32651ca
void Init(Align& c) {
  c.blend = 0.0f;
  c.flags = uint8_t((c.flags & 0xfc) | kBlendIn);
  c.blendTime = kUnset;
  c.rate = kUnset;
  c.blendTarget = 1.0f;
}

// 0x3265520
bool BlendStep(Align& c, float dt) {
  if ((c.flags & 3) == 0) return true;
  if (c.flags & kBlendIn) {
    c.blend = MoveTowards(c.blend, c.blendTarget, c.rate, dt);
    if (c.blend >= c.blendTarget) {  // vcomiss + jb
      c.blend = 1.0f;
      c.flags &= uint8_t(~kBlendIn);  // vf12 0x3265620
    }
    return true;
  }
  c.blend = MoveTowards(c.blend, c.blendTarget, c.rate, dt);
  if (!(c.blend > c.blendTarget)) {  // vcomiss + ja: below, equal or unordered
    c.blend = 0.0f;
    if (c.flags & kRemove) return false;  // vf13 0x3265630
    c.flags &= uint8_t(~kBlendOut);
  }
  return true;
}

// 0x3266290
void BlendOut(Align& c, float time, bool remove) {
  c.blendTarget = 0.0f;
  c.flags = uint8_t((c.flags & 0xfa) | (remove ? kRemove : 0) | kBlendOut);
  c.blendTime = time < kSmall ? kUnset : time;
  c.rate = time >= kSmall ? float(sf(1.0f) / time) : kUnset;
}

// 0x40e0a0
Vec3 RowLengths(const Mat4& m) {
  const auto length = [](const Vec4& r) {
    const sf big = fmax_sse(fmax_sse(fabs_bits(sf(r.z)), fabs_bits(sf(r.y))), fabs_bits(sf(r.x)));
    const sf inv = sf(1.0f) / big;
    const sf x = inv * r.x, y = inv * r.y, z = inv * r.z;
    const sf n = sqrt_ss((y * y + x * x) + z * z) * big;
    return sf(0.0f) < big ? float(n) : 0.0f;
  };
  return {length(m.r[0]), length(m.r[1]), length(m.r[2])};
}

// 0x32664b0
void Process(const Align& c, uint32_t start, uint32_t end, const Mat4& host, const Mat4& guestIn, std::span<JointEntry> entries, const JointFn& joint) {
  const bool fromGuest = (c.flags & kFromGuest) != 0;
  const sf side = fromGuest ? 1.0f : 0.0f;
  // 32665f2..32666f5: the auto weight's axis, from the start joint to the end joint of the pose.
  bool autoWeight = false;
  sf sx = 0.0f, sy = 0.0f, sz = 0.0f, dx = 0.0f, dy = 0.0f, dz = 0.0f, length = 0.0f;
  if (start != 0 && end != 0) {
    const Mat4* a = joint(start);
    const Mat4* b = joint(end);
    if (a && b) {
      sx = a->r[3].x, sy = a->r[3].y, sz = a->r[3].z;
      dx = sf(b->r[3].x) - sx;
      dy = sf(b->r[3].y) - sy;
      dz = sf(b->r[3].z) - sz;
      const sf big = fmax_sse(fmax_sse(fabs_bits(dy), fabs_bits(dz)), fabs_bits(dx));
      if (big > sf(0.0f)) {
        const sf inv = sf(1.0f) / big;
        dy = dy * inv;
        dz = dz * inv;
        dx = dx * inv;
        const sf n = sqrt_ss((dy * dy + dx * dx) + dz * dz);
        const sf k = sf(1.0f) / n;
        dx = dx * k;
        dy = dy * k;
        dz = dz * k;
        length = n * big;
      }
      autoWeight = true;
    }
  }
  Mat4 guest = guestIn;
  if (c.flags & kGuestOffset) {  // 32667c3..32667f9
    guest.r[3] = {float(sf(guest.r[3].x) + c.guestOffset.x), float(sf(guest.r[3].y) + c.guestOffset.y), float(sf(guest.r[3].z) + c.guestOffset.z), 1.0f};
  }
  // 32667fe..32668dd: `from` takes the joint out of the animation's guest frame (or into the target), `to` into the real one.
  Mat4 from, to;
  if (fromGuest) {
    from = c.target;
    to = Mul(host, InverseAffine(guest));
  } else {
    from = InverseAffine(c.target);
    to = Mul(guest, InverseAffine(host));
  }
  if (c.flags & kPositionOnly) {
    const Mat4 back = InverseAffine(from);
    to.r[0] = back.r[0], to.r[1] = back.r[1], to.r[2] = back.r[2];
  }
  for (JointEntry& e : entries) {
    const Mat4* now = joint(e.joint);
    if (!now) continue;
    // 3266936..3266995: a pose the last apply left (no new animation frame) is the one before that apply again.
    Mat4 m = *now;
    if (Same(m.r[3].x, e.applied.x) && Same(m.r[3].y, e.applied.y) && Same(m.r[3].z, e.applied.z)) m = e.pose;
    else e.pose = m;
    m = FixBasis(m);  // after the pose is kept; the weight below reads the translation, which the fix leaves
    const Mat4 moved = Mul(Mul(m, from), to);
    const Mat4 local = Mul(InverseAffine(m), moved);
    const Quat q = MatToQuat({local.r[0].x, local.r[0].y, local.r[0].z}, {local.r[1].x, local.r[1].y, local.r[1].z}, {local.r[2].x, local.r[2].y, local.r[2].z});
    const Vec3 scale = RowLengths(local);
    // 3266a37..3266ad7: the weight (a negative one is the joint's place along the axis), then the blend.
    sf w = e.weight;
    if (autoWeight && !(w >= sf(0.0f))) {
      const sf px = sf(m.r[3].x) - sx, pz = sf(m.r[3].z) - sz, py = sf(m.r[3].y) - sy;
      w = length > sf(0.0f) ? ((py * dy + px * dx) + pz * dz) / length : sf(0.0f);
    }
    w = fmin_sse(fmax_sse(w, sf(0.0f)), sf(1.0f));
    const sf d = side - w;
    const sf k = (fromGuest ? d : -d) * c.blend;
    const Quat turn = QuatSlerp({0.0f, 0.0f, 0.0f, 1.0f}, q, float(k));  // the identity quaternion .data 0xa0199c0
    const sf s0 = (sf(scale.x) - 1.0f) * k + 1.0f, s1 = (sf(scale.y) - 1.0f) * k + 1.0f, s2 = (sf(scale.z) - 1.0f) * k + 1.0f;
    Mat4 out = QuatToMat4(turn);
    out.r[3] = {float(k * local.r[3].x), float(k * local.r[3].y), float(sf(local.r[3].z) * k), 1.0f};
    ScaleRow(out.r[0], s0);
    ScaleRow(out.r[1], s1);
    ScaleRow(out.r[2], s2);
    e.delta = out;
  }
}

// 0x2b12ce0
Mat4 Apply(const Mat4& model, const Mat4& d) {
  using simd::f32x4;
  const f32x4 diag = simd::setr_ps(d.r[0].x, d.r[1].y, d.r[2].z, 0.0f);
  const f32x4 next = simd::setr_ps(d.r[1].x, d.r[2].y, d.r[0].z, 0.0f);
  const f32x4 last = simd::setr_ps(d.r[2].x, d.r[0].y, d.r[1].z, 0.0f);
  const f32x4 move = simd::setr_ps(d.r[3].x, d.r[3].y, d.r[3].z, 1.0f);  // .rdata 0x5305720's w
  Mat4 out;
  for (int i = 0; i < 4; ++i) {
    const f32x4 r = simd::loadu_ps(&model.r[i].x);
    const f32x4 zxy = simd::shuffle_ps<0xd2>(r, r), yzx = simd::shuffle_ps<0xc9>(r, r);
    f32x4 v = i < 3 ? simd::mul_ps(zxy, last) : simd::fmadd_ps(zxy, last, move);
    v = simd::fmadd_ps(yzx, next, v);
    v = simd::fmadd_ps(r, diag, v);
    simd::storeu_ps(&out.r[i].x, v);
  }
  return out;
}

}  // namespace msm2::propalign

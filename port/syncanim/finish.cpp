// The participants' final position (0x36a4530) and the push-apart it adds (0x369dcf0). Float operations are the
// disassembly's, in its operand and summation order (a NaN keeps the first operand's payload); each compare is written as the
// asm's branch: `vcomiss a, b; ja / jae / jb / jbe` is a > b, a >= b, a < b or unordered, a <= b or unordered.
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

sf Abs(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) & 0x7fffffffu); }  // vandps with 0x52f5ab0
constexpr float kTiny = 1.0000000036274937e-15f;  // .rdata 0x52f8500 (1e-15): a squared length below it has no direction

// The participant at an index as the exe addresses it (m + 0x4c + 0x344 * i, no range check).
const Participant& PartAt(const SyncedAnimManager& m, int64_t i) {
  return *reinterpret_cast<const Participant*>(m.raw + offsetof(SyncedAnimManager, part) + 0x344 * i);
}

}  // namespace

// 0x369dcf0
Vec3 PushApart(const SyncedAnimManager& m, const Participant* self, const PushTunables& tun) {
  if ((m.flags & 0x10) == 0) return {0.0f, 0.0f, 0.0f};
  const sf zero = 0.0f, one = 1.0f;
  sf best = 0.0f;  // the longest accepted push so far (xmm12)
  float ox = 0.0f, oz = 0.0f;
  for (const Participant* p = m.part; p != m.part + m.count; ++p) {
    if (p == self) {
      if ((p->flags & 0x20) != 0) return {0.0f, 0.0f, 0.0f};  // a pending join: no push at all
      continue;
    }
    const sf vx = self->pushVec.x, vy = self->pushVec.y, vz = self->pushVec.z;
    // the direction of self's vector (unit, or the vector itself when its largest |component| is not above 0) and its length
    const sf mx = fmax_sse(fmax_sse(Abs(vz), Abs(vy)), Abs(vx));
    sf ux, uy, uz, len;
    if (mx > zero) {
      const sf s = one / mx;
      const sf y = vy * s, z = vz * s, x = vx * s;
      const sf r = sqrt_ss((y * y + x * x) + z * z);
      const sf k = one / r;
      ux = x * k, uy = y * k, uz = z * k;
      len = r * mx;
    } else {
      ux = vx, uy = vy, uz = vz;
      len = zero;
    }
    const sf px = p->pushVec.x, py = p->pushVec.y, pz = p->pushVec.z;
    const sf dot = (uy * py + ux * px) + uz * pz;
    const sf t = fmin_sse(fmax_sse(dot, -len), len);  // the part of p's vector along u, clamped to +-length
    const sf ex = px - ux * t, ez = pz - uz * t;     // what is left of it in the ground plane
    const sf m2 = fmax_sse(Abs(ex), Abs(ez));
    const sf k2 = one / m2;
    const sf a = k2 * ex, b = k2 * ez;
    const sf flen = zero < m2 ? sqrt_ss(a * a + b * b) * m2 : zero;
    if (sf(tun.minLength) >= zero && flen > sf(tun.minLength) && flen > best) {
      const sf mag = fmin_sse(flen * sf(tun.scale), sf(tun.cap));
      const sf s2 = ex * ex + ez * ez;
      const bool tiny = s2 < sf(kTiny);
      const sf q = mag / sqrt_ss(s2);
      ox = tiny ? float(mag) : float(q * ex);
      oz = tiny ? 0.0f : float(q * ez);
      best = flen;
    }
  }
  return {ox, 0.0f, oz};
}

// 0x36a4530
void FinishParticipant(SyncedAnimManager& m, Participant& rec, const PushTunables& tun) {
  const sf t0 = m.part[0].clipTime;
  const sf t2 = rec.times[2];
  const int32_t kind = m.kind;
  const uint32_t rk = rec.kind;
  const Mat4& P = m.part[0].xformCopy;
  const Vec4& at = m.anchor.r[3];
  const sf a = rec.locator0.r[3].x, b = rec.locator0.r[3].y, c = rec.locator0.r[3].z;
  Vec3 o;
  bool pushable;
  const Participant* self;
  switch (kind) {
    case 0:
    case 4:  // follows the first participant
      pushable = kind != 4;
      self = &m.part[0];
      if (rk == 0) {
        o = {at.x, at.y, at.z};
      } else {
        o = {float(((b * sf(P.r[1].x) + a * sf(P.r[0].x)) + c * sf(P.r[2].x)) + sf(at.x)),
             float(((b * sf(P.r[1].y) + a * sf(P.r[0].y)) + c * sf(P.r[2].y)) + sf(at.y)),
             float(((b * sf(P.r[1].z) + a * sf(P.r[0].z)) + c * sf(P.r[2].z)) + sf(at.z))};
      }
      break;
    case 2: {  // the anchor point turned by the pose rotation
      if (rk == 0) {
        const Vec3 src = t0 > sf(rec.times[1]) ? rec.posePos : rec.posB;
        const Vec3 rot = Rotate(src, rec.samples[0].q);
        const sf x = sf(rot.x) + sf(rec.samples[0].p.x), y = sf(rot.y) + sf(rec.samples[0].p.y),
                 z = sf(rot.z) + sf(rec.samples[0].p.z);
        const Mat4& A = m.anchor;
        o = {float((x * sf(A.r[0].x) + y * sf(A.r[1].x)) + z * sf(A.r[2].x) + sf(at.x)),
             float((y * sf(A.r[1].y) + x * sf(A.r[0].y)) + z * sf(A.r[2].y) + sf(at.y)),
             float((y * sf(A.r[1].z) + x * sf(A.r[0].z)) + z * sf(A.r[2].z) + sf(at.z))};
      } else {
        o = {float((b * sf(P.r[1].x) + a * sf(P.r[0].x)) + (c * sf(P.r[2].x) + sf(P.r[3].x))),
             float((b * sf(P.r[1].y) + a * sf(P.r[0].y)) + (c * sf(P.r[2].y) + sf(P.r[3].y))),
             float((b * sf(P.r[1].z) + a * sf(P.r[0].z)) + (c * sf(P.r[2].z) + sf(P.r[3].z)))};
      }
      rec.xformCopy.r[3] = {o.x, o.y, o.z, 1.0f};
      return;
    }
    case 1:
    case 3: {  // follows the host
      pushable = kind != 3;
      const Participant& H = PartAt(m, m.hostIndex);
      self = &H;
      if (rk == 0) {
        // the host's local point through its locator, plus the offset of this participant's inverse locator through the host
        const sf px = H.localPoint.x, py = H.localPoint.y, pz = H.localPoint.z;
        const Mat4& L = H.locator2;
        const Mat4& X = H.xformCopy;
        const Mat4 inv = InverseRigid(rec.locator0);
        const sf ix = inv.r[3].x, iy = inv.r[3].y, iz = inv.r[3].z;
        const sf ox_ = (((sf(L.r[0].x) * px + sf(L.r[1].x) * py) + sf(L.r[2].x) * pz) + sf(at.x)) +
                       ((iy * sf(X.r[1].x) + ix * sf(X.r[0].x)) + iz * sf(X.r[2].x));
        const sf oy_ = ((iy * sf(X.r[1].y) + ix * sf(X.r[0].y)) + iz * sf(X.r[2].y)) +
                       (((sf(L.r[0].y) * px + py * sf(L.r[1].y)) + sf(L.r[2].y) * pz) + sf(at.y));
        const sf oz_ = ((iy * sf(X.r[1].z) + ix * sf(X.r[0].z)) + iz * sf(X.r[2].z)) +
                       (((px * sf(L.r[0].z) + py * sf(L.r[1].z)) + sf(L.r[2].z) * pz) + sf(at.z));
        o = {float(ox_), float(oy_), float(oz_)};
      } else if (int32_t(rk) == m.hostIndex) {
        o = {at.x, at.y, at.z};
      } else {
        const sf d0 = rec.localPoint.x, d1 = rec.localPoint.y, d2 = rec.localPoint.z;
        const Mat4& L = rec.locator2;
        const sf sx = (d0 * sf(L.r[0].x) + d1 * sf(L.r[1].x)) + d2 * sf(L.r[2].x);
        const sf sy = (d1 * sf(L.r[1].y) + d0 * sf(L.r[0].y)) + d2 * sf(L.r[2].y);
        const sf sz = (d1 * sf(L.r[1].z) + d0 * sf(L.r[0].z)) + d2 * sf(L.r[2].z);
        o = {float(((b * sf(P.r[1].x) + a * sf(P.r[0].x)) + (c * sf(P.r[2].x) + sf(P.r[3].x))) - sx),
             float(((b * sf(P.r[1].y) + a * sf(P.r[0].y)) + (c * sf(P.r[2].y) + sf(P.r[3].y))) - sy),
             float(((b * sf(P.r[1].z) + a * sf(P.r[0].z)) + (c * sf(P.r[2].z) + sf(P.r[3].z))) - sz)};
      }
      break;
    }
    default:
      return;
  }
  rec.xformCopy.r[3] = {o.x, o.y, o.z, 1.0f};
  if (pushable && (m.part[0].flags & 8) != 0 && (PartAt(m, m.hostIndex).flags & 8) != 0 && !(t0 >= t2)) {
    const Vec3 r = PushApart(m, self, tun);
    rec.xformCopy.r[3] = {float(sf(r.x) + sf(o.x)), float(sf(r.y) + sf(o.y)), float(sf(r.z) + sf(o.z)), 1.0f};
  }
}

}  // namespace msm2::syncanim

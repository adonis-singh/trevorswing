// The manager's per-participant sync anchor 0x36a0340 (what the finisher camera's mover asks for: 0x99e1e0) and the matrix orthonormalisation it ends
// with, 0x43ef00. Every float operation follows the disassembly's operand order (sf: one strict instruction each).
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

template <class T> T Ld(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}

}  // namespace

// 0x43ef00(out, m): row 0 is the unit cross of m's rows 1 and 2 turned to face m's row 0, row 2 the unit cross of row 1 and that, turned to face m's row 2,
// row 1 m's row 1 normalised; the translation is copied and w = 1. A vector whose largest component is not above 0 becomes the axis the row would
// default to ((1, 0, 0), (0, 1, 0), (0, 0, 1)).
Mat4 Orthonormalize(const Mat4& in) {
  const float* s = &in.r[0].x;
  const sf zero = 0.0f, one = 1.0f;
  const sf s4 = s[4], s5 = s[5], s6 = s[6];
  const sf c8 = s5 * s[10] - s6 * s[9];
  const sf c9 = s6 * s[8] - s4 * s[10];
  const sf c10 = s4 * s[9] - s5 * s[8];
  sf n0, n1, n2;
  const sf mx = fmax_sse(fmax_sse(fabs_bits(c10), fabs_bits(c9)), fabs_bits(c8));
  if (mx > zero) {
    const sf inv = one / mx;
    const sf a4 = inv * c9, a5 = inv * c10, a3 = inv * c8;
    const sf k = one / sqrt_ss((a4 * a4 + a3 * a3) + a5 * a5);
    n1 = k * a4, n2 = k * a5, n0 = k * a3;
  } else {
    n0 = one, n1 = zero, n2 = zero;
  }
  if (!((n1 * s[1] + n0 * s[0]) + n2 * s[2] >= zero)) n0 = -n0, n1 = -n1, n2 = -n2;
  const sf d0 = s6 * n1 - s5 * n2;
  const sf d1 = s4 * n2 - s6 * n0;
  const sf d2 = s5 * n0 - s4 * n1;
  sf r0, r1, r2;  // row 2: xmm13, xmm14, xmm15
  const sf mx2 = fmax_sse(fmax_sse(fabs_bits(d2), fabs_bits(d1)), fabs_bits(d0));
  if (mx2 > zero) {
    const sf inv = one / mx2;
    const sf a4 = inv * d1, a5 = inv * d2, a3 = inv * d0;
    const sf k = one / sqrt_ss((a4 * a4 + a3 * a3) + a5 * a5);
    r1 = k * a4, r2 = k * a5, r0 = k * a3;
  } else {
    r0 = zero, r1 = zero, r2 = one;
  }
  if (!((r1 * s[9] + r0 * s[8]) + r2 * s[10] >= zero)) r0 = -r0, r1 = -r1, r2 = -r2;
  sf q0, q1, q2;  // row 1
  const sf mx3 = fmax_sse(fmax_sse(fabs_bits(s6), fabs_bits(s5)), fabs_bits(s4));
  if (mx3 > zero) {
    const sf inv = one / mx3;
    const sf a4 = s5 * inv, a3 = s4 * inv, a5 = s6 * inv;
    const sf k = one / sqrt_ss((a4 * a4 + a3 * a3) + a5 * a5);
    q0 = k * a3, q1 = k * a4, q2 = k * a5;
  } else {
    q0 = zero, q1 = one, q2 = zero;
  }
  Mat4 o;
  o.r[0] = {float(n0), float(n1), float(n2), 0.0f};
  o.r[1] = {float(q0), float(q1), float(q2), 0.0f};
  o.r[2] = {float(r0), float(r1), float(r2), 0.0f};
  o.r[3] = {in.r[3].x, in.r[3].y, in.r[3].z, 1.0f};
  return o;
}

// 0x36a0340(m, out, id, flagA, flagB). The sync anchor the camera (and any state) asks the manager for: the matrix that puts a participant's clip at its
// current actor transform, i.e. the actor's matrix (or its placed copy) moved back by the clip's pose and sample offsets: inverse(pose * start) * actor,
// orthonormalised. Which participant it uses: the one named `id` (when its entity lives) or the first, by their flags (bit 6 settled, bit 0 playing); with
// neither usable the actor matrix of the named participant's entity, else the owner's. Either flag asks for the "blend" variant: a participant whose clip
// time is before its windows (times[1] / times[4]) takes its sample point / rotation from the manager's solved settings (the translation point posB and the
// placed copy's position, the rotation anchorQuat and the placed copy's rotation) when it is the first or host participant of another kind / mode.
Mat4 SyncAnchor(SyncedAnimManager& m, uint32_t id, bool flagA, bool flagB, SyncedEnv& env) {
  Participant* const first = &m.part[0];
  Participant* named = nullptr;
  for (Participant* p = m.part; p != m.part + m.count; ++p)
    if (int(p->id) == int(id)) {
      named = p;
      break;
    }
  bool blend = flagA || flagB;
  const auto alive = [&](const Participant* r) { return env.Entity(&r->id) != nullptr; };
  Participant* use = nullptr;
  enum { kNamedFirst, kBlendFirst, kPlain, kSkipped, kEnd } step = kNamedFirst;
  // The selection, as the branches of the disassembly (0x36a0394 .. 0x36a04d3).
  if (named != nullptr && alive(named)) {
    const uint8_t f = named->flags;
    if (blend ? (f & 0x40) != 0 : (f & 1) != 0) use = named;
    else step = blend ? kBlendFirst : kPlain;
  } else {
    step = blend ? kBlendFirst : kPlain;
  }
  if (use == nullptr && step == kBlendFirst) {  // 0x36a0424
    if (alive(first) && (first->flags & 0x40) != 0) use = first;
    else if (named != nullptr && alive(named) && (named->flags & 1) != 0) use = named, blend = false;
    step = kPlain;
  }
  if (use == nullptr && step == kPlain) {  // 0x36a03e9
    bool again = false;
    if (alive(first)) {
      if (blend ? (first->flags & 0x40) != 0 : (first->flags & 1) != 0) use = first;
      else again = blend;
    } else {
      again = blend;
    }
    if (use == nullptr && again && alive(first) && (first->flags & 1) != 0) use = first, blend = false;  // 0x36a04be
  }
  if (use == nullptr) {  // 0x36a0467: the actor matrix of the named participant's entity, else the owner's
    const uint8_t* e = named != nullptr ? env.Entity(&named->id) : nullptr;
    return env.ActorMatrix(e != nullptr ? e : m.owner);
  }
  // 0x36a04d6
  const Participant& rc = *use;
  const uint8_t* const entity = env.Entity(&rc.id);
  Quat q = rc.poseQuat;
  Vec3 t = rc.posePos;
  const Mat4 actor = env.ActorMatrix(entity);
  const uint8_t* const object = Ld<const uint8_t*>(entity);
  Vec3 w = object != nullptr ? Vec3{Ld<float>(object + 0x30), Ld<float>(object + 0x34), Ld<float>(object + 0x38)}
                             : Vec3{-1048576.0f, -1048576.0f, -1048576.0f};  // .data 0xac3cc60, set at first use
  float rot[9] = {actor.r[0].x, actor.r[0].y, actor.r[0].z, actor.r[1].x, actor.r[1].y, actor.r[1].z, actor.r[2].x, actor.r[2].y, actor.r[2].z};
  if (blend) {
    bool a = flagA, b = flagB;
    if (rc.clipTime >= rc.times[1]) a = false;
    if (rc.clipTime >= rc.times[4]) b = false;
    const Participant* const host = &m.part[m.hostIndex];
    if (a && ((&rc == first && m.kind != 0) || (&rc == host && m.kind != 1))) {
      t = rc.posB;
      w = {rc.xformCopy.r[3].x, rc.xformCopy.r[3].y, rc.xformCopy.r[3].z};
    }
    if (b && ((&rc == first && m.mode != 0) || (&rc == host && m.mode != 1))) {
      q = rc.anchorQuat;
      const Mat4& c = rc.xformCopy;
      const float r[9] = {c.r[0].x, c.r[0].y, c.r[0].z, c.r[1].x, c.r[1].y, c.r[1].z, c.r[2].x, c.r[2].y, c.r[2].z};
      for (int i = 0; i < 9; ++i) rot[i] = r[i];
    }
  }
  Mat4 pose = QuatToMat4(q);
  pose.r[3] = {t.x, t.y, t.z, 1.0f};
  Mat4 target;
  target.r[0] = {rot[0], rot[1], rot[2], 0.0f};
  target.r[1] = {rot[3], rot[4], rot[5], 0.0f};
  target.r[2] = {rot[6], rot[7], rot[8], 0.0f};
  target.r[3] = {w.x, w.y, w.z, 1.0f};
  Mat4 start = QuatToMat4(rc.samples[2].q);
  start.r[3] = {rc.samples[0].p.x, rc.samples[0].p.y, rc.samples[0].p.z, 1.0f};
  return Orthonormalize(Mul(InverseAffine(Mul(pose, start)), target));
}

}  // namespace msm2::syncanim

// The anchor solve of SyncedAnimManagerGame (0x36a25d0) and the small manager functions it calls: the sync joint matrix
// cache 0x36a0180, the tag setter 0x369d460 and the anchor modifier step 0x369be80. Every float operation follows the
// disassembly's operand order (sf: strict single-instruction arithmetic; unordered compares as the compare
// instruction's branch takes them).
#include "msm2/moving_surface.h"
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// .data 0xa34db58: the sync joint hash by participant index (0xbc899af4 'sync' for the host and the first guest).
constexpr uint32_t kSyncJoint[3] = {0xbc899af4, 0xbc899af4, 0x95fef271};

// 0x8a2460: the rows of a times b, in its operand order (row 1 sums its x and z terms the other way round).
Mat3 MulRows(const Mat3& a, const Mat3& b) {
  const Vec3 &b0 = b.r[0], &b1 = b.r[1], &b2 = b.r[2];
  Mat3 o;
  for (int i = 0; i < 3; ++i) {
    const sf x(a.r[i].x), y(a.r[i].y), z(a.r[i].z);
    const sf ox = i == 1 ? sf(b1.x) * y + sf(b0.x) * x : sf(b0.x) * x + sf(b1.x) * y;
    const sf oz = i == 1 ? sf(b1.z) * y + x * b0.z : sf(b0.z) * x + sf(b1.z) * y;
    o.r[i] = {float(ox + z * b2.x), float((sf(b0.y) * x + sf(b1.y) * y) + sf(b2.y) * z),
              float(oz + (i == 0 ? sf(b2.z) * z : z * b2.z))};
  }
  return o;
}

// 0x56db00(v, out, M): a point of mode 7 through a matrix.
Vec3 TransformV4(const Vec4& v, const Mat4& m) {
  const sf x = v.x, y = v.y, z = v.z, w = v.w;
  return {float((w * m.r[3].x + z * m.r[2].x) + (y * m.r[1].x + x * m.r[0].x)),
          float((w * m.r[3].y + z * m.r[2].y) + (x * m.r[0].y + y * m.r[1].y)),
          float((w * m.r[3].z + z * m.r[2].z) + (x * m.r[0].z + y * m.r[1].z))};
}

// 0x3129560(out, v, angle): v turned about +Y.
Vec3 RotateY(const Vec3& v, float ang) {
  float s, c;
  SinCos(&s, &c, ang);
  return {float(sf(v.x) * c + sf(v.z) * s), v.y, float(sf(v.z) * c - sf(v.x) * s)};
}

// The robust length of a 3-vector as 0x36a25d0 inlines it, m = vmaxss(vmaxss(|a|, |b|), |c|) in the operand order given:
// the scaled components and the length; false when m is not above 0.
struct Scaled3 {
  sf x, y, z, len;
  bool ok;
};

// The participant's rotation rows (xform's x, y, z of rows 0..2).
Mat3 RotationOf(const Mat4& m) {
  return {{{m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z}}};
}

// 0x36a2640 (mode 0) / 0x36a33a0 (mode 1): the participant's own rotation with its pose turned back out of the sync
// locator: QuatMul(inverse(pose), anchorQuat) as a matrix, times the participant's rotation rows.
Mat3 PoseTurn(const Participant& r) {
  const sf x = -sf(r.poseQuat.x), y = -sf(r.poseQuat.y), z = -sf(r.poseQuat.z), w = r.poseQuat.w;
  const sf k = sf(1.0f) / (((w * w + z * z)) + (y * y + x * x));
  const Quat inv{float(k * x), float(k * y), float(k * z), float(k * w)};
  const Quat q = surface::QuatMul(inv, r.anchorQuat);
  return MulRows(QuatToMat(q), RotationOf(r.xform));
}

bool Playing(const Participant& r) { return (r.flags & 2) != 0; }

}  // namespace

// 0x369d460: for the owner's graph and every guest's, the manager's tags (mode 0 all, 1 the owner's, 2 the guests'); for
// a guest also the graph tag 0x93c5124a by its participant kind.
void ApplyTags(SyncedAnimManager& m, const uint8_t* actor, const GraphOwnerView& graph, SyncedEnv& env) {
  if (actor == nullptr || graph.p == nullptr) return;
  const uint8_t* const owner = m.owner;
  for (int i = 0; i < m.tagCount; ++i) {
    const GraphTag& t = m.tags[i];
    if (t.mode != 0) {
      if (actor == owner) {
        if (t.mode != 1) continue;
      } else if (t.mode != 2) {
        continue;
      }
    }
    env.SetGraphTag(graph.TagTarget(), t.hash, t.value);
  }
  if (actor == owner) return;
  const uint32_t id = EntityView{actor}.ParticipantId();
  const Participant* r = m.part;
  const Participant* const end = m.part + m.count;
  for (; r != end; ++r) {
    if (r->id != id) continue;
    uint32_t v = 0;
    if (r->kind == 0) v = 0x7ad14d6d;
    else if (r->kind == 1) v = 0x6988cdee;
    else if (r->kind == 2) v = 0xf0819c54;
    env.SetGraphTag(graph.TagTarget(), 0x93c5124a, v);
    return;
  }
}

// 0x36a0180
const Mat4& SyncMatrix(SyncedAnimManager& m, int index, SyncedEnv& env) {
  if (index == m.cacheIndex) return m.syncCache;
  void* const component = env.Resolve(&m.part[0].handle);
  const uint8_t* ent;
  bool instanced = false;
  if ((m.part[0].flags & 2) == 0) {
    ent = env.LookupOwner(env.InstanceHandle(component, m.part[0].layer));
    if (ent != nullptr) {
      instanced = true;
      ApplyTags(m, m.owner, GraphOwnerView{ent}, env);
    }
  } else {
    ent = env.LookupOwner(env.GraphHandle(component));
  }
  if (ent == nullptr) {
    m.syncCache = kIdentity;
    return m.syncCache;
  }
  const uint8_t* const actorObject = EntityView{m.owner}.Object();
  const uint32_t joint = index == 0 ? kSyncJoint[m.hostIndex] : kSyncJoint[index];
  m.syncCache = env.JointMatrix(ent, actorObject, joint);
  m.cacheIndex = index;
  if (instanced) {
    uint32_t flag;
    __builtin_memcpy(&flag, ent + 0x42c, 4);
    env.SetSyncFlag(env.Resolve(&m.part[0].handle), flag);
  }
  return m.syncCache;
}

// 0x369be80: an enabled modifier (flags +0x98 bit 1) is initialised once (bit 0) and solves the anchor; the result is
// also cached in the modifier at +0x50.
Mat4 ModifierStep(SyncedAnimManager& m, void* mod, float dt, const Mat4& anchor, void* owner, SyncedEnv& env) {
  uint8_t* const flags = static_cast<uint8_t*>(mod) + kModifierFlags;
  if ((*flags & 2) == 0) return anchor;
  if ((*flags & 1) == 0) {
    env.ModifierInit(mod, &m, &anchor, owner);
    *flags |= 1;
  }
  const Mat4 r = *env.ModifierSolve(mod, dt, &m, &anchor, owner);
  __builtin_memcpy(static_cast<uint8_t*>(mod) + 0x50, &r, sizeof r);
  return r;
}


// 0x36a25d0
void SolveAnchor(SyncedAnimManager& m, float dtArg, SyncedEnv& env) {
  const sf zero = 0.0f, one = 1.0f, negOne = -1.0f, pi = 0x1.921fb6p1f;
  const sf dt = dtArg;
  Participant& r0 = m.part[0];
  auto abs = [](sf a) { return sf(fabs_bits(a)); };
  auto row2 = [&] { return Vec3{m.anchor.r[2].x, m.anchor.r[2].y, m.anchor.r[2].z}; };
  auto dot2 = [&](const Vec3& n) {  // n . (anchor row 2): (n.y * c2c + n.x * c28) + n.z * c30
    return (sf(n.y) * m.anchor.r[2].y + sf(n.x) * m.anchor.r[2].x) + sf(n.z) * m.anchor.r[2].z;
  };
  // The rotation being built and the translation, starting from the current anchor.
  Mat3 M = {{{m.anchor.r[0].x, m.anchor.r[0].y, m.anchor.r[0].z},
             {m.anchor.r[1].x, m.anchor.r[1].y, m.anchor.r[1].z},
             {m.anchor.r[2].x, m.anchor.r[2].y, m.anchor.r[2].z}}};
  sf Tx = m.anchor.r[3].x, Ty = m.anchor.r[3].y, Tz = m.anchor.r[3].z;
  const Vec3 up{0.0f, 1.0f, 0.0f};
  const int mode = m.mode;

  if (mode == 0) {
    M = r0.times[4] > r0.clipTime && Playing(r0) ? PoseTurn(r0) : RotationOf(r0.xform);
  } else if (mode == 1) {
    const Participant& rh = m.part[m.hostIndex];
    M = rh.times[4] > rh.clipTime && Playing(rh) ? PoseTurn(rh) : RotationOf(rh.xform);
  } else if (mode == 2 || mode == 3) {
    const Participant& rh = m.part[m.hostIndex];
    const Vec3 B = m.kind == 0 ? Vec3{r0.xform.r[3].x, r0.xform.r[3].y, r0.xform.r[3].z}
                               : Vec3{r0.locator2.r[3].x, r0.locator2.r[3].y, r0.locator2.r[3].z};
    const sf px = rh.localPoint.x, py = rh.localPoint.y, pz = rh.localPoint.z;
    const Mat4& X = rh.xform;
    const sf dx = ((py * X.r[1].x + px * X.r[0].x) + (pz * X.r[2].x + X.r[3].x)) - sf(B.x);
    const sf dy = ((px * X.r[0].y + py * X.r[1].y) + (pz * X.r[2].y + X.r[3].y)) - sf(B.y);
    const sf dz = ((py * X.r[1].z + px * X.r[0].z) + (pz * X.r[2].z + X.r[3].z)) - sf(B.z);
    const sf ddy = mode == 2 ? zero : dy;  // mode 2 is planar
    // n = d / |d| by the robust length
    const sf mx = fmax_sse(fmax_sse(abs(dz), abs(ddy)), abs(dx));
    Vec3 n{float(dx), float(ddy), float(dz)};
    sf len = zero;
    if (mx > zero) {
      const sf inv = one / mx;
      const sf nx = inv * dx, nz = inv * dz, ny = inv * ddy;
      const sf s = sqrt_ss((ny * ny + nx * nx) + nz * nz);
      const sf k = one / s;
      len = s * mx;
      n = {float(k * nx), float(k * ny), float(k * nz)};
    }
    if (mx > zero && len >= sf(0.05f)) {
      if (r0.times[1] > r0.clipTime && mode == 2) {
        // the host's heading (the locator's x, z) against the participant's: turn n so the angle between them closes
        sf hx = r0.locator0.r[3].x, hz = r0.locator0.r[3].z;
        sf len2 = zero;
        const sf m0 = fmax_sse(fmax_sse(abs(hz), zero), abs(hx));
        if (m0 > zero) {
          const sf inv = one / m0;
          const sf a = inv * hx, b = inv * hz;
          const sf s = sqrt_ss(a * a + b * b);
          const sf k = one / s;
          hx = a * k;
          hz = k * b;
          len2 = s * m0;
        }
        Mat4 A = QuatToMat4(r0.poseQuat);
        A.r[3] = {r0.posePos.x, r0.posePos.y, r0.posePos.z, 1.0f};
        Mat4 B4 = QuatToMat4(r0.quatB);
        B4.r[3] = {r0.posB.x, r0.posB.y, r0.posB.z, 1.0f};
        const Mat4 AB = Mul(A, InverseRigid(B4));
        sf tx = AB.r[3].x, tz = AB.r[3].z, len3 = zero;
        const sf m1 = fmax_sse(fmax_sse(abs(tz), zero), abs(tx));
        if (m1 > zero) {
          const sf inv = one / m1;
          const sf a = inv * tx, b = inv * tz;
          const sf s = sqrt_ss(a * a + b * b);
          len3 = s * m1;
          const sf k = one / s;
          tx = k * a;
          tz = k * b;
        }
        const sf dotv = (zero * zero + tx * hx) + tz * hz;
        bool skip = false;
        if (((zero <= len - len2) ? one : negOne) == ((zero <= dotv) ? one : negOne)) {
          const Mat4& C = SyncMatrix(m, m.hostIndex, env);
          const sf qx = r0.locator0.r[3].x, qy = r0.locator0.r[3].y, qz = r0.locator0.r[3].z;
          const sf X0 = ((qy * B4.r[1].x + qx * B4.r[0].x) + (qz * B4.r[2].x + B4.r[3].x)) - sf(r0.posB.x);
          const sf Y0 = ((qy * B4.r[1].y + qx * B4.r[0].y) + (qz * B4.r[2].y + B4.r[3].y)) - sf(r0.posB.y);
          const sf Z0 = ((qy * B4.r[1].z + qx * B4.r[0].z) + (qz * B4.r[2].z + B4.r[3].z)) - sf(r0.posB.z);
          if (abs(dotv) > sf(0.5f) && ((Y0 * C.r[3].y + X0 * C.r[3].x) + Z0 * C.r[3].z) >= zero) skip = true;
        }
        if (!skip && len2 > sf(1e-4f) && len3 > sf(0.05f)) {
          // the turn axis (about y) and the angle: asin of the cross over the length, acos of the heading dot
          const sf ax = tz * zero - zero * hz;
          const sf ay = tx * hz - tz * hx;
          const sf az = zero * hx - tx * zero;
          Vec3 axis{0.0f, 1.0f, 0.0f};
          sf axisLen = zero;
          if (abs(ax) > sf(0.01f) || abs(ay) > sf(0.01f) || abs(az) > sf(0.01f)) {
            const sf mm = fmax_sse(fmax_sse(abs(az), abs(ay)), abs(ax));
            axis = {float(ax), float(ay), float(az)};
            if (mm > zero) {
              const sf inv = one / mm;
              const sf y2 = inv * ay, x2 = inv * ax, z2 = inv * az;
              const sf s = sqrt_ss((y2 * y2 + x2 * x2) + z2 * z2);
              const sf k = one / s;
              axisLen = s * mm;
              axis = {float(k * x2), float(k * y2), float(k * z2)};
            }
          }
          sf ang1 = crt_asinf(float(fmin_sse(fmax_sse(axisLen * len2 / len, negOne), one)));
          if (!(len >= len2)) {
            axis = {float(-sf(axis.x)), float(-sf(axis.y)), float(-sf(axis.z))};
            ang1 = pi - ang1;
          }
          const Vec3 negN{float(-sf(n.x)), float(-sf(n.y)), float(-sf(n.z))};
          const sf ang2 = crt_acosf(float(fmin_sse(fmax_sse(dotv, negOne), one)));
          const Vec3 r = RotateAxisAngle(negN, axis, float((pi - ang2) - ang1));
          n = {float(-sf(r.x)), float(-sf(r.y)), float(-sf(r.z))};
        }
        if ((m.flags & 8) != 0) {
          // once solved, the heading may not turn faster than the clip's own turn or dt * pi / 2
          Mat4 D = QuatToMat4(r0.quatC);
          D.r[3] = {r0.posC.x, r0.posC.y, r0.posC.z, 1.0f};
          const Mat4 T2 = Mul(InverseRigid(D), AB);
          const sf hx0 = r0.locator0.r[3].x, hz0 = r0.locator0.r[3].z;
          const sf a1 = Atan2(float(hx0 - sf(T2.r[3].x)), float(hz0 - sf(T2.r[3].z)));
          const sf a2 = Atan2(float(hx0 - sf(AB.r[3].x)), float(hz0 - sf(AB.r[3].z)));
          const sf lim = fmax_sse(abs(sf(WrapPi(float(a1 - a2)))), dt * sf(1.5707964f));
          const sf ang = crt_acosf(float(fmin_sse(fmax_sse(dot2(n), negOne), one)));
          if (ang > lim) {
            const sf cross = sf(n.x) * m.anchor.r[2].z - sf(n.z) * m.anchor.r[2].x;
            n = RotateY(row2(), float(zero <= cross ? lim : -lim));
          }
        }
      }
      if ((m.flags & 8) != 0 && !(dot2(n) >= sf(-0.707f))) n = row2();
      M = BasisFromDir(n, up);
    } else {
      // too short to steer by: the host's rotation when its facing is the more settled, else the first participant's
      sf fa = -1e30f, fb = -1e30f;
      auto facing = [](const Participant& r) {
        return (sf(r.xform.r[2].y) * r.xformCopy.r[2].y + sf(r.xform.r[2].x) * r.xformCopy.r[2].x) +
               sf(r.xform.r[2].z) * r.xformCopy.r[2].z;
      };
      if ((r0.flags & 0x40) != 0) fa = facing(r0);
      if ((rh.flags & 0x40) != 0) fb = facing(rh);
      if (!(fa >= fb - sf(1e-4f))) {
        M = RotationOf(rh.xform);
        m.mode = 1;
      } else {
        M = RotationOf(r0.xform);
        m.mode = 0;
      }
    }
  } else if (mode == 7) {
    const Participant &g1 = m.part[1], &g2 = m.part[2];
    const Vec3 p1 = TransformV4({g1.localPoint.x, g1.localPoint.y, g1.localPoint.z, 1.0f}, g1.xform);
    const Vec3 p2 = TransformV4({g2.localPoint.x, g2.localPoint.y, g2.localPoint.z, 1.0f}, g2.xform);
    sf dx = sf(p2.x) - p1.x, dz = sf(p2.z) - p1.z;
    sf len = zero;
    const sf mm = fmax_sse(fmax_sse(abs(dz), zero), abs(dx));
    if (mm > zero) {
      const sf inv = one / mm;
      dz = inv * dz;
      dx = inv * dx;
      const sf s = sqrt_ss(dz * dz + dx * dx);
      const sf k = one / s;
      dx = k * dx;
      dz = k * dz;
      len = mm * s;
    }
    Vec3 n{float(dx), 0.0f, float(dz)};
    if ((m.flags & 8) != 0 && !((zero * m.anchor.r[2].y + dx * m.anchor.r[2].x) + dz * m.anchor.r[2].z >= sf(-0.707f)))
      n = row2();
    if (len > sf(0.25f)) {
      M = BasisFromDir(n, up);
    } else {
      M = RotationOf(r0.xform);
      m.mode = 0;
    }
  }

  // The translation: kind 0 follows the first participant, kind 1 the host; project (3 / 2) slides it along +y to the
  // other participant's height.
  const Vec3 D{0.0f, 1.0f, 0.0f};
  auto slide = [&](const Participant& p) {
    const sf px = p.xform.r[3].x, py = p.xform.r[3].y, pz = p.xform.r[3].z;
    const sf t = ((px - Tx) * D.x + (py - Ty) * D.y) + (pz - Tz) * D.z;
    Tx = t * D.x + Tx;
    Ty = t * D.y + Ty;
    Tz = t * D.z + Tz;
  };
  if (m.kind == 0) {
    Tx = r0.xform.r[3].x, Ty = r0.xform.r[3].y, Tz = r0.xform.r[3].z;
    if (m.project == 3) slide(m.part[m.hostIndex]);
  } else if (m.kind == 1) {
    const Participant& rh = m.part[m.hostIndex];
    Tx = rh.xform.r[3].x, Ty = rh.xform.r[3].y, Tz = rh.xform.r[3].z;
    if (m.project == 2) slide(r0);
  }

  m.anchor.r[0] = {M.r[0].x, M.r[0].y, M.r[0].z, 0.0f};
  m.anchor.r[1] = {M.r[1].x, M.r[1].y, M.r[1].z, 0.0f};
  m.anchor.r[2] = {M.r[2].x, M.r[2].y, M.r[2].z, 0.0f};
  m.anchor.r[3] = {float(Tx), float(Ty), float(Tz), 1.0f};

  // The anchor modifiers of the owner, in order, each turning the anchor in place.
  void* const owner = env.Resolve(&r0.handle);
  ComponentIter it;
  env.IterBegin(EntityView{m.owner}.ComponentList(), &it, kAnchorModifierClass);
  while (it.block != nullptr && it.index < *reinterpret_cast<const uint16_t*>(it.block + 0x18)) {
    m.anchor = ModifierStep(m, it.current, dtArg, m.anchor, owner, env);
    env.IterNext(&it);
  }
  m.flags |= 8;
}

}  // namespace msm2::syncanim

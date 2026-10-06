// Dodge to wall: the targeting's wall probes and TransitionDodgeToWall 0x11050c0 (msm2/dodge_to_wall.h).
#include "msm2/dodge_to_wall.h"

#include <cstring>

#include "msm2/state.h"

namespace msm2::state {

namespace {

constexpr float kAbsMaxInit = 0.0f;
constexpr float kNeg1e30 = FloatFromBits(0xf149f2ca);  // .rdata 0x52fb464, -1e30

sf Abs(sf a) { return fabs_bits(a); }

// vucomiss 0 / jne: equal, or unordered.
bool ZeroOrNaN(float v) { return !(v < 0.0f || v > 0.0f); }

// 0x3129560(out, v, angle): v turned about +Y.
Vec3 RotateY(const Vec3& v, float angle) {
  float s, c;
  SinCos(&s, &c, angle);
  return {float(sf(v.x) * sf(c) + sf(v.z) * sf(s)), v.y, float(sf(v.z) * sf(c) - sf(v.x) * sf(s))};
}

// The max-abs then length normalisation of an XZ pair (in place when the largest |component| is above 0); returns
// that largest |component| (0 when none). The originals multiply by the reciprocals first (invFirst) except
// 0x114d8f0's hero-to-wall direction, which multiplies x by them second; NaN payloads follow the operand order.
sf NormalizeXZ(sf& x, sf& z, bool invFirst, sf* len = nullptr) {
  const sf m = fmax_sse(fmax_sse(Abs(z), sf(kAbsMaxInit)), Abs(x));
  if (!(m > sf(0.0f))) {
    if (len) *len = sf(0.0f);
    return m;
  }
  const sf inv = sf(1.0f) / m;
  const sf sz = inv * z, sx = invFirst ? inv * x : x * inv;
  const sf l = SqrtSS(sz * sz + sx * sx);
  const sf inv2 = sf(1.0f) / l;
  x = invFirst ? inv2 * sx : sx * inv2;
  z = invFirst ? inv2 * sz : sz * inv2;
  if (len) *len = l * m;
  return m;
}

}  // namespace

void DodgeWallEvaluate(DodgeWallBlock& b, const DodgeWallHero& h, uint32_t stamp, DodgeWallEnv& env) {
  if (b.stamp == stamp) return;
  b.flags &= 0xfb;
  if (!(b.flags & 8)) return;
  const uint32_t n = b.count;
  b.stamp = stamp;
  if (n == 0) return;
  sf best(kNeg1e30), bestX(0.0f), bestY(0.0f), bestZ(0.0f);
  uint32_t bestIdx = 0;
  uint32_t v = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const Vec3 P = b.pos[i];
    bool sides = false, ledge = false, clear = false;
    const DodgeWallHit* a = env.Result(&b.verify[v++]);
    const DodgeWallHit* c = env.Result(&b.verify[v++]);
    if (a && c && (a->flags & 1) && (c->flags & 1)) {
      const sf ax = sf(a->pos.x) - sf(P.x), az = sf(a->pos.z) - sf(P.z);
      const sf cx = sf(c->pos.x) - sf(P.x), cz = sf(c->pos.z) - sf(P.z);
      if (!(az * az + ax * ax > sf(0.25f))) sides = !(cz * cz + cx * cx > sf(0.25f));
    }
    sf wx(P.x), wy(P.y), wz(P.z);
    const DodgeWallHit* d = env.Result(&b.verify[v++]);
    if (d && (d->flags & 1) && sf(P.y) - sf(d->pos.y) > sf(0.6f)) {
      ledge = true;
      sf dx = sf(P.x) - sf(h.pos.x), dz = sf(P.z) - sf(h.pos.z);
      sf len;
      NormalizeXZ(dx, dz, false, &len);
      const sf along = (sf(d->pos.z) - sf(h.pos.z)) * dz + (sf(d->pos.x) - sf(h.pos.x)) * dx;
      if (!(along >= len)) {
        wx = dx * along + sf(h.pos.x);
        wz = dz * along + sf(h.pos.z);
        wy = sf(d->pos.y);
      } else {
        wy = sf(P.y) + sf(-0.7f);  // .rdata 0x530cc70
      }
    }
    const DodgeWallHit* e = env.Result(&b.verify[v++]);
    clear = !e || !(sf(P.y) - sf(e->pos.y) < sf(1.2f));
    if (ledge && clear && sides) {
      sf tx = wx - sf(h.pos.x), tz = wz - sf(h.pos.z);
      const sf ty = wy - sf(h.pos.y);
      sf fx, fy, fz;
      if (NormalizeXZ(tx, tz, true) > sf(0.0f)) {
        fx = tx, fy = sf(0.0f), fz = tz;
      } else {
        fx = sf(b.dir.x), fy = sf(b.dir.y), fz = sf(b.dir.z);
      }
      const sf dd = fy * sf(b.dir.y) + fx * sf(b.dir.x) + fz * sf(b.dir.z);
      const sf s1 = fmin_sse(fmax_sse(dd, sf(0.0f)), sf(1.0f)) * sf(0.99f);
      const sf k(FloatFromBits(0xbed55555));  // .rdata 0x5430880, -1/2.4
      const sf s2 = fmin_sse(fmax_sse((Abs(ty) - sf(2.4f)) * k, sf(0.0f)), sf(1.0f)) * sf(0.01f);
      const sf score = s2 + s1;
      if (score > best) {
        bestIdx = i;
        bestX = wx, bestY = wy, bestZ = wz;
        best = score;
      }
    }
  }
  if (float(best) == kNeg1e30) return;
  b.selPos = {float(bestX), float(bestY), float(bestZ)};
  b.selId = b.id[bestIdx];
  b.selNormal = b.normal[bestIdx];
  b.flags |= 4;
  b.selMaterial = b.material[bestIdx];
}

void DodgeWallArm(DodgeWallBlock& b, const DodgeWallConfig& c, bool armed, const DodgeWallHero& h, float stateDt) {
  b.flags &= 0xf7;
  if (!armed) return;
  const sf minSpeed = sf(0.0f) <= sf(c.minSpeed) ? sf(c.minSpeed) : sf(3.0f);
  if (minSpeed > sf(h.speed)) return;
  sf look(c.lookAhead);
  if (!(look > sf(0.0f))) look = sf(stateDt) + sf(stateDt);
  const bool zero = ZeroOrNaN(c.dir.x) && ZeroOrNaN(c.dir.y) && ZeroOrNaN(c.dir.z);
  const sf maxRange = sf(0.0f) < sf(c.maxRange) ? sf(c.maxRange) : sf(2.0f);
  const Vec3 src = zero ? h.vel : c.dir;
  b.flags |= 0xa;
  sf x(src.x), y(src.y), z(src.z), len(0.0f);
  const sf m = fmax_sse(fmax_sse(Abs(y), Abs(z)), Abs(x));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf ny = y * inv, nz = inv * z, nx = inv * x;
    const sf l = SqrtSS(ny * ny + nx * nx + nz * nz);
    const sf inv2 = sf(1.0f) / l;
    x = inv2 * nx, y = inv2 * ny, z = inv2 * nz;
    len = l * m;
  }
  const sf reach = len * look;
  b.dir = {float(x), float(y), float(z)};
  const sf base = sf(0.0f) < sf(c.baseRange) ? sf(c.baseRange) : sf(0.25f);
  b.range = float(fmin_sse(reach + base, maxRange));
  b.angle = sf(0.0f) < sf(c.angle) ? c.angle : 10.0f;
  b.raise = 0.75f;
  float maxDot;
  if (sf(c.maxAngle) > sf(0.0f)) maxDot = Cos(float((sf(180.0f) - sf(c.maxAngle)) * sf(FloatFromBits(0x3c8efa35))));
  else maxDot = -0.5f;
  b.flags = uint8_t(((b.flags ^ c.flag0) & 1) ^ b.flags);
  b.maxDot = maxDot;
}

void DodgeWallIssue(DodgeWallBlock& b, const DodgeWallHero& h, DodgeWallEnv& env) {
  if (!(b.flags & 8)) return;
  const sf a(b.angle);
  const sf ux(h.up.x), uy(h.up.y), uz(h.up.z), px(h.pos.x), py(h.pos.y), pz(h.pos.z);
  // Rows at 2, 1.65 and 1.35 m up the hero's up axis.
  const sf k165(1.65f), k135(1.35f);
  const sf midX = ux * k165 + px, midZ = uz * k165 + pz, midY = uy * k165 + py;
  const sf topX = ux + ux + px, topY = uy + uy + py, topZ = uz + uz + pz;
  const sf lowX = ux * k135 + px, lowY = uy * k135 + py, lowZ = uz * k135 + pz;
  const sf raise(b.raise);
  const sf table[6][2] = {{sf(0.0f), sf(0.0f)}, {-a, sf(0.0f)}, {a, sf(0.0f)},
                          {sf(0.0f), raise}, {a * sf(-0.5f), raise}, {a * sf(0.5f), raise}};
  uint32_t k = 0;
  for (int i = 0; i < 6; ++i) {
    const Vec3 r = RotateY(b.dir, float(table[i][0] * sf(FloatFromBits(0x3c8efa35))));
    const sf off = table[i][1];
    const sf rx(r.x), ry(r.y), rz(r.z);
    struct Row {
      sf x, y, z;
    };
    const Row rows[3] = {{topX, off + topY, topZ}, {midX, off + midY, midZ}, {lowX, off + lowY, lowZ}};
    for (int row = 0; row < 3; ++row) {
      const Row& s = rows[row];
      const sf range(b.range);
      // The first row multiplies z as rz * range, the others as range * rz (NaN payloads follow the order).
      const sf tz = row == 0 ? rz * range : range * rz;
      const Vec3 from{float(s.x), float(s.y), float(s.z)};
      const Vec3 to{float(range * rx + s.x), float(range * ry + s.y), float(tz + s.z)};
      b.fan[k++] = env.Sweep(from, to, 0.4f, 1);
    }
  }
}

void DodgeWallCandidates(DodgeWallBlock& b, DodgeWallEnv& env) {
  b.count = 0;
  if (!(b.flags & 8)) return;
  sf dx(b.dir.x), dz(b.dir.z);
  NormalizeXZ(dx, dz, true);
  uint32_t f = 0, v = 0;
  for (int it = 0; it < 6; ++it) {
    const DodgeWallHit* s0 = env.Result(&b.fan[f++]);
    const DodgeWallHit* s1 = env.Result(&b.fan[f++]);
    const DodgeWallHit* s2 = env.Result(&b.fan[f++]);
    const DodgeWallHit *hit, *side = nullptr, *back = nullptr;
    if (s0) {
      if (s1) {
        const sf t0 = sf(s0->fraction) * sf(b.range);
        const sf t1 = sf(s1->fraction) * sf(b.range);
        if (t1 - t0 > sf(0.15f)) {
          hit = s0, side = s1, back = s2;
        } else {
          hit = s1, side = s2;
        }
      } else {
        hit = s0, back = s2;
      }
    } else {
      if (b.flags & 1) continue;
      if (s1) {
        hit = s1, side = s2;
      } else {
        if (!s2) continue;
        hit = s2;
      }
    }
    if (!(hit->flags & 1)) continue;
    if (Abs(sf(hit->normal.y)) > sf(0.6f)) continue;
    sf nx(hit->normal.x), nz(hit->normal.z);
    NormalizeXZ(nx, nz, true);
    if (dz * nz + dx * nx > sf(b.maxDot)) continue;
    if (side) {
      const Vec3 p = hit->pos, q = side->pos;
      const sf ez = sf(q.z) - sf(p.z), ex = sf(q.x) - sf(p.x);
      if (ez * ez + ex * ex > sf(0.3f)) continue;
    }
    if (back) {
      const Vec3 p3 = back->pos, p = hit->pos;
      const sf ex = sf(p.x) - sf(p3.x), ez = sf(p.z) - sf(p3.z);
      if (dx * ex + dz * ez > sf(0.0f) && ez * ez + ex * ex > sf(1.5f)) continue;
    }
    if (const uint64_t actor = env.HitActor(*hit)) {
      if (env.ActorHasC225640(actor)) continue;
      const int32_t type = env.ActorBe27550Type(actor);
      if (type >= 0 && (type <= 1 || type == 7)) continue;
      if (env.ActorHasAe918a0(actor)) {
        if (b.flags & 2) {
          if (env.Ae918a0B0e430(actor)) continue;
        } else if (env.Ae918a0B0e410(actor)) {
          continue;
        }
      }
    }
    const uint32_t n = b.count;
    b.pos[n] = hit->pos;
    b.normal[n] = hit->normal;
    uint32_t id = 0;
    if (env.HitActor(*hit)) id = env.ActorId(env.HitActor(*hit));
    b.id[n] = id;
    b.material[n] = hit->material;
    // The wall's tangent (-nz, nx), normalised the same way.
    sf ta = -nz, tb = nx;
    {
      const sf m = fmax_sse(fmax_sse(Abs(nx), sf(0.0f)), Abs(ta));
      if (m > sf(0.0f)) {
        const sf inv = sf(1.0f) / m;
        const sf sa = ta * inv, sb = nx * inv;
        const sf l = SqrtSS(sb * sb + sa * sa);
        const sf inv2 = sf(1.0f) / l;
        ta = inv2 * sa;
        tb = inv2 * sb;
      }
    }
    const sf sx = ta * sf(0.3f), sz = tb * sf(0.3f);
    const sf ox = nx * sf(0.4f), oz = nz * sf(0.4f);
    const Vec3 P = b.pos[n];
    const sf Px(P.x), Py(P.y), Pz(P.z);
    b.verify[v++] = env.Sweep({float(ox + Px - sx), P.y, float(oz + Pz - sz)},
                              {float(Px - ox - sx), P.y, float(Pz - oz - sz)}, 0.1f, 2);
    b.verify[v++] = env.Sweep({float(ox + Px + sx), P.y, float(oz + Pz + sz)},
                              {float(Px - ox + sx), P.y, float(Pz - oz + sz)}, 0.1f, 2);
    const sf low = Py - sf(0.8f);
    b.verify[v++] = env.Sweep({float(ox + Px), float(low), float(oz + Pz)}, {float(Px - ox), float(low), float(Pz - oz)},
                              0.2f, 2);
    const sf k07(FloatFromBits(0x3f333334));  // .rdata 0x5430844
    const sf fx = nx * k07, fz = nz * k07;
    b.verify[v++] = env.Ray({float(fx + Px), P.y, float(fz + Pz)}, {float(fx + Px), float(Py - sf(2.4f)), float(fz + Pz)},
                            2);
    b.count = n + 1;
    if (v > 0x18) return;
  }
}

const DodgeWallBlock* DodgeWallTarget(DodgeWallBlock& b, const DodgeWallHero& h, uint32_t stamp, DodgeWallEnv& env) {
  DodgeWallEvaluate(b, h, stamp, env);
  return (b.flags & 4) ? &b : nullptr;
}

bool TransitionDodgeToWall(uint32_t tm7c0, uint32_t typeId, DodgeToWallEnv& env) {
  if ((tm7c0 >> 12) & 1) return false;
  if ((tm7c0 >> 10) & 1) return false;
  if (env.TrackerTarget()) return false;
  const DodgeWallBlock* c = env.Target();
  if (!c) return false;
  const uint32_t stance = env.Stance();
  DodgeToWallData d;
  std::memset(&d, 0, sizeof d);
  TransitionDataInitBase(d.base);
  std::memcpy(d.base, &typeId, 4);
  d.base[4] = 0x54;
  sf nx(c->selNormal.x), nz(c->selNormal.z);
  NormalizeXZ(nx, nz, true);
  d.normal = {float(nx), 0.0f, float(nz)};
  d.pos = c->selPos;
  d.handle = env.Handle(c->selId);
  d.id = c->selId;
  d.stance = stance;
  d.material = c->selMaterial;
  d.f50 = 1;
  return env.Request(d);
}

void DodgeWallButtonArm(DodgeWallBlock& b, bool pressed, const Vec3& dir, float range) {
  b.flags &= 0xf7;
  if (!pressed) return;
  b.flags |= 8;
  b.dir = dir;
  b.range = range;
  b.angle = 10.0f;
  b.raise = 0.5f;
  b.maxDot = -0.2f;
}

bool TransitionDodgeWallButton(uint32_t tm7c0, float stick, uint8_t flags, uint32_t typeId, DodgeToWallEnv& env) {
  if (flags & 0x80) return false;
  if ((tm7c0 >> 12) & 1) return false;
  if ((tm7c0 >> 10) & 1) return false;
  if (0.01f >= stick) return false;  // vcomiss / jae: a NaN stick goes on
  if (env.TrackerTarget()) return false;
  const DodgeWallBlock* c = env.ButtonTarget();
  if (!c) return false;
  const uint32_t stance = env.Stance();
  DodgeToWallData d;
  std::memset(&d, 0, sizeof d);
  TransitionDataInitBase(d.base);
  std::memcpy(d.base, &typeId, 4);
  d.base[4] = 0x54;
  d.normal = Norm({c->selNormal.x, 0.0f, c->selNormal.z});
  d.pos = c->selPos;
  d.handle = env.Handle(c->selId);
  d.id = c->selId;
  d.stance = stance;
  d.material = c->selMaterial;
  return env.Request(d);
}

}  // namespace msm2::state

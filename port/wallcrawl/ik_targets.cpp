// WallCrawlCustomIKTargets (msm2/wallcrawl_ik.h): 0x101fde0, vf0 0x101f410, 0x10201a0 / 0x10201b0 / 0x1020210,
// vf10 0x101f650, vf11 0x101fc80, 0x1020ce0 (with 0x1020060), 0x1020230 and the batch 0x101fd00.
#include <cstring>

#include "msm2/wallcrawl_ik.h"
#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

constexpr Mat4 kIdentity4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980

inline Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

// The rays' scratch record (0x38 bytes on the stack of 0x1020ce0), one per look-ahead step.
struct Sample {
  Vec3 pos, normal;
  Vec3 plane;     // +0x18 pos - A3 off the hero's up
  uint32_t body;  // +0x24
  uint64_t stamp; // +0x28
  float h;        // +0x30 height above the hero's plane
  uint8_t mesh;   // +0x34
  uint8_t hit;    // +0x35
};

bool IsArm(uint32_t h) { return h == kLeftArm || h == kRightArm; }

}  // namespace

void IkTargetsConstruct(IkTargets& t) {
  for (auto& r : t.rays)
    for (uint32_t& h : r) h = 0xffff;
  for (auto& r : t.handRays)
    for (uint32_t& h : r) h = 0xffff;
  for (IkContact& c : t.contacts) {
    c.body = 0;
    c.flags = 0;
  }
}

void IkTargetsActivate(IkTargets& t, IkTargetsWorld& w) {
  static constexpr uint8_t kKeep[9] = {0xf7, 0xf7, 0xfb, 0xfb, 0xf2, 0xf3, 0xf2, 0xf2, 0xf2};
  static constexpr uint8_t kSet[9] = {7, 7, 0xb, 0xb, 2, 3, 2, 2, 2};
  for (int i = 0; i < 9; ++i) {
    t.chains[i].hash = kIkTargetChains[i];
    t.chains[i].flags = uint8_t((t.chains[i].flags & kKeep[i]) | kSet[i]);
  }
  t.handOffset[0] = t.handOffset[1] = {0.0f, 0.0f, 0.0f};
  t.handVel[0] = t.handVel[1] = 0.0f;
  for (int i = 0; i < 9; ++i) t.height[i] = t.heightVel[i] = 0.0f;
  t.meanHeight = t.meanHeightVel = t.bodyOffset = t.bodyOffsetVel = t.bodyAngle = t.bodyAngleVel = 0.0f;
  const Mat4* a = w.Actor();
  t.held = a ? *a : kIdentity4;
  t.tilt = kI3;
  t.state = uint8_t(t.state & 0xfc);
  for (IkContact& c : t.contacts) {
    c.stamp = 0xbff0000000000000ull;  // -1.0
    c.flags = 0;
  }
  for (auto& r : t.rays)
    for (uint32_t& h : r) h = 0xffff;
  for (auto& r : t.handRays)
    for (uint32_t& h : r) h = 0xffff;
}

float IkTargetsOffset(const IkTargets& t) { return t.bodyOffset; }

void IkTargetsSnap(IkTargets& t, float v) {
  t.bodyOffsetVel = 0.0f;
  t.meanHeight = v;
  t.bodyOffset = v;
  for (int i = 0; i < 9; ++i) {
    t.height[i] = v;
    t.heightVel[i] = 0.0f;
  }
}

void IkTargetsHold(IkTargets& t, bool on) { t.state = uint8_t((t.state & 0xfd) | (on ? 2 : 0)); }

bool IkTargetsProvide(IkTargets& t, uint32_t hash, Mat4* target, IkTargetsWorld& w) {
  const Mat4* a = w.Actor();
  const Mat4& cur = a ? *a : kIdentity4;
  const Mat4& ref = t.state & 1 ? t.held : cur;
  int i = 0;
  while (i < 9 && t.chains[i].hash != hash) ++i;
  if (i == 9) return false;
  if (!(t.contacts[i].flags & 1)) return true;
  const Vec3 c1 = Row(cur, 1), r1 = Row(ref, 1);
  Mat3 m = kI3;
  if (fabs_bits(sf(c1.x) - r1.x) > sf(F(0x3a83126f)) || fabs_bits(sf(c1.y) - r1.y) > sf(F(0x3a83126f)) ||
      fabs_bits(sf(c1.z) - r1.z) > sf(F(0x3a83126f)))  // 0.001
    m = RotationFromTo(c1, r1);
  const Mat3 rot = MulMat3({{Row(*target, 0), Row(*target, 1), Row(*target, 2)}}, m);
  for (int k = 0; k < 3; ++k) target->r[k] = {rot.r[k].x, rot.r[k].y, rot.r[k].z, 0.0f};
  const sf px = target->r[3].x, py = target->r[3].y, pz = target->r[3].z;
  const sf dx = px - ref.r[3].x, dy = py - ref.r[3].y, dz = pz - ref.r[3].z;
  const sf h = (dy * r1.y + dx * r1.x) + dz * r1.z;
  const sf qx = (dx - sf(r1.x) * h) + ref.r[3].x, qy = (dy - sf(r1.y) * h) + ref.r[3].y,
           qz = (dz - sf(r1.z) * h) + ref.r[3].z;
  const sf hc = ((py - cur.r[3].y) * c1.y + (px - cur.r[3].x) * c1.x) + (pz - cur.r[3].z) * c1.z;
  // The locator's distance from the root in the model's x-z plane (inline, m = vmaxss(vmaxss(|z|, 0), |x|)).
  const sf mx = t.model[i].r[3].x, mz = t.model[i].r[3].z;
  const sf mm = fmax_sse(fmax_sse(fabs_bits(mz), sf(0.0f)), fabs_bits(mx));
  const sf s = sf(1.0f) / mm;
  const sf zs = mz * s, xs = mx * s;
  const sf dist = sf(0.0f) < mm ? sqrt_ss(zs * zs + xs * xs) * mm : sf(0.0f);
  const bool wide = t.chains[i].flags & 4;
  const float lo = wide ? F(0x3e4ccccd) : F(0x3dcccccd), hi = wide ? 1.0f : F(0x3f4ccccd);  // 0.2 / 0.1, 1 / 0.8
  const sf narrow = wide ? F(0x3d4ccccd) : 0.0f;                                            // 0.05 / 0
  const sf band = (narrow - F(0x3e4ccccd)) * Ramp(float(dist), lo, hi) + F(0x3e4ccccd);
  const sf o = t.bodyOffset;
  const sf height = fmin_sse(fmax_sse(sf(t.height[i]), o - band), o + band);
  Vec3 hand{0.0f, 0.0f, 0.0f};
  if (IsArm(hash)) hand = t.handOffset[hash == kLeftArm ? 0 : 1];  // .data 0x99e6ed5 (hand offsets on) is 1
  const sf up = height + hc;
  target->r[3] = {float((sf(r1.x) * up + qx) + hand.x), float((sf(r1.y) * up + qy) + hand.y),
                  float((sf(r1.z) * up + qz) + hand.z), 1.0f};
  return true;
}

void IkTargetsRestore(IkTargets& t, IkTargetsWorld& w) {
  if (!(t.state & 1)) return;
  if (w.Actor()) w.SetActor(t.held);
  t.state = uint8_t(t.state & 0xfe);
}

void IkTargetsProbe(IkTargets& t, float dtf, IkTargetsWorld& w) {
  const Mat4* ap = w.Actor();
  if (!ap || w.ActorHidden()) return;
  const sf dt = dtf;
  sf hx = 0.0f, hy = 0.0f, hz = 0.0f;
  Vec3 vel, mup;
  if (w.Mover(&vel, &mup)) {
    const sf d = (sf(vel.x) * mup.x + sf(vel.y) * mup.y) + sf(vel.z) * mup.z;
    hz = sf(vel.z) - sf(mup.z) * d;
    hy = sf(vel.y) - d * mup.y;
    hx = sf(vel.x) - sf(mup.x) * d;
  }
  const uint64_t clock = w.Clock();
  const Mat4 A = *ap;
  const Vec3 r1 = Row(A, 1), r2 = Row(A, 2), a3 = Row(A, 3);
  float phase, length;
  bool loops;
  const bool clip = w.Clip(&phase, &length, &loops);
  const bool hold = t.state & 2;
  for (int i = 0; i < 9; ++i) {
    const uint32_t hash = t.chains[i].hash;
    Sample samples[4]{};
    int count = 0;
    const bool loc = w.HasLocator(hash);
    if (!loc && !w.HasJoint(hash)) {
      t.model[i] = kIdentity4;
      t.world[i] = kIdentity4;
      break;
    }
    t.model[i] = loc ? w.Locator(hash) : w.Joint(hash);
    t.world[i] = Mul(loc ? w.Locator(hash) : w.Joint(hash), A);
    if (clip && hold) {
      const Mat4 at0 = loc ? w.ClipLocator(hash, 0.0f) : w.ClipJoint(hash, 0.0f);
      t.model[i].r[3].x = at0.r[3].x;
      t.model[i].r[3].z = at0.r[3].z;
      t.model[i].r[3].w = 1.0f;
      t.world[i] = Mul(t.model[i], A);
    }
    const int steps = (t.chains[i].flags & 1) && !hold ? 4 : 1;
    bool found = false;
    bool finish = true;
    for (int it = 0; it < steps; ++it) {
      const sf ts = sf(float(it)) * dt;
      const sf ox = hx * ts, oy = hy * ts, oz = hz * ts;
      Mat4 world = t.world[i];
      if (clip && !hold) {
        sf time = sf(length) * phase + ts;
        if (time > sf(length)) time = loops ? time - length : sf(length);
        const bool l = w.HasLocator(hash);
        const bool j = w.HasJoint(hash);
        if (l || j) {
          const Mat4 at = l ? w.ClipLocator(hash, float(time)) : w.ClipJoint(hash, float(time));
          Mat4 ahead = A;
          ahead.r[3] = {float(ox + a3.x), float(oy + a3.y), float(oz + a3.z), 1.0f};
          world = Mul(at, ahead);
        }
      }
      const sf px = world.r[3].x, py = world.r[3].y, pz = world.r[3].z;
      const sf half = F(0x3f000000);
      const sf dTop = (((sf(r1.x) * half + a3.x) - px) * r1.x + ((sf(r1.y) * half + a3.y) - py) * r1.y) +
                      ((sf(r1.z) * half + a3.z) - pz) * r1.z;
      const sf len2 = (sf(r1.x) * r1.x + sf(r1.y) * r1.y) + sf(r1.z) * r1.z;
      const bool proj = sf(F(0x26901d7d)) < fabs_bits(len2);  // 1e-15
      const sf inv = sf(1.0f) / len2;
      const sf s1 = proj ? dTop * inv : sf(0.0f);
      const Vec3 top{float(s1 * r1.x + px), float(s1 * r1.y + py), float(s1 * r1.z + pz)};
      const sf dBot = (((sf(a3.x) - r1.x) - top.x) * r1.x + ((sf(a3.y) - r1.y) - top.y) * r1.y) +
                      ((sf(a3.z) - r1.z) - top.z) * r1.z;
      const sf s2 = proj ? dBot * inv : sf(0.0f);
      const Vec3 bottom{float(s2 * r1.x + px), float(s2 * r1.y + py), float(s2 * r1.z + pz)};
      Vec3 from = top;  // the mesh query's start: top, or the hand ray's that hit
      Sample* slot = &samples[count++];
      slot->hit = 0;
      const coll::Hit* res = w.Result(&t.rays[i][it]);
      const bool arm = IsArm(hash);  // .data 0x99e6ed5 (hand rays on) is 1
      uint32_t* hands = t.handRays[hash == kLeftArm ? 0 : 1];
      if (it == 0) {
        if (res) {
          if (arm)
            for (int k = 0; k < 4; ++k) hands[k] = 0xffff;
        } else {
          if (arm) {
            for (int k = 0; k < 4; ++k) {
              if (found) {
                hands[k] = 0xffff;
                continue;
              }
              const coll::Hit* hr = w.Result(&hands[k]);
              if (!hr) continue;
              found = true;
              res = hr;
              const sf off = sf(float(k + 1)) * F(0x3da3d70a);  // 0.08
              from = {float(sf(top.x) - off * r2.x), float(off * -sf(r2.y) + top.y),
                      float(off * -sf(r2.z) + top.z)};
              IkContact& c = t.contacts[i];
              c.stamp = clock;
              c.pos = hr->pos;
              c.normal = hr->normal;
              c.body = hr->body;
              c.flags = 1;
            }
          }
          if (!found) {
            t.rays[i][it] = w.Ray(top, bottom);
            if (arm) {
              const Vec3 back{float(-sf(r2.x)), float(-sf(r2.y)), float(-sf(r2.z))};
              for (int k = 1; k <= 4; ++k) {
                const sf off = sf(float(k)) * F(0x3da3d70a);
                const sf bx = off * back.x, by = off * back.y, bz = off * back.z;
                hands[k - 1] = w.Ray({float(bx + top.x), float(by + top.y), float(bz + top.z)},
                                     {float(bx + bottom.x), float(by + bottom.y), float(bz + bottom.z)});
              }
            }
            finish = false;
            break;
          }
        }
      }
      if (res) {
        found = true;
        slot->pos = res->pos;
        slot->normal = res->normal;
        slot->body = res->body;
        slot->stamp = clock;
        slot->mesh = 0;
        slot->hit = 1;
        uint32_t triangles;
        if (w.HitMesh(*res, &triangles)) {
          const int32_t limit = t.chains[i].flags & 2 ? 3000 : 350;  // .data 0x99e6edc / 0x99e6ed8
          Vec3 point, normal;
          if (int32_t(triangles) <= limit &&
              w.MeshPoint(*res, from, {float(-sf(r1.x)), float(-sf(r1.y)), float(-sf(r1.z))}, &point, &normal)) {
            const sf ex = px - point.x, ey = py - point.y, ez = pz - point.z;
            const sf dist = sqrt_ss((ex * ex + ey * ey) + ez * ez);
            const sf near = t.chains[i].flags & 0xc ? F(0x3f4ccccd) : F(0x3f99999a);  // 0.8, 1.2
            if (!(dist >= near)) {
              slot->pos = point;
              slot->normal = normal;
              slot->mesh = 1;
            }
          }
        }
        const sf dx = sf(slot->pos.x) - a3.x, dy = sf(slot->pos.y) - a3.y, dz = sf(slot->pos.z) - a3.z;
        const sf h = (dx * r1.x + dy * r1.y) + dz * r1.z;
        slot->plane = {float(dx - h * r1.x), float(dy - h * r1.y), float(dz - h * r1.z)};
        slot->h = float(h);
      }
      t.rays[i][it] = w.Ray(top, bottom);
      if (arm && it == 0) {
        const sf bx0 = -sf(r2.x), by0 = -sf(r2.y), bz0 = -sf(r2.z);
        for (int k = 1; k <= 4; ++k) {
          const sf off = sf(float(k)) * F(0x3da3d70a);
          const sf bx = bx0 * off, by = by0 * off, bz = bz0 * off;
          hands[k - 1] = w.Ray({float(bx + top.x), float(by + top.y), float(bz + top.z)},
                               {float(bx + bottom.x), float(by + bottom.y), float(bz + bottom.z)});
        }
      }
    }
    if (!finish || !found) continue;
    sf top = F(0xf149f2ca);  // -1e30
    for (int k = 0; k < count; ++k)
      if (samples[k].hit) top = fmax_sse(sf(samples[k].h), top);
    IkContact& c = t.contacts[i];
    const Sample& s0 = samples[0];
    c.stamp = clock;
    c.pos = {float((sf(s0.plane.x) + a3.x) + top * r1.x), float(top * r1.y + (sf(s0.plane.y) + a3.y)),
             float(top * r1.z + (sf(s0.plane.z) + a3.z))};
    c.normal = s0.normal;
    c.body = s0.body;
    c.flags = s0.mesh ? 3 : 1;
  }
  if (!w.Platform()) return;
  for (IkContact& c : t.contacts) {
    if (!(c.flags & 1)) break;
    if (c.flags & 2) continue;
    c.pos = w.PlatformPoint(c.pos);
    const Vec3 d = w.PlatformDir(c.normal);
    sf x = d.x, y = d.y, z = d.z;
    const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      z = z * s, y = y * s, x = x * s;
      const sf k = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
      z = k * z, y = k * y, x = k * x;
    }
    c.normal = {float(x), float(y), float(z)};
  }
}

void IkTargetsFit(IkTargets& t, float dtf, IkTargetsWorld& w) {
  const Mat4* ap = w.Actor();
  const Mat4 A = ap ? *ap : kIdentity4;
  const bool restricted = w.Restricted();
  if (!ap || w.ActorHidden()) return;
  const sf dt = dtf, half = F(0x3f000000);
  sf k = 1.0f;
  Vec3 vel, mup;
  if (w.Mover(&vel, &mup)) {
    const sf d = (sf(vel.x) * mup.x + sf(vel.y) * mup.y) + sf(vel.z) * mup.z;
    const sf x = sf(vel.x) - d * mup.x, z = sf(vel.z) - d * mup.z, y = sf(vel.y) - d * mup.y;
    const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
    sf speed = 0.0f;
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      const sf xs = s * x, ys = s * y, zs = s * z;
      speed = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m;
    }
    if (!(t.state & 2)) k = Ramp(float(speed), 0.5f, 3.5f);
  }
  const sf a = k * F(0x40900000) + half, b = k * F(0x41180000) + half;  // 4.5, 9.5
  const Vec3 r1 = Row(A, 1), r2 = Row(A, 2), a3 = Row(A, 3);
  sf X[9], Y[9];
  sf sumY = 0.0f, sumZ = 0.0f;
  uint32_t n = 0;
  for (int i = 0; i < 9; ++i) {
    const IkContact& c = t.contacts[i];
    if (!(c.flags & 1)) break;
    const sf dx = sf(c.pos.x) - a3.x, dy = sf(c.pos.y) - a3.y, dz = sf(c.pos.z) - a3.z;
    sumZ = sumZ + t.model[i].r[3].z;
    X[n] = (dx * r2.x + dy * r2.y) + dz * r2.z;
    Y[n] = (dx * r1.x + dy * r1.y) + dz * r1.z;
    sumY = sumY + Y[n];
    t.height[i] = ProfileStep(t.height[i], float(Y[n]), &t.heightVel[i], float(a), float(a), float(b), dtf, 0.0f,
                              nullptr);
    ++n;
    const uint32_t hash = t.chains[i].hash;
    if (IsArm(hash)) {  // .data 0x99e6ed5 is 1
      const int side = hash == kLeftArm ? 0 : 1;
      const sf ex = sf(c.pos.x) - t.world[i].r[3].x, ey = sf(c.pos.y) - t.world[i].r[3].y,
               ez = sf(c.pos.z) - t.world[i].r[3].z;
      const sf e = (ex * r1.x + ey * r1.y) + ez * r1.z;
      const Vec3 v{float(ex - e * r1.x), float(ey - e * r1.y), float(ez - e * r1.z)};
      t.handOffset[side] = SpringStepV(t.handOffset[side], v, &t.handVel[side], -1.0f, F(0xbfc00000), 0.5f, dtf);
    }
  }
  const sf meanY = n ? sumY / sf(float(n)) : sf(0.0f);
  const sf meanZ = n ? sumZ / sf(float(n)) : sf(0.0f);
  const Vec3 P{float(meanZ * r2.x + a3.x), float(meanZ * r2.y + a3.y), float(meanZ * r2.z + a3.z)};
  const sf c = k * F(0x42460000) + half;  // 49.5
  t.meanHeight = ProfileStep(t.meanHeight, float(meanY), &t.meanHeightVel, float(c), float(c), float(c), dtf, 0.0f,
                             nullptr);
  if (t.state & 1) return;  // .data 0x99e6ee0 (body fit on) is 1
  t.held = A;
  const sf slope = FitSlope(X, Y, n, n, 0);
  const sf tilt = fmin_sse(fmax_sse(-sf(crt_atanf(float(slope))), sf(F(0xbe0efa35))), sf(F(0x3e860a92)));
  t.bodyAngle = AngleProfileStep(t.bodyAngle, float(tilt), &t.bodyAngleVel, float(b), float(b), float(b), dtf, 0.0f,
                                 nullptr);
  const Vec3 r0 = Row(A, 0);
  const Vec3 nup = Norm(RotateAxisAngle(r1, r0, t.bodyAngle));
  const sf eps = F(0x3a83126f);  // 0.001
  if (!restricted && (fabs_bits(sf(r1.x) - nup.x) > eps || fabs_bits(sf(r1.y) - nup.y) > eps ||
                      fabs_bits(sf(r1.z) - nup.z) > eps))
    t.tilt = RotationFromTo(r1, nup);
  else
    t.tilt = kI3;
  const Mat3& M = t.tilt;
  const sf qx = sf(P.x) - a3.x, qy = sf(P.y) - a3.y, qz = sf(P.z) - a3.z;
  const sf y2 = ((qy * M.r[1].y + qx * M.r[0].y) + qz * M.r[2].y) + a3.y;
  const sf x2 = ((qx * M.r[0].x + qy * M.r[1].x) + qz * M.r[2].x) + a3.x;
  const sf z2 = ((qy * M.r[1].z + qx * M.r[0].z) + qz * M.r[2].z) + a3.z;
  sf off = ((sf(P.y) - y2) * r1.y + (sf(P.x) - x2) * r1.x) + ((sf(P.z) - z2) * r1.z + t.meanHeight);
  if (restricted) off = fmin_sse(off, sf(0.0f));
  t.bodyOffset = ProfileStep(t.bodyOffset, float(off), &t.bodyOffsetVel, float(b), float(b), float(b), dtf, 0.0f,
                             nullptr);
  const Mat3 R = MulMat3({{r0, r1, r2}}, M);
  const sf o = t.bodyOffset;
  Mat4 fitted;
  for (int i = 0; i < 3; ++i) fitted.r[i] = {R.r[i].x, R.r[i].y, R.r[i].z, 0.0f};
  fitted.r[3] = {float(o * R.r[1].x + a3.x), float(o * R.r[1].y + a3.y), float(o * R.r[1].z + a3.z), 1.0f};
  w.SetActor(fitted);
  t.state = uint8_t(t.state | 1);
}

void IkTargetsFrame(IkTargets& t, float dt, IkTargetsWorld& w) {
  if ((t.compFlags & 2) || !(t.compFlags & 1)) return;
  const float d = float(sf(dt) * t.timeScale);
  IkTargetsProbe(t, d, w);
  IkTargetsFit(t, d, w);
}

}  // namespace msm2::wallcrawl

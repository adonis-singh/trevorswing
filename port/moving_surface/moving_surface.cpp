// MovingSurfaceRider and MovingSurface (docs/re/moving-surface.md).
#include "msm2/moving_surface.h"

namespace msm2::surface {

namespace {

constexpr Quat kIdentity{0.0f, 0.0f, 0.0f, 1.0f};

Vec3 Sub(const Vec3& a, const Vec3& b) { return {float(sf(a.x) - b.x), float(sf(a.y) - b.y), float(sf(a.z) - b.z)}; }
Vec3 Add(const Vec3& a, const Vec3& b) { return {float(sf(a.x) + b.x), float(sf(a.y) + b.y), float(sf(a.z) + b.z)}; }

// 0x3123b40 in order 0: rotations about x, y, z, combined as (z y) x.
Quat EulerToQuat(const Vec3& e) {
  const sf hx = sf(0.5f) * e.x, hy = sf(0.5f) * e.y, hz = sf(0.5f) * e.z;
  const Quat x{Sin(float(hx)), 0.0f, 0.0f, Cos(float(hx))};
  const Quat y{0.0f, Sin(float(hy)), 0.0f, Cos(float(hy))};
  const Quat z{0.0f, 0.0f, Sin(float(hz)), Cos(float(hz))};
  return QuatMul(QuatMul(z, y), x);
}

// q's conjugate over its squared length (vf0 0x352e07c, 0x352f8b9, 0x352fb1e).
Quat Inverse(const Quat& q) {
  const sf x = -sf(q.x), y = -sf(q.y), z = -sf(q.z), w = q.w;
  const sf k = sf(1.0f) / ((z * z + w * w) + (y * y + x * x));
  return {float(k * x), float(k * y), float(k * z), float(k * w)};
}

bool DropAll(Rider& r, RiderWorld& w) {
  Drop(r, w);
  r.surfaceFlags = 0;
  return false;
}

void Ride(Rider& r, const MovingSurface& s, uint32_t id, RiderWorld& w) {
  r.link = w.LinkHandle(s);
  r.surface = s.handle;
  r.surfaceFlags = s.flags;
  r.surfaceId = id;
}

// 0x352eee0.
void Register(MovingSurface& s, uint32_t id) {
  if (s.nRiders < 8) s.riders[s.nRiders++] = id;
}

bool Hold(Rider& r, MovingSurface& s, RiderWorld& w) {
  if (!(r.flags & 8)) w.Link(r.owner, w.LinkHandle(s));
  Register(s, w.Id(r.owner));
  return true;
}

}  // namespace

Quat QuatMul(const Quat& a, const Quat& b) {
  return {float(((sf(a.x) * b.w + sf(a.w) * b.x) - sf(a.z) * b.y) + sf(a.y) * b.z),
          float(((sf(a.y) * b.w + sf(a.z) * b.x) + sf(a.w) * b.y) - sf(a.x) * b.z),
          float(((sf(a.z) * b.w - sf(a.y) * b.x) + sf(a.x) * b.y) + sf(a.w) * b.z),
          float(((sf(a.w) * b.w - sf(a.x) * b.x) - sf(a.y) * b.y) - sf(a.z) * b.z)};
}

void Place(MovingSurface& s, const Vec3& pos, const Quat& rot, float dt) {
  s.prevCentre = pos;
  s.prevOrient = rot;
  s.move = {0.0f, 0.0f, 0.0f};
  s.turn = kIdentity;
  s.localTurn = kIdentity;
  s.localMove = {0.0f, 0.0f, 0.0f};
  s.lastLocalTurn = kIdentity;
  s.lastLocalMove = {0.0f, 0.0f, 0.0f};
  s.time = 0;
  s.prevOrientInv = Inverse(rot);
  s.centre = s.prevCentre;
  s.orient = s.prevOrient;
  s.orientInv = s.prevOrientInv;
  s.dt = dt;
}

void Move(MovingSurface& s, const Vec3& pos, const Quat& rot, uint32_t time) {
  const Vec3 local = Rotate(s.localMove, s.orient);
  const Vec3 d{float(sf(pos.x) - (sf(local.x) + s.centre.x)), float(sf(pos.y) - (sf(local.y) + s.centre.y)),
               float(sf(pos.z) - (sf(local.z) + s.centre.z))};
  const Quat r = QuatMul(rot, Inverse(QuatMul(s.localTurn, s.orient)));
  s.move = Rotate(d, s.orientInv);
  const sf m = fmax_sse(fmax_sse(fmax_sse(fabs_bits(sf(r.z)), fabs_bits(sf(r.w))), fabs_bits(sf(r.y))),
                        fabs_bits(sf(r.x)));
  if (m > sf(0.0f)) {
    const sf k = sf(1.0f) / m;
    const sf x = sf(r.x) * k, y = sf(r.y) * k, z = sf(r.z) * k, w = sf(r.w) * k;
    const sf l = sf(1.0f) / sqrt_ss(fmax_sse((w * w + z * z) + (y * y + x * x), sf(0.0f)));
    s.turn = {float(x * l), float(y * l), float(z * l), float(w * l)};
  } else {
    s.turn = kIdentity;
  }
  s.prevCentre = s.centre;
  s.prevOrient = s.orient;
  s.prevOrientInv = s.orientInv;
  s.centre = pos;
  s.orient = rot;
  s.orientInv = Inverse(rot);
  s.lastLocalMove = s.localMove;
  s.lastLocalTurn = s.localTurn;
  s.localMove = {0.0f, 0.0f, 0.0f};
  s.localTurn = kIdentity;
  s.flags |= 1;
  s.time = time;
}

Vec3 CentreDisplacement(const MovingSurface& s) { return Rotate(s.move, s.prevOrient); }

Vec3 Velocity(const MovingSurface& s) {
  const Vec3 v = CentreDisplacement(s);
  const sf k = sf(1.0f) / s.dt;
  return {float(k * v.x), float(k * v.y), float(k * v.z)};
}

Vec3 Displacement(const MovingSurface& s, const Vec3& p) {
  return Sub(Add(Rotate(Rotate(Sub(p, s.prevCentre), s.lastLocalTurn), s.turn), s.centre), p);
}

Vec3 CarryPoint(const MovingSurface& s, const Vec3& p) { return Add(p, Displacement(s, p)); }

Quat RotationDelta(const MovingSurface& s) { return QuatMul(s.lastLocalTurn, s.turn); }

Vec3 CarryDir(const MovingSurface& s, const Vec3& d) { return Rotate(d, RotationDelta(s)); }

Vec3 FollowDisplacement(const MovingSurface& s, const Vec3& p) {
  if (!(s.flags & 0x20)) return {0.0f, 0.0f, 0.0f};
  const Vec3 a = Rotate(Sub(p, s.prevCentre), s.turn);
  const Vec3 b = Rotate(s.move, s.prevOrient);
  return Sub(Add(Add(a, s.prevCentre), b), p);
}

Vec3 RestDisplacement(const MovingSurface& s, const Vec3& p) {
  if (!(s.flags & 0x20)) return Displacement(s, p);
  const Vec3 a = Rotate(Sub(p, s.prevCentre), s.turn);
  const Vec3 b = Rotate(s.move, s.prevOrient);
  return Sub(Add(Displacement(s, p), p), Add(Add(s.prevCentre, a), b));
}

Quat FollowRotation(const MovingSurface& s) { return s.flags & 0x20 ? s.turn : kIdentity; }

Quat Orientation(const MovingSurface& s) { return s.flags & 0x20 ? s.lastLocalTurn : RotationDelta(s); }

void Drop(Rider& r, RiderWorld& w) {
  if (!(r.flags & 8)) w.Unlink(r.owner);
  r.disp = {0.0f, 0.0f, 0.0f};
  r.rotDelta = kIdentity;
  r.rest = {0.0f, 0.0f, 0.0f};
  r.orient = kIdentity;
  r.link = 0;
  r.surface = 0;
  r.surfaceId = 0;
}

void Reset(Rider& r, RiderWorld& w) {
  if (!(r.flags & 8)) w.Unlink(r.owner);
  r.disp = {0.0f, 0.0f, 0.0f};
  r.rotDelta = kIdentity;
  r.rest = {0.0f, 0.0f, 0.0f};
  r.orient = kIdentity;
  r.attach = 0;
  r.surfaceId = 0;
  r.flags = 0;
  r.timer = -1.0f;
  r.link = 0;
  r.surface = 0;
}

void Attach(Rider& r, uint32_t handle, bool a, bool b) {
  r.attach = handle;
  r.flags = uint8_t((r.flags & 0x5b) | (a ? 4 : 0) | (b ? 0x20 : 0));
}

void Release(Rider& r, bool keep, RiderWorld& w) {
  if (keep && w.Entity(r.attach)) {
    r.flags |= 0xa0;
    return;
  }
  r.flags &= 0x5b;
  r.attach = 0;
}

bool Update(Rider& r, const Contact& c, RiderWorld& w) {
  if (r.flags & 1) {
    Drop(r, w);
    return false;
  }
  const void* ent = w.Entity(r.attach);
  if (ent) {
    bool drop = false;
    if (c.entity && (r.flags & 0x20)) {
      const MovingSurface* own = w.Surface(c.entity);
      if (own) {
        if (w.Surface(ent) == own) r.surfaceId = w.Id(c.entity);
        drop = true;
      }
    }
    if (drop || (r.flags & 0x80)) {
      r.flags &= 0x5b;
      r.attach = 0;
      ent = nullptr;
    }
  }
  r.dt = w.Dt(r);
  bool forced;
  if (ent || (r.flags & 0x10)) {
    forced = r.flags & 4;
  } else {
    ent = c.entity;
    forced = (r.flags >> 6) & 1;
  }

  if (!ent) {
    if (c.grounded || c.near) return DropAll(r, w);
    const void* last = w.Entity(r.surfaceId);
    MovingSurface* s = last ? w.Surface(last) : nullptr;
    if (!s || !w.Active(*s) || !(s->flags & 8)) return DropAll(r, w);
    Ride(r, *s, w.Id(last), w);
    r.disp = FollowDisplacement(*s, c.point);
    r.rest = RestDisplacement(*s, c.point);
    r.rotDelta = kIdentity;
    r.orient = kIdentity;
    return Hold(r, *s, w);
  }

  MovingSurface* s = w.Surface(ent);
  if (!s || !w.Active(*s)) return DropAll(r, w);
  const uint32_t id = w.Id(ent);
  const uint8_t sf2 = s->flags & 2;
  if (forced || c.grounded || (s->flags & 4) || (!sf2 && id == r.surfaceId)) {
    Ride(r, *s, id, w);
    r.disp = FollowDisplacement(*s, c.point);
    r.rest = RestDisplacement(*s, c.point);
    r.rotDelta = FollowRotation(*s);
    r.orient = Orientation(*s);
    return Hold(r, *s, w);
  }
  if (!sf2 || id != r.surfaceId) return DropAll(r, w);
  const Vec3 up = w.Up(ent);
  const Vec3 d = Displacement(*s, c.point);
  if (!((sf(up.x) * d.x + sf(up.y) * d.y) + sf(up.z) * d.z > sf(0.0f))) return DropAll(r, w);
  r.disp = FollowDisplacement(*s, c.point);
  r.rest = RestDisplacement(*s, c.point);
  Ride(r, *s, id, w);
  return Hold(r, *s, w);
}

Vec3 RiderPoint(const Rider& r, const Vec3& p, RiderWorld& w) {
  const MovingSurface* s = w.Resolve(r.surface);
  return s ? CarryPoint(*s, p) : p;
}

Vec3 RiderDir(const Rider& r, const Vec3& d, RiderWorld& w) {
  const MovingSurface* s = w.Resolve(r.surface);
  return s ? CarryDir(*s, d) : d;
}

Quat RiderYaw(const Rider& r) {
  const Mat3 m = QuatToMat(QuatMul(r.orient, r.rotDelta));
  const sf xz = sf(m.r[0].x) * m.r[0].x + sf(m.r[0].y) * m.r[0].y;
  const float yaw = Atan2(-m.r[0].z, float(sqrt_ss(fmax_sse(xz, sf(0.0f)))));
  return EulerToQuat({0.0f, yaw, 0.0f});
}

Vec3 RiderDisplacement(const Rider& r) { return Add(r.rest, r.disp); }

Vec3 RiderVelocity(const Rider& r) {
  if (!(r.dt > 1e-4f)) return {0.0f, 0.0f, 0.0f};
  const Vec3 d = RiderDisplacement(r);
  return {float(sf(d.x) / r.dt), float(sf(d.y) / r.dt), float(sf(d.z) / r.dt)};
}

}  // namespace msm2::surface

// HeroStateMeleeAirLocal's motion (msm2/state_melee_air.h).
#include "msm2/state_melee_air.h"

#include <cstring>
#include <stdexcept>

#include "msm2/state_ground_jump.h"

namespace msm2::state {
namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// 0x55a600(&out, &v, &len): v over its length (the largest |component| first), len; v itself and 0 when zero.
Vec3 NormLen(const Vec3& v, float* len) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
  if (!(sf(0.0f) < m)) {
    *len = 0.0f;
    return v;
  }
  const sf k = sf(1.0f) / m;
  const sf y = sf(v.y) * k, z = sf(v.z) * k, x = sf(v.x) * k;
  const sf s = sqrt_ss((y * y + x * x) + z * z);
  const sf inv = sf(1.0f) / s;
  *len = float(s * m);
  return {float(x * inv), float(y * inv), float(z * inv)};
}

}  // namespace

float RangeMap(float x, float a, float b, float c, float d) {
  const sf w = sf(b) - a;
  sf k;
  if (fabs_bits(w) > F(0x38d1b717)) {
    k = fmin_sse(fmax_sse((sf(x) - a) / w, sf(0.0f)), sf(1.0f));
  } else if (!(sf(x) >= sf(a))) {
    k = 0.0f;
  } else {
    k = sf(a) < sf(x) ? sf(1.0f) : sf(0.5f);
  }
  return float((sf(d) - c) * k + c);
}

void MeleeAirMotionInit(MeleeAirMotion& r, const MeleeAirMotionIn& in) {
  r = {};
  r.dir = NormLen(in.v, &r.speed);
  const sf dist = fabs_bits(sf(in.dist));
  r.dist = float(dist);
  sf a = -fabs_bits(sf(in.accel));
  r.accel = float(a);
  const sf time = in.time, speed = r.speed;
  if (!(time > sf(0.0f)) || !(speed > sf(0.0f)) || !(dist > sf(0.0f))) {
    r.speed = 0.0f;
    r.accel = 0.0f;
    return;
  }
  const sf t1 = a >= sf(0.0f) ? time : -(speed / a);
  sf t = fmin_sse(time, t1);
  if (((a * 0.5f) * t + speed) * t > dist) {
    const sf rem = dist - speed * t;
    a = (rem + rem) / (t * t);
    if (!(-(speed / a) >= t)) {
      t = (dist + dist) / speed;
      a = -(speed / t);
    }
    r.accel = float(a);
  }
  const sf e = in.maxEnd;
  if (e >= sf(0.0f) && a * t + speed > e) r.accel = float((fmin_sse(e, speed) - speed) / t);
}

void MeleeAirMotionStep(MeleeAirMotion& r, float dt) {
  const sf old = r.speed;
  const sf v = fmax_sse(sf(dt) * r.accel + old, sf(0.0f));
  const sf s = ((v + old) * 0.5f) * dt;
  r.speed = float(v);
  r.disp = {float(s * r.dir.x), float(s * r.dir.y), float(s * r.dir.z)};
}

void MeleeAirHorizontalInit(MeleeAirMotion& r, const Vec3& v, float time, float dist, float maxEnd) {
  MeleeAirMotionIn in;
  in.v = {v.x, 0.0f, v.z};
  in.time = float(sf(0.0f) <= sf(time) ? sf(time) : F(0x3eb33333));
  in.dist = sf(0.0f) <= sf(dist) ? dist : 2.0f;
  in.accel = -8.0f;
  in.maxEnd = maxEnd;
  MeleeAirMotionInit(r, in);
}

void MeleeAirVerticalInit(MeleeAirMotion& r, const Vec3& v, float time, float lift, float maxEnd, float height) {
  const sf l = sf(0.0f) <= sf(lift) ? sf(lift) : sf(1.5f);
  const sf room = sf(height) - l;
  MeleeAirMotionIn in;
  in.v = {0.0f, v.y, 0.0f};
  in.time = float(sf(0.0f) <= sf(time) ? sf(time) : F(0x3eb33333));
  in.accel = -10.0f;
  in.maxEnd = maxEnd;
  if (sf(v.y) >= sf(0.0f))
    in.dist = 1.0f;
  else
    in.dist = float(fmin_sse(sf(RangeMap(float(fabs_bits(sf(v.y))), 3.0f, 10.0f, 0.5f, 2.5f)), fmax_sse(room, sf(0.0f))));
  MeleeAirMotionInit(r, in);
}

void MeleeAirVf39(AirMotionDriver& d, MeleeAirTail& t, uint8_t cfgLoaded, float& f268, float& f294,
                  MeleeAirVf39Calls& c) {
  if (cfgLoaded) return;
  c.LoadEntityConfig();
  sf end = c.ClipRange(0x737a70ab);
  t.clipEnd = float(end);
  if (!(end >= sf(0.0f))) end = c.ClipRange(0x5c8c0ec0);
  sf at = fmax_sse(end, sf(0.0f));
  t.clipEnd = float(at);
  c.FillWindow(t.window);
  const float s3 = t.window.start[3];
  f268 = float(fmin_sse(sf(s3), sf(f268)));
  f294 = s3;
  t.f478 = s3;
  t.controlTime = s3;
  if (t.flags & 0x10) {
    at = s3;
    if (c.VerticalMode() > 1) {
      const sf f = c.ClipRange(0x34d4f71d);
      if (f >= sf(0.0f)) {
        t.f478 = float(f);
        t.controlTime = float(f);
      }
    }
  }
  c.PickerWindow(t.window);
  t.flags |= 0x20;
  const float time = c.TimeTo(float(at));
  sf dist = -1.0f, maxEnd = -1.0f;
  if (t.flags & 0x10) {
    const sf x = d.vel.x, z = d.vel.z;
    const sf m = fmax_sse(fabs_bits(z), fabs_bits(x));
    const sf k = sf(1.0f) / m;
    const sf xx = x * k, zz = z * k;
    const sf h = sf(0.0f) < m ? sqrt_ss(zz * zz + xx * xx) * m : sf(0.0f);
    dist = (h * at) * 0.5f;
  }
  if (const MeleeAirStateType* s = c.StateType()) {
    dist = fmax_sse(sf(s->maxResidualDistance), dist);
    maxEnd = fmax_sse(sf(s->maxResidualSpeed), sf(-1.0f));
  }
  MeleeAirHorizontalInit(t.horiz, d.vel, time, float(dist), float(maxEnd));
  MeleeAirVerticalInit(t.vert, d.vel, time, -1.0f, 0.0f, c.Height());
  d.vel = {0.0f, 0.0f, 0.0f};
  const sf sp = t.horiz.speed;
  d.velPrev = {float(sp * t.horiz.dir.x), float(sp * t.horiz.dir.y), float(sp * t.horiz.dir.z)};
  d.velDecay = 0.0f;
}

bool MeleeAirVf40(AirMotionDriver& d, MeleeAirTail& t, float dt) {
  if (!(t.flags & 0x20)) return false;
  const sf sp = t.horiz.speed;
  d.velPrev = {float(sp * t.horiz.dir.x), float(sp * t.horiz.dir.y), float(sp * t.horiz.dir.z)};
  MeleeAirMotionStep(t.horiz, dt);
  MeleeAirMotionStep(t.vert, dt);
  return true;
}

bool MeleeAirVf46(const AirMotionDriver& d, const MeleeAirTail& t, float timeInPhase, float airTime,
                  float controlTime) {
  if (!(sf(timeInPhase) >= sf(t.controlTime))) return false;
  return sf(airTime) >= sf(controlTime) && sf(0.0f) >= sf(d.f284);
}

Vec3 MeleeAirVf56(AirMotionDriver& d, MeleeAirTail& t, float mag, float dt, MeleeAirVf56Calls& c) {
  if (c.Paused()) return {0.0f, 0.0f, 0.0f};
  if (sf(t.vyOffset) < F(0x7149f2ca) || sf(t.vyOffset) > F(0x7149f2ca)) d.vy = float(sf(d.vy) - t.vyOffset);
  const sf x = sf(t.vert.disp.x) + t.horiz.disp.x;
  const sf y = sf(t.vert.disp.y) + t.horiz.disp.y;
  const sf z = sf(t.vert.disp.z) + t.horiz.disp.z;
  t.vyOffset = t.vert.speed;
  Vec3 b = c.Base(t.heading, (t.flags & 1) ? 0.0f : mag);
  if (c.ProcessorStop()) {
    b = {0.0f, 0.0f, 0.0f};
    d.gravity = 0.0f;
    d.vy = 0.0f;
  }
  float dy = 0.0f;
  if (c.VerticalOffset(&dy)) {
    b.y = float(sf(dy) + b.y);
    const sf rate = sf(dt) > sf(0.0f) ? sf(dy) / dt : sf(0.0f);
    t.vyOffset = float(rate + t.vyOffset);
  }
  c.Cushion(dt, &b);
  d.vy = float(sf(d.vy) + t.vyOffset);
  return {float(x + b.x), float(y + b.y), float(z + b.z)};
}

Vec3 MeleeAirVf57(const MeleeAirTail& t, bool paused, const Vec3& row2) { return paused ? row2 : t.heading; }

namespace {
// 0x12ded50 JumpData_SetDirection(data, &dir, &up): dir without its component along up, normalised unless every
// |component| <= 0.01.
Vec3 PlaneDirection(const Vec3& d, const Vec3& n) {
  const sf dot = (sf(d.x) * n.x + sf(d.y) * n.y) + sf(d.z) * n.z;
  const Vec3 p = {float(sf(d.x) - dot * n.x), float(sf(d.y) - dot * n.y), float(sf(d.z) - dot * n.z)};
  const sf e = F(0x3c23d70a);
  return fabs_bits(sf(p.x)) > e || fabs_bits(sf(p.y)) > e || fabs_bits(sf(p.z)) > e ? Norm(p) : p;
}
bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }  // ucomiss / jne: unordered counts as zero
}  // namespace

bool MeleeAirRequest(MeleeAirMove& m, const MeleeAirStateType& hst, const uint32_t* query, const MeleeAirTm& tm,
                     const AirMotionMover& mover, uint32_t frame, uint32_t typeId, uint32_t* tmB60, uint32_t* f128,
                     MeleeAirRequestCalls& c) {
  const bool free = (m.f1b8 & 2) != 0;
  if (!free && ((((m.fd0 >> 15) & 1) ? tm.f7c8 >> 2 : tm.f7c0 >> 3) & 1)) return false;
  *tmB60 = frame;
  if (c.Busy()) return false;
  if (!free && ((m.fd0 >> 10) & 1) && ((tm.f7c4 >> 22) & 1)) return false;
  Vec3 dir = m.dir;
  if (Zero(dir.x) && Zero(dir.y) && Zero(dir.z)) {
    dir = sf(F(0x3c23d70a)) >= sf(tm.stickMag) ? tm.facing : tm.stick;
    m.dir = dir;
  }
  *f128 = query[2];
  if (int32_t(query[5]) >= 1) throw std::logic_error("MeleeAirRequest: a move with a target");

  MeleeAirData d;
  std::memset(&d, 0, sizeof d);
  FallData& j = reinterpret_cast<FallData&>(d);
  const FallData base = JumpDataBase(typeId);
  std::memcpy(&d, &base, 0x9c);
  j.size = 0xbb;
  d.move = query[0];
  d.fa0 = query[0x20];
  d.dir = dir;
  const uint32_t stance = c.Stance();
  std::memcpy(d.stance, &stance, 4);
  j.dir = PlaneDirection(dir, {0.0f, 1.0f, 0.0f});

  const sf k = sf(0.0f) < sf(mover.dt) ? sf(1.0f) / mover.dt : sf(0.0f);
  sf vz = k * ((sf(mover.pos.z) - mover.prevPos.z) - mover.platDisp.z);
  sf vx = k * ((sf(mover.pos.x) - mover.prevPos.x) - mover.platDisp.x);
  sf vy = k * ((sf(mover.pos.y) - mover.prevPos.y) - mover.platDisp.y);
  const sf cap0 = hst.maxInitialSpeed;
  if (cap0 >= sf(0.0f)) {
    const sf m1 = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
    if (m1 > sf(0.0f)) {
      const sf s = sf(1.0f) / m1;
      const sf a = vz * s, b = vx * s, cc = vy * s;
      const sf q = sqrt_ss((cc * cc + b * b) + a * a);
      const sf inv = sf(1.0f) / q;
      if (q * m1 > cap0) {
        vx = (b * inv) * cap0;
        vy = (cc * inv) * cap0;
        vz = (a * inv) * cap0;
      }
    }
  }
  if (hst.keepMomentum) {
    const float* cfg = c.KeepConfig();
    const sf m2 = fmax_sse(fmax_sse(fabs_bits(vz), sf(0.0f)), fabs_bits(vx));
    const sf s2 = sf(1.0f) / m2;
    const sf bx = vx * s2, bz = vz * s2;
    const Vec3 n = Norm({float(vx), 0.0f, float(vz)});
    const sf dot = (sf(dir.y) * n.y + sf(dir.x) * n.x) + sf(dir.z) * n.z;
    sf r = Ramp(float(fmax_sse(dot, sf(0.0f))), 0.0f, float(F(0x3f75c28f)));
    const sf hl = sf(0.0f) < m2 ? sqrt_ss(bz * bz + bx * bx) * m2 : sf(0.0f);
    r = r * hl;
    const sf px = r * dir.x, py = sf(dir.y) * r, pz = sf(dir.z) * r;
    const sf m3 = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
    const sf s3 = sf(1.0f) / m3;
    const sf a3 = s3 * py, c3 = s3 * pz, b3 = s3 * px;
    const sf plen = sf(0.0f) < m3 ? sqrt_ss((a3 * a3 + b3 * b3) + c3 * c3) * m3 : sf(0.0f);
    const sf cap = cfg[2];
    if (cap >= sf(0.0f) && !(vy >= sf(0.0f))) vy = fmax_sse(-cap, vy);
    j.hspeed = float(plen);
    j.f40 = {float(vx - px), float(-py), float(vz - pz)};
    j.vy = float(vy);
    j.jumpGravity = cfg[1];
    j.gravity = cfg[0];
  } else {
    j.f40 = {float(vx), float(vy), float(vz)};
    j.vy = 0.0f;
    j.hspeed = 0.0f;
    j.gravity = 0.0f;
    j.jumpGravity = 0.0f;
  }
  SetJumpType(j, 0x39);
  j.flags |= 1;
  if (hst.rateScaleToSpeed) {
    j.f40 = {0.0f, 0.0f, 0.0f};
    d.rateScale = 1;
  }
  return c.Request(d);
}

void MeleeAirEnterPre(MeleeAirTail& t, const MeleeAirData& d, const MeleeAirStateType* hst, const Vec3& row2) {
  t.subLocation = d.subLocation;
  t.move = d.move;
  t.targetCount = 0;
  t.target = 0;
  t.heading = Zero(d.dir.x) && Zero(d.dir.y) && Zero(d.dir.z) ? row2 : d.dir;
  const uint8_t keep = hst && hst->keepMomentum ? 0x10 : 0;
  t.vyOffset = float(F(0x7149f2ca));
  t.f478 = float(F(0x7149f2ca));
  t.controlTime = float(F(0x7149f2ca));
  t.flags = uint8_t((t.flags & 0xc0) | keep);
  TransitionWindowInit(t.window, float(F(0x7149f2ca)));
  t.targetTravel = {0.0f, 0.0f, 0.0f};
  t.horiz = {};
  t.vert = {};
  t.subLocation = 0;
}

void MeleeAirEnterPost(MeleeAirTail& t, bool syncedDamage, const MeleeAirData& d) {
  t.flags = uint8_t((t.flags & 0xfb) | (syncedDamage && !d.fb6 ? 4 : 0));
}

}  // namespace msm2::state

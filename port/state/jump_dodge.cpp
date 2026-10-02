// HeroStateJumpDodge: the HeroStateJumpDodgeLocal driver overrides (docs/re/abilities/dodge.md).
#include "msm2/state_jump_dodge.h"

#include <cfloat>
#include <cstring>

#include "msm2/state_direction.h"

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

void JumpDodgeOnEnter(AirMotionDriver& d, JumpDodgeTail& t, const uint8_t* request, JumpDodgeEnterCalls& c) {
  const uint8_t rf = request[0xa4];
  t.data = c.DataOf(request[0x91]);
  c.JumpOnEnter();
  t.align = {0.0f, 0.0f, 0.0f, 1.0f};
  t.alignOn = 1;
  t.early = rf & 1;
  t.f3c1 = rf >> 1 & 1;
  t.f3c2 = rf >> 2 & 1;
  Vec3 dir;
  std::memcpy(&dir, request + 0x34, sizeof dir);
  d.stickDir = dir;
  d.f198 = dir;
  t.rootMotion = 1;
  t.f3dd = 0;
  t.f3de = 0;
  t.f3df = rf >> 6 & 1;
  t.lift = 1e30f;
  t.stickTime = 0.0f;
  c.AddCushion();
  const Vec3 p = c.Params128();
  std::memcpy(&t.target, request + 0x9c, sizeof t.target);
  t.f3c8 = p;
  if (!t.data->faceDodgeDirection) d.facing = c.Forward();
  c.Cache1e8Enter();
  c.Cache208Enter();
  c.Cache138Mark();
  d.f274 = -1.0f;
}

void JumpDodgeOnExit(const JumpDodgeTail& t, bool toLand, JumpDodgeExitCalls& c) {
  c.Cache1e8Exit();
  if (!toLand) {
    c.Cache208Exit();
    c.Cache138Unmark();
  }
  c.Cache1a8Release();
  if (const uint64_t e = c.Entity(t.target)) c.TargetRelease(e);
  c.TimescaleEnd();
  c.Cache178Exit();
  c.RemoveCushion();
  c.JumpOnExit();
}

bool JumpDodgeVf12(const JumpDodgeTail& t, JumpDodgeCheckCalls& c) {
  return sf(c.AnimTime()) >= sf(t.animEnd) && c.TmVf26();
}

bool JumpDodgeVf28(const AirMotionDriver& d, const JumpDodgeTail& t, uint32_t typeId, JumpDodgeVf28Calls& c) {
  if (c.TmVf6d0()) return true;
  JumpDodgeLandRequest r{};
  r.typeId = typeId;
  r.size = 0x6c;
  r.base05[0x33 - 5] = 0xff;
  const float one = 1.0f;
  std::memcpy(&r.base05[0x36 - 5], &one, 4);
  r.dir = Norm(d.airVel);
  std::memcpy(r.align, &t.align, sizeof r.align);
  r.type = uint8_t(d.type);
  r.clip = c.ParkourIdleClip();
  return c.RequestLand(r);
}

bool JumpDodgeVf25(JumpDodgeTail& t, JumpDodgeTimeCalls& c) {
  if (t.data->requireJumpAnimToFinish) return true;
  if (!c.Cache178Busy() && t.early && !(sf(c.TimeInState()) >= sf(0.35f))) return true;
  t.early = 0;
  return false;
}

void JumpDodgeVf39(JumpDodgeTail& t, uint8_t f360, JumpDodgeVf39Calls& c) {
  if (f360) return;
  c.LoadEntityConfig();
  t.animEnd = c.ActorValue(0xf7b9026f);
}

bool JumpDodgeVf64(JumpDodgeTimeCalls& c) { return c.Cache178Busy() || sf(c.TimeInState()) >= sf(0.4f); }

bool JumpDodgeVf67(float minTime, JumpDodgeTimeCalls& c) {
  if (!c.TypeTimed()) return true;
  const sf limit = fmax_sse(sf(minTime) + sf(0.1f), sf(0.5f));
  return sf(c.TimeInState()) > limit;
}

bool JumpDodgeRootMotion(AirMotionDriver& d, JumpDodgeTail& t, const Mat4& xf, JumpDodgeMotionCalls& c) {
  Mat3 rows{{Row(xf, 0), Row(xf, 1), Row(xf, 2)}};
  Vec3 facing = rows.r[2];
  if (t.alignOn && t.data->alignMotionJointWithTravelDirection) {
    const Vec3 m = c.LayerRootTranslation();
    const sf x = m.x, y = m.y, z = m.z;
    const Vec3 w{float((y * rows.r[1].x + x * rows.r[0].x) + z * rows.r[2].x),
                 float((y * rows.r[1].y + x * rows.r[0].y) + z * rows.r[2].y),
                 float((y * rows.r[1].z + x * rows.r[0].z) + z * rows.r[2].z)};
    if (fabs_bits(sf(w.x)) > sf(1e-4f) || fabs_bits(sf(w.y)) > sf(1e-4f) || fabs_bits(sf(w.z)) > sf(1e-4f)) {
      t.align = QuatFromTo(Norm(w), d.stickDir);
      const Vec3 v = Rotate(rows.r[2], t.align);
      const sf my = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), sf(0.0f)), fabs_bits(sf(v.x)));
      if (my > sf(0.0f)) {
        const sf k = sf(1.0f) / my;
        const sf fy = k * 0.0f, fz = sf(v.z) * k, fx = sf(v.x) * k;
        const sf inv = sf(1.0f) / sqrt_ss((fy * fy + fx * fx) + fz * fz);
        facing = {float(inv * fx), float(inv * fy), float(inv * fz)};
      } else {
        facing = {v.x, 0.0f, v.z};
      }
      rows = BasisFromDir(facing, rows.r[1]);
      d.facing = facing;
      t.align = {0.0f, 0.0f, 0.0f, 1.0f};
    }
  }
  if (sf(c.AnimTime()) >= sf(t.animEnd) || !t.rootMotion) return false;
  const RootMotion root = c.GraphRoot();
  const Vec3 f = Rotate(facing, root.rot);
  const sf x = root.disp.x, y = root.disp.y, z = root.disp.z;
  c.SendRootMotion({float((y * rows.r[1].x + x * rows.r[0].x) + z * rows.r[2].x),
                    float((y * rows.r[1].y + x * rows.r[0].y) + z * rows.r[2].y),
                    float((y * rows.r[1].z + x * rows.r[0].z) + z * rows.r[2].z)},
                   f);
  return true;
}

Speeds JumpDodgeVf22(const JumpDodgeTail& t, float f308) {
  const DodgeJumpEntry& e = *t.data;
  const sf v = f308;
  const float neutral = float(sf(e.neutralStickSpeedPct) * v);
  if (!e.allowSpeedModificationUsingStick) return {neutral, neutral, neutral, 0.7f};
  return {float(sf(e.backwardStickSpeedPct) * v), neutral,
          float(fmax_sse(sf(e.minForwardStickSpeed), sf(e.forwardStickSpeedPct) * v)), 0.7f};
}

void JumpDodgeLiftUndo(AirMotionDriver& d, JumpDodgeTail& t) {
  const sf held = t.lift;
  if ((held < sf(1e30f) || held > sf(1e30f)) && (held < sf(0.0f) || held > sf(0.0f))) {
    d.vy = float(sf(d.vy) - held);
    t.lift = 0.0f;
  }
}

Vec3 JumpDodgeLiftAdd(AirMotionDriver& d, JumpDodgeTail& t, Vec3 r, float lift, float dt) {
  r.y = float(sf(lift) + r.y);
  const sf s = sf(dt) > sf(0.0f) ? sf(lift) / dt : sf(0.0f);
  d.vy = float(s + d.vy);
  t.lift = float(s);
  return r;
}

float JumpDodgeSpeed(JumpDodgeTail& t, const Vec3& dir, float mag, float a, float b, float cc, const Vec3& v49,
                     float stateDt) {
  const Vec3 n = Norm(v49);
  const sf dot = (sf(n.y) * dir.y + sf(n.x) * dir.x) + sf(n.z) * dir.z;
  const sf u = Sat((dot - F(0xbf34fdf4)) * F(0x3f350bf3)) * mag;
  const sf w = (u + u) - sf(1.0f);
  const sf st = t.stickTime;
  sf r;
  if (w >= sf(0.0f)) {
    r = (sf(cc) - b) * w;
    t.stickTime = float(st > sf(0.0f) ? sf(stateDt) + st : sf(stateDt));
  } else {
    r = fabs_bits(w) * (sf(a) - b);
    t.stickTime = float(st >= sf(0.0f) ? -sf(stateDt) : st - stateDt);
  }
  return float(r + b);
}

Vec3 JumpDodgeFacing(AirMotionDriver& d, const AirMotionMover& m, const Vec3& v) {
  const sf inv = sf(0.0f) < sf(m.dt) ? sf(1.0f) / m.dt : sf(0.0f);
  const sf vx = ((sf(m.pos.x) - m.prevPos.x) - m.platDisp.x) * inv;
  const sf vy = ((sf(m.pos.y) - m.prevPos.y) - m.platDisp.y) * inv;
  const sf vz = ((sf(m.pos.z) - m.prevPos.z) - m.platDisp.z) * inv;
  const Vec3& n = m.f2e0;
  const sf dot = (vy * n.y + vx * n.x) + vz * n.z;
  const sf hx = vx - sf(n.x) * dot, hz = vz - sf(n.z) * dot;
  const sf eps = 1e-4f;
  if (!(fabs_bits(hx) > eps || fabs_bits(hz) > eps)) return d.facing;
  if (!(fabs_bits(sf(v.x)) > eps || fabs_bits(sf(v.z)) > eps)) return d.facing;
  const XZ from = NormXZ_MaxZ0X(hx, hz), to = NormXZ_MaxZ0X(v.x, v.z);
  d.facing = Rotate(d.facing, QuatFromTo({float(from.x), 0.0f, float(from.z)}, {float(to.x), 0.0f, float(to.z)}));
  return d.facing;
}

Vec3 JumpDodgeVf59(const AirMotionDriver& d, const Vec3& v) { return SetLen(d.stickDir, Len(v)); }

Vec3 JumpDodgeVf61(const JumpDodgeTail& t, const Vec3& base, const Vec3& tv, float dt, float mag, float cp,
                   float timeInState) {
  const DodgeJumpEntry& e = *t.data;
  sf a = Ramp(timeInState, e.velocityAccelTimeMin, e.velocityAccelTimeMax);
  if (e.allowSpeedModificationUsingStick) {
    const sf st = fabs_bits(sf(t.stickTime)), full = e.timeForMaxStickInput;
    const sf s = fabs_bits(full) > sf(1e-4f) ? Sat(st / full) : sf(0.0f) < st ? sf(1.0f) : sf(0.5f);
    const sf lo = e.maxStickInputAtMinTime;
    a = (((sf(1.0f) - lo) * s + lo) * mag) * a;
  }
  const sf rate = (sf(e.velocityAccelAccelMax) - e.velocityAccelAccelMin) * a + e.velocityAccelAccelMin;
  const Vec3 m = MoveTowardsV(base, tv, float(rate), dt);
  const sf len = fmin_sse(sf(Len(m)), sf(cp));
  const sf x = m.x, y = m.y, z = m.z, q = (y * y + x * x) + z * z;
  if (q < F(0x26901d7d)) return {float(len), 0.0f, 0.0f};
  const sf s = len / sqrt_ss(q);
  return {float(x * s), float(y * s), float(z * s)};
}

void JumpDodgeProcOnEnter(JumpDodgeProc& p, const uint8_t* request, JumpDodgeProcCalls& c) {
  std::memcpy(&p.entity, request + 0xa0, 4);
  p.quiet = request[0xa4] >> 6 & 1;
  p.data = c.DataOf(request[0x91]);
  Vec3 dir;
  std::memcpy(&dir, request + 0x34, sizeof dir);
  if (request[0xa4] & 0x20)
    c.SetTag(kDirection, 0xfc9d388b);
  else if (p.data->useNorthSouthAnimFilterOnly)
    c.SetTag(kDirection, DirectionTagNorthSouth(dir, c.ActorRows(), 0.0f));
  else
    c.SetTag(kDirection, DirectionTag(DirectionLocal(dir, c.ActorRows()), false, false, 0.7071f));
  c.JumpOnEnter();
  if (!p.quiet) c.MacroSet(0x400);
  p.animEnd = c.ActorValue(0xf7b9026f);
  p.vyAtEnter = p.vy;
  p.ignoring = 0;
  if (sf(0.0f) > sf(p.f3d4)) c.ActorF35206b0();
  if (c.MoveFlagOn()) c.MoveFlag(1);
  p.invulnerability = c.Invulnerability(p.data->invulnerableTime, p.data->knockbackImmuneTime, -1.0f);
  p.f458 = 0;
  if ((request[0xa4] & 8) && sf(p.animEnd) > sf(0.0f)) c.AnimJump(p.animEnd);
  if (c.Entity(p.entity) && c.CollisionObject()) {
    c.Ignore(p.entity);
    p.ignoring = 1;
  }
  if (!p.quiet) c.TrackingSense();
  uint32_t handle;
  std::memcpy(&handle, request + 0x9c, 4);
  if (handle) c.Cache228(4, 0, p.f1c);
}

void JumpDodgeProcOnExit(const JumpDodgeProc& p, JumpDodgeProcCalls& c) {
  c.JumpOnExit();
  c.ActorF351fc80();
  c.CollisionScaleReset();
  c.MoveFlag(0);
  c.Release(p.invulnerability);
  if (!p.quiet && c.HasMacro()) c.MacroClear(0x400);
  if (p.ignoring && c.CollisionObject()) c.Unignore(p.entity);
  if (c.HasCache228()) c.Cache228Exit();
}

void JumpDodgeProcVf15(JumpDodgeProc& p, JumpDodgeProcCalls& c) {
  c.JumpVf15();
  if (c.JumpAction() && !(sf(c.AnimTime()) > sf(p.animEnd))) std::memcpy(&p.vy, &p.vyAtEnter, 4);
}

float JumpDodgeProcVf28(const JumpDodgeProc& p, float moverHeight) {
  const sf zero = 0.0f, v = p.vy;
  if (v > zero || !(sf(0.707f) >= sf(p.f370))) return JumpProcessorVf28(*reinterpret_cast<const JumpProcessor*>(&p));
  const sf h = moverHeight;
  if (!(h > zero)) return 0.0f;
  const sf a = sf(-0.5f) * p.f3b8;
  sf t1, t2;
  if (!(a < zero || a > zero)) {
    if (!(v < zero || v > zero)) return FLT_MAX;
    t1 = t2 = -(h / v);
  } else {
    const sf disc = v * v - (a * sf(4.0f)) * h;
    if (!(disc >= zero)) return FLT_MAX;
    if (!(disc > zero)) {
      t1 = t2 = (v * sf(-0.5f)) / a;
    } else {
      const sf s = sqrt_ss(fmax_sse(disc, zero));
      const sf q = !(v >= zero) ? (v - s) * sf(-0.5f) : v * sf(-0.5f) - s * sf(0.5f);
      t1 = q / a;
      t2 = h / q;
    }
  }
  return float(t1 >= zero && t2 >= zero ? fmin_sse(t2, t1) : fmax_sse(t2, t1));
}

void JumpDodgeProcVf30(const JumpDodgeProc& p, float dt, JumpDodgeProcCalls& c) {
  if (!(sf(c.AnimTime()) >= sf(p.animEnd))) {
    c.SetGraphSpeed(1.0f);
    return;
  }
  c.JumpVf30(dt);
  sf r = c.AnimRate();
  const sf lo = p.data->minAnimRate, hi = p.data->maxAnimRate;
  if (lo > sf(0.0f)) r = fmax_sse(lo, r);
  if (hi > sf(0.0f)) r = fmin_sse(hi, r);
  c.SetGraphSpeed(float(r));
}

void JumpDodgeProcVf38(bool next, bool toJumpDodgeLand, JumpDodgeProcCalls& c) {
  if (next && !toJumpDodgeLand && c.HasDodgeManager()) c.DodgeContinue();
}

}  // namespace msm2::state

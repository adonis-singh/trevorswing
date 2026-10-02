// TransitionWallRunLeap 0x1128640 with the request ctor 0x1344650 and setters 0x1345710 / 0x1345770;
// HeroStateWallRunLeap: OnEnter 0x1343e90, OnExit 0x1344460, the frames 0x1344d50, 0x13452c0 / 0x1344e70, the clips
// 0x1344a30, the motion 0x1345ae0 with the phases 0x1345860 and the hands 0x13460a0, the batches 0x1344560 /
// 0x13445d0, the landing test 0x1344d10; HeroStateWallRunLeapLocal: CheckTransitions 0x1346430, the batch 0x1346520.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include <cstring>

#include "msm2/wallrun_base.h"
#include "msm2/wallrun_leap.h"

namespace msm2::wallrun {

namespace {

const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

sf Neg(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) ^ 0x80000000u); }

// 0x13452c0's points: (z r2 + x r0) + (y r1 + t), or (x r0 + z r2) first with xz; the x product matrix first
// with mx.
sf Point(const Mat4& m, int j, const Vec3& v, bool xz, bool mx) {
  const sf r0 = (&m.r[0].x)[j], r1 = (&m.r[1].x)[j], r2 = (&m.r[2].x)[j], t = (&m.r[3].x)[j];
  const sf x = mx ? r0 * sf(v.x) : sf(v.x) * r0, z = sf(v.z) * r2;
  return (xz ? x + z : z + x) + (sf(v.y) * r1 + t);
}

Vec3 Minus(const Vec3& a, const Vec4& t) {
  return {float(sf(a.x) - sf(t.x)), float(sf(a.y) - sf(t.y)), float(sf(a.z) - sf(t.z))};
}

bool Run(uint8_t batch_flags) { return !(batch_flags & 2) && (batch_flags & 1); }

}  // namespace

WallRunLeapRequest NewLeapRequest(uint32_t type_id) {
  WallRunLeapRequest q;
  std::memset(&q, 0, sizeof q);
  q.type = type_id;
  q.size = 0x58;
  q.l_from_normal.z = 1.0f;
  q.l_normal.z = 1.0f;
  return q;
}

bool TransitionWallRunLeap(const WallRunLeapTm& tm, uint32_t type_id, WallRunLeapTransitionCalls& c) {
  if (tm.f7c0 >> 23 & 1) return false;
  if (!c.LeapPressed()) return false;
  const Vec3 n = c.WallNormal();
  const sf d = (sf(n.y) * sf(tm.stick.y) + sf(n.x) * sf(tm.stick.x)) + sf(n.z) * sf(tm.stick.z);
  if (!(Neg(d) >= sf(0.5f)) && !(sf(0.02f) >= sf(tm.stick_mag))) return false;
  Vec3 point{}, normal{};
  uint32_t handle = 0;
  if (!c.ProbeTarget(&point, &normal, &handle)) return false;
  const WallRunLeapContact* k = c.Contact();
  if (k && k->active && !k->done) return false;
  const uint32_t key = c.HeroKey();
  WallRunLeapRequest q = NewLeapRequest(type_id);
  q.hero_ref = c.EntityRef(key);
  q.l_from_normal = c.DirToEntity(n, key);
  q.wall_ref = c.EntityRef(handle);
  q.l_point = c.PointToEntity(point, handle);
  q.l_normal = c.DirToEntity(normal, handle);
  if (!c.Request(q)) return false;
  if (!c.SsmE38()) c.LeapConsume();
  return true;
}

void LeapFrames(WallRunLeap& p, WallRunLeapCalls& c) {
  Mat4 m;
  p.hero_to_world = c.EntityMatrix(p.hero_handle, &m) ? m : kIdentity;
  p.hero_to_local = Inverse(p.hero_to_world);
  p.wall_to_world = c.EntityMatrix(p.wall_handle, &m) ? m : kIdentity;
  p.wall_to_local = Inverse(p.wall_to_world);
}

void LeapToWorld(WallRunLeap& p) {
  const Mat4 &A = p.hero_to_world, &B = p.wall_to_world;
  p.vel = MulDir(B, p.l_vel, kYX, kXY, kXY);
  p.pos = {float(Point(A, 0, p.l_pos, false, true)), float(Point(A, 1, p.l_pos, false, false)),
           float(Point(A, 2, p.l_pos, false, false))};
  p.from_normal = MulDir(A, p.l_from_normal, kYXm, kXY, kXY);
  p.target = {float(Point(B, 0, p.l_target, false, true)), float(Point(B, 1, p.l_target, false, false)),
              float(Point(B, 2, p.l_target, true, false))};
  p.normal = MulDir(B, p.l_normal, kXmY, kYX, kXY);
  p.f294 = MulDir(B, p.l_f294, kXmY, kYX, kXY);
  p.offset = MulDir(B, p.l_offset, kXmY, kYX, kXY);
}

void LeapToLocal(WallRunLeap& p) {
  const Mat4 &A = p.hero_to_local, &B = p.wall_to_local;
  p.l_vel = MulDir(B, p.vel, kYX, kXY, kXY);
  p.l_pos = MulDir(A, Minus(p.pos, p.hero_to_world.r[3]), kYXm, kYX, kYX);
  p.l_from_normal = MulDir(A, p.from_normal, kYX, kXY, kXY);
  p.l_target = MulDir(B, Minus(p.target, p.wall_to_world.r[3]), kYXm, kXY, kXY);
  p.l_normal = MulDir(B, p.normal, kXmY, kXY, kXY);
  p.l_f294 = MulDir(B, p.f294, kXmY, kXY, kXY);
  p.l_offset = MulDir(B, p.offset, kXmY, kYX, kXY);
}

void LeapClips(WallRunLeap& p, WallRunLeapCalls& c) {
  p.launch_len = p.flight_len = p.land_len = 0.05f;
  p.grab_time = p.release_time = 0.25f;
  if (const void* clip = c.ClipFind(0x370fd02eu)) {
    p.launch_len = float(sf(c.ClipLength(clip)) * sf(0.6666667f));
    if (const void* e = c.FindWingsuit(clip, 0xc2b52c3bu)) {
      p.grab_time = __builtin_bit_cast(float, c.WingsuitTime(e));
      switch (c.WingsuitHand(e)) {
        case 1: p.hands = (p.hands & ~1) | 2; break;
        case 2: p.hands = (p.hands | 1) & ~2; break;
        default: p.hands |= 3;
      }
    }
  }
  c.ClipRelease();
  if (const void* clip = c.ClipFind(0x8fa5cff3u)) {
    p.flight_len = c.ClipLength(clip);
    const float r = c.ConfigRange(clip, 0x430d2232u);
    p.release_time = sf(r) < sf(0.0f) ? 0.25f : r;
  }
  c.ClipRelease();
  const void* clip = c.ClipFind(0x6f4eda9fu);
  p.land_len = clip ? c.ClipLength(clip) : 0.05f;
  c.ClipRelease();
}

void LeapOnEnter(WallRunLeap& p, const WallRunLeapRequest& q, WallRunLeapCalls& c) {
  // State::OnEnter 0x3673ab0, HeroState_SetProcFlags 0x119e120(this, 1).
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.proc_flags |= 1;
  const sf half = 0.5f;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  p.l_normal = q.l_normal;
  p.l_target = {float(half * sf(q.l_normal.x) + sf(q.l_point.x)), float(half * sf(q.l_normal.y) + sf(q.l_point.y)),
                float(half * sf(q.l_normal.z) + sf(q.l_point.z))};
  p.hero_handle = c.ResolveHandle(q.hero_ref);
  p.pos = c.ActorPosition();
  p.l_from_normal = q.l_from_normal;
  p.hands |= 3;
  p.lines[0] = p.lines[1] = 0;
  p.phase = p.line_set = 0;
  p.flight_time = 1.0f;
  p.elapsed = 0.0f;
  LeapFrames(p, c);
  // MSM2 converts from_normal (still the last leap's) where it means pos.
  p.l_pos = MulDir(p.hero_to_local, Minus(p.from_normal, p.hero_to_world.r[3]), kYXm, kYX, kYX);
  LeapToWorld(p);
  c.MoverWallAttach(p.wall_handle);
  const Vec3 &N = p.normal, &F = p.from_normal;
  p.offset = {float(half * sf(N.x) - half * sf(F.x)), float(half * sf(N.y) - half * sf(F.y)),
              float(half * sf(N.z) - half * sf(F.z))};
  // With the frame B translation, unlike 0x1344e70.
  p.l_offset = MulDir(p.wall_to_local, Minus(p.offset, p.wall_to_world.r[3]), kYX, kYX, kXY);
  c.ProbeLeap(true);
  c.A8Enter();
  c.AnimRequest(0x370fd02eu);
  c.AnimRate(1.5f);
  c.MoverFlagsSet();
  LeapClips(p, c);
  const Vec3 mv = c.MoverVelocity();
  const Vec3 P = c.ActorPosition();
  const sf one = 1.0f, zero = 0.0f;
  const sf inv = one / sf(p.launch_len);
  const sf dx = sf(p.target.x) - sf(P.x), dy = sf(p.target.y) - sf(P.y), dz = sf(p.target.z) - sf(P.z);
  const sf d = (dy * sf(F.y) + dx * sf(F.x)) + dz * sf(F.z);
  const sf h = (fmax_sse(d, zero) + one) * inv;
  const sf k = h + h;
  p.vel = {float(sf(F.x) * k), float(sf(F.y) * k), float(sf(F.z) * k)};
  p.decel = float(fmax_sse(k - half, zero) * inv);
  const sf vy = fmax_sse(sf(mv.y), sf(8.0f));
  p.vel.y = float(vy + sf(p.vel.y));
  p.fall = float(inv * vy * sf(0.2f));
  p.l_vel = MulDir(p.wall_to_local, p.vel, kXY, kYX, kYX);
  c.EnterSound();
}

void LeapOnExit(WallRunLeap& p, WallRunLeapCalls& c) {
  c.BaseExit();
  c.A8Exit();
  c.MoverFlagsClear();
  c.MoverWallDetach();
  if (p.line_set && c.HasWebLines()) {
    c.LineRelease(&p.lines[0]);
    c.LineRelease(&p.lines[1]);
  }
  c.ProbeLeap(false);
}

void LeapPhases(WallRunLeap& p, WallRunLeapCalls& c) {
  const bool ready = c.AnimReady();
  switch (p.phase) {
    case 0: {
      if (!ready) return;
      const Vec3 P = c.ActorPosition();
      const sf dx = sf(p.target.x) - sf(P.x), dy = sf(p.target.y) - sf(P.y), dz = sf(p.target.z) - sf(P.z);
      const sf vy = fmax_sse(fmin_sse(sf(p.vel.y), sf(45.0f)), sf(30.0f));
      p.elapsed = 0.0f;
      const sf t = sf(2.0f) / ((vy + vy) - sf(6.0f)) * dy;
      p.flight_time = float(t);
      p.vel = {0.0f, float(vy), 0.0f};
      p.fall = float(sf(6.0f) / t);
      const Vec3& F = p.from_normal;
      const sf a = fabs_bits((dy * sf(F.y) + dx * sf(F.x)) + dz * sf(F.z));
      p.decel = float((a + a) / (t * t));
      c.LaunchRumble();
      c.AnimRequest(0x8fa5cff3u);
      c.AnimRate(1.05f);
      p.phase = 1;
      return;
    }
    case 1:
      if (!ready) return;
      c.AnimRequest(0xe1561370u);
      p.phase = 2;
      return;
    case 2: {
      const sf rem = sf(p.flight_time) - sf(p.elapsed), len = p.land_len;
      if (rem > len) return;
      c.AnimRequest(0x6f4eda9fu);
      c.AnimRate(float(len / rem));
      p.phase = 3;
      return;
    }
  }
}

void LeapHands(WallRunLeap& p, WallRunLeapCalls& c) {
  const sf t = c.TimeInPhase();
  const bool place = p.phase == 0 ? t > sf(p.grab_time) : p.phase == 1 && !(t >= sf(p.release_time));
  if (!place) {
    if (p.line_set) {
      c.LineRelease(&p.lines[0]);
      c.LineRelease(&p.lines[1]);
      p.line_set = 0;
    }
    return;
  }
  if (p.line_set) return;
  const sf s = c.HandReach(), zero = 0.0f;
  const sf nx = p.normal.x, ny = p.normal.y, nz = p.normal.z;
  // The side (sx, 0, sz) = the horizontal (nz, -nx) normalized, unchanged when both are 0.
  sf sx = nz, sz = Neg(nx);
  const sf m = fmax_sse(fmax_sse(fabs_bits(sz), zero), fabs_bits(nz));
  if (m > zero) {
    const sf inv = sf(1.0f) / m;
    const sf a = sz * inv, b = inv * nz;
    const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
    sz = r * a, sx = r * b;
  }
  const sf ox = sx * sf(-0.15f), oz = sz * sf(-0.15f);
  const sf rx = nx * s, ry = ny * s, rz = nz * s;
  const sf tx = p.target.x, ty = p.target.y, tz = p.target.z;
  if (p.hands & 1 && c.LineStart(&p.lines[0], 0))
    c.LineTarget(p.lines[0], p.wall_handle, {float((tx + ox) - rx), float(ty - ry), float((tz + oz) - rz)});
  if (p.hands & 2 && c.LineStart(&p.lines[1], 1))
    c.LineTarget(p.lines[1], p.wall_handle, {float((tx - ox) - rx), float(ty - ry), float((tz - oz) - rz)});
  p.line_set = 1;
}

void LeapMotion(WallRunLeap& p, float dt_, WallRunLeapCalls& c) {
  const sf dt = dt_, zero = 0.0f, one = 1.0f, tiny = 1e-15f;
  p.elapsed = float((p.phase > 0 ? dt : zero) + sf(p.elapsed));
  const Vec3 facing = {float(Neg(p.normal.x)), float(Neg(p.normal.y)), float(Neg(p.normal.z))};
  const Vec3 old = p.vel;
  const sf ox = old.x, oz = old.z;
  p.vel = {0.0f, float(sf(old.y) - dt * sf(p.fall)), 0.0f};
  sf vx, vy, vz;
  if (p.phase == 0) {
    const sf m = fmax_sse(fabs_bits(ox), fabs_bits(oz));
    const sf inv = one / m;
    const sf zs = oz * inv, xs = ox * inv;
    const sf len = zero < m ? sqrt_ss(zs * zs + xs * xs) * m : zero;
    const sf L = fmax_sse(len - dt * sf(p.decel), zero);
    const sf sq = (ox * ox + zero * zero) + oz * oz;
    const sf s = L / sqrt_ss(sq);
    const bool small = sq < tiny;
    vx = small ? L : s * ox, vy = small ? zero : s * zero, vz = small ? zero : s * oz;
  } else {
    const Vec3& F = p.from_normal;
    const sf a = p.decel;
    vx = ox - a * sf(F.x) * dt, vy = zero - a * sf(F.y) * dt, vz = oz - a * sf(F.z) * dt;
    const sf d = (vy * sf(F.y) + vx * sf(F.x)) + vz * sf(F.z);
    if (!(d >= zero)) {
      const Vec3 P = c.ActorPosition();
      const Vec3 &T = p.target, &N = p.normal;
      const sf e = ((sf(P.y) - sf(T.y)) * sf(N.y) + (sf(P.x) - sf(T.x)) * sf(N.x)) + (sf(P.z) - sf(T.z)) * sf(N.z);
      const sf lim = e >= zero ? e / dt : zero;
      const sf m = fmax_sse(fmax_sse(fabs_bits(vy), fabs_bits(vz)), fabs_bits(vx));
      const sf inv = one / m;
      const sf ys = vy * inv, zs = vz * inv, xs = vx * inv;
      const sf len = zero < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : zero;
      const sf L = fmin_sse(len, lim);
      const sf sq = (vx * vx + vy * vy) + vz * vz;
      const sf s = L / sqrt_ss(sq);
      const bool small = sq < tiny;
      vx = small ? L : s * vx, vy = small ? zero : s * vy, vz = small ? zero : s * vz;
    }
  }
  p.vel = {float(vx + sf(p.vel.x)), float(vy + sf(p.vel.y)), float(vz + sf(p.vel.z))};
  const sf h = dt * sf(0.5f);
  const sf ax = (ox + sf(p.vel.x)) * h, ay = (sf(p.vel.y) + sf(old.y)) * h, az = (oz + sf(p.vel.z)) * h;

  const sf cx = p.offset.x, cy = p.offset.y, cz = p.offset.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(cz), fabs_bits(cy)), fabs_bits(cx));
  const sf inv = one / m;
  const sf ys = cy * inv, zs = cz * inv, xs = cx * inv;
  const sf len = zero < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : zero;
  sf f = one;
  if (len >= sf(0.01f)) f = fmin_sse(fmax_sse((dt + dt) / len, zero), one);
  const sf kx = cx * f, ky = cy * f, kz = cz * f;
  p.offset = {float(cx - kx), float(cy - ky), float(cz - kz)};
  c.Move({float(kx + ax), float(ky + ay), float(kz + az)}, facing);
  const sf r = 0.4f;
  c.Feet({float(r * sf(p.normal.x)), float(r * sf(p.normal.y)), float(r * sf(p.normal.z))});
  LeapPhases(p, c);
  LeapHands(p, c);
  LeapToLocal(p);
}

void LeapUpdate(WallRunLeap& p, float dt, WallRunLeapCalls& c) {
  if (Run(p.batch_flags)) LeapMotion(p, float(sf(dt) * sf(p.time_scale)), c);
}

void LeapRefresh(WallRunLeap& p, WallRunLeapCalls& c) {
  if (!Run(p.batch_flags)) return;
  LeapFrames(p, c);
  LeapToWorld(p);
}

bool LeapLanding(const WallRunLeap& p, WallRunLeapCalls& c) {
  return sf(1.0f) / sf(c.FrameRate()) > sf(p.flight_time) - sf(p.elapsed);
}

bool LeapCheckTransitions(const WallRunLeap& p, WallRunLeapCalls& pc, WallRunLeapLocalCalls& c) {
  if (!LeapLanding(p, pc)) return false;
  return c.TryWallRun() || c.Fall({0.0f, 0.0f, 0.0f});
}

void LeapFace(const WallRunLeapLocal& d, const WallRunLeap& p, WallRunLeapLocalCalls& c) {
  if (Run(d.batch_flags)) c.WallInfo(p.normal, {0.0f, 1.0f, 0.0f});
}

}  // namespace msm2::wallrun

// Hero::HeroStateWallRunJump, the processor of the wall run jump: OnEnter 0x1419aa0, OnExit 0x1419f10, receiver
// 0x1419ce0, vf20 0x1419f70, phase A 0x141a8b0 with the anim rate 0x141a6e0, the event callback 0x141a560.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include "msm2/wallrun.h"
#include "msm2/wallrun_jumpstate.h"

namespace msm2::wallrun {

namespace {

// 0x141a6e0(this, dt): the playback rate that lands the clip with the hero. Rising (speed against grav_dir
// above 0): the time left to clip_land over the time to the apex; falling: the time left in the clip over the
// predicted time to land. Its Handle_Get / EntityRegistry_Lookup of the current clip go unused.
void AnimRate(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c) {
  if (!p.anim) return;
  const sf s = -(((sf(p.vel.y) * sf(p.grav_dir.y)) + (sf(p.vel.x) * sf(p.grav_dir.x))) +
                 sf(p.vel.z) * sf(p.grav_dir.z));
  sf r;
  if (s > sf(0.0f)) {
    if (!(s > sf(0.0001f)) || !(sf(p.grav) > sf(0.0001f))) {
      c.SetAnimRate(1.0f);
      return;
    }
    const sf apex = s / sf(p.grav);
    const sf t = c.AnimTime();
    const sf rem = (sf(p.clip_land) - t) / apex;
    const sf cur = c.AnimRate();
    r = fmax_sse(sf(0.25f) < apex ? rem : cur, sf(0.05f));
  } else {
    sf end = p.clip_end;
    if (!(end > sf(0.0f))) end = c.AnimLength();
    const sf t = c.AnimTime();
    const sf left = fmax_sse(end - t, sf(0.0f));
    const sf land = p.pred.timeToLand;
    const sf q = left >= sf(0.01f) && land >= sf(0.0001f) ? left / land : sf(1.0f);
    const sf cur = c.AnimRate();
    sf v = sf(0.05f) < land ? q : cur;
    v = v < sf(0.05f) ? sf(1.0f) : v;
    r = fmax_sse(v, sf(0.05f));
  }
  c.SetAnimRate(float(fmin_sse(r, sf(5.0f))));
}

}  // namespace

void JumpProcFrame(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c) {
  Mat4 xf;
  Vec3 s;
  const bool ok = c.WallTransform(p.wall_handle, &xf, &s);
  WallFrameOf(ok ? &xf : nullptr, s, &p.to_world, &p.to_local);
  const Mat4& m = p.to_world;
  {
    const sf x = p.l_grav_dir.x, y = p.l_grav_dir.y, z = p.l_grav_dir.z;
    p.grav_dir = {float((y * sf(m.r[1].x) + sf(m.r[0].x) * x) + z * sf(m.r[2].x)),
                  float((x * sf(m.r[0].y) + y * sf(m.r[1].y)) + z * sf(m.r[2].y)),
                  float((x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z))};
  }
  {
    const sf x = p.l_vel.x, y = p.l_vel.y, z = p.l_vel.z;
    p.vel = {float((y * sf(m.r[1].x) + x * sf(m.r[0].x)) + z * sf(m.r[2].x)),
             float((x * sf(m.r[0].y) + y * sf(m.r[1].y)) + z * sf(m.r[2].y)),
             float((x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z))};
  }
  const sf vx = p.vel.x, vy = p.vel.y, vz = p.vel.z;
  const sf gx = p.grav_dir.x, gy = p.grav_dir.y, gz = p.grav_dir.z;
  const sf d = ((gy * vy) + (vx * gx)) + gz * vz;
  const sf ex = vx - gx * d, ez = vz - gz * d, ey = vy - gy * d;
  const sf mx = fmax_sse(fmax_sse(fabs_bits(ez), fabs_bits(ey)), fabs_bits(ex));
  Vec3 dir = {float(ex), float(ey), float(ez)};
  if (mx > sf(0.0f)) {
    const sf k = sf(1.0f) / mx;
    const sf sx = k * ex, sy = k * ey, sz = k * ez;
    const sf r = sf(1.0f) / sqrt_ss((sy * sy + sx * sx) + sz * sz);
    dir = {float(r * sx), float(r * sy), float(r * sz)};
  }
  c.WallInfo(-p.grav_dir, dir);
}

void JumpProcEnter(WallRunJumpRemote& p, const WallRunJumpEnterRequest& q, WallRunJumpRemoteCalls& c) {
  // Base 0x1413870; State::OnEnter 0x3673ab0.
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  JumpProcFrame(p, c);
  c.MoverWallAttach(p.wall_handle);
  c.MoverFlagsSet();

  p.l_vel = q.vel;
  p.grav = q.grav;
  p.l_grav_dir = -q.normal;
  p.anim = q.anim;
  p.clip_land = 0.15f;
  p.clip_end = -1.0f;
  if (const uint64_t clip = c.ClipLookup(q.anim)) {
    float land = c.ClipRange(clip, 0x4ca735f3);
    if (!(land >= 0.0f)) land = float(sf(c.ClipLength(clip)) * sf(0.5f));
    p.clip_land = land;
    p.clip_end = c.ClipRange(clip, 0x85074850);
  } else {
    p.anim = 0;
  }
  JumpProcFrame(p, c);
  if (p.anim) c.AnimRequest(p.anim);
  predict::ResetTrajectory(p.pred, true);
  p.fx_a = 0;
  p.fx_b = 0;
  p.ev_land = 0xff;
  p.ev_stop = 0xff;
  c.RegisterEvents();
}

void JumpProcExit(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c) {
  c.ExitA8();
  c.MoverWallDetach();
  c.MoverFlagsClear();
  if (!c.HasEffects()) return;
  c.StopEffect(&p.fx_a);
  c.StopEffect(&p.fx_b);
}

void JumpProcReceive(WallRunJumpRemote& p, const WallRunJumpMessage& m, WallRunJumpRemoteCalls& c) {
  p.grav = m.grav;
  c.Move(m.disp, m.forward);
  const sf dt = c.Dt();
  const sf inv = sf(1.0f) / dt;
  const sf vx = inv * sf(m.disp.x), vy = inv * sf(m.disp.y), vz = inv * sf(m.disp.z);
  p.vel = {float(vx), float(vy), float(vz)};
  const Mat4& q = p.to_local;
  p.l_vel = {float((vy * sf(q.r[1].x) + vx * sf(q.r[0].x)) + vz * sf(q.r[2].x)),
             float((vx * sf(q.r[0].y) + vy * sf(q.r[1].y)) + vz * sf(q.r[2].y)),
             float((vx * sf(q.r[0].z) + vy * sf(q.r[1].z)) + vz * sf(q.r[2].z))};
  const sf d = ((vy * sf(p.grav_dir.y)) + (vx * sf(p.grav_dir.x))) + vz * sf(p.grav_dir.z);
  p.fall_speed = float(-d - (dt * sf(p.grav)) * sf(0.5f));
}

void JumpProcPredict(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c) {
  const float offset = c.LandOffset();
  const sf ox = sf(0.05f) * sf(p.grav_dir.x), oy = sf(0.05f) * sf(p.grav_dir.y), oz = sf(0.05f) * sf(p.grav_dir.z);
  const Vec3 P = c.ActorPosition();
  const Vec3 up = -p.grav_dir;
  predict::PredictArgs a;
  a.pos = {float(sf(P.x) - ox), float(sf(P.y) - oy), float(sf(P.z) - oz)};
  a.vel = p.vel;
  a.accel = float(-sf(p.grav));
  a.maxTime = 1e30f;
  a.radius = 0.3f;
  a.up = &up;
  a.offset = offset;
  a.flags = 0;
  c.Predict(p.pred, a);
  AnimRate(p, c);
  if (p.ev_stop != 0xff) {
    c.StopEffect(&p.fx_a);
    c.StopEffect(&p.fx_b);
    p.ev_stop = 0xff;
  }
  if (p.ev_land != 0xff) {
    const Vec3 at = p.pred.land;
    if (p.ev_land != 2) {
      c.StartEffect(&p.fx_a, 1);
      c.PlaceEffect(p.fx_a, p.wall_handle, at);
    }
    if (p.ev_land != 1) {
      c.StartEffect(&p.fx_b, 0);
      c.PlaceEffect(p.fx_b, p.wall_handle, at);
    }
    p.ev_land = 0xff;
  }
}

Vec3 JumpProbeUp(const WallRunJumpRemote& p) {
  const sf gx = p.grav_dir.x, gy = p.grav_dir.y, gz = p.grav_dir.z;
  const sf vx = p.vel.x, vy = p.vel.y, vz = p.vel.z;
  const sf d = ((gx * vx) + (gy * vy)) + (gz * vz);
  return Norm({float(vx - gx * d), float(vy - gy * d), float(vz - gz * d)});
}

void JumpEvent(WallRunJumpRemote& p, uint32_t type, uint8_t value) {
  if (type == 0xc2b52c3b)
    p.ev_land = value;
  else if (type == 0x430d2232)
    p.ev_stop = value;
}

}  // namespace msm2::wallrun

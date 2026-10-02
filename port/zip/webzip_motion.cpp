// HeroStateWebZip processor motion: vf22 0x1391640, vf23 0x1391670, vf25 0x1391b30; MoverStandard vf16.
// Operation order follows the disassembly (docs/re/webzip.md section 2.1).
#include "msm2/zip.h"

namespace msm2::zip {
namespace {

const float k1em4 = FloatFromBits(0x38d1b717), k1em15 = FloatFromBits(0x26901d7d), k1em3 = FloatFromBits(0x3a83126f);

}  // namespace

void SetDuration(WebZipProc& p, const HeroSlingData& s) {
  p.T = s.Duration;
  if (p.b1b5) p.T = fmin_sse(p.T, FloatFromBits(0x3dcccccd));
}

void SetupMotion(WebZipProc& p, const HeroSlingData& s, const Vec3& hero_pos) {
  if (p.b1b7) p.vin = {0.0f, 0.0f, 0.0f};
  p.max_rise = FloatFromBits(0x3dcccccd);
  p.max_drop = FloatFromBits(0xbdcccccd);
  p.rise = 0.0f;
  const float vx = p.vin.x, vz = p.vin.z;
  const float hs = float(LenXZ_MaxZX(vx, vz));
  p.floor = fmin_sse(hs * 0.25f, 2.0f);
  Vec3 in;
  if (hs > k1em3) {
    const XZ n = NormXZ_MaxZ0X(vx, p.vin.z);
    in = {float(n.x), 0.0f, float(n.z)};
  } else {
    in = p.dir;
  }
  if (p.b1b1 || p.b1b2 || p.b1b7) {
    p.vel.x = p.vin.x;
    p.vel.y = p.vin.y;
    p.a = float(FlipSign(hs / p.T));
    p.floor = 0.0f;
    p.g = 0.0f;
    p.vel.z = p.vin.z;
    return;
  }
  float d = (in.y * p.dir.y + in.x * p.dir.x) + in.z * p.dir.z;
  float D = fmax_sse(d, 0.0f) * (hs * p.T - 12.0f) + 12.0f;
  if (p.b1b6) {
    float dx = hero_pos.x - p.target.x, dz = hero_pos.z - p.target.z;
    float t = float(LenXZ_MaxZX(dx, dz)) - 1.0f;
    if (D > t) {
      D = fmax_sse(t, 0.0f);
      p.floor = 0.0f;
    }
  }
  const float T = p.T;
  if ((hs - T * 2.5f) * T >= D)
    p.a = ((D - T * hs) + (D - T * hs)) / (T * T);
  else
    p.a = -5.0f;
  const float vy = p.vin.y;
  const float ty = Ramp(vy, -8.0f, 8.0f);
  const float yDef = (vy - (ty * 3.5f + 9.0f) * T) * T;
  p.max_rise = s.CarryRiseMax;
  const HeroSlingFallData* fd = &s.FallDataBase;
  if (p.rezip_count != 0 && s.FallDataReZipCount != 0) {
    uint32_t i = p.rezip_count - 1, last = s.FallDataReZipCount - 1;
    if (last < i) i = last;
    fd = &s.FallDataReZip[i];
  }
  const float maxRise = p.max_rise;
  float t = 1.0f;
  if (!(vy > 0.0f)) t = Ramp(fabs_bits(vy), fd->InSpeedMin, fd->InSpeedMax);
  p.max_drop = float(FlipSign((fd->MaxFallDeltaMax - fd->MaxFallDeltaMin) * t + fd->MaxFallDeltaMin));
  const float maxDrop = p.max_drop;
  if (yDef > maxRise) {
    float q = maxRise - vy * p.T;
    p.g = (q + q) / (p.T * p.T);
  } else if (!(yDef >= maxDrop)) {
    float q = maxDrop - vy * p.T;
    p.g = (q + q) / (p.T * p.T);
  } else {
    p.g = -18.0f - ty * 7.0f;
  }
  if (!(vy >= 0.0f)) p.max_rise = 0.0f;
  p.vel = p.vin;
}

Vec3 Motion(WebZipProc& p, float dt, const GroundClamp* ground, const Vec3& root_motion, const Mat4& hero_xform) {
  const float vx = p.vel.x, vz = p.vel.z, vy = p.vel.y;
  float vyNew = dt * p.g + vy;
  float hs = float(LenXZ_MaxZ0X(vx, vz));
  float newHs = fmax_sse(hs + dt * p.a, p.floor);
  float nx = 0.0f, nz = 0.0f;
  if (newHs >= k1em4) {
    float q = vz * vz + vx * vx;
    bool small = q < k1em15;
    float k = newHs / float(SqrtSS(q));
    nx = small ? newHs : vx * k;
    nz = small ? 0.0f : vz * k;
  }
  p.vel.x = nx;
  p.vel.y = 0.0f + vyNew;
  p.vel.z = nz;
  Vec3 disp;
  disp.x = (vx + nx) * 0.5f * dt;
  disp.y = (vy + p.vel.y) * 0.5f * dt;
  disp.z = (vz + nz) * 0.5f * dt;
  float dy = disp.y;
  if (p.root_motion) {
    const Vec4* M = hero_xform.r;
    const float rx = root_motion.x, ry = root_motion.y, rz = root_motion.z;
    disp.x = (rz * M[2].x + rx * M[0].x) + (ry * M[1].x + disp.x);
    disp.z = (rz * M[2].z + rx * M[0].z) + (ry * M[1].z + disp.z);
    dy = (rz * M[2].y + rx * M[0].y) + (ry * M[1].y + disp.y);
  }
  float applied = 0.0f;
  if (dy > 0.0f) {
    applied = fmin_sse(p.max_rise - p.rise, dy);
    disp.y = applied;
  } else {
    disp.y = fmax_sse(p.max_drop - p.rise, dy);
    bool stop = false;
    if (ground && ground->active) {
      float y = ground->hero_y + disp.y;
      stop = y < ground->height && ground->height - y >= kGroundClampDepth;
    }
    if (stop) {
      disp.y = 0.0f;
      p.vel.y = 0.0f;
    } else {
      applied = disp.y;
    }
  }
  p.rise = applied + p.rise;
  return disp;
}

Vec3 MoverVelocity(const MoverKinematics& m, bool exclude_platform) {
  float inv = 1.0f / m.dt;
  inv = 0.0f < m.dt ? inv : 0.0f;
  float x = m.pos.x - m.prev.x, y = m.pos.y - m.prev.y, z = m.pos.z - m.prev.z;
  if (exclude_platform) {
    x = x - m.platform.x;
    y = y - m.platform.y;
    z = z - m.platform.z;
  }
  return {x * inv, y * inv, z * inv};
}

void ProcPlatformMoved(WebZipProc& p, ZipPlatform& w) {
  const Quat q = w.PlatformYaw();
  p.target = w.PlatformPoint(p.target);
  p.dir = Rotate(p.dir, q);
  p.vin = Rotate(p.vin, q);
  p.vel = Rotate(p.vel, q);
}

Vec3 BatchUp(const WebZipProc& p, float time_in_state) {
  return SlerpDir(p.up0, Vec3{0.0f, 1.0f, 0.0f}, fmin_sse(fmax_sse(time_in_state * 4.0f, 0.0f), 1.0f));
}

}  // namespace msm2::zip

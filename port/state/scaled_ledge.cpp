// HeroStateScaledAnimToLedge processor: OnEnter 0x121bc90, clip setup 0x121c520, target basis 0x121cd20, world
// target 0x121cc80, batch 0x121c300 with the grab sweeps and the four motion phases, tail and OnExit 0x121c130
// (docs/re/swing-state-machine.md, "ScaledAnimToLedge").
#include "msm2/state_scaled_ledge.h"

#include <cstring>

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// vucomiss 0, x; jne: an unordered compare counts as equal.
bool Nonzero(float x) { return x < 0.0f || x > 0.0f; }

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

Mat4 Identity() { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}; }

// Target pose as the motion phases inline it: Mul(boneInv, basis), translation (t + boneOff) + grab.
Mat4 Target(ScaledLedgeProc& p, ScaledLedgeWorld& w) {
  Mat4 t = Mul(p.boneInv, ScaledLedgeTargetBasis(p, w));
  t.r[3] = {float((sf(t.r[3].x) + p.boneOff.x) + p.grab.x), float((sf(t.r[3].y) + p.boneOff.y) + p.grab.y),
            float((sf(t.r[3].z) + p.boneOff.z) + p.grab.z), 1.0f};
  return t;
}

float HSpeed(const Vec3& step, float dt) { return float(LenXZ_MaxZX(step.x, step.z) / dt); }

}  // namespace

Mat4 ScaledLedgeTargetBasis(ScaledLedgeProc& p, ScaledLedgeWorld& w) {
  const Vec3 up{0.0f, 1.0f, 0.0f};
  Vec3 point = p.ledge->point, dir = p.ledge->dir;
  const Mat4 m = BasisFromDirPos(point, dir, up);
  if (p.pathAdjust && w.PathAdjust(point, dir)) return BasisFromDirPos(point, dir, up);
  if (p.localTarget) {
    const sf a = p.localPos.x, b = p.localPos.y, c = p.localPos.z;
    const Vec3 pos{float(((a * m.r[0].x + b * m.r[1].x) + c * m.r[2].x) + point.x),
                   float(((a * m.r[0].y + b * m.r[1].y) + c * m.r[2].y) + point.y),
                   float(((a * m.r[0].z + b * m.r[1].z) + c * m.r[2].z) + point.z)};
    const sf d = p.localDir.x, e = p.localDir.y, f = p.localDir.z;
    const Vec3 to{float((d * m.r[0].x + e * m.r[1].x) + f * m.r[2].x),
                  float((d * m.r[0].y + e * m.r[1].y) + f * m.r[2].y),
                  float((d * m.r[0].z + e * m.r[1].z) + f * m.r[2].z)};
    return BasisFromDirPos(pos, to, up);
  }
  if (!Nonzero(p.awayDir.x) && !Nonzero(p.awayDir.y) && !Nonzero(p.awayDir.z)) {
    const Mat4 a = w.ActorMatrix();
    const sf dx = sf(point.x) - a.r[3].x, dz = sf(point.z) - a.r[3].z;
    const sf adx = fabs_bits(dx);
    const sf mz = fmax_sse(fabs_bits(dz), sf(0.0f));
    const sf s = fmax_sse(mz, adx);
    const sf sx = dx / s, sz = dz / s;
    const sf q = sqrt_ss(sz * sz + sx * sx);
    const sf len = sf(0.0f).v < s.v ? s * q : sf(0.0f);
    if (!(len.v >= F(0x3d4ccccd))) {
      p.awayDir = Xyz(a.r[2]);
    } else {
      sf x = dx, z = dz;
      if (fmax_sse(mz, adx).v > 0.0f) {
        const sf k = sf(1.0f) / q;
        x = sx * k, z = sz * k;
      }
      p.awayDir = {float(x), 0.0f, float(z)};
    }
  }
  return BasisFromDirPos(point, p.awayDir, up);
}

Mat4 ScaledLedgeTargetWorld(ScaledLedgeProc& p, ScaledLedgeWorld& w) {
  Mat4 t = Mul(p.boneInv, ScaledLedgeTargetBasis(p, w));
  t.r[3] = {float((sf(t.r[3].x) + p.boneOff.x) + p.grab.x), float((sf(p.boneOff.y) + t.r[3].y) + p.grab.y),
            float((sf(p.boneOff.z) + t.r[3].z) + p.grab.z), 1.0f};
  return t;
}

void ScaledLedgeClipSetup(ScaledLedgeProc& p, ScaledLedgeWorld& w) {
  if (!w.Clip(p.anim)) return;
  const float big = F(0x7149f2ca);
  p.fxStart = -1.0f;
  float time;
  uint32_t fxType;
  uint64_t fxId;
  if (w.Reswing(&time, &fxType, &fxId)) p.fxStart = time, p.fxType = fxType, p.fxId = fxId;
  const float stop = w.Config(0x430d2232);
  p.fxStart = p.fxStart < 0.0f ? big : p.fxStart;
  p.fxStop = stop < 0.0f ? big : stop;
  p.clipLen = w.ClipLength();
  p.tMid = w.Config(0x4ca735f3);
  p.yAcc = 0.0f;
  p.tGrab = w.Config(0x3425fd39);
  p.tSample = w.Config(0x2bb08463);
  const float end = w.Config(0xafea2dde);
  p.tEnd = end;
  float s = end;
  if (!(end >= 0.0f)) {
    s = p.tSample;
    if (!(s >= 0.0f)) s = w.ClipLength();
  }
  p.tEnd = fmax_sse(p.tSample, s);
  p.bone = Identity();
  p.boneInv = Identity();
  if (!(F(0x38d1b717) >= p.tSample)) {
    if (p.sampleStart) {
      p.bone = w.SampleBone(0.0f);
      p.boneInv = Inverse(p.bone);
      const Mat4 t = ScaledLedgeTargetWorld(p, w);
      const Vec3 a = w.ActorPosition();
      p.boneOff = {0.0f, float(sf(a.y) - t.r[3].y), 0.0f};
    }
    p.bone = w.SampleBone(p.tSample);
    p.boneInv = Inverse(p.bone);
  } else {
    p.tSample = -1.0f;
  }
  p.rootLen = Len(w.RootMotion());
  w.ClipDone();
  p.rate = 1.0f;  // global 0x99e7f98
  if (!p.scaleRate) return;
  // vf+0xc8 0x121c2a0: rate factor limits 0.6 and 1, weight 0.5.
  const sf lo = F(0x3f19999a), hi = 1.0f, k = 0.5f;
  const Mat4 t = ScaledLedgeTargetWorld(p, w);
  const Mat4 a = w.ActorMatrix();
  const float d = Dist(Xyz(t.r[3]), Xyz(a.r[3]));
  const sf ratio = d >= F(0x38d1b717) ? sf(p.rootLen) / d : sf(2.0f);
  const sf x = sf(1.0f) - (sf(1.0f) - ratio) * k;
  p.rate = float(fmin_sse(fmax_sse(x, lo), hi) * p.rateScale);
}

void ScaledLedgeOnEnter(ScaledLedgeProc& p, const ScaledLedgeData& d, ScaledLedgeWorld& w) {
  w.LedgePathOnEnter(d);
  p.ledgeTarget = d.ledgeBasis != 0;
  p.localTarget = d.ledgeBasis == 0;
  p.activate = d.activate != 0;
  p.anim = d.anim;
  p.rateScale = d.rate;
  p.scaleRate = d.scaleRate != 0;
  p.f2a0 = d.f65 != 0;
  p.f2d7 = d.f68 != 0;
  p.grabDone = d.grab == 0;
  p.f145 = d.f6a != 0;
  p.localPos = d.localPos;
  p.localDir = d.localDir;
  p.noEarly = d.f67 == 1;
  bool flag9, adjust;
  w.PathFlags(&flag9, &adjust);
  p.pathFlag9 = flag9;
  p.pathAdjust = adjust;
  ScaledLedgeClipSetup(p, w);
  if (p.activate) w.Activate();
  w.GraphReset();
  const Mat4 t = Mul(p.boneInv, ScaledLedgeTargetBasis(p, w));
  const sf tx = (sf(t.r[3].x) + p.boneOff.x) + p.grab.x, ty = (sf(t.r[3].y) + p.boneOff.y) + p.grab.y,
           tz = (sf(t.r[3].z) + p.boneOff.z) + p.grab.z;
  const Mat4 m = w.ActorMatrix();
  const Mat3 inv = Inverse(Mat3{{Xyz(m.r[0]), Xyz(m.r[1]), Xyz(m.r[2])}});
  const Vec3 a = w.ActorPosition();
  const sf dx = tx - a.x, dy = ty - a.y, dz = tz - a.z;
  const sf lx = (dy * inv.r[1].x + dx * inv.r[0].x) + dz * inv.r[2].x;
  const sf lz = (dy * inv.r[1].z + dx * inv.r[0].z) + dz * inv.r[2].z;
  const sf yaw = Atan2(float(lx), float(lz));
  w.GraphVar(0xb9381d66, Sat(float((yaw - F(0xc0490fdb)) * F(0x3e22f983))));
  // vf+0xc0 0x121c280 does nothing; vf+0xb8 0x121c270 returns true.
  w.StartClip(p.anim, p.rate);
  if (p.pathAdjust) p.warp.KeepSign = 0;
  w.Enter();
  p.f2a1 = 0;
  w.Callbacks();
}

void ScaledLedgeGrab(ScaledLedgeProc& p, ScaledLedgeFrameWorld& w) {
  if (p.grabDone) return;
  const Mat4 b = ScaledLedgeTargetBasis(p, w);
  if (w.SweepReady()) {
    const bool down = w.SweepHit(p.sweep[0]);
    const bool ahead = w.SweepHit(p.sweep[1]);
    if (!down && ahead) {
      const Vec3 h = w.SweepHitPosition(p.sweep[1]);
      const sf gx = sf(h.x) - b.r[3].x, gy = sf(h.y) - b.r[3].y, gz = sf(h.z) - b.r[3].z;
      const sf fx = b.r[2].x, fy = b.r[2].y, fz = b.r[2].z;
      const sf q = (fx * fx + fy * fy) + fz * fz;
      const sf dot = (fy * gy + fx * gx) + gz * fz;
      const sf s = F(0x26901d7d) < fabs_bits(q).v ? dot / q : sf(0.0f);
      const Vec3 g{float(fx * s), float(fy * s), float(fz * s)};
      const sf ahead2 = (fx * g.x + sf(g.y) * fy) + sf(g.z) * fz;
      p.grab = ahead2.v > 0.0f ? Vec3{0.0f, 0.0f, 0.0f} : g;
    }
    p.grabDone = 1;
    return;
  }
  const sf radius = p.f145 ? 0.5f : F(0x3d4ccccd), back = p.f145 ? 0.75f : 0.5f, half = 0.5f, lead = F(0x3dcccccd);
  const Vec4 &up = b.r[1], &fwd = b.r[2], &pos = b.r[3];
  const sf bx = sf(pos.x) - back * fwd.x, by = sf(pos.y) - back * fwd.y, bz = sf(pos.z) - back * fwd.z;
  const Vec3 above{float(half * up.x + bx), float(by + half * up.y), float(bz + half * up.z)};
  const sf rx = radius * up.x, ry = radius * up.y, rz = radius * up.z;
  const Vec3 below{float(bx - rx), float(by - ry), float(bz - rz)};
  const Vec3 front{float((lead * fwd.x + pos.x) - rx), float((sf(pos.y) + lead * fwd.y) - ry),
                   float((sf(pos.z) + lead * fwd.z) - rz)};
  p.sweep[0] = w.Sweep(float(radius), above, below);
  p.sweep[1] = w.Sweep(float(radius), below, front);
}

void ScaledLedgeEarly(ScaledLedgeProc& p, float dt, ScaledLedgeFrameWorld& w) {
  const Mat4 m = w.MoverMatrix();
  const Mat4 t = Target(p, w);
  const sf vx = m.r[3].x, vy = sf(m.r[3].y) - p.yAcc, vz = m.r[3].z;
  const sf dx = sf(t.r[3].x) - vx, dy = sf(t.r[3].y) - vy, dz = sf(t.r[3].z) - vz;
  const sf adx = fabs_bits(dx), adz = fabs_bits(dz);
  const sf mm = fmax_sse(fmax_sse(fabs_bits(dy), adz), adx);
  const sf s = sf(1.0f) / mm;
  const sf sx = s * dx, sy = s * dy, sz = s * dz;
  const Vec3 rv = w.RootStep();
  const sf len = LenXZ_MaxXZ(rv.x, rv.z);
  const sf q = (dx * dx + dy * dy) + dz * dz;
  const sf acc = sf(rv.y) + p.yAcc;
  const sf f = len / sqrt_ss(q);
  const bool tiny = q.v < F(0x26901d7d);
  const sf ox = tiny ? len : f * dx, oy = tiny ? sf(0.0f) : dy * f, oz = tiny ? sf(0.0f) : dz * f;
  const Vec3 step{float((ox + vx) - m.r[3].x), float(((oy + vy) + acc) - m.r[3].y), float((oz + vz) - m.r[3].z)};
  p.yAcc = float(acc);
  const sf dist = sf(0.0f).v < mm.v ? sqrt_ss((sx * sx + sy * sy) + sz * sz) * mm : sf(0.0f);
  Vec3 face;
  if (!(dist.v >= 0.5f)) {
    face = Xyz(m.r[2]);
  } else {
    const XZ n = NormXZ_MaxZ0X(dx, dz);
    face = {float(n.x), 0.0f, float(n.z)};
  }
  w.Move(step, face);
  p.hspeed = HSpeed(step, dt);
}

void ScaledLedgeHold(ScaledLedgeProc& p, float dt, ScaledLedgeFrameWorld& w) {
  const Mat4 m = w.MoverMatrix();
  const Mat4 t = Target(p, w);
  p.warp.Frame = BasisFromDirPos(Xyz(m.r[3]), Xyz(t.r[2]), Xyz(m.r[1]));
  p.warp.HasFrame = 1;
  Vec3 pos{0.0f, 0.0f, 0.0f}, dir = Xyz(t.r[2]);
  w.WarpUpdate(p.warp, &pos, &dir, Xyz(t.r[3]), Xyz(t.r[2]), p.tEnd, dt);
  const Vec3 step{float(sf(pos.x) - m.r[3].x), float(sf(pos.y) - m.r[3].y), float(sf(pos.z) - m.r[3].z)};
  w.Move(step, dir);
  p.hspeed = HSpeed(step, dt);
}

void ScaledLedgeMid(ScaledLedgeProc& p, float dt, ScaledLedgeFrameWorld& w) {
  const Mat4 m = w.MoverMatrix();
  const Mat4 t = Target(p, w);
  const sf tx = t.r[3].x, ty = t.r[3].y, tz = t.r[3].z;
  const sf vx = m.r[3].x, vy = sf(m.r[3].y) - p.yAcc, vz = m.r[3].z;
  const sf dy = ty - vy, dx = tx - vx, dz = tz - vz;
  const Vec3 rv = w.RootStep();
  const Vec3 rem = w.RootRemaining();
  const sf nx = vx - tx, ny = vy - ty, nz = vz - tz;
  const sf mm = fmax_sse(fmax_sse(fabs_bits(nz), fabs_bits(ny)), fabs_bits(nx));
  const sf s = sf(1.0f) / mm;
  const sf ax = nx * s, ay = ny * s, az = nz * s;
  const sf dist = sf(0.0f).v < mm.v ? sqrt_ss((ay * ay + ax * ax) + az * az) * mm : sf(0.0f);
  const sf remLen = LenXZ_MaxXZ(rem.x, rem.z);
  const sf f = remLen.v >= F(0x3a83126f) ? LenXZ_MaxXZ(rv.x, rv.z) / remLen : sf(1.0f);
  const sf py = f * dy + vy, px = dx * f + vx, pz = dz * f + vz;
  sf acc;
  if (!(w.LayerTime() >= p.tMid)) {
    acc = sf(rv.y) + p.yAcc;
  } else {
    const sf down = fabs_bits(fmin_sse(sf(rem.y), sf(0.0f)));
    const sf g = down.v >= F(0x3a83126f) ? fabs_bits(fmin_sse(sf(rv.y), sf(0.0f))) / down : sf(1.0f);
    const sf y = p.yAcc;
    acc = fmax_sse(y - g * y, sf(0.0f));
  }
  const Vec3 step{float(px - m.r[3].x), float((py + acc) - m.r[3].y), float(pz - m.r[3].z)};
  p.yAcc = float(acc);
  Vec3 face;
  if (!(dist.v >= 0.5f)) {
    face = Xyz(m.r[2]);
  } else {
    const sf mz = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    face = {float(dx), 0.0f, float(dz)};
    if (mz.v > 0.0f) {
      const sf k = sf(1.0f) / mz;
      const sf b = dz * k, a = dx * k;
      const sf j = sf(1.0f) / sqrt_ss(b * b + a * a);
      face = {float(j * a), 0.0f, float(j * b)};
    }
  }
  w.Move(step, face);
  p.hspeed = HSpeed(step, dt);
}

void ScaledLedgeLate(ScaledLedgeProc& p, float dt, ScaledLedgeFrameWorld& w) {
  const float now = w.LayerTime();
  const launch::RootDelta r = w.Root(p.tEnd, now);
  const sf tail = sf(now) - p.tEnd;
  const Mat4 t = Target(p, w);
  const sf rx = r.t.x, ry = r.t.y, rz = r.t.z;
  sf vx = (ry * t.r[1].x + rx * t.r[0].x) + rz * t.r[2].x;
  const sf vy = (ry * t.r[1].y + rx * t.r[0].y) + rz * t.r[2].y;
  sf vz = (ry * t.r[1].z + rx * t.r[0].z) + rz * t.r[2].z;
  if (p.f2d7 && p.hspeed > 0.0f) {
    const sf len = sf(p.hspeed) * tail;
    const sf q = vz * vz + vx * vx;
    const bool tiny = q.v < F(0x26901d7d);
    const sf f = len / sqrt_ss(q);
    const sf nx = tiny ? len : f * vx, nz = tiny ? sf(0.0f) : f * vz;
    vx = nx, vz = nz;
  }
  const Vec3 dir = Rotate(Xyz(t.r[2]), r.q);
  const Vec3 a = w.ActorPosition();
  Vec3 step{float((sf(t.r[3].x) + vx) - a.x), float((sf(t.r[3].y) + vy) - a.y), float((sf(t.r[3].z) + vz) - a.z)};
  if (w.LayerDone()) {
    float phase, prev, duration;
    w.ClipPhase(&phase, &prev, &duration);
    const sf d = (sf(phase) - prev) * duration;
    if (d.v > 0.0f) {
      const sf k = sf(dt) / d;
      step.x = float(k * step.x), step.z = float(k * step.z);
    }
  }
  if (p.f2a1) step.y = 0.0f;
  w.Move(step, dir);
}

void ScaledLedgeTail(ScaledLedgeProc& p, ScaledLedgeFrameWorld& w) {
  const float time = w.TimeInPhase();
  if (time > p.fxStart) {
    if (p.fx[0] == 0) {
      const uint32_t type = p.fxType;
      int slot = 0;
      if (((type - 1) & ~2u) == 0 || type == 0) w.FxSpawn(&p.fx[0], true, p.fxId), slot = 1;
      if (type - 2 <= 1) w.FxSpawn(&p.fx[slot], false, p.fxId);
    }
    if (p.fx[0]) w.FxMove(p.fx[0], p.ledge->point);
    if (p.fx[1]) w.FxMove(p.fx[1], p.ledge->point);
  }
  if (time > p.fxStop) {
    if (p.fx[0] == 0) {
      w.FxClear(&p.fx[0]);
    } else {
      w.FxStop(&p.fx[0]);
      w.FxStop(&p.fx[1]);
    }
    p.fxStart = p.fxStop = F(0x7149f2ca);
  }
}

void ScaledLedgeUpdate(ScaledLedgeProc& p, float dt, ScaledLedgeFrameWorld& w) {
  const uint8_t flags = p.base[0x25];
  if ((flags & 2) || !(flags & 1)) return;
  float scale;
  std::memcpy(&scale, p.base + 0x18, 4);
  const float d = float(sf(dt) * scale);
  w.Advance(d);
  ScaledLedgeGrab(p, w);
  const float t = w.TimeInPhase();
  if (t > p.tEnd)
    ScaledLedgeLate(p, d, w);
  else if (!(t >= p.tGrab) && !p.noEarly)
    ScaledLedgeEarly(p, d, w);
  else if (t >= p.tGrab && !(0.0f >= p.tMid))
    ScaledLedgeMid(p, d, w);
  else
    ScaledLedgeHold(p, d, w);
  ScaledLedgeTail(p, w);
  w.LedgeTick(p.ledge->point);
}

void ScaledLedgeOnExit(ScaledLedgeProc& p, ScaledLedgeFrameWorld& w) {
  w.LedgePathOnExit();
  w.MoverExit();
  if (p.fx[0] && w.HasFx()) {
    w.FxStop(&p.fx[0]);
    w.FxStop(&p.fx[1]);
  }
  if (p.activate) w.Deactivate();
  w.ExitEvents();
}

}  // namespace msm2::state

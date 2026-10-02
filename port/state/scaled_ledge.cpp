// HeroStateScaledAnimToLedge processor: OnEnter 0x121bc90, clip setup 0x121c520, target basis 0x121cd20, world
// target 0x121cc80, batch 0x121c300 with the grab sweeps and the four motion phases, tail and OnExit 0x121c130
// (docs/re/swing-state-machine.md, "ScaledAnimToLedge").
#include "msm2/state_scaled_ledge.h"

#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/zip_ledge_crest.h"
#include "msm2/zip_perch.h"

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
  Vec3 point = p.ledge->point, dir = p.ledge->normal;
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

void ScaledLedgeClipSetup(ScaledLedgeProc& p, const ScaledLedgeClass& c, ScaledLedgeWorld& w) {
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
  const sf lo = c.rateLo, hi = c.rateHi, k = c.rateWeight;
  const Mat4 t = ScaledLedgeTargetWorld(p, w);
  const Mat4 a = w.ActorMatrix();
  const float d = Dist(Xyz(t.r[3]), Xyz(a.r[3]));
  const sf ratio = d >= F(0x38d1b717) ? sf(p.rootLen) / d : sf(2.0f);
  const sf x = sf(1.0f) - (sf(1.0f) - ratio) * k;
  p.rate = float(fmin_sse(fmax_sse(x, lo), hi) * p.rateScale);
}

void ScaledLedgeOnEnter(ScaledLedgeProc& p, const ScaledLedgeClass& c, const ScaledLedgeData& d,
                        ScaledLedgeWorld& w) {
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
  ScaledLedgeClipSetup(p, c, w);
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
  if (c.startClip) {
    w.StartClip(p.anim, p.rate);
    if (p.pathAdjust) p.warp.KeepSign = 0;
  }
  w.Enter();
  p.f2a1 = 0;
  w.Callbacks();
}

void ScaledLedgeGrab(ScaledLedgeProc& p, ScaledLedgeFrameWorld& w) {
  if (p.grabDone) return;
  const Mat4 b = ScaledLedgeTargetBasis(p, w);
  if (w.SweepReady()) {
    const uint64_t down = w.SweepResult(&p.sweep[0]);
    const uint64_t ahead = w.SweepResult(&p.sweep[1]);
    if (!down && ahead) {
      const Vec3 h = w.SweepHitPosition(ahead);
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
  const sf drop = p.f145 ? 0.5f : F(0x3d4ccccd), back = p.f145 ? 0.75f : 0.5f, half = 0.5f, lead = F(0x3dcccccd);
  const Vec4 &up = b.r[1], &fwd = b.r[2], &pos = b.r[3];
  const sf bx = sf(pos.x) - back * fwd.x, by = sf(pos.y) - back * fwd.y, bz = sf(pos.z) - back * fwd.z;
  const Vec3 above{float(half * up.x + bx), float(by + half * up.y), float(bz + half * up.z)};
  const sf rx = drop * up.x, ry = drop * up.y, rz = drop * up.z;
  const Vec3 below{float(bx - rx), float(by - ry), float(bz - rz)};
  const Vec3 front{float((lead * fwd.x + pos.x) - rx), float((sf(pos.y) + lead * fwd.y) - ry),
                   float((sf(pos.z) + lead * fwd.z) - rz)};
  // +0x145 only moves the probes; both sweeps pass radius 0.05 (0x121d71a).
  p.sweep[0] = w.Sweep(F(0x3d4ccccd), above, below);
  p.sweep[1] = w.Sweep(F(0x3d4ccccd), below, front);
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
  ScaledLedgeStep(p, float(sf(dt) * scale), w);
}

void ScaledLedgeStep(ScaledLedgeProc& p, float d, ScaledLedgeFrameWorld& w) {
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

void ScaledLedgeDriverOnEnter(ScaledLedgeDriver& d, const ScaledLedgeData& r, ScaledLedgeDriverWorld& w) {
  w.BaseOnEnter(r);
  d.entity = w.EntityId(r.handle);
  d.t = r.t;
  d.beam = r.ledgeBasis != 0;
  d.f186 = r.f61 != 0;
  d.f187 = r.f62 != 0;
  d.f188 = r.f65 != 0;
  d.exitAnim = r.hash2;
  d.anim = r.anim;
  d.camMotion = r.f66 != 0;
  d.f18d = 0;
  d.exitTime = -1.0f;
  d.f18c = r.f68 != 0;
  d.pathFlag9 = w.PathComponent() && w.PathFlag(9);
  d.camCurve = 0;
  w.CameraEnter(d.camMotion, &d.camStart);
  d.landSweep[0] = d.landSweep[1] = 0xffff;
  d.vault = {0.0f, 0.0f, 0.0f};
  d.camBlendDone = 0;
  d.landDist = 0.0f;
  if (d.beam && w.PathComponent() && w.PathFlag78()) d.camBlendDone = 1;
  if (d.camMotion) w.CameraMotionCallback();
}

void ScaledLedgeJumpOnEnter(ScaledLedgeDriver& d, const ScaledLedgeJumpData& r, ScaledLedgeDriverWorld& w) {
  ScaledLedgeDriverOnEnter(d, r.d, w);
  d.jumpAnim = r.jumpAnim;
}

void ScaledLedgeLandRead(ScaledLedgeDriver& d, ScaledLedgeDriverWorld& w) {
  if (!w.LandSweepReady()) return;
  const Mat4 b = ScaledLedgeTargetBasis(w.Processor(), w.ProcessorWorld());
  d.vault = Xyz(b.r[3]);
  d.landDist = 10.0f;
  const Vec3& P = d.ledge->point;
  if (const uint64_t r = w.LandResult(&d.landSweep[0])) {
    const Vec3 h = w.LandHitPosition(r);
    const Vec3& N = d.ledge->normal;
    const sf dz = sf(h.z) - P.z, dx = sf(h.x) - P.x, nx = -sf(N.x);
    const sf s = nx * dz + dx * N.z;
    d.vault = {float((dx - s * N.z) + P.x), float((sf(h.y) - P.y) + P.y), float((dz - s * nx) + P.z)};
  }
  if (const uint64_t r = w.LandResult(&d.landSweep[1])) {
    const Vec3 h = w.LandHitPosition(r);
    const sf ex = sf(h.x) - P.x, ez = sf(h.z) - P.z;
    const sf m = fmax_sse(fabs_bits(ez), fabs_bits(ex));
    const sf k = sf(1.0f) / m;
    const sf a = k * ez, c = k * ex;
    const sf len = sqrt_ss(a * a + c * c) * m;
    d.landDist = float(sf(0.0f).v < m.v ? len : sf(0.0f));
  }
}

void ScaledLedgeLandProbe(ScaledLedgeDriver& d, ScaledLedgeDriverWorld& w) {
  ScaledLedgeProc& p = w.Processor();
  const Mat4 b = ScaledLedgeTargetBasis(p, w.ProcessorWorld());
  const Vec3& P = d.ledge->point;
  const sf ahead = p.f2a1 == 0 ? F(0x3f266666) : F(0x3dcccccd);
  const float radius = F(0x3dcccccd);
  Vec3 root;
  sf px = P.x, py = P.y, pz = P.z;
  if (w.ClipRoot(d.anim, p.tEnd, &root)) {
    const sf x = root.x, y = root.y, z = root.z;
    pz = ((x * b.r[0].z + y * b.r[1].z) + z * b.r[2].z) + P.z;
    py = ((x * b.r[0].y + y * b.r[1].y) + z * b.r[2].y) + P.y;
    px = ((x * b.r[0].x + y * b.r[1].x) + z * b.r[2].x) + P.x;
  }
  const Vec4& f = b.r[2];
  const sf ez = pz + ahead * f.z, ey = py + ahead * f.y, ex = ahead * f.x + px;
  d.landSweep[0] = w.LandSweep(radius, {float(ex), float(ey + 0.5f), float(ez)},
                               {float(ex), float(ey - 4.0f), float(ez)});
  const sf y1 = py + 1.0f;
  d.landSweep[1] = w.LandSweep(radius, {float(px), float(y1), float(pz)},
                               {float(sf(10.0f) * f.x + px), float(sf(10.0f) * f.y + y1), float(sf(10.0f) * f.z + pz)});
}

void ScaledLedgeCameraBlend(ScaledLedgeDriver& d, ScaledLedgeDriverWorld& w) {
  if (d.camBlendDone) return;
  const sf duration = w.LayerDuration();
  const sf now = w.LayerTime();
  const sf end = fmin_sse(sf(d.exitTime), duration);
  if (!(now.v >= fmax_sse(end - 0.5f, sf(F(0x3d4ccccd))).v)) return;
  const sf left = fmax_sse(end - now, sf(0.0f));
  d.camBlendDone = 1;
  const sf rate = left.v >= F(0x3a83126f) ? sf(0.5f) / left : sf(1.0f);
  w.CameraBlend(float(fmin_sse(fmax_sse(rate, sf(F(0x3e4ccccd))), sf(1.0f))));
}

void ScaledLedgeCameraMotion(ScaledLedgeDriver& d, ScaledLedgeDriverWorld& w) {
  ScaledLedgeProc& p = w.Processor();
  const Mat4 tw = ScaledLedgeTargetWorld(p, w.ProcessorWorld());
  const Vec3 s = d.camStart;
  Vec3 target = Xyz(tw.r[3]);
  if (!d.f18d) target.y = fmax_sse(target.y, s.y);
  const float radius = w.MoverRadius();
  const bool live = (d.camCurve >> 24) && w.CameraCurveLive(d.camCurve);
  if (!live && d.f188) {
    const LedgeRef& l = *d.ledge;
    const sf k = sf(radius) + 0.25f;
    const sf x = sf(l.normal.x) * k + l.point.x, z = sf(l.normal.z) * k + l.point.z;
    const sf y = fmin_sse(fmax_sse(k * l.normal.y + l.point.y, sf(s.y)), sf(target.y));
    const sf dx = x - s.x, dz = z - s.z;
    // comiss / ja: NaN distances take the three-point curve.
    const bool apart = fabs_bits(dx).v > F(0x3a83126f) || fabs_bits(dz).v > F(0x3a83126f);
    if (apart && (dz * l.normal.z + dx * l.normal.x).v > 0.0f) {
      const Vec3 pts[4] = {s, {float(x), s.y, float(z)}, {float(x), float(y), float(z)}, target};
      d.camCurve = w.CameraCurveNew(pts, 4);
    } else {
      const Vec3 pts[3] = {s, {float(x), float(y), float(z)}, target};
      d.camCurve = w.CameraCurveNew(pts, 3);
    }
  }
  float phase;
  if (!w.ClipPhase(d.anim, &phase)) return;
  const ledge::CurveXform* curve = w.CameraCurve(d.camCurve);
  // vf21 0x121edb0 is true for both drivers: t is the clip phase, at most 1 (NaN reads as 1).
  const sf t = fmin_sse(sf(phase), sf(1.0f));
  Vec3 pos;
  if (t.v == 1.0f && d.f18c) {
    pos = w.ActorPosition();
  } else if (curve) {
    const ledge::Curve& c = curve->curve;
    const sf length = c.samples ? c.samples[c.nsamples - 1] : 0.0f;  // 0x310ec80
    const Vec3 q = ledge::Eval(c, zip::CurveAdvance(c, 0.0f, float(length * t), false, nullptr));
    const Mat4& m = curve->m;
    const sf qx = q.x, qy = q.y, qz = q.z;
    pos = {float((qy * m.r[1].x + qx * m.r[0].x) + (qz * m.r[2].x + m.r[3].x)),
           float((qy * m.r[1].y + qx * m.r[0].y) + (qz * m.r[2].y + m.r[3].y)),
           float((qy * m.r[1].z + qx * m.r[0].z) + (qz * m.r[2].z + m.r[3].z))};
  } else {
    pos = {float((sf(target.x) - s.x) * t + s.x), float((sf(target.y) - s.y) * t + s.y),
           float((sf(target.z) - s.z) * t + s.z)};
  }
  pos.y = float(sf(p.yAcc) + pos.y);
  w.CameraMove(pos);
}

void ScaledLedgeDriverUpdateA(ScaledLedgeDriver& d, float dt, ScaledLedgeDriverWorld& w) {
  const uint8_t flags = d.base[0x25];
  if ((flags & 2) || !(flags & 1)) return;
  float scale;
  std::memcpy(&scale, d.base + 0x18, 4);
  w.BaseUpdateA(float(sf(dt) * scale));
  if (0.0f > d.exitTime) {
    const float t = w.ExitEventTime();
    d.exitTime = t < 0.0f ? F(0x7149f2ca) : t;
  }
  if (d.beam) {
    ScaledLedgeCameraBlend(d, w);
  } else {
    ScaledLedgeLandRead(d, w);
    ScaledLedgeLandProbe(d, w);
  }
}

void ScaledLedgeDriverUpdateB(ScaledLedgeDriver& d, float dt, ScaledLedgeDriverWorld& w) {
  const uint8_t flags = d.base[0x25];
  if ((flags & 2) || !(flags & 1)) return;
  float scale;
  std::memcpy(&scale, d.base + 0x18, 4);
  w.BaseUpdateB(float(sf(dt) * scale));
}

void ScaledLedgeDriverOnExit(ScaledLedgeDriver& d, ScaledLedgeDriverWorld& w) {
  w.BaseOnExit();
  w.CameraExit();
  if (d.camCurve >> 24) w.ReleaseCameraCurve(d.camCurve);
}

bool ScaledLedgeCheckTransitions(ScaledLedgeDriver& d, uint32_t overLedgeType, ScaledLedgeDriverWorld& w) {
  const float now = w.LayerTime();
  if (!w.LayerDone() && !(now >= d.exitTime)) return false;
  if (d.beam) {
    if (!w.PathComponent()) return w.Fall();
    const float e = d.exitTime;
    const bool timed = !(e == F(0x7149f2ca)) && e == e;
    return w.RequestBeamIdle(timed ? 0 : d.exitAnim ? d.exitAnim : 0xfbb8c77e, timed);
  }
  if (d.pathFlag9) return w.WallRun() || w.Fall();

  const bool sprint = w.SprintHeld();
  const float ay = w.ActorPosition().y;
  bool always;
  if (w.PathComponent() && !d.f186) {
    const bool f5 = w.PathFlag(5), f4 = w.PathFlag(4), indoor = w.Indoor();
    always = d.f187 || (f5 && (!f4 || !indoor));
  } else {
    always = !d.f186;
  }
  const sf ly = d.ledge->point.y;
  const sf dyA = ly - ay, dyS = ly - d.vault.y;
  const float lo = F(0x3e4ccccd);
  const bool low = !(dyA.v >= lo);
  bool over, toLedge = false;
  if (always) {
    over = true;
  } else if (!(dyS.v > 1.5f)) {
    over = false;
  } else if (!(dyA.v > lo)) {
    over = low;
  } else {
    over = false;
    toLedge = true;
  }

  if (over) {
    if (low && sprint && w.SprintMount()) return true;
    if (dyS.v > 1.5f && !(dyA.v >= lo) && w.JumpDown(Xyz(w.ActorMatrix().r[2]))) return true;
    const LedgeRef& L = *d.ledge;
    const sf height = sf(L.point.y) - w.ActorPosition().y;
    SwingJumpData sj = w.LedgeJump(float(fmax_sse(height, sf(0.0f))));
    if (d.exitAnim) sj.anim = d.exitAnim;
    const float boost = sprint && !(8.0f >= d.landDist) ? 8.0f : 0.0f;
    OverLedgeData j = NewOverLedgeData(overLedgeType);
    j.dir = abilities::JumpDataDirection({-L.normal.x, -L.normal.y, -L.normal.z}, {0.0f, 1.0f, 0.0f});
    j.hspeed = boost;
    j.type = 7;
    j.vy = sj.f14;
    j.jumpGravity = sj.jumpGravity;
    j.gravity = sj.gravity;
    j.anim = sj.anim;
    j.flag = L.flag != 0;
    std::memcpy(j.handle, L.handle, 8);
    j.t = L.t;
    const std::array<uint8_t, 8> h = w.PathEntityHandle();
    std::memcpy(j.handle24, h.data(), 8);
    j.flag96 = L.flag != 0;
    j.t68 = L.t;
    if (!w.RequestOverLedge(j)) return w.Fall();
    const sf T = fabs_bits(sf(sj.f14) / sj.gravity);
    const float rel = float(T * 0.75f);
    w.ReleaseBlend(rel, float(T * F(0x3f8ccccd)));
    const float jb = float(T * F(0x3f28f5c3));
    w.JumpBlend(jb, jb);
    w.SetF3d0(float(T * F(0x3e99999a)));
    w.SetF3d8(rel);
    w.TmA88();
    return true;
  }
  if (toLedge) return w.RequestScaledLedge(0xaa2ce4b5, Xyz(w.ActorMatrix().r[2])) || w.Fall();
  return w.RequestLedgeVault(d.vault);
}

bool ScaledLedgeJumpOverLedge(ScaledLedgeDriver& d, uint32_t overLedgeType, ScaledLedgeDriverWorld& w) {
  ScaledLedgeProc& p = w.Processor();
  const Mat4 b = ScaledLedgeTargetBasis(p, w.ProcessorWorld());
  const Mat4 a = w.ActorMatrix();
  const std::array<uint8_t, 8> h9c = w.EntityPathHandle();
  float g, v;
  zip::JumpArcSolve(F(0x3ea8f5c3), 1.5f, float(sf(b.r[3].y) - a.r[3].y), g, v);
  OverLedgeData j = NewOverLedgeData(overLedgeType);
  j.dir = abilities::JumpDataDirection(Xyz(b.r[2]), {0.0f, 1.0f, 0.0f});
  j.hspeed = 5.0f;
  j.type = 7;
  j.vy = v;
  j.anim = d.jumpAnim;
  j.gravity = g;
  std::memcpy(j.handle, h9c.data(), 8);
  j.jumpGravity = 22.0f;
  const uint8_t flag = p.ledge->flag != 0;
  j.flag = flag;
  j.t = d.t;
  const std::array<uint8_t, 8> h24 = w.EntityHandle();
  std::memcpy(j.handle24, h24.data(), 8);
  j.f78 = 0.25f;
  j.height = F(0x3e4ccccd);
  j.t68 = d.t;
  j.flag96 = flag;
  j.launch = 1;
  return w.RequestOverLedge(j);
}

bool ScaledLedgeJumpCheckTransitions(ScaledLedgeDriver& d, uint32_t overLedgeType, ScaledLedgeDriverWorld& w) {
  return w.AnimNearEnd(F(0x3c23d70a)) && ScaledLedgeJumpOverLedge(d, overLedgeType, w);
}

}  // namespace msm2::state

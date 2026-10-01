// HeroStateScaledAnimToLedge processor entry: OnEnter 0x121bc90, clip setup 0x121c520, target basis 0x121cd20 and
// world target 0x121cc80 (docs/re/swing-state-machine.md, "ScaledAnimToLedge").
#include "msm2/state_scaled_ledge.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// vucomiss 0, x; jne: an unordered compare counts as equal.
bool Nonzero(float x) { return x < 0.0f || x > 0.0f; }

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

Mat4 Identity() { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}; }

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
  if (p.pathAdjust) p.f29a = 0;
  w.Enter();
  p.f2a1 = 0;
  w.Callbacks();
}

}  // namespace msm2::state

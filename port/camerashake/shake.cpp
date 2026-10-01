#include <cstring>

#include "msm2/camera_shake.h"

namespace msm2::camerashake {

namespace {

constexpr sf kTwoPi = 6.2831855f;
constexpr sf kDegToRad = 0.017453292f;

void SetCurve(Curve& c, float magnitude, float frequency, float offset) {
  c.Magnitude = magnitude, c.Frequency = frequency, c.Offset = offset;
}

// 0x304fca0
void CopyCurves(CurveData& dst, const CurveData& src) {
  for (Curve CurveData::*c : {&CurveData::One, &CurveData::Two, &CurveData::Three})
    SetCurve(dst.*c, (src.*c).Magnitude, (src.*c).Frequency, (src.*c).Offset);
}

// Magnitude * sinf((t + Offset) * Frequency * 2pi), or (Offset + t) where the original adds in that order.
sf Wave(const Curve& c, sf t, bool offsetFirst) {
  const sf phase = offsetFirst ? sf(c.Offset) + t : t + sf(c.Offset);
  return sf(crt_sinf(float(phase * sf(c.Frequency) * kTwoPi))) * sf(c.Magnitude);
}

}  // namespace

Data Defaults() {
  Data d;
  std::memset(&d, 0, sizeof d);
  d.FadeinDuration = 0.0f, d.Duration = 1.0f, d.FadeoutDuration = 2.0f;
  d.ReferenceFOV = 0.0f, d.ReferenceScaleMax = 1.0f;
  d.UseRandomBaseOffset = true, d.OverrideViewportBlocking = false;
  d.FilterType = 0;
  for (CurveData* a : {&d.X, &d.Y, &d.Z})
    for (Curve* c : {&a->One, &a->Two, &a->Three}) SetCurve(*c, 1.0f, 1.0f, 0.0f);
  return d;
}

void Reset(Instance& s, uint32_t random) {
  for (int i = 0; i < 4; i++) s.Clock[i] = 0.0f, s.Time[i] = 0.0f;
  s.BaseOffset = float(sf(float(int32_t(random >> 8))) * sf(FloatFromBits(0x33800001)));
  s.Config = Defaults();
  s.InnerRadius = -1.0f;
  s.SourceEntity = 0, s.ViewportMask = 0;
  s.Source = {0.0f, 0.0f, 0.0f};
  s.TickFrame = 0, s.PendingDt = 0.0f;
  s.F294 = 0, s.Flags = 0;
  s.LastScale = 0.0f;
  s.ViewportMaskExtra = 0;
  s.OuterRadius = -1.0f;
  s.Amplitude = 1.0f, s.TimeRate = 1.0f;
}

void Init(Instance& s, uint32_t mask, const Data& d, const Params* p, bool restart) {
  if (mask == 0) return;
  Data& c = s.Config;
  c.FadeinDuration = d.FadeinDuration, c.Duration = d.Duration, c.FadeoutDuration = d.FadeoutDuration;
  c.ReferenceFOV = d.ReferenceFOV, c.ReferenceScaleMax = d.ReferenceScaleMax;
  c.UseRandomBaseOffset = d.UseRandomBaseOffset, c.OverrideViewportBlocking = d.OverrideViewportBlocking;
  c.FilterType = d.FilterType;
  CopyCurves(c.X, d.X), CopyCurves(c.Y, d.Y), CopyCurves(c.Z, d.Z);
  const sf fadein = d.FadeinDuration;
  s.FadeIn = float(fadein);
  if (restart)
    for (int i = 0; i < 32; i++) {
      // The loop reads 32 floats from +0x250 whatever the mask holds.
      float clock;
      std::memcpy(&clock, reinterpret_cast<const uint8_t*>(&s) + offsetof(Instance, Clock) + 4 * i, 4);
      if ((s.ViewportMask >> i & 1) && sf(0.0001f) < sf(clock)) {
        s.FadeIn = float(fmax_sse(fadein - sf(clock), sf(0.0f)));
        break;
      }
    }
  for (int i = 0; i < 4; i++) s.Clock[i] = 0.0f, s.Time[i] = 0.0f;
  s.Flags = 0;
  s.ViewportMask = mask;
  if (!p) {
    s.Amplitude = 1.0f, s.InnerRadius = -1.0f, s.OuterRadius = -1.0f;
    s.Source = {0.0f, 0.0f, 0.0f};
    s.SourceEntity = 0;
    return;
  }
  s.Amplitude = p->Scale, s.InnerRadius = p->InnerRadius, s.OuterRadius = p->OuterRadius;
  s.Source = p->Source;
  s.SourceEntity = p->SourceEntity;
  if (p->Flag) s.Flags |= 1;
}

void Stop(Instance& s, float fadeout) {
  const float clock = float(sf(s.FadeIn) + sf(1.0001f));
  for (float& c : s.Clock) c = clock;
  s.Config.FadeinDuration = s.FadeIn;
  s.Config.FadeoutDuration = fadeout;
  s.Config.Duration = 1.0f;
}

bool Tick(Instance& s, int viewport, float dt, int32_t frame) {
  const Data& c = s.Config;
  const sf duration = c.Duration;
  const bool unbounded = !(duration < sf(-1.0f) || duration > sf(-1.0f));  // vucomiss; je (equal or unordered)
  if (!unbounded && !((sf(s.FadeIn) + sf(c.FadeoutDuration)) + duration > sf(s.Clock[viewport]))) return true;
  if (sf(0.0001f) < sf(dt)) s.PendingDt = dt;
  if (s.TickFrame != frame) {
    s.Clock[viewport] = float(sf(s.PendingDt) + sf(s.Clock[viewport]));
    s.Time[viewport] = float(sf(s.TimeRate) * sf(s.PendingDt) + sf(s.Time[viewport]));
    s.TickFrame = frame;
    s.PendingDt = 0.0f;
  }
  return false;
}

void Envelope(Instance& s, uint32_t viewport, Mat4& m, float fov, const Vec3& source, const Vec3& camera) {
  if (viewport >= 4) return;
  const Data& c = s.Config;
  sf d2 = 0.0f;
  if (!(sf(0.0f) > sf(s.InnerRadius)) && !(sf(0.0f) > sf(s.OuterRadius))) {
    const sf dy = sf(source.y) - sf(camera.y), dx = sf(source.x) - sf(camera.x), dz = sf(source.z) - sf(camera.z);
    d2 = (dy * dy + dx * dx) + dz * dz;
  }
  const sf outer = s.OuterRadius;
  if (outer >= sf(0.0f) && d2 >= outer * outer) {
    if (viewport == 0) s.LastScale = 0.0f;
    return;
  }
  const sf t = s.Clock[viewport], fadein = s.FadeIn;
  const sf dist = sqrt_ss(fmax_sse(d2, sf(0.0f)));
  sf w = 1.0f;
  if (fadein <= t) {
    const sf duration = c.Duration;
    if (duration + fadein < t && duration != sf(-1.0f)) {
      if (!(sf(c.FadeoutDuration) > sf(0.0001f)))
        w = 0.0f;
      else
        w = sf(1.0f) - Sat(((t - fadein) - duration) / sf(c.FadeoutDuration));
    }
  } else {
    w = Sat(t / fadein);
  }
  const sf cosw = Cos(float(w * sf(3.1415927f)));
  sf falloff;
  if (!(dist > sf(0.0f))) {
    falloff = s.Amplitude;
  } else {
    const sf inner = s.InnerRadius, span = sf(s.OuterRadius) - inner;
    if (!(fabs_bits(span) > sf(0.0001f))) {
      sf past = 0.0f;
      if (inner <= dist) past = inner < dist ? sf(1.0f) : sf(0.5f);
      falloff = (sf(1.0f) - past) * sf(s.Amplitude);
    } else {
      falloff = (sf(1.0f) - Sat((dist - inner) / span)) * sf(s.Amplitude);
    }
  }
  sf a = ((sf(1.0f) - cosw) * falloff) * sf(0.5f);
  if (sf(0.0001f) < sf(fov) && sf(0.01f) < sf(c.ReferenceFOV))
    a = fmin_sse((sf(57.29578f) / sf(c.ReferenceFOV)) * sf(fov), sf(c.ReferenceScaleMax)) * a;
  Apply(s, m, int(viewport), float(a));
  if (viewport == 0) s.LastScale = float(a);
}

void Apply(const Instance& s, Mat4& m, int viewport, float a) {
  const Data& c = s.Config;
  const sf t = (c.UseRandomBaseOffset ? sf(s.BaseOffset) : sf(0.0f)) + sf(s.Time[viewport]);
  const Vec3 r0{m.r[0].x, m.r[0].y, m.r[0].z}, r1{m.r[1].x, m.r[1].y, m.r[1].z}, r2{m.r[2].x, m.r[2].y, m.r[2].z};
  const Quat q = MatToQuat(r0, r1, r2);
  const sf angX = ((Wave(c.X.One, t, true) + Wave(c.X.Two, t, true)) + Wave(c.X.Three, t, false)) * -kDegToRad * sf(a);
  const Quat A = AxisAngle(r0, float(angX));
  const sf angY = ((Wave(c.Y.Two, t, false) + Wave(c.Y.One, t, false)) + Wave(c.Y.Three, t, false)) * kDegToRad * sf(a);
  const Quat B = AxisAngle(r1, float(angY));
  const sf angZ = ((Wave(c.Z.One, t, false) + Wave(c.Z.Two, t, false)) + Wave(c.Z.Three, t, false)) * kDegToRad * sf(a);
  const Quat C = AxisAngle(r2, float(angZ));

  const sf qx = q.x, qy = q.y, qz = q.z, qw = q.w;
  const sf cx = C.x, cy = C.y, cz = C.z, cw = C.w;
  const sf x1 = ((cx * qw + qx * cw) - qy * cz) + qz * cy;
  const sf y1 = ((cy * qw + qx * cz) + qy * cw) - qz * cx;
  const sf z1 = ((cz * qw - cy * qx) + qy * cx) + qz * cw;
  const sf w1 = ((cw * qw - qx * cx) - cy * qy) - qz * cz;
  const sf bx = B.x, by = B.y, bz = B.z, bw = B.w;
  const sf x2 = ((bx * w1 + bw * x1) - bz * y1) + by * z1;
  const sf y2 = ((by * w1 + bz * x1) + bw * y1) - bx * z1;
  const sf z2 = ((bz * w1 - by * x1) + bx * y1) + bw * z1;
  const sf w2 = ((bw * w1 - bx * x1) - by * y1) - bz * z1;
  const sf ax = A.x, ay = A.y, az = A.z, aw = A.w;
  const sf x3 = ((x2 * aw + ax * w2) - y2 * az) + ay * z2;
  const sf y3 = ((x2 * az + ay * w2) + y2 * aw) - ax * z2;
  const sf z3 = ((az * w2 - x2 * ay) + y2 * ax) + aw * z2;
  const sf w3 = ((aw * w2 - x2 * ax) - y2 * ay) - az * z2;

  const sf mx = fmax_sse(fmax_sse(fmax_sse(fabs_bits(w3), fabs_bits(z3)), fabs_bits(y3)), fabs_bits(x3));
  Quat r;
  if (!(mx > sf(0.0f))) {
    r = {0.0f, 0.0f, 0.0f, 1.0f};
  } else {
    const sf k = sf(1.0f) / mx;
    const sf w = k * w3, x = k * x3, y = k * y3, z = k * z3;
    const sf inv = sf(1.0f) / sqrt_ss(fmax_sse((w * w + z * z) + (y * y + x * x), sf(0.0f)));
    r = {float(inv * x), float(inv * y), float(inv * z), float(inv * w)};
  }
  const Vec4 pos = m.r[3];
  m = QuatToMat4(r);
  m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
}

}  // namespace msm2::camerashake

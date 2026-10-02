#include "msm2/traversal_shaker.h"

namespace msm2::camerashake {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

// 0x3676890: max(now - since, 0).
sf Elapsed(const TimedMode& m, float now) { return fmax_sse(sf(now) - sf(m.Since), sf(0.0f)); }

// 0x3676910.
void Set(TimedMode& m, int8_t v, float now) {
  if (m.Value != v) m.Prev = m.Value;
  m.Flags |= 1;
  m.Since = now;
  m.Value = v;
}

// Inline length of the swing and glide modes: m = max(max(|y|,|z|),|x|), ((s*y)^2 + (s*x)^2) + (s*z)^2.
sf LenYZX(const Vec3& v) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.y)), fabs_bits(sf(v.z))), fabs_bits(sf(v.x)));
  const sf s = sf(1.0f) / m;
  const sf y = sf(v.y) * s, x = s * sf(v.x), z = s * sf(v.z);
  const sf r = sqrt_ss(y * y + x * x + z * z) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

// The fast-traversal scale (also 0xf81080): speed = max(Len2(velocity), Speed); above 40 m/s
// k = Sat((speed - 40) * 0.05)^1.5, rate 0.3k + 0.9, amplitude (k + 1) * 0.33; else both 0.
void FastScale(const Shaker& s, sf& amplitude, sf& rate) {
  const sf speed = fmax_sse(sf(Len2(s.Velocity)), sf(s.Speed));
  amplitude = rate = sf(0.0f);
  if (!(speed > sf(F(0x42200000)))) return;
  const sf k = Sat((speed - sf(F(0x42200000))) * sf(F(0x3d4ccccd)));
  const sf k3 = sqrt_ss(k) * k;
  rate = k3 * sf(F(0x3e99999c)) + sf(F(0x3f666666));
  amplitude = (k3 + sf(1.0f)) * sf(F(0x3ea8f5c3));
}

// 0xf80f50: the live traversal shake, spawned when the handle is stale.
Instance* Ensure(Shaker& s, ShakerWorld& w) {
  if (Instance* i = w.Resolve(s.Handle)) return i;
  s.Handle = w.Spawn(false);
  return w.Resolve(s.Handle);
}

void Release(Shaker& s, ShakerWorld& w, float fadeout) {
  if (s.Handle == 0) return;
  w.Release(s.Handle, fadeout);
  s.Handle = 0;
}

// 0xf817c0
void SelectMode(Shaker& s, const ShakerIn& in, ShakerWorld& w) {
  s.Swing = in.Swing, s.Slingshot = in.Slingshot, s.Glide = in.Glide;
  s.Suppressed = in.Suppressed, s.HeroCamera = in.HeroCamera, s.Traversal = in.Traversal;
  s.Velocity = in.Velocity;
  s.Speed = in.Speed;
  s.Amount = 0.0f;
  if ((s.Suppressed || !s.HeroCamera) && s.Mode.Value != 0) {
    const bool done = sf(in.BlendProgress) > sf(F(0x3f7ff972)) || !(sf(in.BlendRemaining) >= sf(F(0x3b03126f)));
    Release(s, w, done ? 0.0f : F(0x3e4ccccd));
    if (done) w.StopFlagged();
    Set(s.Mode, 0, in.Now);
  }
  const int8_t mode = s.Mode.Value;
  switch (mode) {
    case 0:
    case 5:
      if (s.Suppressed || !s.HeroCamera) return;
      if (s.Dive) return Set(s.Mode, 1, in.Now);
      if (s.Swing) return Set(s.Mode, 2, in.Now);
      if (s.Glide) return Set(s.Mode, 3, in.Now);
      if (s.Slingshot) return Set(s.Mode, 4, in.Now);
      if (s.Traversal) {
        if (mode != 5) Set(s.Mode, 5, in.Now);
        return;
      }
      if (mode != 5) return;
      Release(s, w, F(0x3f000000));
      return Set(s.Mode, 0, in.Now);
    case 1:
      if (s.Swing) {
        if (Elapsed(s.Mode, in.Now) > sf(F(0x3f400000))) w.Spawn(true);
        Release(s, w, F(0x3e4ccccd));
        return Set(s.Mode, 2, in.Now);
      }
      if (s.Glide) {
        Release(s, w, F(0x3f000000));
        return Set(s.Mode, 3, in.Now);
      }
      if (s.Dive) return;
      Release(s, w, F(0x3f000000));
      return Set(s.Mode, 0, in.Now);
    case 2:
    case 4:
      if (mode == 2 ? s.Swing : s.Slingshot) return;
      Release(s, w, F(0x3eb33333));
      return Set(s.Mode, 0, in.Now);
    case 3:
      if (s.Glide) return;
      Release(s, w, F(0x3eb33333));
      Set(s.Mode, 0, in.Now);
      s.GlideAmount = 0.0f;
      return;
    default:
      return;
  }
}

// 0xf81c00
void SwingMode(Shaker& s, const ShakerIn& in, ShakerWorld& w) {
  Instance* i = Ensure(s, w);
  if (!i || !in.HasSwing) return;
  const sf len = LenYZX(in.SwingVelocity);
  const sf angle = fmin_sse(fmax_sse(sf(in.SwingAngle), sf(0.0f)), sf(F(0x43340000)));
  const sf time = Sat((Elapsed(s.Mode, in.Now) - sf(F(0x3e19999a))) * sf(F(0x3fe8ba30)));
  const sf fast = Sat((len - sf(F(0x41e00000))) * sf(F(0x3d70f0f1)));
  const sf side = Sat((fabs_bits(sf(F(0x42b40000)) - angle) - sf(F(0x41f00000))) * sf(F(0x3d088889)));
  const sf amount = fast * time * (sf(1.0f) - side);
  const sf scaled = amount * sf(F(0x3fa00000));
  s.Amount = float(amount);
  sf amplitude, rate;
  FastScale(s, amplitude, rate);
  i->TimeRate = float(fmax_sse(rate, scaled));
  i->Amplitude = float(fmax_sse(amplitude, scaled));
}

// 0xf81fb0
void GlideMode(Shaker& s, const ShakerIn& in, ShakerWorld& w) {
  Instance* i = Ensure(s, w);
  if (!i) return;
  sf speed = LenYZX(s.Velocity);
  sf pitch = 0.0f;
  if (speed >= sf(F(0x3dcccccd))) {
    const sf m = fmax_sse(fabs_bits(sf(s.Velocity.z)), fabs_bits(sf(s.Velocity.x)));
    const sf k = sf(1.0f) / m;
    const sf z = sf(s.Velocity.z) * k, x = sf(s.Velocity.x) * k;
    const sf r = sqrt_ss(z * z + x * x) * m;
    pitch = sf(Atan2(s.Velocity.y, float(sf(0.0f) < m ? r : sf(0.0f)))) * sf(F(0xc2652ee0));
  }
  sf extra = 0.0f;
  if (in.HasGlide) {
    speed = sf(Len(in.GlideVelocity));
    pitch = sf(NegElev(in.GlideForward)) * sf(F(0x42652ee0));
    extra = sf(in.GlideF5f0);
  }
  const sf down = Sat((pitch - sf(F(0x40a00000))) * sf(F(0x3d23d70a)));
  const sf fast = Sat((speed - sf(F(0x420c0000))) * sf(F(0x3d888889)));
  const sf t = Elapsed(s.Mode, in.Now);
  const sf extraK = Sat((extra - sf(F(0x3f000000))) * sf(F(0x3e924925)));
  const sf time = Sat(((t - sf(F(0x3e800000))) + t) - sf(F(0x3e800000)));
  const sf blend = (sf(1.0f) - down) * fast + down;
  const sf moving = Sat((speed - sf(F(0x41800000))) * sf(F(0x3d3a2e8c)));
  const sf target = time * blend * ((sf(1.0f) - extraK * sf(F(0x3eae147a))) * moving);
  const float rate = sf(s.GlideAmount) < target ? 1.0f : F(0x3f000000);
  const float a = MoveTowards(s.GlideAmount, float(target), rate, in.Dt);
  s.GlideAmount = a;
  s.Amount = a;
  i->TimeRate = float(sf(a) * sf(F(0x3f99999a)));
  i->Amplitude = float(sf(a) * sf(F(0x3f99999a)));
}

// 0xf815f0 UpdateRumbleEvents
ShakerOut Rumble(Shaker& s, const ShakerIn& in) {
  ShakerOut o{};
  const bool on = !(sf(F(0x38d1b717)) >= sf(s.Amount));
  o.RumbleMessage = on != s.RumbleOn;
  s.RumbleOn = on;
  if (s.RumbleDirty || fabs_bits(sf(s.Amount) - sf(s.RumbleSent)) > sf(F(0x38d1b717))) {
    s.RumbleDirty = false;
    s.RumbleSent = s.Amount;
    o.RumbleSet = in.HasRumble;
  }
  return o;
}

}  // namespace

void Start(Shaker& s, float now) {
  Set(s.Mode, 0, now);
  s.RumbleDirty = true, s.Suppressed = false;
  s.Handle = 0;
  s.Dive = s.Swing = s.Glide = s.Slingshot = false;
  s.GlideAmount = s.RumbleSent = 0.0f;
  s.Speed = s.Amount = 0.0f;
  s.RumbleOn = false, s.HeroCamera = false;
}

void Stop(Shaker& s, float now, ShakerWorld& w) {
  Release(s, w, 0.0f);
  w.StopFlagged();
  Set(s.Mode, 0, now);
}

ShakerOut Update(Shaker& s, const ShakerIn& in, ShakerWorld& w) {
  SelectMode(s, in, w);
  switch (s.Mode.Value) {
    case 1:
      if (Instance* i = Ensure(s, w)) {
        const DiveShake& d = in.Dive;
        const sf k = sf(Ramp(float(Elapsed(s.Mode, in.Now)), d.RampStart, d.RampEnd));
        i->TimeRate = float((sf(d.TimeRateTo) - sf(d.TimeRateFrom)) * k + sf(d.TimeRateFrom));
        i->Amplitude = float((sf(d.AmplitudeTo) - sf(d.AmplitudeFrom)) * k + sf(d.AmplitudeFrom));
      }
      break;
    case 2:
      SwingMode(s, in, w);
      break;
    case 3:
      GlideMode(s, in, w);
      break;
    case 4:
      if (Instance* i = Ensure(s, w)) {
        const sf v = Sat(sf(in.HasSlingshot ? in.SlingshotF164 : 0.0f));
        s.Amount = float(v);
        i->TimeRate = float(v * sf(F(0x3eb33332)) + sf(F(0x3f4ccccd)));
        i->Amplitude = float(v * sf(F(0x3e800000)));
      }
      break;
    case 5:
      if (Instance* i = Ensure(s, w)) {
        sf amplitude, rate;
        FastScale(s, amplitude, rate);
        i->TimeRate = float(rate);
        i->Amplitude = float(amplitude);
      }
      break;
  }
  return Rumble(s, in);
}

}  // namespace msm2::camerashake

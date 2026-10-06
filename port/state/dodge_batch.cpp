// The HeroStateAirDodgeLocal / HeroStateJumpDodgeLocal ClassInfo batches (msm2/state_dodge_batch.h).
#include "msm2/state_dodge_batch.h"

namespace msm2::state {

float DodgeWallProgress(float end, float time) {
  const sf zero = 0.0f, one = 1.0f, t = time;
  if (fabs_bits(sf(end)) > sf(0.0001f)) return float(fmin_sse(fmax_sse(t / sf(end), zero), one));
  if (!(t >= zero)) return 0.0f;
  return zero < t ? 1.0f : 0.5f;
}

DodgeWallConfig AirDodgeWallProbe(float progress, const DodgeToWallRange& r) {
  DodgeWallConfig c{};
  c.dir = {0.0f, 0.0f, 0.0f};
  c.maxRange = r.maxRange;
  c.baseRange = float((sf(r.finalExtra) - sf(r.initialExtra)) * sf(progress) + sf(r.initialExtra));
  c.maxAngle = -1.0f;
  c.angle = r.maxAngle;
  c.minSpeed = r.minSpeed;
  c.lookAhead = r.lookAhead;
  c.flag0 = 0;
  return c;
}

DodgeWallConfig JumpDodgeWallProbe(float progress, const Vec3& hvel, float vy, const DodgeToWallRange& r) {
  DodgeWallConfig c = AirDodgeWallProbe(progress, r);
  const sf zero = 0.0f, one = 1.0f;
  const sf m = fmax_sse(fabs_bits(sf(hvel.x)), fabs_bits(sf(hvel.z)));
  const sf q = one / m;
  const sf z = sf(hvel.z) * q, x = q * sf(hvel.x);
  const sf len = SqrtSS(z * z + x * x) * m;
  const sf l = zero < m ? len : zero;
  const sf pitch = fmax_sse(-sf(Atan2(vy, float(l))), sf(FloatFromBits(0xbe860a92)));
  const float yaw = Atan2(hvel.x, hvel.z);
  c.dir = FromYawNegPitch(yaw, float(fmin_sse(pitch, sf(FloatFromBits(0x3db2b8c2)))), float(l));
  return c;
}

void AirDodgeBatchA(AirMotionDriver& d, AirDodgeTail& t, AirDodgeBatchCalls& c) {
  if (d.f363) d.f198 = {0.0f, 0.0f, 0.0f};
  if (!(t.flags & kAirDodgeEarly)) {
    if (t.f3d1) {
      c.Cache178Exit();
      t.f3d1 = 0;
    }
  } else if (t.target && !t.f3d1) {
    const sf delay = c.TargetDelay();
    if (sf(c.TimeInState()) >= delay) {
      c.Cache178Start();
      t.f3d1 = 1;
    }
  }
  c.Motion();
  t.flags &= ~kAirDodgeAlign;
}

void JumpDodgeBatchA(AirMotionDriver& d, uint8_t f360, uint8_t& f36a, float f268, JumpDodgeTail& t,
                     JumpDodgeBatchCalls& c) {
  if (d.f363) d.f198 = {0.0f, 0.0f, 0.0f};
  c.Motion();
  const sf zero = 0.0f;
  if (!t.f3de && f360 && t.target && !(zero > sf(f268)) && !t.data->requireJumpAnimToFinish) {
    const uint64_t lock = c.Cache178Lock();
    float v = c.ActorValue(0x557a3ca9);
    if (!(sf(v) >= zero)) v = float(sf(c.Lock7e0(lock)) + sf(f268));
    c.Cache178Set(v);
    t.f3de = 1;
  }
  if (sf(c.AnimTime()) >= sf(f268)) f36a = 0;
  t.alignOn = 0;
  if (sf(c.AnimTime()) >= sf(t.animEnd)) {
    const sf g = d.gravity;
    const sf apex = (g < zero || g > zero) ? -(sf(d.vy) / g) : zero;  // vucomiss: unordered is equal
    if (apex >= sf(t.f3c8.x) && !(apex > sf(t.f3c8.y))) {
      t.f3dd = 1;
      if (const uint64_t e = c.Entity(t.target)) c.TargetFlag(e, true);
    } else if (t.f3dd) {
      t.f3dd = 0;
      if (const uint64_t e = c.Entity(t.target)) {
        c.TargetFlag(e, false);
        c.Cache1a8Clear();
      }
    }
  }
  if (t.f3c1 && !(sf(c.TimeInState()) >= sf(0.25f))) c.Consume(0x5f911068);
  if (t.f3c2 && !(sf(c.TimeInState()) >= sf(0.25f))) c.Consume(0xd69724b0);
  c.TmMinTime(float(fmin_sse(sf(FloatFromBits(0x3ecccccd)), sf(c.TimeInState()))));
}

}  // namespace msm2::state

// HeroStateJumpLocal vf27 0x12e9f30 and the layer-0 clip queries it makes.
#include "msm2/state_jump_exit.h"

namespace msm2::state {

bool JumpVf27(JumpLocal& d, JumpExitEnv& env) {
  if (d.type - 0xb <= 1 || d.type == 0x38) return false;
  if (!(env.TimeInState() >= 0.05f)) return false;
  const FallProc& p = env.Processor();
  const float t = env.ClipTime();
  const bool late = d.f374 && t >= d.f298;
  if (!(t >= d.f268) && !late) return false;
  if (!(0.0f > env.MoverVy())) return false;
  const float wait = fmax_sse(d.f2a0, d.f294);
  const HeroObj50& h = env.Hero50();
  if ((p.flags474 & 0x40) && !late) {
    float end = d.f278;
    if (!(end > 0.0f)) end = env.ClipDuration();
    const float rate = env.ProcessorRate();
    const float left = rate > 0.0f ? float(fmax_sse(sf(end) - t, sf(0.0f)) / rate) : 1e30f;
    if ((h.fa0 & 1) && !(h.fa8 & 1)) {
      if (left >= p.timeToLand) return false;
      if (!(t > wait)) return false;
    }
    d.f36b = 0;
    return true;
  }
  if (!(wait >= 0.0f && t > wait) && !late && (h.fa0 & 1) && !(h.fa8 & 1)) return false;
  d.f36b = !env.ClipEndsWithin(0.1f);
  return true;
}

float JumpProcessorRate(const FallProc& p) { return (p.flags474 & 0x40) ? 0.5f : 0.8f; }

float ClipTime(const ClipClock& c) { return c.present ? float(sf(c.duration) * c.phase) : 0.0f; }

float ClipDuration(const ClipClock& c) { return c.present ? c.duration : 0.0f; }

bool ClipEndsWithin(const ClipClock& c, float t) {
  if (c.present && ((c.flags >> 2) & 1)) return false;
  const sf left = sf(ClipDuration(c)) - ClipTime(c);
  return sf(c.present ? c.rate : 1.0f) * t >= left;
}

}  // namespace msm2::state

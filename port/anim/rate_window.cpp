// AnimRateWindowController 0x3b6e00 / 0x3b6bd0 / 0x3b5da0 (msm2/anim_rate_window.h).
#include "msm2/anim_rate_window.h"
#include "msm2/math.h"
#include <cstring>

namespace msm2::anim {

void RateWindowUpdate(RateWindows& c, float dtIn, RateWindowEnv& e) {
  uint32_t anim;
  if (c.count == 0 || !e.Instance(&anim) || anim != c.anim) {
    e.Remove();
    return;
  }
  const sf zero = 0.0f, one = 1.0f;
  const sf dt = e.Frozen() ? zero : sf(dtIn);
  const sf t = e.AnimTime();
  const sf r = e.AnimRate();
  const sf step = dt * r;
  sf out = one;
  const sf adt = e.ActorDt();
  for (int32_t i = 0; i < c.count; ++i) {
    RateWindow& w = c.window[i];
    const sf dur = w.duration;
    if (!(dur > zero)) continue;
    const float from = w.from, to = w.to;
    if (!(from < -1e30f || from > -1e30f)) continue;  // -1e30 (0x52fb464) or a NaN
    if (!(to < 1e30f || to > 1e30f)) continue;        // 1e30 (0x52f96c0) or a NaN
    if (!(t >= sf(from) - sf(0.5f) * step) || t >= sf(to)) {
      w.active = 0;
      continue;
    }
    if (!w.active) {
      sf over = fmax_sse(t - sf(from), zero);
      w.active = 1;
      if (r > zero) over = over / r;
      w.remaining = float(dur - over);
    } else if (float(t) < w.lastTime || float(t) > w.lastTime) {
      w.remaining = float(sf(w.remaining) - dt);
    }
    const sf rem = w.remaining;
    if (rem > zero) {
      const sf left = sf(to) - t;
      sf blend = one;
      if (fabs_bits(adt) > sf(0.0001f)) blend = fmin_sse(fmax_sse(rem / adt, zero), one);
      out = fmax_sse((left / rem - one) * blend + one, sf(0.05f));
      w.rate = float(out);
    }
    w.lastTime = float(t);
  }
  if (c.hold) e.SetRate(float(out));
  c.rate = float(out);
}

void RateWindowApply(const RateWindows& c, RateWindowEnv& e) {
  uint32_t anim;
  if (c.hold && e.Instance(&anim) && anim == c.anim) e.SetRate(c.rate);
}

void RateWindowSet(RateWindows& c, const uint8_t* request, RateWindowEnv& e) {
  std::memcpy(&c, request, 0x108);
  c.hold = 1;
  RateWindowUpdate(c, 0.0f, e);
}

}  // namespace msm2::anim

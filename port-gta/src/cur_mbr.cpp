#include "gta/cur_mbr.h"

#include <cmath>

namespace gta {

namespace {

// minss / maxss a, b: b when either is NaN.
float minss(float a, float b) { return a < b ? a : b; }
float maxss(float a, float b) { return a > b ? a : b; }

// 0x1908901-0x1908935 per component: min(limit, |d|) times the sign of d (+1 for NaN, 0 for zero).
float limit_signed(float limit, float d) {
  float s = d < 0.0f ? -1.0f : (d != 0.0f ? 1.0f : 0.0f);
  return minss(limit, std::fabs(d)) * s;
}

}  // namespace

bool UpdateCurrentMbr(const CurMbrIn& in, CurMbrCalls& calls, CurMbrOut& out) {
  if (in.ped_5e0 & 0x40) return false;
  out.task_2c0 = in.task_2c0;
  bool alt = !(in.ped_5e0 & 2) && ((~in.ped_1090) & 3) != 0;  // bpl
  float scale = in.task_36 == 8 ? in.slow_scale : 1.0f;
  bool auto_move = calls.Call1b5f3d0();
  float up, down;
  if (auto_move) {
    up = down = 1000.0f;
  } else {
    const float* r = alt ? in.rates + 2 : in.rates;
    up = scale * r[0];
    down = scale * r[1];
  }

  float cur[2] = {in.cur[0], in.cur[1]};
  float target[2] = {limit_signed(in.limit, in.desired[0]), limit_signed(in.limit, in.desired[1])};
  if (!alt && in.g_29cb211) calls.Call190f570(cur, target);
  float& t = target[1];
  if (in.ped_5e0 & 0x20) t = minss(t, 2.0f);
  if ((in.ped_1456 & 0x10) || in.task_248 > 0.0f || (in.has_10b8 && calls.Chain10b8())) t = minss(t, 2.0f);
  if ((in.ped_18a & 0x40) && in.ped_230 != 0 && in.ped_248 > 0.2f) {
    t = minss(t, 2.0f);
    out.task_2c0 = in.time_ms;
  }
  if (0xfau + out.task_2c0 > in.time_ms) t = minss(t, 2.0f);
  if (in.ped_14aa & 8) t = minss(t, 2.0f);
  if (auto_move && (in.ped_0c0 & 0x80) && !(in.ped_1479 & 8) &&
      !(in.has_108_30 && in.ped_100 > 0 && calls.Callc6b6f0()))
    t = minss(t, 2.0f);

  float c = in.cur[1];  // xmm8 keeps the value from before 0x190f570
  float y = t;
  if (t > c) {
    y = minss(up * in.dt + c, minss(t, 3.0f));
  } else if (c > t) {
    y = maxss(c - down * in.dt, maxss(t, 0.0f));
  }
  out.forward = maxss(0.0f, y);
  out.keep = in.keep;
  out.ped_5ac = in.has_anim ? in.anim_60 : 0.0f;
  out.ped_5e4 = (in.dt + in.dt) * (in.ped_5e8 - in.ped_5e4) + in.ped_5e4;
  return true;
}

}  // namespace gta

#include "gta/stick_mbr.h"

#include <cmath>

namespace gta {

namespace {

// minss a, b: a < b ? a : b (b when either is NaN).
float minss(float a, float b) { return a < b ? a : b; }

// cmpltss/andps/orps clamp of 0x18c22f9 and 0x18c24f1: v < 0 ? 0 : minss(cap, v).
float cap_mbr(float cap, float v) { return v < 0.0f ? 0.0f : minss(cap, v); }

}  // namespace

StickMbrOut StickToDesiredMbr(const StickMbrIn& in, StickMbrCalls& calls) {
  StickMbrOut out{0.0f, in.task_a0};
  float x = in.stick_x;   // xmm8
  float y = -in.stick_y;  // xmm9
  bool auto_move = calls.Call1b5f3d0();  // bpl
  if (auto_move && !(in.pi_1060 & 1) && calls.Calld694a0()) {
    float s2 = in.stick_x * in.stick_x + in.stick_y * in.stick_y;
    if (!in.g_15f0d0_8eb || s2 == 0.0f) {
      y = 1.0f;
      x = 0.0f;
    }
  }

  float mag;  // xmm7
  if (in.has_anim_flags && (in.anim_flags & 0xe) && (in.anim_flags & 0xf) != 0xd) {
    mag = 0.0f;
  } else {
    mag = std::sqrt(x * x + y * y);
  }
  if (calls.Call1b6bff0() && (in.ped_14d0 & 1)) mag = calls.Calld82b60(3);
  float v = 1.0f;  // xmm6
  if (!(mag > 1.0f)) {
    if (0.45f > mag) out.task_a0 = 1;
    v = mag;
  }

  bool hold = in.pi_1060 & 1;
  if (v > 0.0f) {
    if (hold && (!(in.pi_1054 & 8) || in.pi_ecc > in.pi_ec8)) hold = false;
  } else if (hold) {
    if (0.0f > in.pi_ec8 || in.pi_ec8 >= in.pi_ecc) {
      x = 0.0f;
      y = 1.0f;
    } else {
      hold = false;
    }
  }

  if (hold) {
    v = in.pi_ec0;
  } else {
    float r = calls.Calld82b60(0);
    bool no_run_flag;  // al at 0x18c2205
    if (!(1.0f > r) && (in.pi_1057 & 1)) {
      r = 1.0f;
      out.task_a0 = 0;
      no_run_flag = false;
    } else if (r > 0.0f) {
      out.task_a0 = 0;
      no_run_flag = false;
    } else {
      no_run_flag = out.task_a0 != 0;
    }
    bool run = false;  // 0x18c2212
    if (!(r > 1.0f) && in.g_47cf780 && !no_run_flag) {
      run = true;
    } else if (!(r > 1.0f)) {
      if (r > 0.0f) {
        run = true;
      } else if (calls.Call1b83300()) {
        if (v >= 0.9f) v = 2.0f;
      } else {
        v = minss(v * in.walk, in.walk);
      }
    } else {
      v = 0.0f < v ? in.sprint : 0.0f;
    }
    if (run) v = 0.0f < v ? in.run : 0.0f;
    if (v > 0.0f && in.run > v) {
      float t = in.ped_622 ? 2.0f : v;
      if (!in.keyboard) v = t;
    }
  }

  v = cap_mbr(in.task_b4, v);
  if (v > 0.0f && in.start_min > v && in.cur_mbr_x == 0.0f && in.cur_mbr_y == 0.0f && !calls.Call1b83300() &&
      (in.ped_1098 & 0x1fc000) != 0x70000)
    v = 0.0f;
  float d2 = in.des_mbr_x * in.des_mbr_x + in.des_mbr_y * in.des_mbr_y;
  if (!auto_move && d2 > 0.0f && in.g_54eae0 && v > 0.0f) v = minss(std::sqrt(d2), 2.0f);
  if (in.ped_14cb & 2) v = 0.0f;
  if (in.ped_147c & 4) v = 0.0f;

  if (in.g_d878c0) {
    float vx = x * v, vy = y * v;
    v = cap_mbr(in.task_b4, std::sqrt(vx * vx + vy * vy));
  }
  out.mbr = v;
  return out;
}

}  // namespace gta

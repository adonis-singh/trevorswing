// Shadows for port/swing/steer.cpp. Besides the recorded calls, every stub reruns port and original on
// mutated copies of the recorded pre state (entries named <fn>/var, on every 4th call), for branches the
// recordings do not reach.
#include <cstring>

#include "shadow.h"
#include "steer.h"

using msm2::SwingDriver;
using msm2::Vec3;

namespace {

struct Pre {
  alignas(16) uint8_t drv[0x730];
  explicit Pre(const uint8_t* d) { std::memcpy(drv, d, sizeof drv); }
};

// One variant: `mut` edits a copy of the pre-call driver, `run(s, buf)` runs port and original on it and
// compares. Camera-turn queries in the variant answer `cam`.
template <class Mut, class Run>
void variant(const char* name, const Pre& pre, float cam, Mut mut, Run run) {
  alignas(16) static uint8_t buf[0x730];
  std::memcpy(buf, pre.drv, sizeof buf);
  mut(*reinterpret_cast<SwingDriver*>(buf));
  static ts::PhysicsCase q;
  q.cam = {cam};
  ts::QueryReplay saved = ts::query_replay();
  ts::query_replay().reset(&q);
  {
    ts::ShadowCall s(name, buf);
    run(s, buf);
  }
  ts::query_replay() = saved;
}

MS float* shadow_engage_boost(uint8_t* drv, float* out, const float* v, const float* t, float h) {
  Pre pre(drv);
  Vec3 V0, T0;
  std::memcpy(&V0, v, 12), std::memcpy(&T0, t, 12);
  {
    ts::ShadowCall s("EngageBoost", drv);
    Vec3 p = msm2::Swing_EngageBoost(s.d, s.env, s.vec(v), s.vec(t), h);
    s.store(out, p);
    s.original();
    ts::original<decltype(&shadow_engage_boost)>(0x13327d0)(drv, out, v, t, h);
    s.cmp("out", p, out);
  }
  static unsigned turn = 0;
  if (++turn % 4 != 0) return out;
  auto run = [&](Vec3 V, Vec3 T) {
    return [=](ts::ShadowCall& s, uint8_t* b) {
      Vec3 p = msm2::Swing_EngageBoost(s.d, s.env, V, T, h);
      s.original();
      Vec3 o;
      ts::original<decltype(&shadow_engage_boost)>(0x13327d0)(b, &o.x, &V.x, &T.x, h);
      s.cmp("out", p, &o.x);
    };
  };
  auto on = [](SwingDriver& d) { d.boost_active = 1, d.engage = 1.0f, d.pull_back = 0.0f; };
  variant("EngageBoost/var", pre, 0, [&](SwingDriver& d) { on(d), d.mode = 1, d.boost_accel_tgt = 1e4f; }, run(V0, T0));
  variant("EngageBoost/var", pre, 0, [&](SwingDriver& d) { on(d), d.mode = 1, d.boost_accel_tgt = 0.05f; }, run(V0, T0));
  variant("EngageBoost/var", pre, 0, [&](SwingDriver& d) { on(d), d.pull_back = 0.5f; }, run(V0, T0));
  variant("EngageBoost/var", pre, 0, [&](SwingDriver& d) { on(d), d.boost_speed = 0.0f; }, run(V0, T0));
  variant("EngageBoost/var", pre, 0, on, run(V0, Vec3{0, 0, 0}));
  variant("EngageBoost/var", pre, 0, on, run(Vec3{V0.x, -V0.y, V0.z}, T0));
  return out;
}
SWING_SHADOW(EngageBoost, 0x13327d0, shadow_engage_boost, {0x1334d5f});

MS float* shadow_steer_to_tangent(uint8_t* drv, float* out, const float* v, const float* t, const float* a,
                                  float tilt, float h) {
  Pre pre(drv);
  Vec3 V0, T0, A0;
  std::memcpy(&V0, v, 12), std::memcpy(&T0, t, 12), std::memcpy(&A0, a, 12);
  {
    ts::ShadowCall s("SteerToTangent", drv);
    Vec3 p = msm2::Swing_SteerToTangent(s.d, s.vec(v), s.vec(t), s.vec(a), h);
    s.store(out, p);
    s.original();
    ts::original<decltype(&shadow_steer_to_tangent)>(0x13332b0)(drv, out, v, t, a, tilt, h);
    s.cmp("out", p, out);
  }
  static unsigned turn = 0;
  if (++turn % 4 != 0) return out;
  auto run = [&](Vec3 V, Vec3 T) {
    return [=](ts::ShadowCall& s, uint8_t* b) {
      Vec3 p = msm2::Swing_SteerToTangent(s.d, V, T, A0, h);
      s.original();
      Vec3 o;
      ts::original<decltype(&shadow_steer_to_tangent)>(0x13332b0)(b, &o.x, &V.x, &T.x, &A0.x, tilt, h);
      s.cmp("out", p, &o.x);
    };
  };
  auto same = [](SwingDriver&) {};
  variant("SteerToTangent/var", pre, 0, [](SwingDriver& d) { d.engage = 0.0f; }, run(V0, T0));
  variant("SteerToTangent/var", pre, 0, [](SwingDriver& d) { d.mode = 1; }, run(V0, T0));
  variant("SteerToTangent/var", pre, 0, same, run(Vec3{V0.x, V0.y < 0 ? -V0.y : V0.y + 5.0f, V0.z}, T0));
  variant("SteerToTangent/var", pre, 0, same, run(Vec3{-V0.x, V0.y, -V0.z}, T0));
  variant("SteerToTangent/var", pre, 0, same, run(V0, Vec3{0, 0, 0}));
  return out;
}
SWING_SHADOW(SteerToTangent, 0x13332b0, shadow_steer_to_tangent, {0x1334da2});

MS float* shadow_pivot_shift(uint8_t* drv, float* out, const float* a, const float* p, const float* u,
                             const float* n, float h) {
  Pre pre(drv);
  Vec3 A0, P0, U0, N0;
  std::memcpy(&A0, a, 12), std::memcpy(&P0, p, 12), std::memcpy(&U0, u, 12), std::memcpy(&N0, n, 12);
  {
    ts::ShadowCall s("PivotShift", drv);
    Vec3 r = msm2::Swing_PivotShift(s.d, s.env, s.vec(a), s.vec(p), s.vec(u), s.vec(n), h);
    s.store(out, r);
    s.original();
    ts::original<decltype(&shadow_pivot_shift)>(0x1335f80)(drv, out, a, p, u, n, h);
    s.cmp("out", r, out);
  }
  static unsigned turn = 0;
  if (++turn % 4 != 0) return out;
  auto run = [&](Vec3 U) {
    return [=](ts::ShadowCall& s, uint8_t* b) {
      Vec3 r = msm2::Swing_PivotShift(s.d, s.env, A0, P0, U, N0, h);
      s.original();
      Vec3 o;
      ts::original<decltype(&shadow_pivot_shift)>(0x1335f80)(b, &o.x, &A0.x, &P0.x, &U.x, &N0.x, h);
      s.cmp("out", r, &o.x);
    };
  };
  Vec3 near = {A0.x + 1.0f, A0.y + 1.0f, A0.z + 1.0f};
  variant("PivotShift/var", pre, 0, [](SwingDriver& d) { d.mode = 3; }, run(U0));
  variant("PivotShift/var", pre, 0, [](SwingDriver& d) { d.loop = 1, d.loop_done = 0, d.upswing_reached = 0; }, run(U0));
  variant("PivotShift/var", pre, 0,
          [](SwingDriver& d) { d.loop = 1, d.loop_done = 0, d.upswing_reached = 1, d.locked_pivot = {0, 0, 0}; },
          run(U0));
  variant("PivotShift/var", pre, 0,
          [&](SwingDriver& d) { d.loop = 1, d.loop_done = 0, d.upswing_reached = 1, d.locked_pivot = near; },
          run(U0));
  variant("PivotShift/var", pre, 0,
          [&](SwingDriver& d) { d.loop = 1, d.loop_done = 1, d.pivot_timer = 0.3f, d.locked_pivot = near; },
          run(U0));
  variant("PivotShift/var", pre, 0, [](SwingDriver& d) { d.pivot_timer = 1.0f, d.turn_ang_vel = 1.5f; }, run(U0));
  variant("PivotShift/var", pre, 0, [](SwingDriver& d) { d.assist = 0.0f; }, run(U0));
  variant("PivotShift/var", pre, 0, [](SwingDriver&) {}, run(Vec3{U0.x, U0.y < 0 ? -U0.y : U0.y + 5.0f, U0.z}));
  return out;
}
SWING_SHADOW(PivotShift, 0x1335f80, shadow_pivot_shift, {0x1335101});

MS void shadow_steering(uint8_t* drv, float* v, float* p, float h) {
  Pre pre(drv);
  Vec3 V0, P0;
  std::memcpy(&V0, v, 12), std::memcpy(&P0, p, 12);
  {
    ts::ShadowCall s("Steering", drv);
    Vec3 V = s.vec(v), P = s.vec(p);
    msm2::Swing_Steering(s.d, s.env, V, P, h);
    s.original();
    ts::original<decltype(&shadow_steering)>(0x1331c40)(drv, v, p, h);
    s.cmp("V", V, v);
    s.cmp("P", P, p);
  }
  static unsigned turn = 0;
  if (++turn % 4 != 0) return;
  auto run = [&](Vec3 V0v) {
    return [=](ts::ShadowCall& s, uint8_t* b) {
      Vec3 V = V0v, P = P0, Vo = V0v, Po = P0;
      msm2::Swing_Steering(s.d, s.env, V, P, h);
      s.original();
      ts::original<decltype(&shadow_steering)>(0x1331c40)(b, &Vo.x, &Po.x, h);
      s.cmp("V", V, &Vo.x);
      s.cmp("P", P, &Po.x);
    };
  };
  auto flick = [](float dang, float delay, float enable) {
    return [=](SwingDriver& d) {
      d.stick_change = 45.0f, d.steer_enable = enable, d.flick = 0.0f, d.steer_delay = delay;
      d.stick_ref = d.stick_angle - dang;
    };
  };
  Vec3 back = msm2::Norm(Vec3{-V0.x, 0.0f, -V0.z});
  const char* n = "Steering/var";
  variant(n, pre, 0, flick(0.05f, 0.0f, 0.3f), run(V0));
  variant(n, pre, 0, flick(0.05f, 1.0f, 0.3f), run(V0));
  variant(n, pre, 0, flick(0.3f, 0.0f, 0.3f), run(V0));
  variant(n, pre, 0, flick(0.3f, 0.0f, 0.98f), run(V0));
  variant(n, pre, 0, flick(0.3f, 0.0f, 1.0f), run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.tan_dir = -d.tan_dir; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.stick_ref = d.stick_angle - 1.5f; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.loop = 1; }, run(V0));
  variant(n, pre, 0, [&](SwingDriver& d) { d.stick_dir = back; }, run(V0));
  variant(n, pre, 0, [&](SwingDriver& d) { d.stick_dir = back, d.steer_base = back, d.loop = 1; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.mode = 3, d.stick_mag = 0.01f; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.mode = 3, d.stick_mag = 0.5f; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.stick_mag = 0.005f; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.stick_angle = d.stick_ref = 1.0f; }, run(V0));
  variant(n, pre, 0.5f, [](SwingDriver&) {}, run(V0));
  variant(n, pre, -0.5f, [](SwingDriver& d) { d.cam_turn = 0.9f; }, run(V0));
  variant(n, pre, 0, [](SwingDriver& d) { d.first_step = 1; }, run(V0));
  variant(n, pre, 0, [](SwingDriver&) {}, run(Vec3{0.0f, V0.y, 0.0f}));
  uint8_t* tp = ts::physics_world().trk + 0x4a8;
  uint8_t saved[0x40];
  std::memcpy(saved, tp, sizeof saved);
  std::memcpy(tp + 0x30, tp + 0x2c, 4);
  std::memcpy(tp + 0x3c, tp + 0x38, 4);
  variant(n, pre, 0, [](SwingDriver&) {}, run(V0));
  std::memcpy(tp, saved, sizeof saved);
}
SWING_SHADOW(Steering, 0x1331c40, shadow_steering, {0x1334df4});

}  // namespace

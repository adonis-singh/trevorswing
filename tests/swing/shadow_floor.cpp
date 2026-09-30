// Shadows for port/swing/floor.cpp.
#include "floor.h"
#include "shadow.h"

using msm2::Vec3;

namespace {

MS float shadow_gravity(uint8_t* drv, const float* u, float arc, float tilt, float lineLen, float h) {
  ts::ShadowCall s("Gravity", drv);
  float p = msm2::Swing_Gravity(s.d, s.vec(u), arc, tilt, lineLen);
  s.original();
  float o = ts::original<decltype(&shadow_gravity)>(0x1337cb0)(drv, u, arc, tilt, lineLen, h);
  s.cmp("out", p, o);
  return o;
}
SWING_SHADOW(Gravity, 0x1337cb0, shadow_gravity, {0x133520d});

MS void shadow_floor_lift(uint8_t* drv, const float* pc, float arc, float h) {
  ts::ShadowCall s("FloorLift", drv);
  msm2::Swing_FloorLift(s.d, s.env, s.vec(pc), arc, h);
  s.original();
  ts::original<decltype(&shadow_floor_lift)>(0x133c4c0)(drv, pc, arc, h);
}
SWING_SHADOW(FloorLift, 0x133c4c0, shadow_floor_lift, {0x13359b4});

MS void shadow_look_ahead(uint8_t* drv, float* pc, float h) {
  ts::ShadowCall s("LookAhead", drv);
  Vec3 p = s.vec(pc);
  msm2::Swing_LookAhead(s.d, s.env, p, h);
  s.original();
  ts::original<decltype(&shadow_look_ahead)>(0x1331320)(drv, pc, h);
  s.cmp("Pc", p, pc);
}
SWING_SHADOW(LookAhead, 0x1331320, shadow_look_ahead, {0x13359de});

MS float* shadow_speed_limit(uint8_t* drv, float* out, const float* v, const float* t, float lenS, float h) {
  ts::ShadowCall s("SpeedLimit", drv);
  Vec3 p = msm2::Swing_SpeedLimit(s.d, s.env, s.vec(v), s.vec(t), lenS, h);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_speed_limit)>(0x1336440)(drv, out, v, t, lenS, h);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(SpeedLimit, 0x1336440, shadow_speed_limit, {0x1335a23});

MS float* shadow_swing_floor(uint8_t* drv, float* out, const float* v, const float* pos, const float* pc,
                             const float* piv, float tilt, float arc, float h) {
  ts::ShadowCall s("SwingFloor", drv);
  Vec3 p = msm2::Swing_SwingFloor(s.d, s.vec(v), s.vec(pos), s.vec(pc), s.vec(piv), tilt, arc, h);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_swing_floor)>(0x13366c0)(drv, out, v, pos, pc, piv, tilt, arc, h);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(SwingFloor, 0x13366c0, shadow_swing_floor, {0x1335a7b});

}  // namespace

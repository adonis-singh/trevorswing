#include <cstring>

#include "msm2/zip_target.h"

namespace msm2::zip {

void ContextFlagsPreAim(TargetingCtx& t, TargetingFlags& fl, const ContextInputs& in) {
  t.f23c = in.mover_716 == 0;
  t.f23d = in.htm && in.htm_387d0;
  uint8_t* raw = reinterpret_cast<uint8_t*>(&t);
  raw[0x248 - 0x40] = in.htm && in.htm_389b0;
  t.f245 = in.rt_down;
  t.f242 = (in.tracker_76f >> 5) & 1;
  fl.f1503f = in.aim_assist;
  t.f243 = in.cam_68;
  auto macro = [&](uint32_t mask) -> uint8_t { return (in.macro & mask) != 0; };
  t.f235 = macro(0x4);
  t.f237 = macro(0x4000);
  t.f238 = macro(0x10000);
  t.f239 = macro(0x40000);
  t.f23b = macro(0x80000);
  t.f23a = macro(0x100000);
  t.f234 = macro(0x10000000);
  t.f247 = macro(0x100);
  t.f236 = 0;
  if (t.f235) {
    std::memcpy(raw + (0x214 - 0x40), in.tracker_104, sizeof in.tracker_104);
    float c;
    std::memcpy(&c, raw + (0x224 - 0x40), 4);
    t.f236 = !(0.7f >= c);
  }
  if (t.f237) t.plane_n = in.mover_plane;
  if (t.f238) t.plane_n = {t.hero.r[2].x, t.hero.r[2].y, t.hero.r[2].z};
  t.f246 = in.lt_down && (t.f23c || t.f23b || t.f23a);
}

void ContextFlagsPostAim(TargetingCtx& t, const ContextInputs& in) {
  t.f23e = in.comp_b24b850;
  t.f23f = in.comp_b247140;
  t.f240 = in.comp_b247140 && (in.tracker_state == 2 || in.tracker_state == 4);
  t.f241 = in.comp_b242f10;
  t.f244 = in.htm && in.htm_38620;
}

}  // namespace msm2::zip

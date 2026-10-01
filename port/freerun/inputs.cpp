// HeroFreeRunTargeting inputs phase 0x109c800 / 0x109d230 (docs/re/abilities/free-run.md).
#include <algorithm>
#include <cstring>

#include "msm2/freerun.h"

namespace msm2::freerun {

void Inputs(FreeRunTargeting& h, InputWorld& w) {
  static const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const Mat4* m = w.frame();
  h.frame = m ? *m : kIdentity;

  h.stickDir = w.stick(kStickArgs, &h.stickMag);
  if (!(h.stickMag >= 0.01f)) h.stickDir = {h.frame.r[2].x, h.frame.r[2].y, h.frame.r[2].z};
  // ucomiss / jne: NaN reads as zero.
  const auto set = [](float v) { return v != 0.0f && v == v; };
  if (set(h.pointOverride.x) || set(h.pointOverride.y) || set(h.pointOverride.z))
    h.frame.r[3] = {h.pointOverride.x, h.pointOverride.y, h.pointOverride.z, 1.0f};

  const Mat3 c = w.camera();
  for (int i = 0; i < 3; ++i) h.camera.r[i] = {c.r[i].x, c.r[i].y, c.r[i].z, 0.0f};
  h.camera.r[3] = {0.0f, 0.0f, 0.0f, 1.0f};
  const XZ f = NormXZ_MaxZ0X(sf(h.camera.r[2].x), sf(h.camera.r[2].z));
  h.flatFwd = {float(f.x), 0.0f, float(f.z)};
  const XZ r = NormXZ_MaxZ0X(sf(h.flatFwd.z), -sf(h.flatFwd.x));
  h.flatRight = {float(r.x), 0.0f, float(r.z)};

  h.vel = w.velocity();
  if (LenXZ_MaxXZ(sf(h.vel.x), sf(h.vel.z)) >= sf(0.1f)) {
    const XZ v = NormXZ_MaxZ0X(sf(h.vel.x), sf(h.vel.z));
    h.velDir = {float(v.x), 0.0f, float(v.z)};
  } else {
    h.velDir = h.flatFwd;
  }

  uint32_t f7c4;
  h.flag114 = w.flags7c4(&f7c4) ? (f7c4 >> 8) & 1 : 0;
}

void InputsPhase(FreeRunTargeting& h, InputWorld& w) {
  if ((h.compFlags & 2) || !(h.compFlags & 1)) return;
  Inputs(h, w);
  const std::span<const Entry> p = w.paths();
  h.pathCount = std::min<uint32_t>(uint32_t(p.size()), kListCap);
  std::memcpy(h.paths, p.data(), sizeof(Entry) * h.pathCount);
}

}  // namespace msm2::freerun

// 0x12e8050 HeroStateJumpLocal::OnExit, 0x12d2f60 HeroStateFallLocal::OnExit.
#include <cstring>

#include "msm2/state_air_onexit.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

uint8_t& Byte(FallDriver& s, size_t off) { return reinterpret_cast<uint8_t*>(&s)[off]; }

// 0xf33050(trk, 0).
void TrackerClear770(TraversalTrackerExit& t, double now) {
  if (t.f770 & 2) t.f3fc = static_cast<float>(now);
  t.f770 &= 0xfd;
}

// 0xf2d500(trk, diveTime).
void TrackerDive(TraversalTrackerExit& t, float x, const SwingDiveExitConfig& c) {
  const float d = c.f103c - c.f1038;
  float k;
  if (fabs_bits(d) > F(0x38d1b717))  // 0.0001
    k = fmin_sse(fmax_sse((x - c.f1038) / d, 0.0f), 1.0f);
  else if (!(x >= c.f1038))
    k = 0.0f;
  else
    k = c.f1038 < x ? 1.0f : 0.5f;
  const float v = fmin_sse(fmax_sse(fmin_sse(c.f1028, k * c.f1044) - t.f398, 0.0f), 1.0f);
  t.f39c = fmax_sse(t.f39c, c.f1040);
  t.f398 = v + t.f398;
}

}  // namespace

void JumpDriverOnExit(FallDriver& s, uint32_t next, const AirExitObjects& o, AirOnExitEnv& env) {
  // 0x119f330 HeroStateBaseLocal::OnExit.
  if ((Byte(s, 0x138) & 1) && o.cacheD0) {
    *o.cacheD0 &= ~1u;
    Byte(s, 0x138) &= 0xfe;
  }
  if ((Byte(s, 0x138) & 2) && o.cacheD0) {
    *o.cacheD0 &= ~0x10000u;
    Byte(s, 0x138) &= 0xfd;
  }

  if (o.weaponD8) *o.weaponD8 = 0;
  if (next && !env.NextIsA(kClassJumpLocal)) env.DeactivateComponent(kClassMoveInputLock);
  if (s.f378) {
    env.TrickRewardExit();
    if (o.obj1b8) env.Obj1b8Exit();
  }
  if (o.graph48) *o.graph48 |= 2;
  if (next && !env.NextIsA(kClassJumpLocal) && o.cam1302) *o.cam1302 = 1;
  env.DeactivateComponent(kClassHeroStuckFallTracker);
  if (o.trk) TrackerClear770(*o.trk, env.Now());
  if (o.moverManager) env.MoverManagerExit();
  env.DeactivateHandle(s.h30c);
  if (s.f37b && env.MovingSurfaceRiderExit()) s.f37b = 0;
  if (!next) return;
  if (s.f37a && next == kClassWebZipLocal) {  // 0x113a610(tm, 0)
    const uint32_t three = 3;
    std::memcpy(o.tmAe0, &three, 4);
    o.tmAe0[4] = 0;
    return;
  }
  if (!env.NextIsA(kClassWingsuitGlideLocal)) env.WingsuitManagerExit();
}

void FallDriverOnExit(FallDriver& s, uint32_t next, const AirExitObjects& o, AirOnExitEnv& env) {
  JumpDriverOnExit(s, next, o, env);
  if (s.pitchSet && next) {
    if (s.dive) env.CameraShakerExit(next == kClassSwingLocal);
    if (s.pitchSet) {
      if (o.cam1302) {
        uint8_t blk[0x38];  // CameraPitchLimits_Init 0x105b370, then the Fall limits
        const uint32_t init[14] = {0x7149f2ca, 0x7149f2ca, 0x7149f2ca, 0x7149f2ca, 0x7149f2ca,
                                   0x7149f2ca, 0x7149f2ca, 0x7149f2ca, 0xbf800000, 0xbf800000,
                                   0xbf800000, 0xbf800000, 0,          0xffffffff};
        std::memcpy(blk, init, sizeof blk);
        const float lim[3] = {F(0x3f19999a), F(0x3ff33333), 0.0f};  // 0.6, 1.9, 0
        std::memcpy(blk + 0x20, lim, sizeof lim);
        blk[0x33] = 1;
        env.CameraPitchLimits(blk);
      }
      s.pitchSet = 0;
    }
  }
  if (!env.AbilityLocked(0x50) && env.Dodge1d30() != 0) env.DodgeContinue();
  if (s.f3b7 && o.surface && o.surface->active) {
    const Mat4& xf = o.actorXf ? *o.actorXf : Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    const Vec3 up{xf.r[2].x, xf.r[2].y, xf.r[2].z};
    env.LandingEvent(o.surface->f164, BasisFromDirPos(o.surface->pos, o.surface->dir, up));
  }
  if (s.diveTime > F(0x38d1b717) && next && o.trk) TrackerDive(*o.trk, s.diveTime, env.DiveExitConfig());
  const uint32_t h = s.f3bc;  // 0x29bd730(&drv+0x3bc)
  s.f3bc = 0;
  env.ReleaseHandle(h);
}

}  // namespace msm2::state

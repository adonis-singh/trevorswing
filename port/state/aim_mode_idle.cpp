// HeroStateAimModeIdle and TM +0x298 (docs/re/abilities/slingshot.md "Aim mode").
#include "msm2/state_aim_mode_idle.h"

namespace msm2::state {

namespace {

constexpr uint32_t kFacing = 0xb37847ee;
// 0xa019980 at run time.
constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

}  // namespace

bool TransitionAimModeIdle(const TransitionManager& tm, int32_t aimType, uint32_t anim, bool force, float stickMin,
                           uint32_t typeId, TmAimIdleEnv& env) {
  if (tm.f801 & 0x10) return false;
  if (aimType == 0) return false;
  if (tm.f7c4 >> 6 & 1) return false;
  if (tm.f84 & 4) return false;
  if (tm.f800 & 2) return false;
  if (env.CombatBlocks()) return false;
  // vcomiss stickMin, +0x7d4; jb: refused when stickMin < +0x7d4 or unordered.
  if (!force && !(sf(stickMin) >= sf(tm.f7d4))) return false;
  if (env.InAimModeIdle()) return false;
  IdleData d = MakeIdleData(typeId);
  if (anim) {
    d.flags |= 8;
    d.anim = anim;
  }
  return env.Request(d);
}

void AimModeIdleProcOnEnter(const IdleData& d, AimModeIdleProcEnv& env) {
  env.IdleOnEnter(d);
  env.CombatSet888(3);
  env.CombatAim(1);
}

void AimModeIdleProcOnExit(AimModeIdleProcEnv& env) {
  env.IdleOnExit();
  if (env.HasGraph()) {
    env.SetGraphRate(1.0f);
    if (env.Layer0Instance()) {
      env.InstFlag(0xe2e03384);
      env.InstFlag(0x4548da6);
      env.InstFlag(0x3b8958d4);
    }
  }
  if (env.HasCombat()) env.CombatAimEnd();
}

uint32_t AimModeIdleProcAnim(const IdleProc& p, int32_t mode, AimModeIdleProcEnv& env) {
  if (mode == 3 && p.anim != 0) return p.anim;
  if (env.WeaponFiring()) return 0x21fdeac3;
  if (env.IsClip(0xa75c7bf0)) return 0xa75c7bf0;
  return env.IsClip(0x3d19d259) ? 0x3d19d259u : 0xecb475a5u;
}

float AimModeIdleProcBlend(int32_t mode, float timeScale) {
  if (mode == 3) return 1.0f;
  return float(fmin_sse(fmax_sse(sf(timeScale), sf(0.1f)), sf(1.0f)));  // .rdata 0x52f7de8
}

float AimModeIdleProcRate(float timeScale, float stateScale) {
  const sf g = sf(timeScale) * sf(stateScale);
  if (!(g > sf(0.0f)) || g >= sf(1.0f)) return 1.0f;
  return float(sf(1.0f) / g);
}

void AimModeIdleDriverOnEnter(AimModeIdleDriver& d, const IdleData& data, AimModeIdleDriverEnv& env) {
  env.IdleOnEnter(data);
  d.combat = env.CombatHandle();
  env.TargetTick();
}

void AimModeIdleDriverMotion(const AimModeIdleDriver& d, float dt, AimModeIdleDriverEnv& env) {
  env.IdleMotion(dt);
  if (!env.CombatResolve(d.combat) || !env.CombatAction() || !env.ActionAims()) return;
  const Vec3 f = env.Vf24();
  env.MessageSet(kFacing, &f, 12);
}

bool AimModeIdleDriverTransitions(AimModeIdleDriverEnv& env) { return env.WeaponReady() && env.IdleTransitions(); }

bool AimModeIdleDriverExit(AimModeIdleDriverEnv& env) {
  if (!env.WeaponReady()) return false;
  if (env.TmRun()) return true;
  if (env.AimType() != 0) return false;
  if (!(sf(env.TimeInState()) > sf(1.0f))) return false;
  const uint32_t want = env.CombatStance() == 0 ? 0x26d562c7u : 0x99ffbd0du;
  const uint32_t anim = env.GraphHas(want) ? want : 0u;
  return env.TmIdle(anim);
}

Vec3 AimModeIdleDriverFacing(AimModeIdleFacingEnv& env) {
  Vec3 v = env.CameraFacing();
  bool found;
  const Mat4* cam = env.CameraActorMatrix(&found);
  if (found) {
    const Mat4& c = cam ? *cam : kIdentity;
    v = {c.r[2].x, c.r[2].y, c.r[2].z};
  }
  const Mat4* a = env.ActorMatrix();
  const Mat4& m = a ? *a : kIdentity;
  const sf ux = m.r[1].x, uy = m.r[1].y, uz = m.r[1].z;
  const sf d = (sf(v.x) * ux + sf(v.y) * uy) + sf(v.z) * uz;
  const sf y = sf(v.y) - d * uy;
  const sf x = sf(v.x) - d * ux;
  const sf z = sf(v.z) - d * uz;
  const sf big = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  Vec3 dir{float(x), float(y), float(z)};
  if (big > sf(0.0f)) {
    const sf inv = sf(1.0f) / big;
    const sf nx = x * inv, ny = y * inv, nz = z * inv;
    const sf len = SqrtSS((ny * ny + nx * nx) + nz * nz);
    const sf r = sf(1.0f) / len;
    dir = {float(r * nx), float(r * ny), float(r * nz)};
  }
  Vec3 b{m.r[2].x, m.r[2].y, m.r[2].z};
  if (env.Probe(dir, &b)) return b;
  return dir;
}

}  // namespace msm2::state

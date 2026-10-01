// Air tricks: TransitionAirTrick 0x1133780 and the HeroStateAirTrick2 processor (docs/re/abilities/air-tricks.md).
#include "msm2/abilities_air_tricks.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/state_air.h"

namespace msm2::abilities {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

bool Set(float x) { return x < F(0x7149f2ca) || x > F(0x7149f2ca); }  // ucomiss/jne against 1e30
bool NonZero(float x) { return x < 0.0f || x > 0.0f; }

// m * |(x, z) / m| with m = max(|x|, |z|); 0 when m is not positive.
float ScaledLenXZ(float x, float z) {
  const float m = fmax_sse(fabs_bits(x), fabs_bits(z));
  const float inv = 1.0f / m;
  const float xs = x * inv, zs = z * inv;
  const float r = std::sqrt(zs * zs + xs * xs) * m;
  return 0.0f < m ? r : 0.0f;
}

// 0x12ded50 JumpData_SetDirection with up (0, 1, 0): remove the component along up, normalise unless every
// |component| <= 0.01.
Vec3 PlaneDirUp(const Vec3& d) {
  const Vec3 n{0.0f, 1.0f, 0.0f};
  float dot = (d.x * n.x + d.y * n.y) + d.z * n.z;
  Vec3 p{d.x - dot * n.x, d.y - dot * n.y, d.z - dot * n.z};
  const float e = F(0x3c23d70a);
  return fabs_bits(p.x) > e || fabs_bits(p.y) > e || fabs_bits(p.z) > e ? Norm(p) : p;
}

Vec3 LoadVec3(const uint64_t* q, size_t byteOff) {
  Vec3 v;
  std::memcpy(&v, (const uint8_t*)q + byteOff, sizeof v);
  return v;
}

const TrickModeData& Chain(const AirTrickProcessor& p, const HeroTrickConfig& cfg) {
  const uint64_t off = p.chain - p.cfg;
  if (off < offsetof(HeroTrickConfig, up) || off + sizeof(TrickModeData) > sizeof cfg ||
      (off - offsetof(HeroTrickConfig, up)) % sizeof(TrickModeData)) {
    std::fprintf(stderr, "air tricks: chain %#llx is not a chain of config %#llx\n", (unsigned long long)p.chain,
                 (unsigned long long)p.cfg);
    std::abort();
  }
  return *(const TrickModeData*)((const uint8_t*)&cfg + off);
}

// 0x3676910.
void SetPhase(AirTrickProcessor& p, uint8_t v, TrickClipEnv& env) {
  const float t = env.StateClockNow();
  if (p.phase.value != v) p.phase.prev = p.phase.value;
  p.phase.flags |= 1;
  p.phase.time = t;
  p.phase.value = v;
}

// 0x12c3a20.
void SetClipVar(const AirTrickProcessor& p, TrickClipEnv& env) {
  if (!env.HasGraph()) return;
  static const uint32_t kVar[4] = {0x65982004, 0x0c3180de, 0x44bcda47, 0x6aa9f78d};
  env.SetClipVar((uint32_t)p.trick <= 7 ? kVar[p.trick & 3] : 0x09c66779);
}

// The clip in p.next is requested; its range key decides whether the next trick may cut it short.
void PlayNext(AirTrickProcessor& p, uint8_t phase, TrickClipEnv& env) {
  const uint64_t ent = env.Entity(env.RequestClip(p.next));
  const float r = env.Range(ent, kTrickRangeKey);
  p.next = 0;
  p.chainable = r < 0.0f || std::isnan(r);
  SetPhase(p, phase, env);
  p.lastTrick = p.trick;
}

}  // namespace

bool TransitionAirTrick(const state::TransitionManager& tm, const state::SwingJumpData& desc, float f9c, bool force,
                        uint8_t fa0, uint32_t typeId, AirTrickEnv& env) {
  if ((uint32_t)tm.f7c0 >> 5 & 1) return false;
  if (state::TmGet<uint32_t>(tm, kTmTrickBlock) >> 11 & 1) return false;
  if (!force && state::TmGet<uint8_t>(tm, kTmTrickRequested) == 0) return false;

  const Vec3 v = tm.heroVel;
  const float hspeed = Set(desc.f10) ? desc.f10 : ScaledLenXZ(v.x, v.z);
  const float vy = Set(desc.f14) ? desc.f14 : v.y;
  const float gravity = Set(desc.gravity) ? desc.gravity : env.HeroGravity();
  const float jumpGravity = Set(desc.jumpGravity) ? desc.jumpGravity : fmin_sse(env.HeroGravity(), 20.0f);
  const Vec3 f40 = LoadVec3(&desc.f40, 0);
  const Vec3 descDir = LoadVec3(&desc.f40, 0xc);

  Vec3 dir = tm.facing;
  if (NonZero(descDir.x) || NonZero(descDir.y) || NonZero(descDir.z)) {
    dir = descDir;
  } else if (ScaledLenXZ(v.x, v.z) > F(0x3c23d70a)) {
    float x = v.x, z = v.z;
    const float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
    if (m > 0.0f) {
      const float inv = 1.0f / m;
      const float zs = inv * z, xs = inv * x;
      const float k = 1.0f / std::sqrt(zs * zs + xs * xs);
      x = k * xs;
      z = k * zs;
    }
    dir = {x, 0.0f, z};
  }

  // 0x12c2aa0 on 0x12dec80 on 0x3674cd0.
  AirTrickData d;
  std::memset(&d, 0, sizeof d);
  d.typeId = typeId;
  d.size = 0xa4;
  d.jumpGravity = F(0x7149f2ca);
  d.minStartY = F(0xf149f2ca);
  d.f7c = -1.0f;
  d.f80 = -1.0f;
  d.f84 = F(0x7149f2ca);
  d.f88 = -1.0f;
  d.id = 0x3e;
  d.trk97 = 0xff;

  d.dir = PlaneDirUp(dir);
  d.f74 = tm.f7d4;
  d.type = 0x38;  // 0x12df2d0
  d.flags |= 1;
  d.id = (uint8_t)desc.f0c;
  d.f40 = f40;
  d.fa0 = fa0;
  d.vy = vy;
  d.hspeed = hspeed;
  d.gravity = gravity;
  d.jumpGravity = jumpGravity;
  d.f9c = f9c;
  return env.Request(d);
}

void TrickDirection(AirTrickProcessor& p, float dt, TrickDirEnv& env) {
  const int32_t old = p.dir;
  p.trickOn = env.TrickOn();
  const float mag = env.StickMag();
  const Vec3 s = env.Stick();
  const Vec3 c = env.CameraForward();

  float cx = c.x, cy = 0.0f, cz = c.z;
  const float m = fmax_sse(fmax_sse(0.0f, fabs_bits(c.z)), fabs_bits(c.x));
  if (m > 0.0f) {
    const float inv = 1.0f / m;
    const float ys = inv * 0.0f, zs = inv * c.z, xs = inv * c.x;
    const float k = 1.0f / std::sqrt((ys * ys + xs * xs) + zs * zs);
    cx = k * xs;
    cy = k * ys;
    cz = k * zs;
  }
  const float dot = (cy * s.y + s.x * cx) + s.z * cz;

  int32_t dir = 10;
  if (mag > 0.1f) {
    if (fabs_bits(dot) > F(0x3f333333)) {  // 0.7
      dir = dot < 0.0f ? 3 : 0;
    } else {
      const float cross = s.x * cz - s.z * cx;
      dir = (cross > 0.0f ? 0 : 1) + 1;
    }
  }
  if (p.f4e2 && p.dir == 10 && p.chainIdx == 10)
    dir = 8 + (env.JumpState() == 2);
  else if (dir == 10 && p.chain == 0)
    dir = 0;

  if (dir != p.dir) {
    const int32_t base = p.phase.value ? 4 : 0;
    if (dir <= 3) p.want = base + dir;
    else if (dir == 8 || dir == 9) p.want = dir;
    p.dir = dir;
  }
  p.dirTime = dir == old && dir != 10 ? dt + p.dirTime : 0.0f;
}

static float OverrideTime(float r) { return r < F(0x38d1b717) ? F(0x7149f2ca) : r; }  // under 0.0001 -> 1e30

uint32_t TrickOverrideClip(int32_t trick, TrickOverrideEnv& env) {
  const uint64_t ent = env.Entity();
  if (!ent) return 0;
  const float t = float(sf(env.Phase(ent)) * sf(env.Duration(ent)));
  const float one = OverrideTime(env.Range(ent, kOverrideOneKey));
  const float two = OverrideTime(env.Range(ent, kOverrideTwoKey));
  const float dOne = fabs_bits(float(sf(t) - sf(one))), dTwo = fabs_bits(float(sf(t) - sf(two)));
  const TrickOverride o = env.Event(ent, dTwo >= dOne ? kOverrideOneKey : kOverrideTwoKey);
  return trick == 4 ? o.up : trick == 5 ? o.left : trick == 6 ? o.right : trick == 7 ? o.down : 0;
}

void ChainTrick(AirTrickProcessor& p, int32_t trick, const HeroTrickConfig& cfg, TrickClipEnv& env) {
  uint32_t clip = env.OverrideClip(trick);
  const TrickModeData* ch = p.chain ? &Chain(p, cfg) : nullptr;
  const TrickModeData::Trick* t = !ch                ? nullptr
                                  : trick == 4 ? &ch->up
                                  : trick == 5 ? &ch->left
                                  : trick == 6 ? &ch->right
                                  : trick == 7 ? &ch->down
                                               : nullptr;
  if (ch && clip == 0 && t) clip = t->name;
  if (clip) env.Event(0x2c38e1a9);
  if (ch) env.Event(0x8d92bc1b);
  p.next = t ? t->loop : 0;
  p.trick = trick;
  p.chainable = 0;
  if (!env.ClipValid(clip)) return;
  env.RequestClip(clip);
  SetPhase(p, 3, env);
  SetClipVar(p, env);
  env.Reward(env.Component(), p.chainIdx, p.trick);
  p.dirTime = 0.0f;
  env.Event(0x59718b4f);
}

void TrickClips(AirTrickProcessor& p, const HeroTrickConfig& cfg, TrickClipEnv& env) {
  if (p.chain == 0 && (uint32_t)p.want <= 9) {
    static const int32_t kOff[10] = {0x30, 0x1b0, 0x270, 0xf0, -1, -1, -1, -1, 0x330, 0x3f0};
    if (kOff[p.want] >= 0) {
      p.chain = p.cfg + kOff[p.want];
      if (p.chain) p.chainIdx = p.want;
    }
  }
  const bool graph = env.HasGraph();
  const uint64_t comp = env.Component();
  if (!graph || !comp) return;

  const uint8_t ph = p.phase.value;
  if (p.chain && ph == 0) {
    const TrickModeData& ch = Chain(p, cfg);
    p.next = ch.pose;
    p.trick = p.want;
    p.chainable = 0;
    if (env.Entity(env.RequestClip(ch.intoPose))) {
      SetPhase(p, 1, env);
    } else {
      PlayNext(p, 2, env);
    }
    SetClipVar(p, env);
    env.Reward(comp, p.chainIdx, p.trick);
    return;
  }
  if (ph == 1 || ph == 3) {
    if (p.chainable && p.want != p.trick && p.trickOn) {
      p.lastTrick = p.trick;
      ChainTrick(p, p.want, cfg, env);
      return;
    }
    if (env.ClipDone()) PlayNext(p, ph == 1 ? 2 : 4, env);
  } else if (ph == 2 || ph == 4) {
    if (p.chainable && p.want != p.lastTrick && p.trickOn) ChainTrick(p, p.want, cfg, env);
  }
}

bool AirTrickCheckTransitions(AirTrickLocal& d, AirTrickCheckEnv& env) {
  if (env.Vf35()) return true;
  if (env.Chainable()) {
    if (env.JumpChecks()) return true;
    if (!(0.05f >= d.f3b8)) {
      d.land = 0;
      return env.Vf29();
    }
  } else {
    if (env.WebZip(d.j.type == 0x11 ? 0x10 : 0, d.j.type)) return true;
    if (env.Tm130() || env.Tm128() || env.SwingCorner() || env.PointLaunch()) return true;
  }
  if (!env.HasMover()) return false;
  const float p = env.ProcessorVf28();
  const float h = env.Height();
  const float land = env.LandHeight();
  if (h >= 4.0f && p >= 0.25f) return false;
  if (env.JumpChecks()) return true;
  d.land = !(h >= land) && F(0x38d1b717) > d.f3b8;  // 0.0001
  return env.Vf29();
}

// CameraTargetBlender lead blend toward `to` over `dur` (0x3333f10 / 0x3333eb0); `snap` is the lead set when
// dur < 0.001.
void LeadBlend(camera::CameraTargetBlender& b, float to, float snap, float dur) {
  b.lead_from = b.lead;
  b.lead_to = to;
  if (dur >= F(0x3a83126f)) {  // 0.001
    b.lead_t = 0.0f;
    b.lead_rate = 1.0f / dur;
  } else {
    b.lead = snap;
    b.lead_t = 1.0f;
    b.lead_rate = 1.0f;
  }
}

void AirTrickEnterTail(AirTrickLocal& d, const AirTrickData& t, AirTrickEnterEnv& env) {
  auto put = [&](uint32_t off, auto v) { std::memcpy((uint8_t*)&d + off, &v, sizeof v); };
  const float s = t.hspeed;
  put(0x15c, Vec3{s * t.dir.x, s * t.dir.y, s * t.dir.z});
  put(0x363, uint8_t{1});
  d.f3bd = t.fa0;
  if (const uint32_t* e = env.Entity()) d.entity = *e;
  env.Htm76e() |= 0x10;
  if (camera::CameraTargetBlender* b = env.TargetBlender()) {
    const float v = 3.0f;  // 0x3333f10(b, v, 2.0)
    LeadBlend(*b, v > 0.0f ? v : 0.0f, v, 2.0f);
  }
  if (d.f3bd) env.CameraCd8() = 1;
}

void AirTrickExitTail(const AirTrickLocal& d, AirTrickExitEnv& env) {
  if (env.HasTracker()) {
    env.Tracker76e() &= 0xef;
    if (const float* cfg = env.SwingConfig1098()) {  // 0xf330b0
      const float v = *cfg, a = v * 0.5f;
      const float m = a > F(0x3dcccccd) ? a : F(0x3dcccccd);  // 0.1
      const float w = m > v ? m : v;
      float* t = env.Tracker310();
      t[1] = w;
      t[2] = w;
      t[0] = m;
    }
  }
  if (env.HasCamera()) {
    if (d.f3bd) env.CameraCd8() = 0;
    if (camera::CameraTargetBlender* b = env.TargetBlender()) LeadBlend(*b, 12.0f, 12.0f, 1.5f);  // 0x3333eb0(b, 1.5)
  }
  if ((uint8_t)env.TrickModeSetting() == 1 && env.TmB00()) {  // 0x1136170(tm, 0)
    env.TmB00() = 0;
    env.TmAf8() = 0;
  }
}

void AirTrickOnEnter(AirTrickLocal& d, const AirTrickData& t, state::JumpEnterEnv& jump, AirTrickEnterEnv& env) {
  static_assert(sizeof(state::FallDriver) == sizeof(AirTrickLocal));
  state::FallDriver s;
  state::FallData fd{};
  std::memcpy(&s, &d, sizeof s);
  std::memcpy(&fd, &t, sizeof t);
  state::JumpOnEnter(s, fd, jump);
  std::memcpy(&d, &s, sizeof s);
  AirTrickEnterTail(d, t, env);
}

bool AirTrickLeave(const AirTrickLocal& d, int32_t trickDir, uint32_t fallAnim, AirTrickFallEnv& env) {
  auto at = [&](uint32_t off, auto v) {
    std::memcpy(&v, (const uint8_t*)&d + off, sizeof v);
    return v;
  };
  const uint32_t landAnim = d.fallAnim ? d.fallAnim : 0xaeed5231;
  const uint32_t landAnim2 = d.fallAnim2 ? d.fallAnim2 : 0x1fc77309;
  const Vec3 vel = env.Velocity();
  state::FallRequest r = state::DefaultFallRequest();
  r.minStartY = d.j.startY;
  r.anim = d.land ? landAnim : fallAnim;
  r.f08 = d.land ? landAnim2 : 0;
  r.f58 = d.j.type;
  r.flags98 = (r.flags98 & 0xf9) | (at(0x364, uint8_t{}) & 1) << 1;
  r.f60 = at(0x254, 0.0f);
  r.f74 = at(0x180, Vec3{});
  r.jumpGravity = env.HeroGravity();
  r.flags98 = (r.flags98 & 0xbf) | (at(0x373, uint8_t{}) & 1) << 6;
  r.flags99 = (r.flags99 & 0xf8) | (d.f3bd & 1) << 2 | (trickDir == 3 ? 2 : 0);
  if (d.land) {
    r.flags99 |= 8;
    const Vec3 n = env.LandNormal();
    const float e = F(0x3c23d70a);
    if (fabs_bits(n.x) > e || fabs_bits(n.y) > e || fabs_bits(n.z) > e) {
      Vec3 v = n;
      const float m = fmax_sse(fmax_sse(fabs_bits(n.y), fabs_bits(n.z)), fabs_bits(n.x));
      if (m > 0.0f) {
        const float k = 1.0f / m;
        const float y = n.y * k, z = k * n.z, x = n.x * k;
        const float k2 = 1.0f / std::sqrt((y * y + x * x) + z * z);
        v = {k2 * x, k2 * y, k2 * z};
      }
      r.dir = v;
    } else if (const ActorXform* xf = env.Xform()) {
      const float k = xf->scale > 0.0f ? 1.0f / xf->scale : 0.0f;
      r.dir = {k * xf->fwd.x, k * xf->fwd.y, k * xf->fwd.z};
    } else {
      r.dir = {0.0f, 0.0f, 1.0f};
    }
  }
  if (!env.Fall(vel, r)) return false;
  if (d.land) env.LandedEvent();
  env.AfterFall();
  return true;
}

bool JumpTrickSlot(uint32_t jumpType, float gravity, float procVf28, float timeInState, float moverHeight, uint8_t fa0,
                   TrickSlotEnv& env) {
  if (!(procVf28 >= F(0x3f266666))) return false;     // 0.65
  if (!(timeInState >= F(0x3d4ccccd))) return false;  // 0.05
  if (4.0f > moverHeight) return false;
  state::SwingJumpData desc;
  desc.f0c = jumpType;
  desc.gravity = gravity;
  return env.AirTrick(desc, 0.0f, false, fa0);
}

bool TrickPoseRate(const AirTrickProcessor& p, float* rate) {
  if (((uint8_t)(p.phase.value - 2) & 0xfd) != 0) return false;
  const float k = fmin_sse(fmax_sse((p.dirTime - 1.0f) * F(0x3ecccccd), 0.0f), 1.0f);  // 0.4
  *rate = k * F(0x3e4cccd0) + 1.0f;                                                 // 0.2
  return true;
}

float TrickPhaseAge(const AirTrickProcessor& p, float clockNow) { return fmax_sse(clockNow - p.phase.time, 0.0f); }

namespace {
void SetFallAnim(AirTrickProcessor& p, const TrickEvent& e) {
  p.fallAnim = e.fallAnim;
  uint8_t& f475 = reinterpret_cast<uint8_t*>(&p)[0x475];
  f475 = (uint8_t)(((uint8_t)(e.flag << 5) ^ f475) & 0x20) ^ f475;
}
}  // namespace

void TrickTransitionOn(AirTrickProcessor& p, const TrickEvent& e, float phaseAge) {
  if (e.suppressed || !(phaseAge > F(0x3dcccccd))) return;
  p.chainable = 1;
  SetFallAnim(p, e);
}

void TrickTransitionOff(AirTrickProcessor& p, const TrickEvent& e, float phaseAge) {
  if (e.suppressed || !(phaseAge > F(0x3dcccccd))) return;
  p.chainable = 0;
}

void TrickSetToFall(AirTrickProcessor& p, const TrickEvent& e) { SetFallAnim(p, e); }

}  // namespace msm2::abilities

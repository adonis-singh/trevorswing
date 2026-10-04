// HeroStateFall processor activation, OnEnter and OnExit (docs/re/swing-state-machine.md, "HeroStateFall processor").
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "msm2/state_fall_proc.h"

namespace msm2::state {
namespace {

constexpr uint32_t kAirHeadAim = 0xc10f3dee;  // crc32_name("Air_HeadAim"), 0x307b620

}  // namespace

void JumpOnEnter(FallProc& p, const FallEnterData& d, const FallGlobals& g, FallProcEnv& env, const JumpClass& c) {
  p.stateFlags |= 4;  // 0x3673ab0 State::OnEnter
  p.stateE9 = d.f21;
  FallMover& m = env.Mover();
  m.flags77c |= 0xa0;
  m.flags154 |= 0x1000000;
  p.type = d.type;
  p.subtype = d.subtype;
  p.flags474 &= ~0x10;
  p.flags474 = (p.flags474 & ~0x20) | (env.TypeF3c960(p.type) << 5);
  uint8_t f = (p.flags475 & ~1) | ((p.flags475 & 1) || (d.f9a & 1));
  f = (f & ~2) | (((d.flags >> 9) & 1) << 1);
  f = (f & ~4) | (((d.flags >> 10) & 1) << 2);
  p.flags475 = f;
  if ((d.flags >> 10) & 1) {
    if (uint64_t o = env.Cache1d8()) p.flags475 = (p.flags475 & ~8) | (env.Obj10b5220(o) << 3);
    env.Subscribe(p, 0xba7e748, 0x10001);
    env.Subscribe(p, 0xba7e750, 0x10001);
  }
  uint8_t* ev = env.Event({0x2903bc21, 0, 1, 0.0f, 0.0f}, env.ActorHandle());
  auto orFlags = [&](uint64_t bit) {
    uint64_t v;
    std::memcpy(&v, ev + 8, 8);
    v |= bit;
    std::memcpy(ev + 8, &v, 8);
    std::memcpy(&v, ev + 0x18, 8);
    v |= bit;
    std::memcpy(ev + 0x18, &v, 8);
  };
  std::memcpy(ev + 0x138, &p.type, 4);
  orFlags(0x200);
  std::memcpy(ev + 0x13c, &p.subtype, 4);
  orFlags(0x400);
  if (p.type - 0x1c <= 2 || p.type == 0x22) {
    ev[0x140] = 1;
    orFlags(0x800);
  }
  if (p.type - 0xb <= 1) {
    ev[0x141] = 1;
    orFlags(0x1000);
  }
  if (env.TypeF3c920(p.type)) {
    ev[0x142] = 1;
    orFlags(0x2000);
  }
  if (!env.FindComponent(0xb1f3cd0)) env.CreateStatsComponent(d.type);
  if (d.flags & 2) {
    env.TmF828();
    env.WeaponC8();
  }
  if (env.TmF810()) env.WeaponD8();
  if (const FallAnimInstance* e = env.Instance(env.LayerHandle())) {
    env.AnimIflag2(e, 0xe2e03384);
    env.AnimIflag2(e, 0x6db5aa73);
    env.AnimIflag(e, 0x9cd7d442);
    env.AnimIflag(e, 0xe205dc76);
    env.AnimIflag(e, 0xe2320803);
    env.AnimIflag(e, 0xf8d44865);
  }
  env.AnimSetVarI(0x6db5aa73, env.AnimVarTable(d.trkArg));
  env.AnimSetBool(0xe205dc76, (d.flags >> 3) & 1);
  env.AnimSetBool(0xe2320803, (d.flags >> 4) & 1);
  if (d.animVar) env.AnimSetVarI(0xe2e03384, d.animVar);
  p.f3b8 = d.f3b8;
  p.f3bc = d.f3bc;
  p.vy = d.vy;
  p.fallTime = d.fallTime;
  p.dir = d.dir;
  if (!(fabs_bits(p.dir.x) > 0.0001f) && !(fabs_bits(p.dir.y) > 0.0001f) && !(fabs_bits(p.dir.z) > 0.0001f) &&
      0.0001f > d.f5c) {
    const Mat4& x = env.Transform();
    float s = env.TransformScaleZ();
    float k = s > 0.0f ? 1.0f / s : 0.0f;
    float z = k * x.r[2].z, y = k * x.r[2].y, xx = k * x.r[2].x;
    p.dir = {xx, y, z};
  }
  float q = (p.dir.x * p.dir.x + p.dir.y * p.dir.y) + p.dir.z * p.dir.z;
  if (fabs_bits(1.0f - q) > 0.002f) p.dir = Norm(p.dir);
  p.f408 = 0.0f;
  p.vel = {0.0f, d.vy, 0.0f};
  p.f3e8 = 0.0f;
  p.f404 = 0.0f;
  float y = fmax_sse(env.Transform().r[3].y, d.peakY);
  p.peakY = y;
  p.fallDist = y;
  p.flags475 &= ~0x10;
  p.anim454 = d.anim;
  p.anim454 = c.vf40(p, d.anim, env);
  if (p.flags475 & 4) {
    uint32_t h = env.Anim28ce180(p.anim454, true);
    if (const FallAnimInstance* e = env.Instance(h)) {
      float v = env.Anim3257000(e, 0x8cfd8f70);
      if (v >= 0.0f && !(v >= 0.1f) && !(p.flags475 & 8)) {
        if (uint64_t o = env.Cache1d8()) {  // 0x12deef0(proc, 0)
          env.Obj10b46e0(o);
          p.flags475 |= 8;
        }
      }
    }
    env.Anim28cc150(h);
  }
  uint32_t lh = env.LayerHandle();
  const FallAnimInstance* e = c.vf46 ? env.Instance(lh) : nullptr;
  bool playing = e && e->hash == p.anim454;
  if (p.anim454 != 0 && ((p.flags475 & 1) || !playing)) {
    float v = d.f84;
    if (v < 1e30f || v > 1e30f) {
      env.AnimRestart(0);
      env.AnimSetVar(0x9d1aea3d, v);
    }
    const FallAnimInstance* cur = env.Instance(env.LayerHandle());
    uint32_t h = env.AnimRequest(p.anim454, d.f99 == 0 && cur ? 1.0f : 0.0f);
    e = env.Instance(h);
    p.anim450 = e ? p.anim454 : p.anim450;
  }
  env.CfgBegin(e);
  p.f3e8 = (float)env.FrameNow();
  p.webTimer2 = env.CfgFloat(0x430d2232);
  p.webTimer1 = -1.0f;
  if (const float* r = env.CfgEvent(0xc2b52c3b)) {
    uint64_t cfg = env.StartWebLineCfg();
    p.webTimer1 = r[2];
    p.webCfg = cfg;
  }
  if (playing) {
    float lim = e->f3f4 * e->f400;
    p.webTimer1 = p.webTimer1 < lim ? -1.0f : p.webTimer1;
  }
  uint32_t* gf = env.GraphFlags();
  *gf = (*gf & ~0x100u) | 4;
  p.flags474 = (p.flags474 & ~0x40) | (c.vf45 ? 0x40 : 0);
  if (e) {
    p.f3c0 = e->f400 * 0.5f;
    if (const float* r = env.CfgEvent(0x4ca735f3)) {
      bool peak = env.JumpPeakFlag();
      p.f3c0 = r[2];
      p.flags474 = (p.flags474 & ~0x40) | (peak ? 0x40 : 0);
    }
  } else {
    p.f3c0 = 0.5f;
  }
  p.f3c4 = env.CfgActor(0x85074850);
  if (p.f3c4 > 0.0f) p.flags474 |= 0x40;
  p.f3ec = env.CfgFloat(0xae16face);
  p.phaseLimit = env.CfgFloat(0xf7b9026f);
  p.f3c8 = env.CfgFloat(0xa47f1d9e);
  p.f3d0 = env.CfgFloat(0x30c3cdb8);
  p.flags474 = (p.flags474 & 0x7f) | (0.0f < p.phaseLimit ? 0x80 : 0);
  p.f3d4 = env.CfgFloat(0xbbdfd32d);
  p.f3d8 = env.CfgFloat(0xa47e6834);
  p.headAim = kAirHeadAim;
  p.leanAnim = 0x28d7c72d;
  p.trkState460 = -1;
  p.trkFlag464 = 0;
  p.leanStart = 0.0f;
  p.leanRate = 6.0f;
  p.leanBlend = 1.0f;
  p.lean = 0.5f;
  p.leanVel = 0.0f;
  if (p.type - 0xb <= 1 && p.subtype != 0x3e) {
    p.lean = env.AnimGetVar(0xf8d44865);
    p.leanVel = g.leanVel;
    if (uint64_t trk = env.CacheTracker()) {
      p.trkState460 = (int32_t)env.TrackerState(trk);
      p.trkFlag464 = env.TrackerFlag(trk);
    }
  }
  if (const float* r = env.CfgEvent(0xf02c7cd5)) {
    float t = env.StartLeansTime();
    p.leanBlend = 0.0f;
    p.leanStart = r[2];
    p.leanRate = t >= 0.001f ? 1.0f / t : 6.0f;
  }
  if (e && !(e->flags & 4) && !(0.0001f > p.vy) && p.type != 0xb) env.AnimSetRate(0.001f);
  env.AnimSetVar(0x1f45b9f2, 0.0f);
  env.AnimSetBool(0xebc4cc9b, false);
  if (uint32_t* c = env.Cache2d8()) *c = 2;
  env.JumpVf37();
  env.JumpVf42(p);
  env.ResetPredictor(p);
  JumpBaseVf20(p, g, env);
  uint64_t cfg = env.TraversalConfig();
  if (p.cfg480 && p.f490) std::abort();  // config release (0x29d8ab0, 0x29618e0) is not recorded
  p.f488 = ~0ull;
  p.cfg478 = cfg;
  uint64_t h = env.ConfigHandle(cfg);
  if (h == 0 || !env.ConfigLookup(h)) {
    p.cfg480 = 0;
  } else {
    std::abort();  // config resource subscription (0x29d8a00) is not recorded
  }
  env.Subscribe(p, 0xc2750c8, 0x10101);
}

void FallActivate(FallProc& p, FallProcEnv& env) {
  p.stateFlags |= 2;  // State::vf10 0x3673aa0
  p.procFlags = 0;
  p.cache = env.HeroPointerCache();
  env.Subscribe(p, 0xba45e08, 0x10101);
  env.MacroSet(0x20);
  env.Mover().flags154 |= 0x10;
  env.AnimSetVarI(0x4548da6, 0xfc9d388b);
  p.procFlags |= 0x41;
  p.flags474 = (p.flags474 & ~4) | 3;
  p.f3b8 = 0.0f;
  p.anim450 = 0;
  p.flags475 = (p.flags475 & 0xe0) | 0x20;
  p.f3bc = -1.0f;
  p.webCfg = 0;
}

void JumpBaseVf20(FallProc& p, const FallGlobals& g, FallProcEnv& env) {
  FallMover& m = env.Mover();
  if (!m.f460 || !(g.groundEps >= m.f444)) return;
  if (uint64_t o = env.Cache320()) env.LandType(o, 0, m.f424);
  (void)p;
}

void FallOnEnter(FallProc& p, const FallEnterData& d, const FallGlobals& g, FallProcEnv& env) {
  uint64_t trk = env.CacheTracker();
  if (d.trkState != -1) env.TrackerSetState(trk, d.trkState, d.trkArg, (d.flags >> 3) & 1);
  p.trkHandle = env.TrackerHandle(trk);
  p.landAnim = 0;
  p.f4b8 = 0.0f;
  p.f4bc = 0.0f;
  p.b4d0 = p.b4d1 = 0;
  p.trkState4a8 = -1;
  p.b4d2 = 0;
  p.f4c0 = 1e30f;
  p.anim4ac = d.anim4ac;
  p.anim4b0 = d.anim4b0;
  p.b4d4 = d.anim4ac != 0;
  p.b4d3 = 0;
  p.b4d5 = p.b4d6 = p.b4d7 = p.b4d8 = 0;
  p.f4c4 = 0.1f;
  p.f4cc = 1e30f;
  p.b4d9 = 0;
  p.msgDir = {0.0f, 0.0f, 0.0f};
  if (uint64_t c = env.FindComponent(0xb215ce0)) p.h4a0 = env.ComponentHandle(c);
  JumpOnEnter(p, d, g, env, kHeroStateFall);
  p.f498 = d.subtype;
  p.t4a4 = 0.0f;
  p.phaseLimit = -1.0f;
  if (d.enterEvent) env.Event({0xeb5bbab, 1, 0, 0.0f, 0.0f}, env.ActorHandle());
  p.f4c8 = env.CfgActor(0xde88296f);
  FallAnimSelect(p, false, -1, env);
  p.procFlags |= 0x20;  // 0x119e120
}

void JumpOnExit(FallProc& p, uint64_t next, const uint8_t* nextData, FallGlobals& g, FallProcEnv& env) {
  // 0x12dfb20 HeroStateJumpBase::vf13: StateProcessorBase::vf13 0x3674a80 calls vf18 (+0x90, empty).
  if (env.CacheA8()) env.MacroClear();
  FallMover& m = env.Mover();
  m.flags77c &= 0xefffff5fu;
  if (p.flags475 & 2) {
    env.PlatformRelease(env.Platform());
    p.flags475 &= ~2;
  }
  uint32_t* gf = env.GraphFlags();
  if (gf) *gf |= 0x104;
  if (gf && next) {
    bool rm = !env.IsA(next, 0xb245e90) || env.IsA(next, 0xb2464b0);
    for (uint32_t c : {0xb2429f0u, 0xb23ada0u, 0xb242c00u, 0xb2392e0u, 0xb242f10u, 0xb2547a0u})
      rm = rm || next == env.ClassInfo(c);
    if (rm) {
      for (uint32_t h : {p.leanAnim, p.headAim})
        if (const FallAnimInstance* e = env.AnimFindLayer(h)) {
          env.AnimRestart(e->slot);
          env.AnimRemove(h);
        }
    }
    if (p.flags475 & 0x20 && env.IsA(next, 0xb244ea0)) {
      uint32_t a;
      std::memcpy(&a, nextData + 0x2c, 4);
      if (a != p.anim450) env.AnimSetRate(0.01f);
    }
  }
  if (uint64_t c = env.FindComponent(0xc0db720)) env.SoundDeinit(c, g.soundId[0]);
  if (p.flags475 & 0x10) {
    env.Event({0x37356b17, 1, 0, 0.0f, 0.0f}, env.ActorHandle());
    p.flags475 &= ~0x10;
  }
  JumpBaseVf21(p, p.vy, next && env.IsA(next, 0xb24b330), g, env);
  if (!(0.0f > p.f3d4) && 0.0f < p.f3d8)  // vf43 0x12de710
    if (uint64_t cam = env.Cache108()) env.Camera105c6b0(cam, p.f468);
  for (uint32_t cls : {0xb1f3dd0u, 0xb1f3ec0u})
    if (uint64_t c = env.FindComponent(cls)) env.Component29ba570(c);
  if (env.Cache2e8()) env.Lines().ReleaseDelayed();
  if (p.flags475 & 8 && next) {
    uint16_t fl;
    std::memcpy(&fl, nextData + 0x94, 2);
    if (!(env.IsA(next, 0xb244ea0) && ((fl >> 10) & 1)))
      if (uint64_t o = env.Cache1d8()) {
        env.Obj10b4640(o);
        p.flags475 &= ~8;
      }
  }
  if (!next || next != env.ClassInfo(0xb244c70))  // vf38 0x12de0f0
    if (env.Cache168()) env.DodgeEnd();
}

void FallOnExit(FallProc& p, uint64_t next, const uint8_t* nextData, FallGlobals& g, FallProcEnv& env) {
  JumpOnExit(p, next, nextData, g, env);
  if (p.b4d5) env.Event({0x54595073, 1, 0, 0.0f, 0.0f}, env.ActorHandle());
}

}  // namespace msm2::state

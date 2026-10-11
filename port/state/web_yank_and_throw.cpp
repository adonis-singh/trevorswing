// HeroStateWebYankAndThrow vf10 / vf21 / vf22 / vf13 and its Local's vf10 / CheckTransitions from the disassembly
// (msm2/state_web_yank_and_throw.h).
#include <cstring>

#include "msm2/state_web_yank_and_throw.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
constexpr uint32_t kPerkClass = 0xb6b9bf0, kSturdyClass = 0xb6b7610;

// 0x2a3eea0's message: the entity word at +0x138, the two flag words OR 0x200.
void StampMessage(uint8_t* msg, uint32_t target) {
  st<uint32_t>(msg, 0x138, target);
  st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x200);
  st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x200);
}
}  // namespace

void AtInit(AndThrowProc& p, AndThrowEnv& env) {
  env.BaseInit();
  const uint8_t f2 = p.b[kAtFlags2];
  p.b[kAtFlags] &= 0xc0;
  st<uint32_t>(p.b, 0x360, 0), st<uint32_t>(p.b, 0x358, 0), st<uint64_t>(p.b, 0x38c, 0), st<uint32_t>(p.b, 0x34c, 0);
  st<uint32_t>(p.b, 0x310, 0);
  p.b[kAtFlags2] = uint8_t((f2 & 0xf5) | 0x10);
  st<uint32_t>(p.b, 0x348, 0xbf800000), st<uint32_t>(p.b, 0x350, 0x3f800000), st<uint32_t>(p.b, 0x364, 0x3f800000);
  st<uint64_t>(p.b, 0x368, 0x3f800000), st<uint32_t>(p.b, 0x378, 0x3f800000), st<uint32_t>(p.b, 0x37c, 0x3f800000);
  st<uint32_t>(p.b, 0x374, 0xbf800000);
  const uint32_t hero = env.HeroId();
  p.b[0x2fe] = uint8_t((p.b[0x2fe] & 0xf9) | 8);
  st<uint32_t>(p.b, 0x304, hero);
  p.b[kAtFlags] |= 0x80;
}

void AtPerkClips(AndThrowProc& p, AndThrowEnv& env) {
  env.BaseVf21();
  const uint8_t d = p.b[0x2ed];
  st<uint32_t>(p.b, 0x384, 0x20f58fe3), st<uint32_t>(p.b, 0x2d4, 0x39908058), st<uint32_t>(p.b, 0x388, 0x74e2cb33);
  p.b[kAtFlags] &= 0xbf;
  const uint32_t yankClass = (d & 2) ? 0x47a89bf8 : 0xc4e9885e;
  uint8_t t = uint8_t(~(d >> 2));
  const uint8_t b2ec = p.b[0x2ec];
  st<uint32_t>(p.b, 0x2d0, yankClass);
  t = uint8_t(t + t);
  t ^= b2ec;
  st<uint32_t>(p.b, 0x354, 0x5f20b9f2);
  t &= 2;
  st<uint32_t>(p.b, 0x394, 0);
  t ^= b2ec;
  const uint8_t f2 = p.b[kAtFlags2] & 0xfe;
  p.b[0x2ec] = t, p.b[kAtFlags2] = f2;
  const uint8_t* actor = ld<const uint8_t*>(p.b, kAtActor);
  if (f2 & 2) {
    if (const uint8_t* perk = env.FindComp(actor, kPerkClass)) {
      const bool air = (p.b[kAtFlags2] >> 3) & 1;
      bool done = false;
      if (ld<uint32_t>(p.b, kAtKind) == 0x13) {
        if (env.PerkYank(perk, air) != 0) st<uint32_t>(p.b, 0x2d4, env.PerkYank(perk, air));
        if (env.PerkThrow(perk, air) != 0) {
          st<uint32_t>(p.b, 0x354, env.PerkThrow(perk, air));
          done = true;
        }
      }
      if (!done) st<float>(p.b, 0x37c, env.PerkRate(perk));
    }
  }
  const uint8_t* cfg = env.HeroConfig();
  float speed;
  if (p.b[kAtFlags] & 2) {
    std::memcpy(p.b + 0x2ac, cfg + 0xc20, 4);
    speed = ld<float>(cfg, 0xc28);
  } else if (p.b[0x2ed] & 2) {
    std::memcpy(p.b + 0x2ac, cfg + 0xc38, 4);
    speed = ld<float>(cfg, 0xc40);
  } else {
    std::memcpy(p.b + 0x2ac, cfg + 0xc08, 4);
    speed = ld<float>(cfg, 0xc10);
  }
  st<float>(p.b, 0x378, speed);
  if (p.b[kAtFlags2] & 2) {
    if (const uint8_t* perk = env.FindComp(actor, kPerkClass)) st<float>(p.b, 0x378, env.PerkSpeed(perk));
  }
}

void AtEntryTail(AndThrowProc& p, AndThrowEnv& env) {
  uint8_t* graph = env.Graph();
  st<uint32_t>(graph, 0x74, (ld<uint32_t>(graph, 0x74) & ~0x100u) | 4);
  const uint32_t target = ld<uint32_t>(p.b, kAtTarget);
  uint32_t tag = 0x18c9caa8;
  bool found = false;
  if (const uint8_t* e = env.Entity(target)) {
    if (env.FindComp(e, 0xad6ec60)) tag = 0x40db7c52, found = true;
  }
  if (!found && (p.b[kAtFlags] & 8)) tag = 0x9d389f4d;
  env.GraphTag(0xb1486cf6, tag);
  StampMessage(env.PostMessage(0xd9a79ac8, env.HeroId()), target);
  env.Call12a76f0();
  env.Call12a6fe0();
  if (p.b[0x2ec] & 2) env.TailVf110();
  else if (p.b[kAtFlags] & 4) env.Tail129aa50();
  else env.TailVf118();
}

void AtOnExit(AndThrowProc& p, uint64_t next, AndThrowEnv& env) {
  env.BaseExit(next);
  if (uint8_t* graph = env.Graph()) st<uint32_t>(graph, 0x74, ld<uint32_t>(graph, 0x74) | 0x104);
  if (p.b[kAtFlags] & 0x20) {
    if (env.HasPose()) {
      env.PoseCall(0xa, 2);
      env.PoseCall(5, 2);
      env.PoseCall(6, 2);
    }
    p.b[kAtFlags] &= 0xdf;
  }
  env.ReleaseHandle(0x2f8);
  const uint8_t* actor = ld<const uint8_t*>(p.b, kAtActor);
  if (const uint8_t* perk = env.FindComp(actor, kSturdyClass)) env.SturdyOff(perk);
  const uint32_t target = ld<uint32_t>(p.b, kAtTarget);
  if (p.b[kAtFlags2] & 8) {
    if (env.Cache228()) env.Call10537b0();
  }
  if (!(p.b[kAtFlags] & 1)) StampMessage(env.PostMessage(0xe496d789, env.HeroId()), target);
  if (const uint8_t* x = env.Call2be4170()) env.Call2bd7490(x, target);
  if (env.Vf6()) env.CombatCameraOff();
  env.ReleaseHandle(0x2f4);
  env.ReleaseHandle(0x2f0);
  if (env.HasStance()) env.StanceClear();
  if ((p.b[kAtFlags2] & 2) && (p.b[kAtFlags2] & 8)) {
    if (env.HasMover()) env.MoverClearBits(0xffffff5f);
  }
}

void AtlInit(AndThrowLocal& l, AndThrowEnv& env) {
  env.LocalBaseInit();
  st<uint32_t>(l.b, 0x404, 0xffffffff), st<uint64_t>(l.b, 0x3f4, 0), st<uint32_t>(l.b, 0x3fc, 0), st<uint32_t>(l.b, 0x42c, 0);
  env.Init420(l.b + 0x420);
  l.b[0x430] = uint8_t((l.b[0x430] & 0xe3) | 0x22);
  st<uint64_t>(l.b, 0xf0, env.MessageClass("HeroStateWebYankAndThrowUpdate"));
  st<uint64_t>(l.b, 0xf8, env.MessageClass("HeroStateWebYankAndThrowAction"));
  uint32_t id = env.HeroId();
  l.b[0x412] = uint8_t((l.b[0x412] & 0xf9) | 8);
  st<uint32_t>(l.b, 0x418, id);
  id = env.HeroId();
  l.b[0x422] = uint8_t((l.b[0x422] & 0xf9) | 8);
  st<uint32_t>(l.b, 0x428, id);
  st<uint32_t>(l.b, 0x3ec, 0), st<uint64_t>(l.b, 0x408, 0);
}

bool AtlCheckTransitions(AndThrowLocal& l, const AtGlobals& g, AndThrowEnv& env) {
  if (env.ObjVf700()) return true;
  if (env.ObjVfC8(g.checkWindow)) return true;
  if (!env.Call108ac00()) {
    if (env.ObjVfF8()) return true;
  }
  const uint32_t b = env.SelfVf88();
  const uint8_t a = env.SelfVf80();
  if (env.ObjVf2a8(a, b, g.checkWindow)) return true;
  if (uint8_t(l.b[0x410] - 4) > 1) return false;
  bool skipVf = false;  // 0x12a2c12: straight to the transitions
  if (const uint8_t* e = env.Entity(ld<uint32_t>(l.b, 0x3ec)); e && !((ld<uint32_t>(e, 0x10) >> 10) & 1)) {
    if (l.b[0x430] & 4) {
      skipVf = true;
    } else if (const uint8_t* c = env.FindComp(e, 0xae90a30)) {
      if (c[0x18a] != 0) skipVf = true;
    }
  }
  if (!skipVf && env.ObjVfB0()) return true;
  return env.Transitions();
}

}  // namespace msm2::state

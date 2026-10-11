// HeroTransitionManager +0x268 0x110d4b0 (the web yank request) from the disassembly (msm2/state_web_yank.h). The data
// constructors (0x12b5220, 0x1299ea0, 0x129dc20, 0x1296500, 0x12b3690, 0x12b2110, 0x12769a0 on 0x12a6ee0 / 0x119e0f0)
// are the b() helpers below; bytes the constructors leave to the stack are zero here.
#include <cstring>

#include "msm2/state.h"
#include "msm2/state_web_yank.h"

namespace msm2::state {

namespace {

constexpr uint32_t kClassHitReact = 0xadf08f0, kClassHealth = 0xc21e6b0;
constexpr uint32_t kWebYankBot = 0xb513d2d6;

struct Data {
  uint8_t b[0xc0] = {};
  template <class T> void put(size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
  template <class T> T get(size_t off) const {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
  }
};

// WebLineLocation init 0x34d2b30 / 0x1160d50 at `off`: the handle and fields zero, +0x3c the attach index 0xffff.
void LocInit(Data& d, size_t off) { d.put<uint16_t>(off + 0x3c, 0xffff); }

// 0x12a6ee0: the base of the AndThrow / AndThrowDown / AirSlam / LiftAndSlam / Generic data (0x80 bytes).
Data Base80(uint32_t id) {
  Data d;
  TransitionDataInitBase(d.b);
  LocInit(d, 0x24);
  d.put<uint32_t>(0, id);
  d.b[4] = 0x80;
  return d;
}

uint32_t ActorId(const uint8_t* a) {  // 0x29ba730: the actor's id word (+8 low 11 bits << 20 | +0xc low 20 bits)
  uint16_t w;
  uint32_t v;
  std::memcpy(&w, a + 8, 2);
  std::memcpy(&v, a + 0xc, 4);
  return uint32_t(w & 0x7ff) << 20 | (v & 0xfffff);
}

// The flags the AndThrow-family data carries at +0x7d: bit 0 the line's side, bit 1 / 2 from the call's flags.
void Flags7d(Data& d, bool side, uint32_t flags, bool bit6) {
  uint8_t f = d.b[0x7d];
  if (side) f |= 1;
  if (flags & 8) f |= 2;
  if (bit6 && (flags & 0x40)) f |= 4;
  d.b[0x7d] = f;
}

}  // namespace

bool WebYankInfoIsThrow(const WebYankInfo& i, WebYankEnv& env) {
  if (i.desc2b8 && (env.DescHas(i.desc2b8, 0xec2adfff) || env.DescHas(i.desc2b8, 0x38ef69e))) return true;
  return i.desc2c8 && env.DescHas(i.desc2c8, 0x1111a067);
}

bool WebYankInfoIsSynced(const WebYankInfo& i, WebYankEnv& env) {
  if (i.desc2b8 && env.DescHas(i.desc2b8, 0x9656fe42)) return true;
  return i.desc2c8 && env.DescHas(i.desc2c8, 0xd684e308);
}

bool TransitionWebYank(const WebYankTm& tm, const uint8_t* owner, const uint8_t* target, const WebYankArgs& a,
                       const WebYankGlobals& g, WebYankEnv& env) {
  if (!target) return false;
  if ((tm.f7c4 >> 17) & 1) return false;
  const uint32_t stance = env.Stance();
  uint32_t flags = a.flags;
  const bool flag7 = (flags >> 7) & 1;  // r14b
  uint32_t kindSlot = uint32_t(a.kind);  // [rsp+0x3c]
  const uint32_t consumeKey = flag7 ? env.ButtonHash(7) : kWebYankBot;  // r12d
  uint32_t kind = uint32_t(a.kind);                                      // edi
  const uint32_t heroId = ActorId(owner);

  const uint64_t hitReact = env.FindComponent(target, kClassHitReact);
  if (hitReact) {
    if (a.kind == -1) {
      kind = env.ResolveKind(hitReact, (flags >> 2) & 1, &kindSlot);
    } else if (!env.PacketAccepts(hitReact, kind, heroId)) {
      kind = 0xa;
    }
    if (!env.KindOk(hitReact, heroId, kindSlot)) kind = 0xa;
  }
  bool forced = false;  // r15b: the kinds 0x5d / 0x8d are requested even when the reaction refuses them
  const uint64_t health = env.FindComponent(target, kClassHealth);
  if (health && (env.HealthDown(health) || ((env.HealthFlags(health) >> 1) & 1))) kind = 0xa;
  if (kind == 0xa && (kindSlot == 0x5d || kindSlot == 0x8d)) kind = kindSlot, forced = true;
  if ((flags & 0x10) && kind == 0xa) return false;

  env.LocNew(ActorId(target));
  WebYankInfo info{};
  env.InfoNew();
  const bool filled = !forced && hitReact && env.InfoFill(hitReact, kind, heroId, &info);
  bool ok = forced || filled;  // r15b
  if (!filled && kind == 0x12) flags |= 4, ok = true;

  const bool hasLoc = a.hasLocation;
  auto finish = [&](bool taken) {
    if (taken && !env.MachineLocked()) env.Consume(consumeKey);
    env.InfoDone();
    return taken;
  };
  const bool refused = (tm.f7c4 >> 18) & 1;

  // [cache+0x1c0] (HasHeld) is zero in these states: the originals' calls of 0x10c8e80 on it never run.
  if (!env.HasHeld() && ok) {
    if (kind == 0xd || kind - 0x11 <= 2) {
      if (!(flags & 3)) env.LocSetAttached(0);
      if (!((flags >> 1) & 1)) env.LocSetAttached(1);
    }
    if (g.f80b8 == 0 || (flags & 4)) {
      if (kind == 0x12) kind = 0xd;
    }
    const bool side = flags & 2;  // r15d
    if (kind == 0x12) {
      if (refused) return finish(false);
      Data d;
      TransitionDataInitBase(d.b);
      LocInit(d, 0x23);
      d.put<uint32_t>(0, g.idStruggle);
      d.b[4] = 0x7a;
      env.LocCopy(d.b + 0x23, hasLoc);
      d.b[0x63] = 1;
      d.b[0x79] = flag7;
      const Vec3 v = env.MoverVec();
      std::memcpy(d.b + 0x6c, &v, 12);
      if (side) d.b[0x78] = 1;
      if (env.Request(kClsWebYankStruggle, d.b)) return finish(true);
    }
    if (kind == 0x13 && !refused) {
      Data d = Base80(g.idAndThrow);
      d.put<uint64_t>(0x80, 8);
      d.put<uint32_t>(0x8c, 0x40a00000), d.put<uint32_t>(0x90, 0x41f00000), d.put<uint32_t>(0x94, 0x3e99999a);
      d.put<uint32_t>(0x98, 0x3f19999a), d.put<uint32_t>(0x9c, 0x40000000), d.put<uint32_t>(0xa0, 0x41a00000);
      d.put<uint32_t>(0xa4, 0x3e99999a), d.put<uint32_t>(0xa8, 0x3f666666), d.put<uint32_t>(0xac, 0x3f000000);
      d.b[4] = 0xb4;
      env.LocCopy(d.b + 0x24, hasLoc);
      d.put<uint32_t>(0x80, kind), d.put<uint32_t>(0x84, 0), d.put<uint32_t>(0x88, 0);
      d.put<uint32_t>(0x64, stance);
      d.b[0xb0] = (d.b[0xb0] & 0xfe) | flag7;
      Flags7d(d, side, flags, true);
      if (env.Request(kClsWebYankAndThrow, d.b)) return finish(true);
    }
    if (WebYankInfoIsThrow(info, env)) {
      bool taken;
      if (kind == 0x1d) {  // the same data as kind 0x13, without its bit 2
        Data d = Base80(g.idAndThrow);
        d.put<uint64_t>(0x80, 8);
        d.put<uint32_t>(0x8c, 0x40a00000), d.put<uint32_t>(0x90, 0x41f00000), d.put<uint32_t>(0x94, 0x3e99999a);
        d.put<uint32_t>(0x98, 0x3f19999a), d.put<uint32_t>(0x9c, 0x40000000), d.put<uint32_t>(0xa0, 0x41a00000);
        d.put<uint32_t>(0xa4, 0x3e99999a), d.put<uint32_t>(0xa8, 0x3f666666), d.put<uint32_t>(0xac, 0x3f000000);
        d.b[4] = 0xb4;
        env.LocCopy(d.b + 0x24, hasLoc);
        d.put<uint32_t>(0x80, kind), d.put<uint32_t>(0x84, 0), d.put<uint32_t>(0x88, 0);
        d.put<uint32_t>(0x64, stance);
        d.b[0xb0] = (d.b[0xb0] & 0xfe) | flag7;
        Flags7d(d, side, flags, false);
          taken = env.Request(kClsWebYankAndThrow, d.b);
      } else {
        Data d = Base80(g.idAndThrowDown);
        d.put<uint64_t>(0x80, 0x25);
        d.put<uint32_t>(0x8c, 0xbf800000);
        d.b[4] = 0x94;
        env.LocCopy(d.b + 0x24, hasLoc);
        d.put<uint32_t>(0x80, kind), d.put<uint32_t>(0x84, 0), d.put<uint32_t>(0x88, 0);
        d.put<uint32_t>(0x64, stance);
        d.b[0x90] = uint8_t(flag7 << 1) | (d.b[0x90] & 0xfd);
        Flags7d(d, side, flags, false);
        taken = env.Request(kClsWebYankAndThrowDown, d.b);
      }
      if (taken) return finish(true);
    }
    if (WebYankInfoIsSynced(info, env)) {
      Data d;
      TransitionDataInitBase(d.b);
      d.put<uint32_t>(0, g.idSyncedThrow);
      d.b[4] = 0x50;
      d.put<uint32_t>(0x38, 0x1b63de2e), d.put<uint32_t>(0x3c, 0x26);
      d.put<uint64_t>(0x44, 2), d.put<uint32_t>(0x40, 1);
      d.put<uint64_t>(0x24, env.EntityHandle(target));
      d.put<uint32_t>(0x3c, kind);
      d.put<uint64_t>(0x2c, uint64_t(tm.f784[0]) | uint64_t(tm.f784[1]) << 32);
      d.put<uint32_t>(0x34, tm.f784[2]);
      if (info.desc2c8 && env.DescHas(info.desc2c8, 0xd684e308)) {
        const uint8_t* s = info.desc2c8;
        std::memcpy(d.b + 0x40, s + 0xe0, 4);
        std::memcpy(d.b + 0x48, s + 0xe4, 4);
        uint32_t anim;
        std::memcpy(&anim, s + 0xdc, 4);
        if (anim == 0) std::memcpy(&anim, s + 0xac, 4);
        d.put<uint32_t>(0x38, anim);
      } else if (const uint8_t* s = info.desc2b8) {
        if (kind == 0x5b) {
          d.put<uint32_t>(0x40, 0), d.put<uint32_t>(0x48, 1);
        } else {
          d.put<uint32_t>(0x48, 2);
        }
        uint32_t anim, alt;
        std::memcpy(&anim, s + 0x54, 4);
        if (anim == 0) {
          std::memcpy(&alt, s + 0x34, 4);
          anim = alt ? alt : d.get<uint32_t>(0x38);
        }
        d.put<uint32_t>(0x38, anim);
      }
      if (env.Request(kClsSyncedThrow, d.b)) return finish(true);
    }
    if (kind == 9) {
      Data d = Base80(g.idAirSlam);
      env.LocCopy(d.b + 0x24, hasLoc);
      d.put<uint32_t>(0x64, stance);
      Flags7d(d, side, flags, false);
      if (env.Request(kClsWebYankAirSlam, d.b)) return finish(true);
    }
    if (kind == 0x8d) {
      Data d = Base80(g.idLiftAndSlam);
      env.LocCopy(d.b + 0x24, hasLoc);
      d.put<uint32_t>(0x64, stance);
      if (side) d.b[0x7d] |= 1;
      if (env.Request(kClsWebYankLiftAndSlam, d.b)) return finish(true);
    }
  }

  Data d = Base80(g.idGeneric);
  d.put<uint64_t>(0x80, 0);
  d.put<uint32_t>(0x89, 0);
  d.b[4] = 0x90;
  env.LocCopy(d.b + 0x24, hasLoc);
  d.put<uint32_t>(0x64, stance);
  d.b[0x8d] = a.byteArg;
  if (env.HasHeld()) d.put<uint32_t>(0x80, 0x56f1c641), d.put<uint32_t>(0x84, 0x885c162d);
  if ((flags >> 1) & 1) d.b[0x7d] |= 1;
  if (flags & 8) d.b[0x7d] |= 2;
  d.b[0x88] = (flags & 0x20) ? 0 : uint8_t(kind);
  return finish(env.Request(kClsWebYankGeneric, d.b));
}

}  // namespace msm2::state

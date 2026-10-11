// HeroStateWebYankAndThrow's OnEnter 0x1298330, message handler 0x12989c0, batch 0x1299db0 with 0x129b110 / 0x12a7930 and the yank base's
// 0x12a4ef0 / 0x12a5990 / 0x12a57c0 / 0x12a76f0 / 0x12a6fe0 from the disassembly (msm2/state_web_yank_and_throw_proc.h). Strict float arithmetic (sf).
#include <cstring>

#include "msm2/state_web_yank_and_throw_proc.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
// vcomiss a, b; jb: below, or unordered.
bool Below(sf a, sf b) { return !(a >= b); }

constexpr uint32_t kMeleeClass = 0xae90a30, kShotClass = 0xc241da0, kWamClass = 0xb21e790, kSturdyClass = 0xb6b7610, kMomentumClass = 0xb6b8110;
constexpr size_t kBlend = 0x360, kPressWindow = 0x358, kPressCount = 0x35c, kSpin = 0x348, kSpinRef = 0x374;
}  // namespace

void AtOnEnter(AndThrowProc& p, const uint8_t* data, const AtProcGlobals& g, AtProcEnv& env) {
  st<uint32_t>(p.b, 0x358, ld<uint32_t>(data, 0x88));
  st<uint32_t>(p.b, 0x35c, ld<uint32_t>(data, 0x84));
  const uint8_t al = p.b[kAtFlags2];
  p.b[kAtFlags2] = uint8_t(uint8_t((uint8_t(data[0xb0] << 2) ^ al) & 4) ^ al);
  std::memcpy(p.b + 0x320, data + 0x8c, 0x20);
  st<uint32_t>(p.b, 0x340, ld<uint32_t>(data, 0xac));
  env.BaseEnter(data);
  const uint32_t kind = ld<uint32_t>(data, 0x80);
  uint32_t id;
  if (kind == 0x13) {
    env.LocSetAttached(2);
    id = env.LocId1160180();
  } else {
    id = env.LocEntity();
  }
  st<uint32_t>(p.b, kAtTarget, id);
  if (const uint8_t* e = env.Entity(id)) {
    const uint8_t* mi = env.FindComp(e, kMeleeClass);
    const uint8_t* shot = env.FindComp(e, kShotClass);
    if (shot) {
      p.b[kAtFlags] |= 2;
      p.b[0x2ed] &= 0xfd;
      st<uint32_t>(p.b, 0x358, 0);
    } else if (mi) {
      p.b[0x2ed] &= 0xfd;
      if (mi[0x2a9] != 0) {
        p.b[kAtFlags] |= 0x10;
        st<uint32_t>(p.b, 0x358, 0);
      }
      if (env.Entity(ld<uint32_t>(mi, 0x254))) {
        p.b[kAtFlags] |= 2;
        st<uint32_t>(p.b, 0x358, 0);
      } else if (ld<uint32_t>(mi, 0x80) == 1) {
        p.b[kAtFlags] |= 4;
      } else if (ld<uint32_t>(mi, 0x80) == 2) {
        p.b[kAtFlags] |= 4;
        p.b[kAtFlags] |= 8;
      }
    }
  }
  std::memcpy(p.b + 0x314, p.b + 0x2c4, 8);
  std::memcpy(p.b + 0x31c, p.b + 0x2cc, 4);
  st<uint32_t>(p.b, 0x398, kind);
  const uint8_t a2 = p.b[kAtFlags2];
  const uint8_t cl = uint8_t(uint8_t((uint8_t(data[0x7d] >> 1) ^ a2) & 2) ^ a2);
  uint8_t dl = uint8_t(~uint8_t(cl >> 1));
  dl = uint8_t(dl << 4);
  dl = uint8_t(uint8_t((dl ^ cl) & 0x10) ^ cl);
  const bool notDefault = ld<uint32_t>(data, 0x64) != 0x28320e0e;
  p.b[kAtFlags2] = uint8_t((notDefault ? 8 : 0) | (dl & 0xf7));
  if (!(sf(0.0f) >= sf(ld<float>(p.b, 0x358)))) st<uint32_t>(p.b, 0x2f8, env.Call145fe00());
  const uint8_t* actor = ld<const uint8_t*>(p.b, kAtActor);
  if (const uint8_t* perk = env.FindComp(actor, kSturdyClass)) env.SturdyOn(perk);
  if (const uint8_t* perk = env.FindComp(actor, kMomentumClass)) env.MomentumOn(perk, ld<uint32_t>(p.b, kAtTarget));
  if (env.HasStance()) env.StanceSet();
  if ((p.b[kAtFlags2] & 2) && (p.b[kAtFlags2] & 8)) env.MoverSetBits(0xa0);
  const uint8_t* entity = env.Entity(ld<uint32_t>(p.b, kAtTarget));
  WebYankBaseSetup(p, entity, ld<uint32_t>(p.b, 0x398), env);
  env.SelfVfA8();
  env.SelfVfB0();
  if (kind == 0x13) {
    if (uint8_t* ev = env.LineEvent(0x144)) {
      uint8_t* loc = ev + 0x4c;
      if (env.LineEventQuery(loc, 0) != 1) env.LineEventAttach(loc, 0, 2);
    }
    if (uint8_t* ev = env.LineEvent(0x148)) {
      uint8_t* loc = ev + 0x4c;
      if (env.LineEventQuery(loc, 1) != 1) env.LineEventAttach(loc, 1, 2);
    }
  }
  env.RegisterHandler(0x129a780, g.handlerKey);
}

void AtHandleMessage(AndThrowProc& p, const void* msg, const AtProcGlobals& g, AtProcEnv& env) {
  if (env.MsgClassOf(msg) != env.MessageClass("HeroStateWebYankAndThrowTargetAction")) {
    WebYankBaseMessage(p, msg, env);
    return;
  }
  uint8_t handle[8];
  env.HandleInit(handle);
  uint32_t idx = 0;
  if (env.MsgLookup(msg, 0x98554e8c, &idx)) {
    if (env.MsgRead(msg, idx, handle, 8)) st<uint32_t>(p.b, 0x30c, env.HandleId(handle));
  }
  if (env.MsgLookup(msg, 0x4b3b1694, &idx)) env.MsgRead(msg, idx, p.b + 0x314, 0xc);
  if (env.MsgLookup(msg, 0x82665f99, &idx)) env.MsgRead(msg, idx, p.b + 0x310, 4);
  int32_t flagIdx = -1;
  if (env.MsgLookup(msg, 0x60b61c3a, &idx)) flagIdx = int32_t(idx & 0xff);
  if (!env.MsgPresent(msg, flagIdx)) return;
  const uint8_t* target = env.Entity(ld<uint32_t>(p.b, kAtTarget));
  if (!target) return;
  const uint8_t* wam = env.FindComp(target, kWamClass);
  if (!wam || sf(0.0f) >= sf(ld<float>(p.b, kSpin))) return;
  const sf time = env.GraphTime();
  const sf rate = env.GraphRate();
  sf x = 0.0f;
  if (rate > sf(0.0f)) x = fmax_sse((sf(ld<float>(p.b, kSpinRef)) - time) / rate, sf(0.0f));
  const sf v = (sf(ld<float>(p.b, kSpin)) - sf(ld<float>(p.b, kSpinRef))) + x;
  if (!(v > sf(0.0f))) return;
  const float fv = env.Call129a670(p);
  const sf step = Ramp(fv, 0.0f, g.quarterPi2);
  const sf blend = sf(g.one) - step * sf(g.carryScale);
  env.WamCarry(wam, float(v), float(blend));
}

void AtProcStep(AndThrowProc& p, float dt, const AtProcGlobals& g, AtProcEnv& env) {
  if (!(p.b[kAtFlags] & 0x40)) {
    const bool down = env.ButtonDown(0x6f08475b) || env.ButtonDown(0xb513d2d6) || env.ButtonDown(env.ButtonHash(7)) || env.ButtonDown(env.ButtonHash(8));
    if (!down) p.b[kAtFlags] |= 0x40;
  }
  const sf window = ld<float>(p.b, kPressWindow);
  if (!(window > sf(0.0f))) {
    st<uint32_t>(p.b, kBlend, 0x3f800000);
    return;
  }
  sf count = ld<float>(p.b, kPressCount), blend = g.minusOne;
  enum { kFrom263, kFrom269, kFrom279 } next;
  if (Below(count, sf(0.0f))) {
    next = kFrom263;
  } else if (count >= window) {
    next = kFrom269;
  } else if (!(p.b[kAtFlags2] & 4) && (p.b[kAtFlags] & 0x40)) {
    st<uint32_t>(p.b, kPressCount, 0xbf800000);
    next = kFrom279;
  } else {
    count = count + sf(dt);
    st<float>(p.b, kPressCount, float(count));
    next = kFrom263;
  }
  if (next == kFrom263) next = Below(count, sf(0.0f)) ? kFrom279 : kFrom269;
  if (next == kFrom269) blend = fmin_sse(fmax_sse(count / window, sf(0.0f)), sf(g.one));
  st<float>(p.b, kBlend, float(blend));
  const uint8_t* entity = env.Entity(ld<uint32_t>(p.b, kAtTarget));
  const sf b = ld<float>(p.b, kBlend);
  const bool neg = Below(b, sf(0.0f));
  const bool full = !Below(b, sf(g.one)) && int8_t(p.b[0x2fc]) >= 1;
  if (neg || full || !entity) env.WamUserEnd();
  else env.WamUserCarry(entity, env.LocId11606f0(p), float(b));
}

void AtBaseStep(AndThrowProc& p, float dt, AtProcEnv& env) {
  env.SelfVfD0(p, dt);
  env.SelfVfD8(p, dt);
  env.SelfVfF0(p);
  env.SelfVf108(p);
}

void AtBatch(AndThrowProc** list, int count, float dt, const AtProcGlobals& g, AtProcEnv& env) {
  for (int i = 0; i < count; i++) {
    AndThrowProc& p = *list[i];
    const uint8_t f = p.b[0x25];
    if ((f & 2) || !(f & 1)) continue;
    const float sdt = float(sf(dt) * sf(ld<float>(p.b, 0x18)));
    AtProcStep(p, sdt, g, env);
    AtBaseStep(p, sdt, env);
  }
}

void WebYankBaseInit(AndThrowProc& p, AtProcEnv& env) {
  env.InitProcessor();
  p.b[0x2ec] &= 2;
  p.b[0x2ed] = uint8_t((p.b[0x2ed] & 4) | 8);
  st<uint64_t>(p.b, 0x2a4, 0);
  p.b[0x2ee] &= 0xfe;
  st<uint32_t>(p.b, 0x2b0, 0);
  st<uint32_t>(p.b, 0x14c, 0);
  st<uint32_t>(p.b, 0x2ac, 0xbf800000);
  st<uint32_t>(p.b, 0x2b4, 0xbf800000);
  st<uint64_t>(p.b, 0x2d8, 0);
  st<uint32_t>(p.b, 0x2e4, 0xbf800000);
  st<uint32_t>(p.b, 0x2e0, 0);
  st<uint64_t>(p.b, 0x2b8, 0);
  st<uint32_t>(p.b, 0x2c0, 0);
}

void WebYankBaseLook(AndThrowProc& p, const AtProcGlobals& g, AtProcEnv& env) {
  env.LookYaw(g.minus180, g.plus180);
  env.LookPitch(g.minus90, g.plus90);
  env.LookDone();
  st<uint32_t>(p.b, 0x2d0, 0x47a89bf8);
  st<uint32_t>(p.b, 0x2d4, 0xcf7556d3);
  st<uint32_t>(p.b, 0x2d8, 0);
}

void WebYankBaseExit(AndThrowProc& p, AtProcEnv& env) {
  env.ExitBase();
  WebYankBaseLines(p, env);
  env.SelfVf138();
  if (env.HasObjA8()) env.ObjA8Vf58(0x400000);
  if (env.HasObj1f8()) env.Obj1f8Call1161330(3);
  if (env.Graph()) {
    env.GraphCall28cb150();
    env.GraphTag(0xc082b23, 0xb9161f1f);
  }
  for (uint32_t i = 0; i < ld<uint32_t>(p.b, 0x290); i++) {
    env.ReleaseHandle(0x140 + size_t(i) * 0x50);
    if (!env.SelfVf160() && p.b[0x14e + size_t(i) * 0x50] != 0) {
      env.SelfVf148(i, 1);
      p.b[0x14e + size_t(i) * 0x50] = 0;
    }
  }
  if ((p.b[0x2ed] & 1) && env.HasObj318()) env.Obj318End();
  if (env.Vf6()) env.CombatCameraOff();
}

void WebYankEntryMessage(AndThrowProc& p, AtProcEnv& env) {
  if (p.b[0x2ed] & 0x10) return;
  p.b[0x2ed] |= 0x10;
  const uint32_t hero = env.HeroId();
  uint8_t* msg = env.PostBaseMessage(0x38184121, hero);
  if (const uint8_t* e = env.Entity(env.LocEntity())) {
    if (env.FindComp(e, 0xad6ec60)) {
      msg[0x138] = 1;
      st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x200);
      st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x200);
    }
    if (env.FindComp(e, kMeleeClass)) {
      msg[0x139] = 1;
      st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x400);
      st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x400);
    }
    if (env.FindComp(e, 0xaeadbc0)) {
      msg[0x13a] = 1;
      st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x800);
      st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x800);
    }
  }
}

void WebYankEntryLines(AndThrowProc& p, AtProcEnv& env) {
  if (p.b[0x2ed] & 0x20) return;
  p.b[0x2ed] |= 0x20;
  if (const uint8_t* mgr = env.FindComp(ld<const uint8_t*>(p.b, kAtActor), 0xb21e980)) {
    uint32_t h = env.LineEventHandle(mgr, 0);
    if (env.HandleResolves(h)) {
      st<uint32_t>(p.b, 0x294, 0xbf800000);
      st<uint32_t>(p.b, 0x144, h);
      p.b[0x14c] = 1;
      p.b[0x14e] = 1;
    }
    if (!(p.b[0x2ec] & 2)) {
      h = env.LineEventHandle(mgr, 1);
      if (env.HandleResolves(h)) {
        st<uint32_t>(p.b, 0x29c, 0xbf800000);
        st<uint32_t>(p.b, 0x148, h);
        st<uint16_t>(p.b, 0x14d, 0x101);
      }
    }
    env.Call29ba570(mgr);
  }
  for (size_t off : {size_t(0x144), size_t(0x148)}) {
    const uint32_t h = ld<uint32_t>(p.b, off);
    if (h == 0) continue;
    const void* obj = env.HandleObject(h);
    const void* line = (obj && env.IsA(env.ObjClass(obj), 0xb21ea90)) ? obj : nullptr;
    env.SelfVf158(line);
  }
}

void WebYankBaseSetup(AndThrowProc&, const uint8_t* entity, uint32_t kind, AtProcEnv& env) {
  const uint32_t hero = env.HeroId();
  uint8_t* msg = env.PostBaseMessage(0x4fef3195, hero);
  if (int32_t(kind) == 0x13 || int32_t(kind) == 0xd) {
    msg[0x139] = 1;
    st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x400);
    st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x400);
    return;
  }
  if (!entity) return;
  if (env.FindComp(entity, 0xad6ec60)) {
    msg[0x138] = 1;
    st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x200);
    st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x200);
    return;
  }
  if (env.FindComp(entity, 0xaeadbc0)) {
    msg[0x13a] = 1;
    st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x800);
    st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x800);
    return;
  }
  if (env.FindComp(entity, kMeleeClass)) {
    msg[0x13b] = 1;
    st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x1000);
    st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x1000);
  }
}

void WebYankBaseLines(AndThrowProc& p, AtProcEnv& env) {
  for (uint32_t i = 0; i < ld<uint32_t>(p.b, 0x290); i++) {
    const uint8_t* e = env.Entity(env.LocEntityAt(0x100 + size_t(i) * 0x50));
    if (!e) continue;
    if (const uint8_t* c = env.FindComp(e, 0xb21c410)) {
      env.Call1011100(c);
      env.Call1010230(c, 5, 1);
    }
  }
}

void WebYankBaseMessage(AndThrowProc& p, const void* msg, AtProcEnv& env) {
  uint32_t idx = 0;
  if (env.MsgLookup(msg, 0xbcb74ebf, &idx)) env.MsgRead(msg, idx, p.b + 0x2b8, 0xc);
  HeroStateBaseMessage(msg, p, env);
}

void HeroStateBaseMessage(const void* msg, AndThrowProc& p, AtProcEnv& env) {
  uint32_t idx = 0, again = 0;
  bool first = false, second = false;
  if (env.MsgLookup(msg, 0xcb86ef8f, &idx)) {
    const int32_t at = env.MsgLookup(msg, 0xcb86ef8f, &again) ? int32_t(again & 0xff) : -1;
    first = env.MsgPresent(msg, at);
  }
  if (env.MsgLookup(msg, 0xb37847ee, &idx)) {
    int32_t at = -1;
    if (env.MsgLookup(msg, 0xb37847ee, &again)) at = int32_t(again & 0xff);
    second = env.MsgPresent(msg, at);
  }
  if (!first && !second) return;
  uint8_t flag = 0;
  if (env.MsgLookup(msg, 0x7a248ff0, &idx)) {
    if (env.MsgLookup(msg, 0x7a248ff0, &again)) env.MsgRead(msg, again, &flag, 1);
  }
  env.StateMessageApply(p, msg, flag);
}

}  // namespace msm2::state

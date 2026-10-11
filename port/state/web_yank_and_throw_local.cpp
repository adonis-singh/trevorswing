// HeroStateWebYankAndThrowLocal's OnEnter 0x12a28c0, OnExit 0x12a2c60, update 0x12a3070, batches 0x12a3920 / 0x12a3ae0 and their steps 0x12a9050 /
// 0x12a91e0 from the disassembly (msm2/state_web_yank_and_throw_local.h). The float arithmetic is strict (sf), in the operand order of the code.
#include <cstring>

#include "msm2/state_web_yank_and_throw_local.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
// vucomiss against 0 then jne: only an ordered, unequal value counts as nonzero.
bool NonZero(float f) { return f > 0.0f || f < 0.0f; }

constexpr uint32_t kProcClass = 0xb240010, kBaseClass = 0xb2404b0, kRiderClass = 0xc22cdf0, kWamClass = 0xb21e790, kMeleeClass = 0xae90a30,
                   kAirCombatClass = 0xb215ce0, kCushionClass = 0xae90720;
constexpr uint32_t kFieldDirection = 0xbcb74ebf, kFieldSnapFacing = 0x7a248ff0, kFieldTargetFlag = 0x60b61c3a;

// 0x3676910 StateValue set: the time source first, then the previous value, the "set" bit, the time and the value.
void SetState(uint8_t* o, uint8_t v, AtRunEnv& env) {
  const float t = env.StateClock(o);
  if (o[0] != v) o[1] = o[0];
  o[2] |= 1;
  st<float>(o, 4, t);
  o[0] = v;
}
// 0x3676890 StateValue age: max(now - set time, 0), a NaN gives 0.
float StateAge(const uint8_t* o, AtRunEnv& env) {
  const float set = ld<float>(o, 4);
  const sf now = env.StateClock(o);
  return float(fmax_sse(now - sf(set), sf(0.0f)));
}

// The rotation of a graph delta by the actor matrix's rows 0, 1, 2 in the three operand orders the code uses.
Vec3 DeltaFirst(const AtGraphMotion& m, const float* M) {  // phase < 2 (0x12a31d3 ..)
  const sf dx = m.delta.x, dy = m.delta.y, dz = m.delta.z;
  const sf x = (dy * sf(M[4]) + dx * sf(M[0])) + dz * sf(M[8]);
  const sf y = (dx * sf(M[1]) + dy * sf(M[5])) + dz * sf(M[9]);
  const sf z = (dx * sf(M[2]) + dy * sf(M[6])) + dz * sf(M[10]);
  return {float(x), float(y), float(z)};
}
Vec3 DeltaSecond(const AtGraphMotion& m, const float* M) {  // phase 4 and the rest (0x12a3322 ..)
  const sf dx = m.delta.x, dy = m.delta.y, dz = m.delta.z;
  const sf x = (dy * sf(M[4]) + dx * sf(M[0])) + dz * sf(M[8]);
  const sf y = (dy * sf(M[5]) + dx * sf(M[1])) + dz * sf(M[9]);
  const sf z = (dy * sf(M[6]) + dx * sf(M[2])) + dz * sf(M[10]);
  return {float(x), float(y), float(z)};
}
// 0x3129560: the vector turned about +Y by the angle.
Vec3 TurnY(const Vec3& v, float ang) {
  float s, c;
  SinCos(&s, &c, ang);
  const sf z = sf(v.z) * sf(c) - sf(v.x) * sf(s);
  const sf x = sf(v.x) * sf(c) + sf(v.z) * sf(s);
  return {float(x), v.y, float(z)};
}
}  // namespace

void AtlOnEnter(AndThrowLocal& l, const uint8_t* data, const AtRunGlobals& g, AtRunEnv& env) {
  l.b[kAtlFlags] &= 0xfe;
  env.LocalBaseEnter(l, data);
  if (ld<uint32_t>(data, 0x80) == 0x13) {
    env.LocSetAttached(l, 2);
    st<uint32_t>(l.b, kAtlTargetHandle, env.LocId1160180(l));
    const uint32_t second = env.LocEntity(l);
    st<uint32_t>(l.b, kAtlSecondHandle, second);
    if (second == ld<uint32_t>(l.b, kAtlTargetHandle)) st<uint32_t>(l.b, kAtlSecondHandle, 0);
  } else {
    st<uint32_t>(l.b, kAtlTargetHandle, env.LocEntity(l));
  }
  st<uint32_t>(l.b, 0x41c, ld<uint32_t>(data, 0x88));
  const uint8_t al = l.b[kAtlFlags];
  const uint8_t cl = uint8_t(uint8_t((al ^ data[0x7d]) & 4) ^ al);  // bit 2 from the data
  uint8_t dl = uint8_t(~uint8_t(cl >> 2));
  dl = uint8_t(dl << 5);
  dl = uint8_t(uint8_t((dl ^ cl) & 0x20) ^ cl);  // bit 5 = !bit 2
  const bool notDefault = ld<uint32_t>(data, 0x64) != 0x28320e0e;
  l.b[kAtlFlags] = uint8_t((notDefault ? 8 : 0) | (dl & 0xf7));
  if (notDefault) env.Call_afa480(l);
  env.Lock271f0(g.minusOne);
  env.Lock26ea0(0x200000);
  env.Wam104a980(4);
  env.Wam1047b20(0);
  env.SelfVfA0(l);
  const uint64_t sink = env.EventSink();
  const uint32_t hero = env.HeroId();
  env.PostTransition(sink, (l.b[kAtlFlags] & 4) ? 0xc1142241u : 0xeb8fabfbu, hero, "Hero::HeroStateWebYankAndThrowLocal::OnTransition");
}

void AtlOnExit(AndThrowLocal& l, const AtRunGlobals& g, AtRunEnv& env) {
  env.LocalBaseExit(l);
  env.Call_afa4a0(l);
  env.FxStart(l);
  if (env.HasCamObj()) env.CamEnd();
  if (env.HasWam()) env.WamEnd();
  if (env.HasLock()) env.LockEnd();
  const uint8_t* proc = env.Processor(l);
  if (!proc || (proc[0x39c] & 1)) {
    env.Call14595b0(ld<uint32_t>(l.b, 0x3e8), g.one);
  } else {
    env.ReleaseLocalHandle(0x3e8);
    const uint8_t* target = env.Entity(ld<uint32_t>(l.b, kAtlTargetHandle));
    if (target && !((ld<uint32_t>(target, 0x10) >> 10) & 1)) {
      env.ProcCall129a0f0(proc);
      const uint8_t* wam = env.FindComp(target, kWamClass);
      if (wam) const_cast<uint8_t*>(wam)[0x200] |= 0x40;  // the component's flag byte (the host hands out its bytes)
      if (const uint8_t* mi = env.FindComp(target, kMeleeClass)) {
        const uint32_t owner = ld<uint32_t>(mi, 0x208);
        const Vec3 zero{0.0f, 0.0f, 0.0f};
        if (owner == env.HeroId()) {
          const Vec3 tp = env.ComponentPosition(mi);
          const Vec3 hp = env.ActorPosition(l);
          const Vec3 d{float(sf(hp.x) - sf(tp.x)), float(sf(hp.y) - sf(tp.y)), float(sf(hp.z) - sf(tp.z))};
          Vec3 u = Norm(d);
          if (wam) {
            const Vec3 w = Norm(ld<Vec3>(wam, 0x178));
            if (NonZero(w.x) || NonZero(w.y) || NonZero(w.z)) u = w;
          }
          env.Launch(mi, env.HeroId(), zero, u);
        } else if ((proc[0x39c] & 0x10) && mi[0x2a9] == 0) {
          const Vec3 u{g.minusZero, g.minusOne, g.minusZero};
          env.Launch(mi, env.HeroId(), zero, u);
        }
      }
    }
  }
  if (env.HasEventBus()) {
    const uint64_t sink = env.EventSink();
    if (sink && !(l.b[kAtlFlags] & 4))
      env.PostDeinit(sink, env.HeroId(),
                     "void __cdecl Hero::HeroStateWebYankAndThrowLocal::StateDeinit(const class ComponentClassInfo *,const class StateTransitionDataBase *)");
  }
}

void AtlUpdate(AndThrowLocal& l, float dt, AtMsg* out, const AtRunGlobals& g, AtRunEnv& env) {
  const uint8_t* actor = ld<const uint8_t*>(l.b, 0x10);
  const uint8_t* proc = env.FindComp(actor, kProcClass);
  env.Entity(ld<uint32_t>(l.b, kAtlTargetHandle));  // 0x28a8970: the result is not used here
  const float* M = env.ActorMatrix();
  Vec3 facing{M[8], M[9], M[10]};  // the matrix's third row: 0x28c8f30's second argument
  Vec3 move{0.0f, 0.0f, 0.0f};
  uint8_t flag = 1;
  const float time = env.GraphTime();
  const int8_t phase = int8_t(l.b[kAtlPhase]);
  Vec3 scratch{0.0f, 0.0f, 0.0f};  // [rsp+0x40]: what the next branch left there (the z of the first branch is stale stack in the exe)
  if (phase < 2) {
    const AtGraphMotion mo = env.GraphMotion();
    move = DeltaFirst(mo, M);
    const Vec3 p = ld<Vec3>(l.b, kAtlPos);
    AtFacingDesc d{};
    d.pos = p, d.scale = g.facingScale, d.f10 = 0.0f, d.f14 = g.noEvent, d.zero = 0, d.one = 1;
    scratch.x = p.x, scratch.y = p.y;
    const sf dot = (sf(p.y) * sf(M[9]) + sf(p.x) * sf(M[8])) + sf(p.z) * sf(M[10]);
    d.sign = dot > sf(0.0f);
    env.GraphFacing(facing, d);
  } else if (phase == 4 && (NonZero(ld<float>(l.b, 0x388)) || NonZero(ld<float>(l.b, 0x38c)) || NonZero(ld<float>(l.b, 0x390))) && !(proc[0x39c] & 1)) {
    const float spin = ld<float>(l.b, 0x37c);
    if (sf(time) >= sf(spin)) {
      facing = ld<Vec3>(l.b, 0x388);
      flag = 0;
    } else {
      const AtGraphMotion mo = env.GraphMotion();
      move = DeltaSecond(mo, M);
      const float fv = env.ProcCall129a670(proc);
      const sf rate = env.GraphRate();
      const sf remain = sf(spin) - sf(time);
      const sf num = rate * sf(dt);
      sf frac = g.one;
      if (remain >= sf(g.minRemain)) frac = fmin_sse(fmax_sse(num / remain, sf(0.0f)), sf(g.one));
      facing = TurnY(facing, float(frac * sf(fv)));
      scratch = facing;
      if (sf(fv) > sf(0.0f) && (l.b[kAtlFlags] & 0x20) && !(l.b[kAtlFlags] & 0x10) && sf(time) >= sf(0.0f)) {
        l.b[kAtlFlags] |= 0x10;
        uint8_t v = (l.b[kAtlFlags] >> 4) & 1;
        AtMsg* m = env.MsgNew(env.MessageClass("HeroStateWebYankAndThrowTargetUpdate"));
        env.MsgField(m, kFieldTargetFlag, &v, 1);
        env.MsgSend(l, m);
        v = (l.b[kAtlFlags] >> 4) & 1;
        m = env.MsgNew(env.MessageClass("HeroStateWebYankAndThrowTargetAction"));
        env.MsgField(m, kFieldTargetFlag, &v, 1);
        env.MsgSendA(l, m);
      }
    }
  } else {
    const AtGraphMotion mo = env.GraphMotion();
    move = DeltaSecond(mo, M);
    facing = Rotate(facing, mo.rot);
    scratch = facing;
  }
  if (const uint8_t* target = env.Entity(ld<uint32_t>(l.b, kAtlTargetHandle))) {
    if (const uint8_t* wam = env.FindComp(target, kWamClass)) {
      const Vec3 pos = env.ActorPosition(l);
      scratch.x = pos.x, scratch.y = pos.y;  // vmovsd [rsp+0x40]
      const sf dx = sf(pos.x) - sf(ld<float>(wam, 0xd0)), dy = sf(pos.y) - sf(ld<float>(wam, 0xd4)), dz = sf(pos.z) - sf(ld<float>(wam, 0xd8));
      const sf d2 = (dy * dy + dx * dx) + dz * dz;
      if (!(d2 >= sf(g.nearSq))) {
        scratch = Norm(Vec3{float(dx), 0.0f, float(dz)});
        const sf k = g.pushSpeed;
        const sf sdt = dt;
        move.x = float((k * sf(scratch.x)) * sdt + sf(move.x));
        move.y = float((k * sf(scratch.y)) * sdt + sf(move.y));
        move.z = float((k * sf(scratch.z)) * sdt + sf(move.z));
      }
    }
  }
  if (l.b[kAtlFlags] & 8) {
    if (const uint8_t* ac = env.FindComp(actor, kAirCombatClass)) {
      float boost = 0.0f;
      if (env.AirCombatBoost(ac, &boost)) {
        sf y = move.y;
        if (sf(g.one) > sf(ld<float>(ac, 0xdc))) y = fmax_sse(y, sf(0.0f));
        move.y = float(y + sf(boost));
      }
    }
    if (const uint8_t* cc = env.FindComp(actor, kCushionClass)) move = env.Cushion(cc, scratch, dt, move);
  }
  env.MoveActor(move);
  if (l.b[0x381]) move = {0.0f, 0.0f, 0.0f};
  env.BaseUpdate(l, out, move, facing);
  env.MsgField(out, kFieldSnapFacing, &flag, 1);
}

void AtlPlatformStep(AndThrowLocal& l, float dt, AtRunEnv& env) {
  const uint8_t* actor = ld<const uint8_t*>(l.b, 0x10);
  const uint8_t* base = env.FindComp(actor, kBaseClass);
  const bool noHand = !(base && ((base[0x2ec] >> 1) & 1));  // 0x12a7520
  const uint8_t* rider = env.FindComp(actor, kRiderClass);
  const Vec3 pos = env.ActorPosition(l);
  const Vec3 p = env.PlatformPos(rider, pos, ld<Vec3>(l.b, kAtlPos));
  std::memcpy(l.b + kAtlPos, &p, sizeof p);
  AtMsg* m = env.MsgNew(ld<uint64_t>(l.b, 0xf8));
  env.SelfVfA8(l);
  env.SelfVfB0(l, dt, m);
  env.SelfVfA0(l);
  if (noHand) env.SelfVf98(l, false);
  env.MsgField(m, kFieldDirection, l.b + kAtlThrowVel, 0xc);
  env.MsgSendA(l, m);
}

void AtlKeepAliveStep(AndThrowLocal& l, float dt, const AtRunGlobals& g, AtRunEnv& env) {
  env.DriverUpdate(l, dt);
  if (!(sf(env.TimeSinceMessage(l)) > sf(g.sinceMessage))) {
    if (NonZero(env.TimeInState(l))) return;
  }
  AtMsg* m = env.MsgNew(ld<uint64_t>(l.b, 0xf0));
  env.MsgTarget(l, m);
  env.MsgKeepAlive(l, m, g.keepAliveTime);
  env.MsgField(m, kFieldDirection, l.b + kAtlThrowVel, 0xc);
  env.MsgSend(l, m);
}

void AtlBatchA(AndThrowLocal** list, int count, float dt, const AtRunGlobals& g, AtRunEnv& env) {
  for (int i = 0; i < count; i++) {
    AndThrowLocal& l = *list[i];
    const uint8_t f = l.b[0x25];
    if ((f & 2) || !(f & 1)) continue;
    const float sdt = float(sf(dt) * sf(ld<float>(l.b, 0x18)));
    const uint8_t* proc = env.FindComp(ld<const uint8_t*>(l.b, 0x10), kProcClass);
    uint8_t* state = l.b + kAtlPhase;
    if (proc[0x2fc] != state[0]) SetState(state, proc[0x2fc], env);
    const int8_t cur = int8_t(state[0]);
    if (cur == 3) {
      if (sf(StateAge(state, env)) > sf(g.effectDelay)) env.FxStop(l);
    } else if (cur == 4 || cur == 5) {
      const uint8_t b = l.b[0x412];
      l.b[0x412] = b & 0xfe;
      if (b & 1) {
        env.FxStart(l);
        env.SelfVf98(l, true);
      }
    }
    AtlPlatformStep(l, sdt, env);
    if (state[0] == 4 && sf(StateAge(state, env)) > sf(g.one)) env.WamRelease();
  }
}

void AtlBatchB(AndThrowLocal** list, int count, float dt, const AtRunGlobals& g, AtRunEnv& env) {
  for (int i = 0; i < count; i++) {
    AndThrowLocal& l = *list[i];
    const uint8_t f = l.b[0x25];
    if ((f & 2) || !(f & 1)) continue;
    AtlKeepAliveStep(l, float(sf(dt) * sf(ld<float>(l.b, 0x18))), g, env);
  }
}

}  // namespace msm2::state

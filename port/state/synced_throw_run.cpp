// HeroStateSyncedThrow's event step 0x1276d30, batch B's direction step 0x12767b0, SetThrow 0x1276a60 / 0x1276f10 and the Local's step
// 0x1277da0 from the disassembly (msm2/state_synced_throw_run.h).
#include <cstring>

#include "msm2/state_synced_throw_run.h"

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
Vec3 LdVec(const uint8_t* b, size_t off) { return ld<Vec3>(b, off); }
void FaceThrow(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env) {  // 0x1276f10
  const uint32_t target = ld<uint32_t>(p.b, 0x110);
  if (env.Entity(target)) {
    env.FaceEntity(env.Entity(target), g.faceBlend);
  } else {
    env.FaceDir(p.b + kStThrowDir, g.faceBlend);
  }
  if (const uint64_t m = env.Manager()) {
    env.FaceManager(m);
    env.ManagerOr2(m);
  }
}
}  // namespace

void StStepEvent(SyncedThrowProc& p, SyncedThrowRunEnv& env) {
  if (!(sf(env.TimeInPhase()) > sf(ld<float>(p.b, kStEventTime)))) return;
  st<uint32_t>(p.b, kStEventTime, 0x7149f2ca);
  const uint32_t target = ld<uint32_t>(p.b, kStTarget);
  const uint32_t kind = ld<uint32_t>(p.b, kStKind);
  const uint8_t* entity = env.Entity(target);
  env.AddHit(target, kind, env.HeroId());
  env.Call145a610(entity);
  uint8_t* msg = env.PostMessage(0x6dd404f7, env.HeroId());
  st<uint32_t>(msg, 0x138, target);
  st<uint64_t>(msg, 8, ld<uint64_t>(msg, 8) | 0x200);
  st<uint64_t>(msg, 0x18, ld<uint64_t>(msg, 0x18) | 0x200);
  if (kind == 0x37) env.PostMessage(0xfdaccd56, env.HeroId());
  else if (kind == 0x5b) env.PostMessage(0x429a6e23, env.HeroId());
  if (env.Vf6()) {
    if (const uint64_t c = env.CombatComp()) env.Call995b20(c, target);
  }
}

void StThrowDirection(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  const Vec3 dir = env.PlatformDir(env.ActorPosition(), LdVec(p.b, kStThrowDir));
  std::memcpy(p.b + kStThrowDir, &dir, 12);
  if (const uint64_t c = env.Modifier(); c && env.ModifierIsA(c, 0xc24e950)) {
    env.SetTravelDir(c, dir);
    return;
  }
  if (const uint64_t c = env.Modifier(); c && env.ModifierIsA(c, 0xc24e750)) {
    const Vec3 d = LdVec(p.b, kStThrowDir);
    const Vec3 pos = env.ActorPosition();
    const sf ten(g.pointDistance);
    env.SetAlignPos(c, {float(ten * sf(d.x) + sf(pos.x)), float(ten * sf(d.y) + sf(pos.y)), float(ten * sf(d.z) + sf(pos.z))});
  }
}

void StBatchB(SyncedThrowProc** list, int count, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  for (int i = 0; i < count; i++) {
    SyncedThrowProc& p = *list[i];
    const uint8_t f = p.b[0x25];
    if ((f & 2) || !(f & 1) || ld<uint32_t>(p.b, 0x110) != 0) continue;
    StThrowDirection(p, g, env);
  }
}

void StSetThrow(SyncedThrowProc& p, const uint8_t* entity, const float dir[3], const StRunGlobals& g, SyncedThrowRunEnv& env) {
  p.b[kStStarted] = 1;
  std::memcpy(p.b + kStThrowDir, dir, 12);
  if (entity) st<uint32_t>(p.b, 0x110, uint32_t(ld<uint16_t>(entity, 8) & 0x7ff) << 20 | (ld<uint32_t>(entity, 0xc) & 0xfffff));
  FaceThrow(p, g, env);
}

void StStep(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  Vec3 disp{0.0f, 0.0f, 0.0f};
  Vec3 heading = env.ActorFacing();
  const sf t(env.GraphTime());
  const sf f134(ld<float>(p.b, kStJumpStop));
  if (!(sf(0.0f) > f134)) {
    env.MoverOr(1u << 28);
    if (!p.b[kStAttached]) {
      if (t >= f134) {
        p.b[kStAttached] = 1;
        env.MoverOr(0xa0);
        env.PoseAttach();
      }
    } else {
      const sf end(ld<float>(p.b, kStJumpEnd));
      if (t >= (f134 + end) * sf(g.releaseFraction)) env.MoverAnd(~0x80u);
      if (t >= end) {
        p.b[kStAttached] = 0;
        st<uint32_t>(p.b, kStJumpEnd, 0xbf800000);
        st<uint32_t>(p.b, kStJumpStop, 0xbf800000);
        env.MoverAnd(0xffffff5f);
        env.PoseRelease();
      }
    }
  }
  const uint64_t sam = env.Sam();
  if (sam) {
    if (!p.b[0x121] && p.b[kStStarted] && env.IsPlaying(sam, ld<uint32_t>(p.b, kStTarget))) {
      const uint32_t mode = ld<uint32_t>(p.b, 0x144);
      const sf f130(ld<float>(p.b, kStJumpStart));
      if (mode == 1) {
        if (sf(env.GraphTime()) >= f130) {
          p.b[0x121] = 1;
          uint8_t desc[0x18] = {};
          st<float>(desc, 0, float(f130));
          float ev = env.EventTime(0x654cd1bc);
          if (!(ev >= 0.0f)) {
            ev = env.EventTime(0xf31c709e);
            if (!(ev >= 0.0f)) ev = env.ClipLength();
          }
          st<float>(desc, 4, ev);
          st<uint32_t>(desc, 8, ld<uint32_t>(p.b, 0x110));
          std::memcpy(desc + 0xc, p.b + kStThrowDir, 12);
          st<uint32_t>(p.b, 0x108, env.CreateModifier(0xc24e950, desc, sizeof desc));
          env.SamClearBa8(sam);
        }
      } else if (mode == 2) {
        if (sf(env.GraphTime()) >= f130) {
          p.b[0x121] = 1;
          uint8_t desc[0x1e] = {};
          const float ev1 = env.EventTime(0xf31c709e);
          st<float>(desc, 0, ld<float>(p.b, kStJumpStart));
          const float ev2 = env.EventTime(0x654cd1bc);
          float x = ev2 < 0.0f ? ev1 : ev2;
          if (!(x >= 0.0f)) x = env.ClipLength();
          st<float>(desc, 4, x);
          st<uint32_t>(desc, 8, ld<uint32_t>(p.b, 0x110));
          st<float>(desc, 0x18, ev1);
          if (!env.Entity(ld<uint32_t>(p.b, 0x110))) {
            const Vec3 d = ld<Vec3>(p.b, kStThrowDir);
            const Vec3 pos = env.ActorPosition();
            desc[0x1c] = 1;
            const sf ten(g.pointDistance);
            st<float>(desc, 0xc, float(ten * sf(d.x) + sf(pos.x)));
            st<float>(desc, 0x10, float(ten * sf(d.y) + sf(pos.y)));
            st<float>(desc, 0x14, float(ten * sf(d.z) + sf(pos.z)));
          }
          st<uint32_t>(p.b, 0x108, env.CreateModifier(0xc24e750, desc, sizeof desc));
        }
      }
    }
    env.Motion(sam, env.HeroId(), &disp, &heading);
  }
  env.Call0f0cb50(disp);
  if (env.Check1458ce0()) {
    disp.x = 0.0f, disp.z = 0.0f;
    if (!p.b[kStAttached]) disp.y = 0.0f;
  }
  env.MoverMove(disp, heading);
}

void StSetupManager(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  if (const uint64_t sam = env.Sam()) env.Call29ba570(sam);
  const uint32_t anim = ld<uint32_t>(p.b, kStAnim);
  uint32_t handle = 0;
  const uint64_t manager =
      env.CreateManager(anim, ld<uint32_t>(p.b, 0x13c), ld<uint32_t>(p.b, 0x140), ld<uint32_t>(p.b, kStTarget), &handle);
  st<uint32_t>(p.b, kStManager, handle);
  FaceThrow(p, g, env);
  const uint64_t comp = env.AnimController();
  env.GraphRequest(comp, anim);
  env.StartManager(manager, env.HeroId());
  env.ConfigBegin(env.OwnerRecord(comp));
  float f = env.ConfigFloat(0x737a70ab);
  st<float>(p.b, kStEventTime, f);
  if (!(f >= 0.0f)) f = env.ConfigFloat(0x5c8c0ec0);
  st<float>(p.b, kStEventTime, f);
  st<float>(p.b, kStJumpStart, float(fmax_sse(sf(env.ConfigFloat(0x7452c742)), sf(0.0f))));
  st<float>(p.b, kStJumpStop, env.ConfigFloat(0xf7b9026f));
  f = env.ConfigFloat(0x57180d87);
  st<float>(p.b, kStJumpEnd, f);
  if (!(f >= 0.0f)) f = env.ClipLengthOf(comp);
  st<float>(p.b, kStJumpEnd, f);
  env.DestroyDescriptor();
}

void StBatchA(SyncedThrowProc** list, int count, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  for (int i = 0; i < count; i++) {
    SyncedThrowProc& p = *list[i];
    const uint8_t f = p.b[0x25];
    if ((f & 2) || !(f & 1)) continue;
    StStepEvent(p, env);
    StStep(p, g, env);
  }
}

void StlBatch(SyncedThrowLocal** list, int count, float dt, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  for (int i = 0; i < count; i++) {
    SyncedThrowLocal& l = *list[i];
    const uint8_t f = l.b[0x25];
    if ((f & 2) || !(f & 1)) continue;
    StlStep(l, float(sf(dt) * sf(ld<float>(l.b, 0x18))), g, env);
  }
}

void StlStep(SyncedThrowLocal& l, float dt, const StRunGlobals& g, SyncedThrowRunEnv& env) {
  env.Blend(float(fmin_sse(sf(g.blendMax), sf(env.TimeInState()))));
  if (!l.b[0x178]) {
    l.b[0x178] = 1;
    env.Call14563e0();
    st<float>(l.b, 0x17c, float(fmax_sse(sf(ld<float>(l.b, 0x17c)), sf(env.EventTime(0x7452c742)))));
  }
  if (sf(env.TimeInPhase()) >= sf(ld<float>(l.b, 0x17c))) {
    st<uint32_t>(l.b, 0x17c, 0x7149f2ca);
    env.Call10def50();
    const uint8_t* target = env.TargetOf();
    const Vec3 tdir = env.TargetDir();
    float out[3] = {tdir.x, tdir.y, tdir.z};
    if (target) {
      const Vec3 pos = env.ActorPosition();
      const Vec3 p2 = env.EntityPosition(target);
      sf dz = sf(p2.z) - sf(pos.z), dx = sf(p2.x) - sf(pos.x);
      const sf big = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
      if (sf(0.0f) < big) {
        const sf inv = sf(1.0f) / big;
        dz = inv * dz, dx = inv * dx;
        const sf inv2 = sf(1.0f) / sqrt_ss(dz * dz + dx * dx);
        dx = inv2 * dx, dz = inv2 * dz;
      }
      out[0] = float(dx), out[1] = 0.0f, out[2] = float(dz);
    } else if (!NonZero(out[0]) && !NonZero(out[1]) && !NonZero(out[2])) {
      const Vec3 f = env.ActorFacing();
      out[0] = f.x, out[1] = f.y, out[2] = f.z;
    }
    if (SyncedThrowProc* proc = env.ThrowState()) StSetThrow(*proc, target, out, g, env);
  }
  if (const uint64_t sam = env.Sam()) {
    if (env.WindowOpen(sam, env.HeroId())) {
      const sf x(ld<float>(l.b, 0x184));
      if (x > sf(0.0f)) {
        if (x > sf(dt) || !(sf(dt) >= sf(0.0f))) {
          st<float>(l.b, 0x184, float(x - sf(dt)));
        } else {
          st<uint32_t>(l.b, 0x184, 0);
          env.Call10478d0();
        }
      }
    }
  }
}

}  // namespace msm2::state

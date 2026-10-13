// HeroStateSyncedThrow processor (vf10, OnEnter, OnExit) and Local (vf10, CheckTransitions, OnExit) from the disassembly
// (msm2/state_synced_throw.h).
#include <cstring>

#include "msm2/state_synced_throw.h"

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
}  // namespace

void StInit(SyncedThrowProc& p, SyncedThrowEnv& env) {
  env.InitProcessorBase();
  st<uint64_t>(p.b, kStEventTime, 0x7149f2ca);  // +0x12c a float sentinel, +0x130 0
  st<uint16_t>(p.b, kStStarted, 0);
  st<uint32_t>(p.b, kStJumpStop, 0xbf800000);   // +0x134 -1.0
  st<uint32_t>(p.b, kStJumpEnd, 0xbf800000);    // +0x138 -1.0
  p.b[kStAttached] = 0;
  st<uint32_t>(p.b, kStF140, 2);
}

void StOnEnter(SyncedThrowProc& p, const uint8_t* data, SyncedThrowEnv& env) {
  env.EnterBase(data);
  st<uint32_t>(p.b, kStTarget, env.HandleId(data + kStdHandle));
  st<uint32_t>(p.b, kStAnim, ld<uint32_t>(data, kStdAnim));
  st<uint32_t>(p.b, kStKind, ld<uint32_t>(data, kStdKind));
  // The throw direction: the data's, or the actor's facing when all three words are zero (or unordered).
  if (NonZero(ld<float>(data, kStdDir)) || NonZero(ld<float>(data, kStdDir + 4)) || NonZero(ld<float>(data, kStdDir + 8))) {
    std::memcpy(p.b + kStThrowDir, data + kStdDir, 12);
  } else {
    const Vec3 f = env.ActorFacing();
    std::memcpy(p.b + kStThrowDir, &f, 12);
  }
  st<uint32_t>(p.b, kStF140, ld<uint32_t>(data, kStdF44));
  st<uint32_t>(p.b, kStF144, ld<uint32_t>(data, kStdF48));
  st<uint32_t>(p.b, kStMode, ld<uint32_t>(data, kStdMode));
  env.RegisterTarget(env.Entity(ld<uint32_t>(p.b, kStTarget)));
  st<uint32_t>(p.b, kStWebLines, env.AddWebLineManager(ld<uint32_t>(p.b, kStTarget)));
  env.TrackingSenseOn();
  env.SturdyOn();
  env.SetupManager();
  if (env.Vf6()) env.CombatCamera(true);
  env.AbilityLock();
  env.SetAnim(ld<uint32_t>(p.b, kStAnim));
}

void StOnExit(SyncedThrowProc& p, uint64_t next, SyncedThrowEnv& env) {
  env.ExitBase(next);
  env.UnregisterTarget(env.Entity(ld<uint32_t>(p.b, kStTarget)));
  if (env.HasWebLines()) {
    env.WebLineEnd(7, 0);
    env.WebLineEnd(7, 1);
  }
  if (env.Vf6()) env.CombatCamera(false);
  env.ReleaseHandle(kStManager);
  env.ReleaseHandle(kStWebLines);
  env.ReleaseHandle(kStModifier);
  if (p.b[kStAttached]) {
    if (env.HasMover()) env.MoverClearBits(0xefffff5f);
    if (env.HasPose()) env.PoseCall(0x20);
  }
  env.SturdyOff();
}

void StlInit(SyncedThrowLocal& l, SyncedThrowEnv& env) {
  env.InitDriverBase();
  st<uint16_t>(l.b, 0x178, 0);
  st<uint32_t>(l.b, 0x17c, 0x3dcccccd);
  st<uint32_t>(l.b, 0x184, 0x3e800000);
}

bool StlCheckTransitions(SyncedThrowLocal&, SyncedThrowEnv& env) { return env.Transitions(); }

void StlOnExit(SyncedThrowLocal& l, SyncedThrowEnv& env) {
  env.ExitLocalBase();
  if (env.Has(0x138)) env.CacheCall(0x138);
  if (env.Has(0x128)) env.CacheCall(0x128);
  if (env.Has(0x1a8)) env.CacheCall0(0x1a8);
  if (l.b[kStlCamera] && env.Has(0x60)) env.CacheVf58();
  if (env.Has(0x168)) env.CacheCall(0x168);
  if (env.Has(0x188)) env.CacheClearBit();
  if (env.Has(0x160)) env.CacheClearByte();
}

}  // namespace msm2::state

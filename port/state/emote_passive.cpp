#include "msm2/emote_passive.h"

namespace msm2::emote {

namespace {
constexpr uint32_t kHeroStateIdle = 0xb2503d0, kHeroStateRun = 0xb248790, kHeroWeaponStateIdleReady = 0xb263bb0;  // ClassInfo RVAs
// A position without a transform: the static 0xac3cc60, three times .rdata 0x52f5aac.
const float kNoPosition = FloatFromBits(0xc9800000);
}  // namespace

void PassiveStart(EmoteManager& m, float dt, PassiveEnv& e) {
  m.passive = 1;
  if (e.AvoidCount() == 0) m.passive = 0;
  int8_t state;
  if (e.CombatState(&state) && state != 1) m.passive = 0;
  if (e.MoverMode() != 0) m.passive = 0;
  const float t = m.promptTime;
  m.promptTime = 0.0f;
  m.prompt = 0;
  const auto allowed = [&] {
    if (!m.locked || !m.passive || e.EmoteCount() == 0) return false;
    if (e.GraphTag() != 0x4796a3f6) return false;
    if (e.HasCharacter() && !e.CharacterIs(0x42e14ae8) && !e.CharacterIs(0xca15752a)) return false;
    const uint64_t cls = e.CurrentState();
    if (!cls) return false;
    if (!e.StateIsA(cls, kHeroStateIdle) && !e.StateIsA(cls, kHeroStateRun)) return false;
    const uint64_t weapon = e.WeaponState();
    if (!weapon || !e.StateIsA(weapon, kHeroWeaponStateIdleReady)) return false;
    if (e.StateIsA(cls, kHeroStateRun) && e.RunFlag17e()) return false;
    return e.HasTm() && !(e.TmF7d0() >> 6 & 1);
  };
  if (allowed()) {
    m.promptTime = float(sf(t) + sf(dt));
    m.prompt = 1;
  }
  e.EmotePick();
}

void PassiveLock(EmoteManager& m, float stickMin, PassiveEnv& e) {
  if (e.HasHalo()) {
    const uint64_t a = e.HaloA();
    const uint64_t b = e.HaloB();
    if (a && e.HaloAny(a, kHaloFar)) m.passive = 0;
    if (b) {
      Vec3 dir = e.Forward();
      if (e.HasTm() && e.StickAmount() >= stickMin) dir = e.StickDirection();
      uint64_t actors[32];
      const uint32_t n = e.HaloQuery(b, kHaloNear, actors);
      for (uint32_t i = 0; i < n; ++i) {
        if (!e.ActorLive(actors[i])) continue;
        Vec3 hero{kNoPosition, kNoPosition, kNoPosition}, p = hero;
        e.HeroPosition(&hero);
        e.ActorPosition(actors[i], &p);
        sf dx = sf(p.x) - sf(hero.x), dz = sf(p.z) - sf(hero.z), dy = sf(p.y) - sf(hero.y);
        const sf big = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
        if (big > sf(0.0f)) {
          const sf inv = sf(1.0f) / big;
          dy = inv * dy, dz = inv * dz, dx = inv * dx;
          const sf r = sf(1.0f) / sqrt_ss((dy * dy + dx * dx) + dz * dz);
          dx = r * dx, dy = r * dy, dz = r * dz;
        }
        const sf dot = (sf(dir.x) * dx + sf(dir.y) * dy) + sf(dir.z) * dz;
        if (dot > sf(kAheadDot)) m.passive = 0;
      }
    }
  }
  const uint8_t passive = m.passive;
  if (m.locked == passive) return;
  m.locked = passive;
  if (passive) e.LockAdd(kPassiveLock, kPassiveLockSet, 0.0f);
  else e.LockRelease(kPassiveLock, kPassiveLockSet);
}

}  // namespace msm2::emote

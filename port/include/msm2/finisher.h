// The decision side of MSM2's active finisher (Y+B): WAM::WAMFinisherStateTracker (a component of every finishable actor),
// the HeroSpiderAssaultManager's focus bars and the two WAM graph nodes that ask them. Notes: docs/re/finisher.md and
// docs/log/claude-finisher.md. RVAs are image-relative (Spider-Man2.exe 1.131.0.0). The engine calls these functions make
// (handle lookups, component reads, hostility, behaviors, messages) go through TrackerEnv / FocusEnv.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wam_user.h"

namespace msm2::finisher {

using Actor = uint64_t;     // an actor (the component's +0x10), opaque here
using Obj = const void*;    // a component a handle resolved to, opaque here; null = no such component

// ---- WAM::WAMFinisherStateTracker ---------------------------------------------------------------------------------------
// ClassInfo 0xb216a40 (registration 0x10ec90), vtable 0x541fd30, 0x78 bytes. Layout (offsets read from the code below):
//   +0x10 actor         the owning actor
//   +0x4c target        handle of the actor's WAMTarget (class 0xb2173d0); OnActivate 0xfc3a80
//   +0x50 health        handle of the actor's health component (class 0xc21e6b0)
//   +0x58 bot           handle of the actor's Bot (class 0xad6ec60)
//   +0x5c level         active finisher bars required (BotConfigHitReactGame.ActiveFinisherBarsRequired, 1 from configure)
//   +0x60 timer         seconds the health condition has held (0xfc4a40), 0 from configure; FinisherLocked waits 0.15 s
//   +0x64 threshold     WAMTargetPrius.OverrideFinisherHealthThreshold (< 0: the hero's, 0xfb9c50)
//   +0x68 damage        WAMTargetPrius.OverrideActiveFinisherDamage (flat; < 0: percent of health)
//   +0x6c percent       the percent in use (0xfc3c10: +0x70 or the weapon's or the bot kind's default; 1 when negative)
//   +0x70 percent cfg   WAMTargetPrius.OverrideActiveFinisherDamagePercent
//   +0x74 state         bit 0 possible, bit 1 not hostile (reserved: FinisherLocked), bit 2 timer running and not
//                       state-vulnerable, bit 3 no finisher at all (level 0); configure keeps the high nibble
//   +0x75 always        WAMTargetPrius.IgnoreStateForFinishers (a state-vulnerable target no matter its state)
//   +0x76 flags         bit 0 hostility not yet decided, bit 1 decided not hostile, bit 2 percent fixed, bit 3 percent to
//                       compute, bit 4 level 0, bit 5 WAMTargetPrius.OverrideIsPercentOfCurrentPhase
struct Tracker {
  alignas(16) uint8_t b[0x80];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kActor = 0x10, kTarget = 0x4c, kHealth = 0x50, kBot = 0x58, kLevel = 0x5c, kTimer = 0x60, kThreshold = 0x64,
    kDamage = 0x68, kPercent = 0x6c, kPercentConfig = 0x70, kState = 0x74, kAlways = 0x75, kFlags = 0x76,
  };
  Actor actor() const { return at<Actor>(kActor); }
  uint32_t target() const { return at<uint32_t>(kTarget); }
  uint32_t health() const { return at<uint32_t>(kHealth); }
  uint32_t bot() const { return at<uint32_t>(kBot); }
};

// What WAMTarget 0xfdc800 hands the tracker's configure 0xfc3a10 (its stack record at +0x20: WAMTargetPrius +0xc4, +0xcc,
// +0xd0 as floats, +0xc0 and +0xd4 as bytes).
struct TrackerSetup {
  float threshold;        // +0x00 OverrideFinisherHealthThreshold
  float damage;           // +0x04 OverrideActiveFinisherDamage
  float percent;          // +0x08 OverrideActiveFinisherDamagePercent
  uint8_t always;         // +0x0c IgnoreStateForFinishers
  uint8_t ofPhase;        // +0x0d OverrideIsPercentOfCurrentPhase (bit 0)
};

// The exe's global switches the tracker reads (.data bytes; all 1 and the first 0 in the image). 0xb216a20: 0 makes every
// living hostile target "possible" at once; 0x99c9b74: 0 makes CanKill always true.
struct Switches {
  uint8_t b216a20, b99c9b74, b99c9b75, b99c9b76, b99c9b77, b99c9b78, b99c9b79, b99c9b7a, b99c9b7b;
};

// HeroMeleeConfig +0xf68 / +0xf6c / +0xf70 (DefaultFinisherDamagePercents), what the update takes for a bot kind.
struct FinisherDamagePercents {
  float heavyBot, meleeWeaponBot, shieldBot;
};

// Every engine call the tracker functions make. A pointer returned by Resolve is only handed back to the other methods.
class TrackerEnv {
 public:
  virtual ~TrackerEnv() = default;
  virtual const Switches& Globals() = 0;
  virtual Obj Resolve(uint32_t handle) = 0;                       // 0x29bd7b0(&handle): the component, null when stale
  // The health component (class 0xad82720 is its base class: vf+0x48 returns the object's ClassInfo, 0x29ba530 tests it).
  virtual bool IsHealth(Obj c) = 0;
  virtual uint8_t HealthLocked(Obj c) = 0;                        // +0x1a1
  virtual float HealthMax(Obj c) = 0;                             // +0xa0
  virtual float HealthNow(Obj c) = 0;                             // +0xd0
  virtual float HealthFraction(Obj c) = 0;                        // 0x3470de0
  virtual float HealthPhase(Obj c) = 0;                           // 0x447080 (health of the current phase)
  virtual Obj ResolveSelf(Obj c) = 0;                             // 0x29bd7b0(c + 0x1c): the component's own handle
  virtual bool HealthDead(Obj c) = 0;                             // vf+0x50
  virtual uint8_t HealthByte100(Obj c) = 0;                       // +0x100 (bit 1: dying)
  // The WAMTarget (class 0xb2173d0): flags +0x108 | +0x10c, and the part its handle +0x68 names.
  virtual uint32_t TargetFlagsLow(Obj wt) = 0;                    // +0x108
  virtual uint32_t TargetFlagsHigh(Obj wt) = 0;                   // +0x10c
  virtual uint32_t TargetPartHandle(Obj wt) = 0;                  // +0x68
  virtual bool PartHas(Obj part, int what) = 0;                   // 0xfc35d0(part, what)
  // 0xfc41b0(actor, derived): the BehaviorHost's (class 0xc1e3820) behavior that blocks active finishers, if any (it walks
  // the active behaviors under the host's lock and compares their type id, vf+0x58, with the thread's id 0x4b24a0 -
  // derived: 0x327c850 - ); false without a BehaviorHost.
  virtual bool BlockingBehavior(Actor a, bool derived) = 0;
  // WAMTargetExclude (class 0xb2174c0) on the actor: false when absent, else +0x48 in *allow.
  virtual bool AllowActiveFinishers(Actor a, uint8_t* allow) = 0;
  // Hostility 0x36a60a0(tracker actor, hero actor).
  virtual bool Hostile(Actor a, Actor hero) = 0;
  // The "air" test chain of 0xfc4a40 (hero in the air): 0xfb5500(actor), 0x5ea5b0(actor, 1), 0x4b1010(that).
  virtual bool NearGroundActor(Actor a) = 0;
  virtual Obj Comp5ea5b0(Actor a) = 0;
  virtual bool Test4b1010(Obj c) = 0;
  virtual float UserThreshold(const wamuser::HeroWAMUser& u) = 0; // 0xfb9c50: the hero's own threshold (config +0x6c)
  // The percent update 0xfc3c10 (bot = Resolve(+0x58)): the weapon's override, the bot kind.
  virtual Obj BotWeaponActor(Obj bot) = 0;                        // 0x3ef7d0
  virtual Obj FindWeaponComponent(Obj weaponActor) = 0;           // the actor's component of class 0xae07bf0
  virtual Obj Weapon760810(Obj c) = 0;                            // 0x760810
  virtual float WeaponPercent(Obj w) = 0;                         // +0x400 (BotWeaponPrius.OverrideActiveFinisherDamagePercent)
  virtual int BotKind(Obj bot) = 0;                               // vf+0x328
  virtual bool BotIsType(Obj bot, int t) = 0;                     // 0x3f1c40
};

// 0xfc4500: the bars the target needs (0 when its health says no finisher, or state bit 3).
uint32_t Level(const Tracker& t, TrackerEnv& e);
// 0xfc4580 (CanFinish): possible (state bit 0), `bars` >= level, the WAMTarget flags (kActiveFinisherImmune 0x20000 clear,
// kActiveFinisherVulnerable 0x40000 set), no blocking behavior, WAMTargetExclude.AllowActiveFinishers.
bool CanFinish(const Tracker& t, uint32_t bars, TrackerEnv& e);
// 0xfc4320 (CanKill): a flat damage covers the health, or the percent of the health is below the fraction; kForceLethal
// (0x100000) lets it kill anyway.
bool CanKill(const Tracker& t, TrackerEnv& e);
// 0xfc4440: the damage scale (the flat damage, else percent * health max, else the phase health when state bit 5).
float DamageScale(const Tracker& t, TrackerEnv& e);
// 0xfc4570: the flat damage is not negative.
bool FlatDamage(const Tracker& t);
// 0xfc4cc0 / 0xfc4cd0 (FinisherLocked): not the prompt yet.
bool FinisherLocked(const Tracker& t, TrackerEnv& e);
// 0xfc3a10 (the part after the base Component::vf0): the setup record into the tracker.
void Configure(Tracker& t, const TrackerSetup& c);
// 0xfc3a80 OnActivate (after the base Component::vf7): the handles of the actor's components and the level.
class ActivateEnv {
 public:
  virtual ~ActivateEnv() = default;
  virtual uint32_t HandleOf(Actor a, uint32_t classRva) = 0;      // [component of that class + 0x1c], 0 without one
  virtual bool HitReactLevel(Actor a, uint32_t* level) = 0;       // 0x69ade0(component 0xadf08f0) config +0x6c; false without
};
void Activate(Tracker& t, ActivateEnv& e);
// 0xfc4a40 (the +0x74 state): dt is the batch's. `user` is the hero's HeroWAMUser, null without a hero.
void UpdateState(Tracker& t, const wamuser::HeroWAMUser* user, float dt, TrackerEnv& e);
// 0xfc3c10, the batch update of the tracker components: the percent in use (once), the state, the level-0 bit.
// `melee` is the hero's HeroMeleeConfig percents, null without the hero's melee manager.
void Update(Tracker* const* list, int count, float dt, const wamuser::HeroWAMUser* user, const FinisherDamagePercents* melee,
            TrackerEnv& e);

// ---- the WAM graph nodes ------------------------------------------------------------------------------------------------
// WAMCanDoFinisherOnTarget 0xfd7700: the True output (+0x28) when the context's target (ctx +0x80) has a tracker (the handle
// at WAMTarget +0x6c) and CanFinish(tracker, ctx +0x50), else False (+0x2c). WAMCanFinisherKillTarget 0xfd7770: True when
// CanKill. Both decide on `tracker` (null: no tracker or no target) and report the output slot.
bool CanDoFinisherOnTarget(const Tracker* tracker, uint32_t bars, TrackerEnv& e);
bool CanFinisherKillTarget(const Tracker* tracker, TrackerEnv& e);

}  // namespace msm2::finisher

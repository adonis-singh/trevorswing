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

// ---- Hero::HeroSpiderAssaultManager (the focus bars) ---------------------------------------------------------------------
// [hero cache +0x188], component of the hero. Layout (the full image is wamuser::SpiderAssault's, see msm2/wam_user.h):
//   +0x10 actor  +0x48 cache (the hero's)  +0x54 handle of the DamageModMultOutgoing component  +0x68 (zeroed when no bar is full)
//   +0xc0 f32 scale on every gain (1)  +0xc8 f64 stamp of the last add (the clock 0xc10e6e0)  +0x120 / +0x128 f64 (the bonus loop's
//   stamps)  +0xd9 flags: 0x02 no loss, 0x08 gain allowed, 0x10 bars active, 0x20 count from +0x10c  +0xe8 four (fill, max) f32 pairs
//   +0x108 / +0x10c bar count  +0x110 index of the open bar  +0x114 used  +0x118 full bars  +0x134 f32 saved amount (the reset)
struct Focus {
  alignas(16) uint8_t b[0x140];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kActor = 0x10, kCache = 0x48, kDamageMod = 0x54, kClear = 0x68, kScale = 0xc0, kStamp = 0xc8, kFlags = 0xd9, kBars = 0xe8,
    kCount = 0x108, kCountAlt = 0x10c, kOpen = 0x110, kUsed = 0x114, kFull = 0x118, kBonusStamp = 0x120, kBonusSince = 0x128,
    kSaved = 0x134,
  };
  float& fill(uint32_t i) { return at<float>(kBars + 8 * size_t(i)); }
  float& max(uint32_t i) { return at<float>(kBars + 8 * size_t(i) + 4); }
  float fill(uint32_t i) const { return at<float>(kBars + 8 * size_t(i)); }
  float max(uint32_t i) const { return at<float>(kBars + 8 * size_t(i) + 4); }
};

// HeroSpiderAssaultConfig as AddFocus reads it (0x107dc50 of the hero's config manager): Segments (+0x60, count +0x68; 0x20 bytes
// each: +0xc FocusMultiplier, +0x10 DamageMultiplierWhenFull, +0x14 AbilityCooldownRateMultiplier, +0x18 RageMeterMultiplier) and
// +0x1e4 RageModeMultiplier. Read from the install (docs/log/claude-finisher.md): configs/hero/hero_spider_assault.config.
struct FocusSegment {
  float maxEnergy, focusMultiplier, damageMultiplierWhenFull, abilityCooldownRate, rageMeterMultiplier;
};
struct FocusConfig {
  uint32_t segmentCount;
  const FocusSegment* segments;  // the original indexes past the count too (0xfb... never does with its own counts)
  float rageModeMultiplier;
};

// A message AddFocus posts to the bus 0xbb51c20 and then fills in (the engine fills the sender and the options by hash, see
// docs/log/claude-finisher.md "AddFocus events"): +0x8 and +0x18 flag words, +0x138 / +0x139 / +0x148 payload.
struct FocusEvent {
  uint64_t flags8, flags18;
  union {
    float f138;           // the gain
    uint32_t u138;        // the full bars
    uint8_t bytes138[4];  // +0x139 is bytes138[1]
  };
  float f148;
};
enum : uint32_t {
  kEventGain = 0xaa419fdb,        // +0x138 the gain, flags |= 0x200
  kEventBarStep = 0xea3937ca,     // +0x139 = 1, flags |= 0x400 (a gain with flag 0x20)
  kEventEmpty = 0x89510a93,       // all bars empty (no payload)
  kEventFullChanged = 0x2285f3b0, // +0x138 the full bars, flags |= 0x200 (gain)
  kEventFullGain = 0xddb02caa,    // no payload (gain)
  kEventFullLoss = 0x9190f51f,    // +0x138 the full bars, flags |= 0x200 (loss)
  kEventBonus = 0xbeee89b7,       // +0x148 seconds, flags |= 0x400 (one per bar filled during an engaged fight)
};

class FocusEnv {
 public:
  virtual ~FocusEnv() = default;
  virtual double Clock() = 0;                                // f64 0xc10e6e0
  virtual double Clock2() = 0;                               // f64 0xa17ede0
  virtual const FocusConfig& Config() = 0;                   // 0x107dc50([[cache +0x80]]); never null here
  virtual bool RageActive() = 0;                             // [[cache +0x220]] +0x90 bit 0
  virtual bool PerkBonus(float* v) = 0;                      // the hero's component 0xb6b39c0: 0x1581d90(it)
  virtual bool PerkScale(float* v) = 0;                      // the hero's component 0xb6afdf0: 0x156fc70(it)
  virtual float FocusScale() = 0;                            // 0xbeac40(0x99bd190, 1.0, 0xf, hero actor) result +8
  virtual Obj ResolveDamageMod(uint32_t handle) = 0;         // 0x29bd7b0(&mgr +0x54)
  virtual Obj CreateDamageMod(uint32_t* handle) = 0;         // 0x28a42c0(hero, class 0xc2188e0, DamageModMultOutgoingPrius) its +0x1c
  virtual void SetDamageMod(Obj c, float v) = 0;             // 0x3420d10: +0x78
  virtual void SetRageMeterMultiplier(float v) = 0;          // [[cache +0x220]] +0x84
  virtual void SetCooldownRate(float v) = 0;                 // [[cache +0x180]] +0x7cc
  virtual bool Engaged() = 0;                                // [[cache +0x148]] +0x48 == 3
  virtual FocusEvent& Post(uint32_t hash) = 0;
  virtual void ActorEvent(uint32_t id) = 0;                  // 0x338b410(hero, id, 0)
};
// 0x10f28f0: the bar count (+0x10c with flag 0x20, else +0x108). 0x10f2910: bars not used yet.
uint32_t BarCount(const Focus& m);
uint32_t BarsAvailable(const Focus& m);
// 0x10f1ed0 (AddFocus; SpendFocus is the same function with a negative amount: -100 x level, flags 10, "Used Finisher").
void AddFocus(Focus& m, float amount, uint32_t flags, FocusEnv& e);
// 0x10f2d50: with flag 0x08 the bars empty and the saved amount (+0x134) is added again (flags 2); without it only +0x134 = 0.
void ResetFocusSaved(Focus& m, FocusEnv& e);
// 0x10f3130: the bars empty and `amount` is added (flags 2).
void ResetFocus(Focus& m, float amount, FocusEnv& e);

// ---- the WAM graph nodes ------------------------------------------------------------------------------------------------
// WAMCanDoFinisherOnTarget 0xfd7700: the True output (+0x28) when the context's target (ctx +0x80) has a tracker (the handle
// at WAMTarget +0x6c) and CanFinish(tracker, ctx +0x50), else False (+0x2c). WAMCanFinisherKillTarget 0xfd7770: True when
// CanKill. Both decide on `tracker` (null: no tracker or no target) and report the output slot.
bool CanDoFinisherOnTarget(const Tracker* tracker, uint32_t bars, TrackerEnv& e);
bool CanFinisherKillTarget(const Tracker* tracker, TrackerEnv& e);
// The nodes as the graph runs them: `wamTarget` is the context's +0x80 (the target's WAMTarget component image, null without
// a target), its +0x6c handle goes through TrackerEnv::Resolve (0x29bd7b0) to the tracker, `bars` the context's +0x50. true
// fires the node's output +0x28, false +0x2c (the oracle logs the same).
bool NodeCanDo(const uint8_t* wamTarget, uint32_t bars, TrackerEnv& e);
bool NodeCanKill(const uint8_t* wamTarget, TrackerEnv& e);

}  // namespace msm2::finisher

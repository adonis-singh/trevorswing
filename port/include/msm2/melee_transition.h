// The hero's melee transitions on the HeroTransitionManager (docs/re/melee-air.md): TM +0x168 0x1108c30, the request of
// the state a WAM move's HeroStateType names; TM +0x170 0x1108b50, the WAM attack query then +0x168; TM +0x148
// 0x11083e0, the one-target attack inside a melee window (then TM +0x140). The WAM move, its action and HeroStateType,
// the target's components and the state requests are behind the env (the WAM picker port is separate).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_melee_air.h"
#include "msm2/transition_window.h"

namespace msm2::state {

// The WAM attack buffer (0x90 bytes): 0xfc5590 initialises it, the attack query 0xfc7740 fills it (0xfc68a0).
struct WamAttack {
  uint32_t move;         // +0x00 the move handle (0xfbe2c0)
  float start;           // +0x04 the attack's start time (-1 from 0xfc5590)
  uint32_t f08;          // +0x08 0x1108c30 copies it to [cache+0x1f0] +0x128 (0xe819c15e from 0xfc5590)
  uint32_t target;       // +0x0c the target handle (0x28a8970)
  uint32_t f10;
  int32_t targetCount;   // +0x14
  uint8_t f18[0x80 - 0x18];  // +0x18 HeroStateMeleeIntoCollision copies +0x18..+0x23 and +0x64..+0x7f
  uint32_t f80;          // +0x80 the melee data's +0x33 (MeleeAir +0xa0)
  uint8_t f84[0x90 - 0x84];
};
static_assert(sizeof(WamAttack) == 0x90 && offsetof(WamAttack, targetCount) == 0x14 && offsetof(WamAttack, f80) == 0x80);

// The WAM move (0xfbe2c0's result, 0x1c0 bytes): the fields the hero states read.
struct WamMove {
  uint8_t pad0[0x14];
  Vec3 dir;              // +0x14 the move's direction; 0x1108c30 fills it from the stick or the facing when zero
  uint8_t pad20[0x60 - 0x20];
  uint32_t targets[2];   // +0x60
  int32_t count;         // +0x68
  uint8_t pad6c[0x90 - 0x6c];
  uint64_t action;       // +0x90 the WAM action def (its fields through the env)
  uint8_t pad98[0xac - 0x98];
  int32_t kind;          // +0xac
  uint8_t padb0[0xd0 - 0xb0];
  uint32_t fd0;          // +0xd0 bit 10: blocked by TM +0x7c4 bit 22; bit 15: TM +0x7c8 bit 2 gates instead of +0x7c0 bit 3
  uint8_t padd4[0x1b8 - 0xd4];
  uint8_t f1b8;          // +0x1b8 bit 1: no gate
  uint8_t pad1b9[0x1c0 - 0x1b9];
};
static_assert(sizeof(WamMove) == 0x1c0 && offsetof(WamMove, dir) == 0x14 && offsetof(WamMove, count) == 0x68 &&
              offsetof(WamMove, action) == 0x90 && offsetof(WamMove, kind) == 0xac && offsetof(WamMove, fd0) == 0xd0 &&
              offsetof(WamMove, f1b8) == 0x1b8);

// The move's HeroStateType ([[move+0x90]+0x258] vf+0x8): crc32_name of the WAMHeroStateType_ class names.
enum : uint32_t {
  kWamStateThrowHeldBot = 0x5b03475f, kWamStateGroundPound = 0x20de86cc, kWamStateSyncedToPerch = 0x30ae4bd3,
  kWamStateSynced = 0x4e24ef8e, kWamStateVaultIntro = 0x50c2b097, kWamStateSymbioteStrike = 0xace3ec00,
  kWamStateWebLineFire = 0x741c8ae2, kWamStateJump = 0x88c7c67c, kWamStateTweakSync = 0x9643ec51,
  kWamStateAir = 0xa8b625e1, kWamStateIronWhiplash = 0xa916196f, kWamStateIntoCollision = 0xad6cf965,
  kWamStateWebStrikeIntro = 0xc6aa87cb, kWamStateGroundPoundLand = 0xd4805b2f, kWamStatePivot = 0xe3e56aff,
  kWamStateUnsynced = 0xe4a09a8e,
};

#pragma pack(push, 1)
// HeroStateMeleeBase transition data: 0x1248d40 on TransitionData_InitBase (0x3f bytes; +0x1d..+0x20 not written).
// The subclasses only change the type id: Synced 0x1253fc0, SyncedToPerch 0x1254c60, IronWhiplash 0x124e630 (both on
// Synced's), TweakSync 0x1257b30, Unsynced 0x125d9a0.
struct MeleeData {
  uint8_t base[0x23];
  Vec3 dir;              // +0x23 the move direction (HeroStateMeleeBase vf11 0x1247170's heading)
  uint32_t move;         // +0x2f the query's move handle
  uint32_t f33;          // +0x33 query +0x80
  uint32_t subLocation;  // +0x37 the target's sub-location (0xfddcd0 +0x1c), 0 without
  uint32_t stance;       // +0x3b 0xfb9650([cache+0x1f0])
};
// HeroStateMeleeIntoCollision data (0x124d2f0 on 0x1248d40, 0x67 bytes): 0x124d8a0(d, &q +0x18) copies the query's
// +0x18..+0x23 to +0x3f and +0x64..+0x7f to +0x4b.
struct MeleeIntoCollisionData {
  MeleeData melee;
  uint8_t q18[0xc];      // +0x3f
  uint8_t q64[0x1c];     // +0x4b
};
// HeroStateJumpGroundPound data (0x123bd30 on 0x119e0f0, 0x3b bytes).
struct GroundPoundData {
  uint8_t base[0x23];
  uint32_t kind;         // +0x23 4 from the constructor, 3 here
  Vec3 dir;              // +0x27
  uint32_t move;         // +0x33
  uint32_t stance;       // +0x37 (not written by the constructor)
};
// HeroStateJumpGroundPoundLand data (0x123d010 on 0x119e0f0, 0x30 bytes; +0x23, +0x2e, +0x2f not written).
struct GroundPoundLandData {
  uint8_t base[0x23];
  uint8_t pad23;
  uint32_t kind;         // +0x24 4 from the constructor, 3 here
  uint32_t move;         // +0x28
  uint16_t f2c;          // +0x2c 1 here
  uint8_t pad2e[2];
};
// HeroStateThrowHeldBot data (0x127f9f0 on 0x119e0f0, 0x44 bytes; +0x23, +0x40 bits 2..7 and +0x41..+0x43 not written).
struct ThrowHeldBotData {
  uint8_t base[0x23];
  uint8_t pad23;
  uint32_t move;         // +0x24
  uint64_t bot;          // +0x28 EntityHandle_FromEntity 0x34d2ea0 of the held bot
  uint32_t tm784[3];     // +0x30 TM +0x784..+0x78f
  uint32_t f3c;          // +0x3c 0xed30b40a
  uint8_t flags;         // +0x40 bits 0, 1 cleared
  uint8_t pad41[3];
};
#pragma pack(pop)
static_assert(sizeof(MeleeData) == 0x3f && offsetof(MeleeData, dir) == 0x23 && offsetof(MeleeData, stance) == 0x3b &&
              sizeof(MeleeIntoCollisionData) == 0x67 && sizeof(GroundPoundData) == 0x3b &&
              offsetof(GroundPoundData, move) == 0x33 && sizeof(GroundPoundLandData) == 0x30 &&
              offsetof(GroundPoundLandData, f2c) == 0x2c && sizeof(ThrowHeldBotData) == 0x44 &&
              offsetof(ThrowHeldBotData, bot) == 0x28 && offsetof(ThrowHeldBotData, flags) == 0x40);

// The HeroTransitionManager words 0x1108c30 reads.
struct MeleeTm {
  uint32_t f7c0, f7c4, f7c8;
  Vec3 facing;          // +0x700
  Vec3 stick;           // +0x760 the stick in the world
  float stickMag;       // +0x7d4
  uint32_t f784[3];     // +0x784 HeroStateThrowHeldBot data +0x30
};

// The transition data type ids (.data, filled at registration).
struct MeleeTransitionGlobals {
  uint32_t synced;          // 0xb23c03c
  uint32_t syncedToPerch;   // 0xb23c23c
  uint32_t tweakSync;       // 0xb23c45c
  uint32_t ironWhiplash;    // 0xb23b54c
  uint32_t unsynced;        // 0xb23c64c
  uint32_t intoCollision;   // 0xb23b33c
  uint32_t groundPound;     // 0xb23a4cc
  uint32_t groundPoundLand; // 0xb23a5ec
  uint32_t throwHeldBot;    // 0xb23ea8c
  uint32_t meleeAir;        // 0xb23ae1c
};

// 0x1108c30's callees; [cache] is TM +0x658. Target calls take the query's target handle (+0x0c).
struct MeleeTransitionEnv {
  virtual WamMove* Move(const WamAttack& q) = 0;    // 0xfbe2c0(&q), null without
  virtual bool Busy() = 0;                          // 0xf1f570([cache+0x2d8]) non-null
  virtual float MoverF6dc() = 0;                    // [cache+0xf8] +0x6dc
  virtual void SetUserF128(uint32_t v) = 0;         // [cache+0x1f0] +0x128 = v
  virtual bool TargetActor(uint32_t target) = 0;    // 0x28a8970(&target) non-null
  virtual bool WamTarget(uint32_t target) = 0;      // that actor's WAMTarget (0xb2173d0) component
  virtual bool WamTargetFlag(uint32_t target) = 0;  // 0xfdde50(component): +0x108 or +0x10c bit 26
  // 0xfddcd0(component, [tm+0x10], move) non-null: *sub its +0x1c.
  virtual bool WamTargetSub(uint32_t target, uint32_t move, uint32_t* sub) = 0;
  virtual uint32_t StateTypeHash(const WamMove& m) = 0;  // [[move+0x90]+0x258] vf+0x8
  // That HeroStateType's vf+0x40(0xa8b625e1) true: the object, else null (MSM2 then reads it without a null test).
  virtual const MeleeAirStateType* AirStateType(const WamMove& m) = 0;
  virtual bool ActionF1f2(const WamMove& m) = 0;    // [move+0x90] +0x1f2
  virtual bool TargetInterest(uint32_t target) = 0; // 0xf19de0(actor, 1): HeroInterestData (0xb1f1c10) +0x4c bit 0
  virtual uint8_t TargetOnGround(uint32_t target) = 0;  // 0xfb55c0(actor)
  virtual uint32_t Stance() = 0;                    // 0xfb9650([cache+0x1f0])
  virtual const AirMotionMover& Mover() = 0;        // [cache+0xf8]
  virtual const float* KeepConfig() = 0;            // 0x107ddc0([cache+0x80]) +0x780: gravity, jump gravity, fall cap
  virtual bool HasThrow() = 0;                      // [cache+0x1c0] non-null
  // 0x10c8cf0([cache+0x1c0]) non-null (the held bot), *h = EntityHandle_FromEntity 0x34d2ea0 of it.
  virtual bool HeldBot(uint64_t* h) = 0;

  // The state requests, [tm+0x50] vf+0x50(ClassInfo, &data).
  virtual bool RequestThrowHeldBot(const ThrowHeldBotData& d) = 0;          // 0xb23ea10
  virtual bool RequestGroundPound(const GroundPoundData& d) = 0;            // 0xb23a450 HeroStateJumpGroundPound
  virtual bool RequestGroundPoundLand(const GroundPoundLandData& d) = 0;    // 0xb23a570 HeroStateJumpGroundPoundLand
  virtual bool RequestSyncedToPerch(const MeleeData& d) = 0;               // 0xb23c1c0 HeroStateMeleeSyncedToPerch
  virtual bool RequestSynced(const MeleeData& d) = 0;                      // 0xb23bfc0 HeroStateMeleeSynced
  virtual bool RequestTweakSync(const MeleeData& d) = 0;                   // 0xb23c3e0 HeroStateMeleeTweakSync
  virtual bool RequestIronWhiplash(const MeleeData& d) = 0;                // 0xb23b4d0 HeroStateMeleeIronWhiplash
  virtual bool RequestUnsynced(const MeleeData& d) = 0;                    // 0xb23c5d0 HeroStateMeleeUnsynced
  virtual bool RequestIntoCollision(const MeleeIntoCollisionData& d) = 0;  // 0xb23b2c0 HeroStateMeleeIntoCollision
  virtual bool RequestMeleeAir(const MeleeAirData& d) = 0;                 // 0xb23ada0 HeroStateMeleeAir
  // The TM's own transitions for the other HeroStateTypes (tm vf(q)).
  virtual bool VaultIntro(const WamAttack& q) = 0;      // +0x180 0x11097e0 HeroStateMeleeVaultIntro
  virtual bool Pivot(const WamAttack& q) = 0;           // +0x188 0x1109a20 HeroStateMeleeParkourPivot
  virtual bool WebLineFire(const WamAttack& q) = 0;     // +0x190 0x1109e20 HeroStateWebLineFire
  virtual bool WebStrikeIntro(const WamAttack& q) = 0;  // +0x198 0x110a0c0 HeroStateWebRushToMelee
  virtual bool SymbioteStrike(const WamAttack& q) = 0;  // +0x1a8 0x110a310 HeroStateSymbioteStrike
  virtual bool JumpMelee(const WamAttack& q) = 0;       // +0x1b0 0x110a520 HeroStateJumpMelee
};

// HTM +0x168 0x1108c30(tm, &q): the gates (the move's +0x1b8 / +0xd0 against TM +0x7c0 / +0x7c4 / +0x7c8, the busy
// object), TM +0xb60 = frame (0xc10e708), the move direction filled from the stick or the facing, the target's
// WAMTarget, then the request of the state the move's HeroStateType names (the default and IronWhiplashIntroToGround:
// HeroStateMeleeSynced). q null: false.
bool TransitionMelee(const WamAttack* q, const MeleeTm& tm, uint32_t frame, uint32_t& tmB60,
                     const MeleeTransitionGlobals& g, MeleeTransitionEnv& env);

// TM +0x170 0x1108b50's callees.
struct MeleeAttackEnv {
  virtual bool Busy() = 0;                          // 0xf1f570([cache+0x2d8]) non-null
  // 0xfc5590(&q), then [cache+0x208] non-null and 0xfc7740([cache+0x208], &q, 0, 0, 0, 0, 0).
  virtual bool Query(WamAttack& q) = 0;
  virtual bool Move(const WamAttack& q) = 0;        // 0xfbe2c0(&q) non-null
  virtual bool Melee(const WamAttack& q) = 0;       // TM vf+0x168 (TransitionMelee)
};
// HTM +0x170 0x1108b50(tm): with TM +0x7c0 bit 3 clear, TM +0xb60 = +0xb74 = frame, the WAM attack query and its move
// into +0x168.
bool TmMeleeAttack(uint32_t tm7c0, uint32_t frame, uint32_t& tmB60, uint32_t& tmB74, MeleeAttackEnv& env);

// TM +0x148 0x11083e0's callees.
struct MeleeTargetEnv {
  virtual bool LockOn(float* f08) = 0;  // 0xfc8c30([cache+0x208]) non-null: *f08 its +0x8 (picker +0x300)
  virtual float GraphTime() = 0;        // 0x28cc750([cache+0x50], 0)
  virtual bool Attack() = 0;            // TM vf+0x140(target, 1, 0) 0x1108130
};
// HTM +0x148 0x11083e0(tm, target, &w, time, impact, &out): with a lock-on whose +0x8 is not before the graph time and
// a target, *out = 1 and, from window start[0] (or with impact and time >= 0, min(time + 0.1, w.combo)) outside the
// lock range, TM +0x140; *out = 0 again when that declines.
bool TmMeleeTarget(bool target, const TransitionWindow& w, float time, bool impact, uint8_t* out, MeleeTargetEnv& env);

}  // namespace msm2::state

// MSM2's web strike / web yank entry (docs/re/web-strike.md): HTM +0x260 0x110c8a0 TransitionWebLineFire, which every
// hero state's CheckTransitions tries. On a kWebStrike press (or the web yank / alternate actions) it takes the target
// from the HeroRangedTargetCollider ([cache+0x128]: the chase-zip target, slot 0x16, then 0x10481a0 types 2 and 1), runs
// the held-bot throw (HeroStateThrowHeldBot) or the enviro yank (TM +0x788) when the hero carries a bot, the target's
// web yank type (0x1460ac0: 0x5b -> TM +0x268 the bot yank on a held press) and otherwise requests HeroStateWebLineFire
// (ClassInfo 0xb23f190) with its transition data, then consumes the press.
// The hero's components and the engine calls are behind WebLineFireTmEnv, one virtual per MSM2 call (or per fixed call
// group, named where it is declared). Actors are opaque nonzero ids (0 none).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

#pragma pack(push, 1)
// HeroStateWebLineFire transition data (0x69 bytes): 0x1287f90 on TransitionData_InitBase.
struct WebLineFireData {
  uint8_t base[0x23];
  uint64_t target;    // +0x23 EntityHandle of the target (0x34d2ae0), 0 without (0x34d2b30)
  uint32_t f2b;       // +0x2b 0
  uint32_t f2f;       // +0x2f 0 (0x1287f90)
  uint32_t stance;    // +0x33 0xfb9650([cache+0x1f0])
  uint32_t anim[3];   // +0x37 the fire clip classes: 0x80043313, 0x56f1c641, 0xf3c32c1a (the HitReact path), else 0
  Vec3 vel;           // +0x43 the wall crawl / perch stances' launch (5 x facing or mover +0x60c, 7 x heading)
  Vec3 dir;           // +0x4f the heading to the target (XZ normalized), stance overrides
  float aim[2];       // +0x5b the HeroRangedTargetProcessor record's +0x10 / +0x14
  float f63;          // +0x63 -1 (0x1287f90)
  uint8_t flags67;    // +0x67 bit 0 yank mode (TM +0x7c4 bit 17 or a WebStrikeTarget), bit 1 strike mode
                      // (b21), bit 2 !lock-on target | 2-type, bits 4..7 0x98 / 0x40 / 0x50 / bit 7 type-2 target
  uint8_t flags68;    // +0x68 0x1287f90's 0x22 | ...
};
#pragma pack(pop)
static_assert(sizeof(WebLineFireData) == 0x69 && offsetof(WebLineFireData, stance) == 0x33 &&
              offsetof(WebLineFireData, vel) == 0x43 && offsetof(WebLineFireData, dir) == 0x4f &&
              offsetof(WebLineFireData, aim) == 0x5b && offsetof(WebLineFireData, flags67) == 0x67);

// HeroStateThrowHeldBot data as 0x110c8a0 builds it (0x127f9f0, 0x44 bytes).
#pragma pack(push, 1)
struct WebThrowHeldBotData {
  uint8_t base[0x23];
  uint8_t pad23;
  uint32_t f24;        // +0x24 0
  uint64_t bot;        // +0x28 EntityHandle_FromEntity of the held bot
  uint32_t tm784[3];   // +0x30 TM +0x784..+0x78f
  uint32_t f3c;        // +0x3c 0x44152663 below the ground contact (mover +0x6dc < 0), else 0xed30b40a
  uint8_t flags;       // +0x40 bit 1 below the ground contact
  uint8_t pad41[3];
};
#pragma pack(pop)
static_assert(sizeof(WebThrowHeldBotData) == 0x44);

// .data words 0x110c8a0 reads.
struct WebLineFireGlobals {
  uint32_t frame;           // 0xc10e708
  float windowRecent;       // 0x99e7ab0 (0.1)
  float windowMin;          // 0x99e7aac (0.2)
  float yankHold;           // 0x99c9b84 (0.26667)
  uint8_t altYank;          // 0x99e7880: the alternate web yank control (kYankBot 0x9207eef4)
  uint8_t altYank2;         // 0x99e7881
  uint32_t lineFireId;      // 0xb23f20c HeroStateWebLineFire's transition type id
  uint32_t throwId;         // 0xb23ea8c HeroStateThrowHeldBot's
};

// The TM words 0x110c8a0 reads and writes.
struct WebLineFireTm {
  uint8_t f7d3;     // +0x7d3 bit 0: off
  uint32_t f7c4;    // +0x7c4 bits 15, 17
  uint32_t f7d0;    // +0x7d0 0x1c000
  uint32_t fb60;    // +0xb60
  uint32_t fb6c;    // +0xb6c (written: the frame)
  float f9c;        // +0x9c the input window
  Vec3 facing;      // +0x700
  Vec3 pos;         // +0x710
  Vec3 stick;       // +0x760
  float stickAmount;  // +0x7d4
  uint32_t f784[3];   // +0x784
};

struct WebLineFireTmEnv {
  virtual ~WebLineFireTmEnv() = default;
  // HeroButtonCache [TM +0x60].
  virtual bool Pressed(uint32_t hash, float window) = 0;  // 0x1056720(cache, hash, window, 0, 0)
  // 0x1056430(cache, hash, minHold, maxAge, evenConsumed, inputHeld).
  virtual bool Held(uint32_t hash, float minHold, float maxAge, bool evenConsumed, bool inputHeld) = 0;
  virtual void Consume(uint32_t hash) = 0;                 // 0x1056b90(cache, hash, 0, 0, 0)
  virtual uint32_t InputAction8() = 0;                     // 0x381260(0xac3d400, 8)
  virtual bool PickerBuffered4() = 0;                      // 0xfc9430([cache+0x208], 4)
  // HeroRangedTargetCollider [cache+0x128].
  virtual bool CollSlotFlag(uint32_t slot) = 0;            // 0x1048c30(coll, slot)
  virtual uint32_t CollSlotHandle(uint32_t slot) = 0;      // 0x1048510(coll, &h, slot, 0)
  virtual uint64_t CollTarget(uint32_t type) = 0;          // 0x10481a0(coll, type, 1)
  virtual uint32_t CollF68() = 0;                          // coll +0x68
  // The record 0x10ddbd0([cache+0x138], &out, 1) returns (0x18 bytes; +0x10 / +0x14 go to the data's aim).
  virtual void ProcessorRecord1(float out[6]) = 0;
  virtual uint64_t Resolve(uint32_t handle) = 0;           // 0x28a8970
  // The hero's HeroChaseZip (0xb1f1500): false without; its target handle 0xf14650.
  virtual bool ChaseZip() = 0;
  virtual uint32_t ChaseZipTarget() = 0;
  virtual bool TmVf120(uint64_t actor) = 0;                // TM +0x120(actor)
  // The target's WebStrikeTarget (0xad99bb0): false without; else 0x62e4c0(c, TM +0x7d4, &TM +0x760) (valid),
  // 0x62e4b0 (forces yank mode), 0x62e4a0 (forces strike mode).
  virtual bool WebStrikeTarget(uint64_t actor, float stickAmount, const Vec3& stick, bool* valid, bool* yank,
                               bool* strike) = 0;
  // The target's PropCarryableBody (0xae95e00): false without; its +0x182 bit 0.
  virtual bool PropCarryable(uint64_t actor, bool* f182) = 0;
  // The hero's HeroWebLineFireTracker (0xb23f290): false without; its +0x50 (0x1288270 refuses no target while
  // it is not <= 0).
  virtual bool LineFireTracker(float* f50) = 0;
  // [cache+0x1c0]: the hero's held-bot component.
  virtual bool HasThrowComponent() = 0;
  virtual uint64_t HeldBot() = 0;                          // 0x10c8cf0(comp)
  virtual uint64_t BotHandle(uint64_t bot) = 0;            // EntityHandle_FromEntity 0x34d2ea0
  virtual float MoverF6dc() = 0;                           // [cache+0xf8] +0x6dc
  virtual bool RequestThrowHeldBot(const WebThrowHeldBotData& d) = 0;  // sm vf+0x50(0xb23ea10, d)
  virtual bool StateRequested() = 0;                       // sm +0xe38
  virtual bool ThrowCanYank(uint64_t target) = 0;          // 0x10c7fc0(comp, target)
  virtual bool TmVf788(uint64_t target) = 0;               // TM +0x788(target)
  // The DamagePacket 0x110c8a0 builds (0x39ec800 / 0x39ef460, +0x138 the hero's actor handle 0x29ba730, flags 0x200,
  // 0xbe01e0(p, 0x87)) and, with a target, its HitReactGame (0xadf08f0): false without (or target 0); else
  // 0x69a3d0(c, 0, 0, &p, 0).
  virtual bool HitReactAccepts(uint64_t target, bool* accepts) = 0;
  virtual bool ThrowF80e0() = 0;                           // 0x10c80e0(comp)
  virtual bool WamTargetPicker() = 0;                      // [cache+0x1e8] != 0
  virtual bool TargetOnGround(uint64_t target) = 0;        // 0xfb55c0
  virtual bool TargetNearGround(uint64_t target) = 0;      // 0xfb5510(target, -1)
  virtual uint32_t YankType(uint64_t target) = 0;          // 0x1460ac0(target, hero, 0)
  virtual bool TmVf268(uint64_t target, uint32_t type) = 0;  // TM +0x268(target, type, 0, 0, 0)
  virtual uint32_t Stance() = 0;                           // 0xfb9650([cache+0x1f0])
  virtual uint64_t TargetHandle(uint64_t target) = 0;      // 0x34d2ae0 of the target's id
  virtual bool StateIs(uint32_t classInfo) = 0;            // the global 0xb223c48 non-null and ClassInfo_IsA it
  // The hero's HeroStateWebLineFire component: false without, else its +0x1d9; HeroStateWingsuitGlide's +0x104.
  virtual bool LineFireComponent(uint8_t* f1d9) = 0;
  virtual bool GlideComponent(uint8_t* f104) = 0;
  virtual Vec3 TargetPosition(uint64_t target) = 0;        // 0x378800
  virtual Vec3 MoverF60c() = 0;                            // [cache+0xf8] +0x60c
  virtual bool RequestWebLineFire(const WebLineFireData& d) = 0;  // sm vf+0x50(0xb23f190, d)
};

// HTM +0x260 0x110c8a0(tm, prev, flags): flags bit 0 refuses a request without a target (with collider +0x68 or TM
// +0x7d0 & 0x1c000 also), bit 1 goes to the data's +0x68 bit 3; prev is the target the caller already has.
bool TransitionWebLineFire(WebLineFireTm& tm, uint64_t prev, uint32_t flags, const WebLineFireGlobals& g,
                           WebLineFireTmEnv& env);

}  // namespace msm2::state

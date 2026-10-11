// MSM2's web yank request: HeroTransitionManager +0x268 (HTM slot 77) 0x110d4b0, which HeroStateWebLineFireLocal's
// CheckTransitions 0x128a460 (and the held-press path of TM +0x260) calls with the target, the yank kind and flags. It
// asks the target's HitReactGame for the reaction to the kind and requests HeroStateWebYankStruggle / WebYankAndThrow /
// WebYankAndThrowDown / SyncedThrow / WebYankAirSlam / WebYankLiftAndSlam / WebYankGeneric. Recon: docs/re/web-yank.md.
// The hero's components, the target's reaction data and the engine calls are behind WebYankEnv, one virtual per MSM2
// call (or per fixed call group, named where it is declared). Actors are the actor's bytes (+0x8 word, +0xc dword).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

// The TM fields 0x110d4b0 reads.
struct WebYankTm {
  uint32_t f7c4;       // +0x7c4 bit 17 refuses the yank, bit 18 refuses the struggle / throw states
  uint32_t f784[3];    // +0x784 the synced throw's direction
};

// .data words 0x110d4b0 reads: the state-machine type ids each data constructor stores (set at startup) and 0x99e80b8.
struct WebYankGlobals {
  uint8_t f80b8;       // 0x99e80b8: 0 turns a struggle (kind 0x12) into kind 0xd
  uint32_t idStruggle, idAndThrow, idAndThrowDown, idAirSlam, idLiftAndSlam, idGeneric, idSyncedThrow;
};

// 0x110d4b0's arguments after the TM and the target: flags (r9d) and the call's two stack arguments.
//   bit 1 (2): the line's location is attached on side 1; bit 2 (4): 0x69b000's "air" argument and the struggle -> 0xd
//   swap; bit 3 (8) / bit 6 (0x40): the throw data's flag bits; bit 4 (0x10): refuse when the kind ends as 0xa; bit 5
//   (0x20): the generic data's kind byte stays 0; bit 7 (0x80): pick the button 0x381260(7) instead of kWebYankBot.
struct WebYankArgs {
  int32_t kind;        // -1: 0x69b000 picks it from the target's reaction data
  uint32_t flags;
  bool hasLocation;    // [rsp+0x28] (a WebLineLocation to copy into the data) is non-null, else the fresh one on the target
  uint8_t byteArg;     // [rsp+0x30] low byte: the generic data's +0x8d
};

// What 0x69ae40 leaves in the 0x2d0 byte reaction record at +0x2b8 / +0x2c8: two reaction descriptors (objects with a
// virtual "has tag" at vf +0x40 and plain fields), null when the reaction has none.
struct WebYankInfo {
  const uint8_t* desc2b8;
  const uint8_t* desc2c8;
};

struct WebYankEnv {
  virtual ~WebYankEnv() = default;
  virtual uint32_t Stance() = 0;                                  // 0xfb9650([cache+0x1f0])
  virtual uint32_t ButtonHash(uint32_t slot) = 0;                 // 0x381260(.data 0xac3d400, slot)
  // The target's component of a class: Actor_FindComponent(actor + 0x80) when its +0x88 word is nonzero, else
  // 0x29bea20(actor + 0x58). HitReactGame is 0xadf08f0, Health 0xc21e6b0.
  virtual uint64_t FindComponent(const uint8_t* actor, uint32_t cls) = 0;
  // 0x69b000(hitReact, hero, bit2, &kind): the reaction manager's kind for the hero's hit (0xa: none); stores it too.
  virtual uint32_t ResolveKind(uint64_t hitReact, bool bit2, uint32_t* kindSlot) = 0;
  // A DamagePacket for the kind (0x39ec800 / vf10, +0x138 = key, 0x39ef460's flags |= 0x200, 0xbe01e0(kind)) tried on
  // 0x69a3d0(hitReact, 0, 0, packet, 0), then destroyed.
  virtual bool PacketAccepts(uint64_t hitReact, uint32_t kind, uint32_t key) = 0;
  virtual bool KindOk(uint64_t hitReact, uint32_t key, uint32_t kind) = 0;  // 0x69bec0
  virtual bool HealthDown(uint64_t health) = 0;                   // Health vf +0x50
  virtual uint8_t HealthFlags(uint64_t health) = 0;               // Health +0x100
  // The WebLineLocation on the target (0x34d2b30, 0x1160d50, 0x11610d0(loc, id), 0x1161130(loc, 0)) and its attach.
  virtual void LocNew(uint32_t id) = 0;
  virtual void LocSetAttached(uint32_t side) = 0;                 // 0x1161030(loc, 0, side)
  virtual void LocCopy(uint8_t dst[0x40], bool given) = 0;        // 0x115f9b0(dst, the given location or the fresh one)
  virtual void InfoNew() = 0;                                     // 0x696af0 (descriptors null)
  virtual bool InfoFill(uint64_t hitReact, uint32_t kind, uint32_t key, WebYankInfo* info) = 0;  // 0x69ae40
  virtual void InfoDone() = 0;                                    // 0x696ba0
  virtual bool DescHas(const uint8_t* desc, uint32_t hash) = 0;   // desc vf +0x40
  virtual bool HasHeld() = 0;                                     // [cache+0x1c0] != 0 (the hero holds something)
  virtual Vec3 MoverVec() = 0;                                    // [cache+0xf8] vf +0x80(buf, 1)
  virtual uint64_t EntityHandle(const uint8_t* actor) = 0;        // 0x34d2b10
  virtual bool Request(uint32_t cls, const uint8_t* data) = 0;    // sm vf +0x50(ClassInfo RVA, data)
  virtual bool MachineLocked() = 0;                               // [sm+0xe38] != 0: no button consume
  virtual void Consume(uint32_t key) = 0;                         // HeroButtonCache_Consume(tm +0x60, key, 0, 0, 0)
};

// HeroStateWebYank* ClassInfo RVAs.
inline constexpr uint32_t kClsWebYankStruggle = 0xb241cf0, kClsWebYankAndThrow = 0xb240010,
                          kClsWebYankAndThrowDown = 0xb240150, kClsWebYankAirSlam = 0xb23fc50,
                          kClsWebYankLiftAndSlam = 0xb241ab0, kClsWebYankGeneric = 0xb2418a0,
                          kClsSyncedThrow = 0xb23e310;

// TM +0x268 0x110d4b0(tm, target, args, location): owner = tm +0x10's actor (its +0x8 / +0xc make the hero's id).
bool TransitionWebYank(const WebYankTm& tm, const uint8_t* owner, const uint8_t* target, const WebYankArgs& a,
                       const WebYankGlobals& g, WebYankEnv& env);

// 0x696fa0 / 0x697120 on the reaction record: the descriptors say the reaction is a throw / a synced throw.
bool WebYankInfoIsThrow(const WebYankInfo& i, WebYankEnv& env);
bool WebYankInfoIsSynced(const WebYankInfo& i, WebYankEnv& env);

// HTM +0x480 0x1120e60: the synced throw on a target without the reaction lookups (the other path into the same state).
struct SyncedThrowTmEnv {
  virtual ~SyncedThrowTmEnv() = default;
  virtual uint64_t HandleOfId(uint32_t id) = 0;                   // 0x34d2ae0(&id): the entity handle of an actor id
  virtual bool Request(uint32_t cls, const uint8_t* data) = 0;    // sm vf +0x50(HeroStateSyncedThrow, data)
};
// `object` is the target's physics object ([actor +0], null for none): +0x78 a scale, +0x20 .. +0x28 a Vec3.
bool TransitionSyncedThrow(const uint8_t* target, const uint8_t* object, uint32_t idSyncedThrow, SyncedThrowTmEnv& env);

}  // namespace msm2::state

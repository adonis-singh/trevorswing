// HeroStateWebYankAndThrow (ClassInfo 0xb240010, 0x3a0 bytes, vtable 0x544f5a0) and its Local (0xb240360, 0x438 bytes, vtable
// 0x544faf8): the web yank's spin and throw, which the Web Whip (kind 0x13, WebWhipPitchPerk) uses (docs/re/web-yank.md). Ported here:
// the processor's vf10 0x1298260, vf21 0x1298c00 (the perk's clips), vf22 0x1298e20 (the intro event and the entry's tail), vf13 0x12987a0
// (OnExit) and the Local's vf10 0x12a27e0 and CheckTransitions 0x12a2a90. Every engine call is one virtual of AndThrowEnv.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

// Processor fields (0x3a0 bytes).
inline constexpr size_t kAtActor = 0x10, kAtCache = 0xf0, kAtTarget = 0x308, kAtKind = 0x398, kAtFlags = 0x39c, kAtFlags2 = 0x39d;
struct AndThrowProc {
  uint8_t b[0x3a0];
};
// Local fields (0x438 bytes).
inline constexpr size_t kAtlCache = 0x128;
struct AndThrowLocal {
  uint8_t b[0x438];
};

// .rdata float 0x53059a0 (the Local's transition window).
struct AtGlobals {
  float checkWindow;
};

struct AndThrowEnv {
  virtual ~AndThrowEnv() = default;
  virtual uint32_t HeroId() = 0;                                       // 0x29ba730(self)
  virtual const uint8_t* Entity(uint32_t id) = 0;                      // 0x28a8970(&id)
  // The actor's / entity's component of a class (Actor_FindComponent 0x29bd860 or 0x29bea20 by the selector word); bytes, null for none.
  virtual const uint8_t* FindComp(const uint8_t* actor, uint32_t cls) = 0;
  // ---- processor
  virtual void BaseInit() = 0;                                         // HeroStateWebYankBase::vf10 0x12a4ef0
  virtual void BaseVf21() = 0;                                         // HeroStateWebYankBase::vf21 0x12a5990
  virtual uint32_t PerkYank(const uint8_t* perk, bool air) = 0;        // 0x15a08f0
  virtual uint32_t PerkThrow(const uint8_t* perk, bool air) = 0;       // 0x15a08b0
  virtual float PerkRate(const uint8_t* perk) = 0;                     // 0x15a0890
  virtual float PerkSpeed(const uint8_t* perk) = 0;                    // 0x15a0910
  virtual const uint8_t* HeroConfig() = 0;                             // 0x10b7370([[cache]+0x178]): the hero's config record
  virtual uint8_t* Graph() = 0;                                        // [[cache]+0x50]: the anim graph (flags at +0x74)
  virtual void GraphTag(uint32_t hash, uint32_t value) = 0;            // 0x28ce990(graph, hash, value)
  virtual uint8_t* PostMessage(uint32_t key, uint32_t hero) = 0;       // 0x2a3eea0(.data 0xbb51c20, key, hero, 0, ...): the message
  virtual void Call12a76f0() = 0;                                      // the base's entry continuation
  virtual void Call12a6fe0() = 0;
  virtual void TailVf110() = 0;                                        // self vf +0x110
  virtual void TailVf118() = 0;                                        // self vf +0x118
  virtual void Tail129aa50() = 0;                                      // jmp 0x129aa50(self)
  virtual void BaseExit(uint64_t next) = 0;                            // HeroStateWebYankBase::vf13 0x12a57c0
  virtual bool HasPose() = 0;                                          // [[cache]+0x60] != 0
  virtual void PoseCall(uint32_t a, uint32_t b) = 0;                   // that object's vf +0x58(a, b)
  virtual void ReleaseHandle(size_t offset) = 0;                       // 0x29bd730(&self+offset)
  virtual void SturdyOff(const uint8_t* perk) = 0;                     // 0x1595d30
  virtual const uint8_t* Cache228() = 0;                               // [[cache]+0x228]
  virtual void Call10537b0() = 0;                                      // 0x10537b0([[cache]+0x228])
  virtual const uint8_t* Call2be4170() = 0;                            // 0x2be4170(actor)
  virtual void Call2bd7490(const uint8_t* obj, uint32_t target) = 0;   // 0x2bd7490
  virtual bool Vf6() = 0;                                              // self vf +0x30
  virtual void CombatCameraOff() = 0;                                  // 0x103c0f0([[cache]+0x110])
  virtual bool HasStance() = 0;                                        // [[cache]+0x1f0] != 0
  virtual void StanceClear() = 0;                                      // 0xfb95f0(stance), 0xfbb010(stance, 0x200000)
  virtual bool HasMover() = 0;                                         // [[cache]+0xf8] != 0
  virtual void MoverClearBits(uint32_t keep) = 0;                      // [mover+0x77c] &= keep
  // ---- Local
  virtual void LocalBaseInit() = 0;                                    // HeroStateWebYankBaseLocal::vf10 0x12a79b0
  virtual void Init420(uint8_t* obj) = 0;                              // 0x3676910(self+0x420, 0): initialises the 0x18 bytes at obj
  virtual uint64_t MessageClass(const char* name) = 0;                 // 0x3505f00(name)
  virtual bool ObjVf700() = 0;                                         // [self+0x110] vf +0x700(0, 0, 0)
  virtual bool ObjVfC8(float w) = 0;                                   // vf +0xc8(w, 0, 0)
  virtual bool Call108ac00() = 0;
  virtual bool ObjVfF8() = 0;                                          // vf +0xf8(0)
  virtual uint32_t SelfVf88() = 0;
  virtual uint8_t SelfVf80() = 0;
  virtual bool ObjVf2a8(uint8_t a, uint32_t b, float w) = 0;           // vf +0x2a8(a, b, 0, 0, w)
  virtual bool ObjVfB0() = 0;                                          // vf +0xb0(&zero vec, 0, 0)
  virtual bool Transitions() = 0;                                      // 0x11a0de0(self, &self+0x344, -1, 0)
};

void AtInit(AndThrowProc& p, AndThrowEnv& env);                                          // vf10 0x1298260
void AtPerkClips(AndThrowProc& p, AndThrowEnv& env);                                     // vf21 0x1298c00
void AtEntryTail(AndThrowProc& p, AndThrowEnv& env);                                     // vf22 0x1298e20
void AtOnExit(AndThrowProc& p, uint64_t next, AndThrowEnv& env);                         // vf13 0x12987a0
void AtlInit(AndThrowLocal& l, AndThrowEnv& env);                                        // vf10 0x12a27e0
bool AtlCheckTransitions(AndThrowLocal& l, const AtGlobals& g, AndThrowEnv& env);       // vf12 0x12a2a90

}  // namespace msm2::state

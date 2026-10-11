// HeroStateWebYankBaseLocal (the Local base of every yank state; HeroStateWebYankAndThrowLocal derives from it): vf10 0x12a79b0 (init), vf11 0x12a7a40
// (OnEnter) and vf13 0x12a7f10 (OnExit), ported from the disassembly. Every engine call is one virtual of WylEnv. Local fields (0x438 bytes for the
// AndThrow Local; see msm2/state_web_yank_and_throw_local.h): +0x10 actor, +0x128 cache, +0x140 + i * 0x40 the target locations (WebLineLocation, 0x40 bytes
// each, i < +0x340), +0x340 their count (data +0x7c plus one), +0x374 byte, +0x378 float, +0x37c qword, +0x380 byte (data +0x7d bit 1), +0x382 byte (the lock
// is held), +0x384 byte, +0x388 qword, +0x390 dword, +0x394 / +0x398 / +0x39c the direction from the hero to the target (x, 0, z), +0x3a0 / +0x3c4 objects.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"

namespace msm2::state {

struct WylEnv {
  virtual ~WylEnv() = default;
  // ---- vf10
  virtual void InitDriver(AndThrowLocal& l) = 0;                          // HeroStateLocal_InitDriver 0x119f2a0(self)
  virtual void InitObject(uint8_t* o) = 0;                                // 0x1465bc0(o)
  virtual uint64_t MessageClass(const char* name) = 0;                    // 0x3505f00(name)
  // ---- vf11
  virtual void DriverEnter(AndThrowLocal& l, const uint8_t* data) = 0;    // StateDriverBase::vf11 0x3678b70(self, data)
  virtual void LocCopy(uint8_t* dst, const uint8_t* src) = 0;             // 0x115f9b0(dst, src)
  virtual void LocTemp() = 0;                                             // 0x34d2b30(&tmp), then 0x1160d50(&tmp): a temporary that is not used
  virtual void LocSetA(uint8_t* loc, uint32_t v) = 0;                     // 0x11610d0(loc, v)
  virtual void LocSetB(uint8_t* loc, uint8_t v) = 0;                      // 0x1161130(loc, v)
  virtual uint32_t LocEntityAt(size_t off) = 0;                           // *0x11602a0(self + off, &tmp)
  virtual const uint8_t* Entity(uint32_t id) = 0;                         // 0x28a8970(&id)
  virtual const uint8_t* Transform(const uint8_t* entity) = 0;            // [entity]: the entity's transform record (its position at +0x30), null for none
  virtual Vec3 ActorPosition(AndThrowLocal& l) = 0;                       // Driver_ActorPosition 0x29ba760(self)
  virtual const uint8_t* ActorTransform(AndThrowLocal& l) = 0;            // [[actor]]: the actor's matrix record, or .data 0xa019980 without one (+0x20 qword, +0x28 dword)
  virtual uint8_t* WamObj208() = 0;                                       // [[cache]+0x128] +0x208 (the WAM user's object; the code does not test it on entry)
  virtual uint8_t* Obj188() = 0;                                          // [[cache]+0x128] +0x188
  virtual uint8_t* Obj160() = 0;                                          // [[cache]+0x128] +0x160
  virtual uint8_t* Obj1b8() = 0;                                          // [[cache]+0x128] +0x1b8
  virtual void Call_afa480(AndThrowLocal& l) = 0;                         // 0xafa480(actor)
  virtual void Call_afa4a0(AndThrowLocal& l) = 0;                         // 0xafa4a0(actor)
  virtual void LockHold(const uint8_t* entity) = 0;                       // 0xf272a0([[cache]+0x1a8], entity, 0x10000, -1.0, -1.0, 4)
  virtual bool HasLock() = 0;                                             // [[[cache]+0x128]+0x1a8] != 0
  virtual void LockRelease() = 0;                                         // 0xf26f10(lock, 0)
  // ---- vf13
  virtual void DriverExit(AndThrowLocal& l) = 0;                          // HeroStateBaseLocal_OnExit 0x119f330(self)
  virtual uint32_t HeroId(AndThrowLocal& l) = 0;                          // 0x29ba730(self)
  virtual void PostEntityMessage(uint32_t hero, uint32_t id) = 0;         // 0x2a3f080(.data 0xbb51c20, 0x620097db, hero, &id, 1, 0, 0, 0, 0, 0.0, 0.0, 0, 0)
};

void WylInit(AndThrowLocal& l, WylEnv& env);                              // vf10 0x12a79b0
void WylOnEnter(AndThrowLocal& l, const uint8_t* data, WylEnv& env);      // vf11 0x12a7a40
void WylOnExit(AndThrowLocal& l, WylEnv& env);                            // vf13 0x12a7f10

}  // namespace msm2::state

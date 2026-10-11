// HeroStateWebYankBase's OnEnter (vf11) 0x12a4f70: the base of every yank state (HeroStateWebYankAndThrow's AtOnEnter calls it first, msm2/state_web_yank_and_throw_proc.h
// BaseEnter). From the disassembly. It copies the data's flags and target locations into the instance, derives the horizontal direction from the hero to the target
// (+0x2c4 / +0x2cc), reads the target list of the hero's look object ([cache+0x1f8]) into the line handles, creates the ShotBase damage component on each target, sets the
// camera and tracker state and registers two message handlers (0x12a73d0 / 0x12a7420: their bodies are not ported). Every engine call is one virtual of WybEnv.
// Instance fields: +0x100 + i * 0x50 the locations (i <= data +0x7c, at most 4 more than the first), +0x140 + i * 0x50 a handle (the ShotBase component made for the target),
// +0x144 / +0x148 the line event handles, +0x14c / +0x14d created flags, +0x14e any created, +0x290 count, +0x2c4 / +0x2cc the direction, +0x2e8 the clip hash,
// +0x2ec / +0x2ed flags (data +0x7d: bit 1 -> +0x2ec bit 6, bit 3 -> +0x2ec bit 7, bit 0 -> +0x2ed bit 2, +0x2ec bit 1 = not +0x2ed bit 2).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"

namespace msm2::state {

// The look object's target list (0x1160240): two handles and the count (the stack words rsp+0x70 .. +0x78).
struct WybLineList {
  uint32_t handle[2];
  int32_t count;
};

struct WybGlobals {
  float minusTen;      // 0x532ae04 (-10.0)
  float fourPi;        // 0x53655e0 (12.5664)
  float shotDelay;     // 0x52fa0d8 (0.45)
  uint64_t key1, key2; // .data 0xba45ee0 / 0xba802f8 (the handlers' message keys, set at startup)
};

struct WybEnv {
  virtual ~WybEnv() = default;
  virtual void StateOnEnter(AndThrowProc& p, const uint8_t* data) = 0;      // State_OnEnter 0x3673ab0(self, data)
  virtual void LocCopy(uint8_t* dst, const uint8_t* src) = 0;               // 0x115f9b0(dst, src)
  virtual void LocTemp() = 0;                                               // 0x34d2b30(&tmp), 0x1160d50(&tmp): a temporary that is not used
  virtual void LocSetA(uint8_t* loc, uint32_t v) = 0;                       // 0x11610d0(loc, v)
  virtual void LocSetB(uint8_t* loc, uint8_t v) = 0;                        // 0x1161130(loc, v)
  virtual uint32_t LocEntityAt(size_t off) = 0;                             // *0x11602a0(self + off, &tmp)
  virtual const uint8_t* Entity(uint32_t id) = 0;                           // 0x28a8970(&id)
  virtual const uint8_t* FindComp(const uint8_t* actorOrEntity, uint32_t cls) = 0;  // 0x29bd860 / 0x29bea20
  virtual const uint8_t* Transform(const uint8_t* entity) = 0;              // [entity]: the transform record (position at +0x30), null for none
  virtual Vec3 ActorPosition(AndThrowProc& p) = 0;                          // Driver_ActorPosition 0x29ba760(self)
  virtual const uint8_t* ActorTransform(AndThrowProc& p) = 0;               // [[actor]], or .data 0xa019980 without one (+0x20 qword, +0x28 dword)
  virtual void LineList(WybLineList& out) = 0;                              // 0x1160240([cache+0x1f8], &out), then 0x115f8b0([cache+0x1f8])
  virtual const uint8_t* ObjC10(uint32_t i) = 0;                            // 0x1160c10([cache+0x1f8], i): a record with a handle at +0xc
  virtual uint8_t ObjC40(uint32_t a, uint32_t b) = 0;                       // 0x1160c40([cache+0x1f8], a, b)
  virtual const uint8_t* HandleObject(uint32_t h) = 0;                      // 0x29bd7b0(&h): the line event object (its type at +0xb8)
  virtual void ObjA8Vf50(uint32_t mask) = 0;                                // [[cache]+0xa8] vf +0x50(mask)
  virtual void MoverSetF5c8(float a, float b, float c) = 0;                 // Mover_SetF5c8 0x3514e50([[cache]+0xf8], a, b, c)
  virtual uint32_t HeroId(AndThrowProc& p) = 0;                             // 0x29ba730(self)
  virtual void PostEntityMessage(uint32_t hero, uint32_t id) = 0;           // 0x2a3f080(.data 0xbb51c20, 0xf465e05f, hero, &id, 1, 0, 0, 0, 0, 0.0, 0.0, 0, 0)
  virtual uint32_t AddShotComponent(const uint8_t* entity) = 0;             // the component descriptor 0x3b2d190 / 0x3b39360 (flags |= 4, a float 1.0), 0x28a42c0(entity, .data 0xc2164f0, &desc), 0x3b36b60, 0x3b2e580: its handle (+0x1c)
  virtual void TrackerSet(const uint8_t* tracking, uint32_t v) = 0;         // 0x1010720(tracking, v)
  virtual void HeroTrackingOn(const uint8_t* tracking) = 0;                 // 0x1013280(tracking)
  virtual float MoverF6dc() = 0;                                            // [[[cache]+0xf8]+0x6dc]
  virtual bool HasObj318() = 0;                                             // [[cache]+0x318] != 0
  virtual void Obj318Enter(float delay) = 0;                                // 0x3260850(obj), then 0x325e780(obj, 0x6c8e2082, 1, 1, 0, delay, delay, 0) and the same with 0x96811de1
  virtual void Call_fbb0a0() = 0;                                           // 0xfbb0a0([[cache]+0x1f0])
  virtual void TrackerFallMode() = 0;                                       // Tracker_SetFallMode 0xf329f0([[cache]+0x250], 0, 0, 0), then 0xf32b40
  virtual void RegisterHandler(uint32_t fnRva, uint64_t key) = 0;           // 0x29b9ef0(self, {fn, 0, 0, key, 0, 0x10101})
  virtual bool MsgIsReact(const uint8_t* msg) = 0;                          // 0x3258280(msg)
  virtual void LineEventSet(const void* eventObj, uint8_t v) = 0;           // 0x10352c0(eventObj, v)
};

void WebYankBaseOnEnter(AndThrowProc& p, const uint8_t* data, const WybGlobals& g, WybEnv& env);  // vf11 0x12a4f70
// The two message handlers OnEnter registers (0x29b9ef0): the first takes the new clip pair from a reaction message (msg +0x144 / +0x148), the second switches the line events
// of side msg +0x138 (0: the second event, 1: the first) on or off.
void WebYankBaseOnReact(AndThrowProc& p, const uint8_t* msg, WybEnv& env);       // 0x12a73d0
void WebYankBaseOnLineEvent(AndThrowProc& p, const uint8_t* msg, WybEnv& env);   // 0x12a7420

}  // namespace msm2::state

// HeroStateWebYankAndThrow's OnEnter 0x1298330 (vf11), the message handler 0x12989c0 (vf15), the processor batch 0x1299db0 with its per-instance
// steps 0x129b110 (the button latch and the carry blend) and 0x12a7930 (four virtuals), and the yank base's own functions it calls: the init
// 0x12a4ef0, the look limits 0x12a5990, the exit 0x12a57c0 and the entry's two continuations 0x12a76f0 / 0x12a6fe0. The third part of the Web Whip
// port (msm2/state_web_yank_and_throw.h, ..._local.h). Every engine call is one virtual of AtProcEnv.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"
#include "msm2/state_web_yank_and_throw_local.h"

namespace msm2::state {

// Processor fields used here (0x3a0 bytes; the common ones are in state_web_yank_and_throw.h):
//   +0x100 WebLineLocation of the target (0x28 bytes)  +0x144 / +0x148 handles of the two line events  +0x14c..+0x14e flags of the first one (0x50 each)
//   +0x290 count of line events  +0x2ec flags (bit 1: the first line only)  +0x2ed flags (bit 0 camera, bit 1, bit 4 / 5: the entry's continuations done)
//   +0x2f8 / +0x2f0 / +0x2f4 handles  +0x2fc phase  +0x308 target entity handle  +0x30c / +0x310 / +0x314 the handler's target actor, float, vec3
//   +0x320 .. +0x340 the data's +0x8c block  +0x348 float spin time  +0x358 / +0x35c / +0x360 floats (the press window, its counter, the blend)
//   +0x374 float  +0x398 kind  +0x39c flags (bit 1 / 2 / 3 / 4 / 6)  +0x39d flags (bit 1 / 2 / 3 / 4)
struct AtProcGlobals {
  float one;          // 0x52f5cb8 (1.0)
  float minusOne;     // 0x52f5cbc (-1.0)
  float quarterPi2;   // 0x52f8518 (1.5708)
  float carryScale;   // 0x5326004 (0.65)
  float minus180, plus180, minus90, plus90;  // 0x5367d98, 0x531efbc, 0x531efdc, 0x531efb8 (the look limits)
  uint64_t handlerKey;                       // .data 0xba4dab8 (set at startup)
};

struct AtProcEnv : AndThrowEnv {
  // ---- OnEnter
  virtual void BaseEnter(const uint8_t* data) = 0;                           // HeroStateWebYankBase::vf11 0x12a4f70(self, data)
  virtual void LocSetAttached(uint8_t side) = 0;                             // 0x1161030(self+0x100, 0, side)
  virtual uint32_t LocId1160180() = 0;                                       // *0x1160180(self+0x100, &tmp, 1)
  virtual uint32_t LocEntity() = 0;                                          // *0x11602a0(self+0x100, &tmp)
  virtual uint32_t Call145fe00() = 0;                                        // *0x145fe00(&tmp, actor, 2)
  virtual void SturdyOn(const uint8_t* perk) = 0;                            // 0x1595e50(perk)
  virtual void MomentumOn(const uint8_t* perk, uint32_t target) = 0;         // 0x1598cc0(perk, target id)
  virtual void StanceSet() = 0;                                              // 0xfbbe60(stance) then 0xfb8c80(stance, 0x200000)
  virtual void MoverSetBits(uint32_t bits) = 0;                              // [[[cache]+0xf8]+0x77c] |= bits
  virtual void SelfVfA8() = 0;                                               // self vf +0xa8()
  virtual void SelfVfB0() = 0;                                               // self vf +0xb0()
  virtual uint8_t* LineEvent(size_t handleOffset) = 0;                       // 0x29bd7b0(&self+off): the line event object (its location is +0x4c), null for none
  virtual uint8_t LineEventQuery(uint8_t* loc, uint8_t idx) = 0;             // 0x1160220(loc, idx)
  virtual void LineEventAttach(uint8_t* loc, uint8_t idx, uint8_t side) = 0;  // 0x1161030(loc, idx, side)
  virtual void RegisterHandler(uint32_t fnRva, uint64_t key) = 0;            // 0x29b9ef0(self, {fn, 0, 0, key, 0, 0x10101})
  // ---- message handler
  virtual uint64_t MsgClassOf(const void* msg) = 0;                          // [msg]
  virtual bool MsgLookup(const void* msg, uint32_t hash, uint32_t* idx) = 0;  // 0x3093b20([msg]+0x10, hash): the field's index byte
  virtual bool MsgRead(const void* msg, uint32_t idx, void* out, uint32_t size) = 0;  // 0x35051c0(msg, idx, out, size)
  virtual bool MsgPresent(const void* msg, int32_t idx) = 0;                 // [msg + 0x410 + idx] != 0
  virtual void HandleInit(uint8_t* handle) = 0;                              // 0x34d2b30(handle)
  virtual uint32_t HandleId(const uint8_t* handle) = 0;                      // *0x34d2e50(handle, &tmp)
  virtual void StateMessageApply(AndThrowProc& p, const void* msg, uint8_t flag) = 0;  // 0x3674ba0(self, msg, snap facing flag)
  virtual float GraphTime() = 0;                                             // 0x28cc750(graph, 0)
  virtual float GraphRate() = 0;                                             // 0x28cc700(graph, 0)
  virtual float Call129a670(AndThrowProc& p) = 0;                            // 0x129a670(self)
  virtual void WamCarry(const uint8_t* wam, float t, float blend) = 0;       // 0x102f710(wam, 0, t, blend)
  // ---- batch
  virtual bool ButtonDown(uint32_t hash) = 0;                                // 0x1056430([[cache]+0x68], hash, 0.0, -1.0, true, false)
  virtual uint32_t ButtonHash(uint32_t slot) = 0;                            // 0x381260(.data 0xac3d400, slot)
  virtual void WamUserEnd() = 0;                                             // 0x1047870([[cache]+0x128])
  virtual void WamUserCarry(const uint8_t* entity, uint32_t loc, float v) = 0;  // 0x1047b30([[cache]+0x128], entity, loc, v)
  virtual uint32_t LocId11606f0(AndThrowProc& p) = 0;                        // 0x11606f0(self+0x100)
  virtual void SelfVfD0(AndThrowProc& p, float dt) = 0;                      // self vf +0xd0(dt): the phase machine (AtPhaseStep, msm2/state_web_yank_and_throw_phase.h)
  virtual void SelfVfD8(AndThrowProc& p, float dt) = 0;                      // self vf +0xd8(dt)
  virtual void SelfVfF0(AndThrowProc& p) = 0;                                // self vf +0xf0
  virtual void SelfVf108(AndThrowProc& p) = 0;                               // self vf +0x108 (tail call)
  // ---- the yank base
  virtual void InitProcessor() = 0;                                          // HeroState_InitProcessor 0x119deb0(self)
  virtual void LookYaw(float lo, float hi) = 0;                              // 0x1160dd0([[cache]+0x1f8], lo, hi)
  virtual void LookPitch(float lo, float hi) = 0;                            // 0x1160da0([[cache]+0x1f8], lo, hi)
  virtual void LookDone() = 0;                                               // 0x1160dc0([[cache]+0x1f8])
  virtual void ExitBase() = 0;                                               // StateProcessorBase::vf13 0x3674a80(self)
  virtual uint32_t LocEntityAt(size_t offset) = 0;                           // *0x11602a0(self+offset, &tmp)
  virtual void Call1011100(const uint8_t* comp) = 0;                         // 0x1011100(comp)
  virtual void Call1010230(const uint8_t* comp, uint32_t a, uint32_t b) = 0;  // 0x1010230(comp, a, b)
  virtual void SelfVf138() = 0;                                              // self vf +0x138
  virtual bool HasObjA8() = 0;                                               // [[cache]+0xa8] != 0
  virtual void ObjA8Vf58(uint32_t mask) = 0;                                 // [[cache]+0xa8] vf +0x58(mask)
  virtual bool HasObj1f8() = 0;                                              // [[cache]+0x1f8] != 0
  virtual void Obj1f8Call1161330(uint8_t v) = 0;                             // 0x1161330([[cache]+0x1f8], v)
  virtual bool HasObj318() = 0;                                              // [[cache]+0x318] != 0
  virtual void Obj318End() = 0;                                              // 0x32607f0(obj) then 0x325e720(obj, 0x6c8e2082, 0), (obj, 0x96811de1, 0)
  virtual bool SelfVf160() = 0;                                              // self vf +0x160
  virtual void SelfVf148(uint32_t i, uint8_t v) = 0;                         // self vf +0x148(i, v)
  virtual void GraphCall28cb150() = 0;                                       // 0x28cb150(graph, 0) (the graph tag after it is GraphTag 0x28ce990)
  virtual uint8_t* PostBaseMessage(uint32_t key, uint32_t hero) = 0;         // 0x2a3eea0(.data 0xbb51c20, key, hero, &hero, 1, 0 ...): the message
  virtual uint32_t LineEventHandle(const uint8_t* mgr, uint8_t idx) = 0;     // 0x1032210(mgr, &out, idx)
  virtual bool HandleResolves(uint32_t h) = 0;                               // 0x29bd7b0(&h) != 0
  virtual const void* HandleObject(uint32_t h) = 0;                          // 0x29bd7b0(&h)
  virtual const void* ObjClass(const void* o) = 0;                           // o vf +0x48
  virtual bool IsA(const void* cls, uint32_t rva) = 0;                       // ClassInfo_IsA 0x29ba530(cls, .data rva)
  virtual void SelfVf158(const void* line) = 0;                              // self vf +0x158(line)
  virtual void Call29ba570(const uint8_t* mgr) = 0;                          // 0x29ba570(mgr, 0)
};

void AtOnEnter(AndThrowProc& p, const uint8_t* data, const AtProcGlobals& g, AtProcEnv& env);   // vf11 0x1298330
void AtHandleMessage(AndThrowProc& p, const void* msg, const AtProcGlobals& g, AtProcEnv& env); // vf15 0x12989c0
void AtProcStep(AndThrowProc& p, float dt, const AtProcGlobals& g, AtProcEnv& env);            // 0x129b110
void AtBaseStep(AndThrowProc& p, float dt, AtProcEnv& env);                                    // 0x12a7930
void AtBatch(AndThrowProc** list, int count, float dt, const AtProcGlobals& g, AtProcEnv& env); // 0x1299db0
void WebYankBaseInit(AndThrowProc& p, AtProcEnv& env);                                         // 0x12a4ef0
void WebYankBaseLook(AndThrowProc& p, const AtProcGlobals& g, AtProcEnv& env);                 // vf21 0x12a5990
void WebYankBaseExit(AndThrowProc& p, AtProcEnv& env);                                         // vf13 0x12a57c0
void WebYankEntryMessage(AndThrowProc& p, AtProcEnv& env);                                     // 0x12a76f0
void WebYankBaseSetup(AndThrowProc& p, const uint8_t* entity, uint32_t kind, AtProcEnv& env);   // 0x12a7530 (the entry message by target kind)
void WebYankBaseLines(AndThrowProc& p, AtProcEnv& env);                                        // 0x12a7180
void WebYankBaseMessage(AndThrowProc& p, const void* msg, AtProcEnv& env);                     // vf15 0x12a5930 (the Direction field, then 0x119dfd0)
void HeroStateBaseMessage(const void* msg, AndThrowProc& p, AtProcEnv& env);                   // HeroStateBase::vf15 0x119dfd0
void WebYankEntryLines(AndThrowProc& p, AtProcEnv& env);                                       // 0x12a6fe0

}  // namespace msm2::state

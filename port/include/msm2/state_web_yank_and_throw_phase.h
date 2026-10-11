// HeroStateWebYankAndThrow's phase machine (the clip timeline of the Web Whip) and the yank base's three per-frame virtuals that 0x12a7930
// (AtBaseStep, msm2/state_web_yank_and_throw_proc.h) calls: the phase byte +0x2fc is a StateValue (0 start, 1 intro, 2 yank, 3 spin, 4 throw,
// 5 end) that these functions write. AndThrow's own: vf26 +0xd0 0x12991d0 (AtPhaseStep: the dispatcher with phases 0 and 1), vf34 +0x110
// 0x1299820, vf35 +0x118 0x1299860 (to phase 2), vf36 +0x120 0x1299c90 (to phase 5), and the functions it jumps to: 0x129aa50 (to phase 1),
// 0x129be90 (phase 2), 0x129ab90 (to phase 3), 0x129b420 (phase 3), 0x129ae30 (to phase 4), 0x129b9d0 (phase 4). The base's (shared by the
// yank states): vf27 +0xd8 0x12a5e70, vf30 +0xf0 0x12a6070, vf33 +0x108 0x12a6310, vf34 0x12a6780, vf36 0x12a6a30. Ported from the disassembly;
// every engine call and every virtual that is not ported is one virtual of AtPhaseEnv. Calls between the ported functions are direct.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"

namespace msm2::state {

// Processor fields used here besides those of state_web_yank_and_throw[_proc].h:
//   +0x1c hero id word  +0x100 + i * 0x50 the line locations, +0x144 / +0x148 + i * 0x50 handles of the two line events, +0x14c / +0x14d created flags,
//   +0x14e started, +0x14f done  +0x290 count  +0x294 / +0x29c event times, +0x298 / +0x2a0 their "after the phase" flags  +0x2a4 / +0x2a8 float event times
//   +0x2b0 float, +0x2ac / +0x2e4 floats  +0x2d0 / +0x2d8 / +0x2dc clip classes, +0x2e0 byte layer  +0x2ec flags (bit 0 events started, 1 ended, 2 base ended, 3, 5)
//   +0x2fc StateValue (phase) +0x30c / +0x310 / +0x314 the TargetAction handler's  +0x344 / +0x348 / +0x34c / +0x354 / +0x364 / +0x368 / +0x36c / +0x374 / +0x37c
//   floats and clip classes  +0x388 spin clip class  +0x38c count of loops, +0x390 / +0x394 floats
struct AtPhaseGlobals {
  float one;             // 0x52f5cb8 (1.0)
  float minusOne;        // 0x52f5cbc (-1.0)
  float hundred;         // 0x52f82c8 (100.0)
  float nearSq;          // 0x52f959c (4.0)
  float introCap;        // .data 0x99e80a0 (the intro rate's cap, set at startup)
  float rateMin;         // 0x52fc0c4 (-20.0)
  float rateMax;         // 0x52f9ddc (20.0)
  float spinRate;        // .data 0x99e80a4 (5.0)
  float wamThreshold;    // 0x536721c (0.125)
  float pressWindow;     // 0x53059a0 (0.2)
  float defaultThrow;    // 0x5308774 (0.4)
  float defaultF374;     // 0x52f8510 (0.25)
  float twoPi;           // 0x5308778 (6.28319)
  float epsilon;         // 0x52f7dd4 (0.0001)
  float half;            // 0x52f7df0 (0.5)
  float pitchBias;       // 0x534cb54 (5 degrees)
  float halfPi;          // 0x52f8518 (1.5708)
  float noEvent;         // 0x52f96c0 (1e30 = the bits 0x7149f2ca)
  float lineEps;         // 0x52fcc00 (0.001)
  uint8_t noPerkDebug;   // .data 0x99e8081 (a debug byte, 1 in the exe image and in the takes: the Generic asks for the whip)
};

// The arguments of 0x2a3eea0 / 0x2a3eba0 (the message poster; .data 0xbb51c20 is the first argument): the stack words in the order of the calls.
struct AtPost {
  bool alt;           // 0x2a3eba0 instead of 0x2a3eea0
  uint32_t key, hero;
  bool hasR9;         // r9 points at r9Value
  uint32_t r9Value;
  uint32_t a;         // [rsp+0x20]
  uint8_t b;          // [rsp+0x28]
  uint64_t d;         // [rsp+0x30]
  uint32_t e;         // [rsp+0x38]
  uint8_t f;          // [rsp+0x40]
  float g, h;         // [rsp+0x48], [rsp+0x50]
  uint64_t i, j;      // [rsp+0x58], [rsp+0x60] (the alt poster has no j)
};

struct AtPhaseEnv {
  virtual ~AtPhaseEnv() = default;
  // ---- the world
  virtual uint32_t HeroId() = 0;                                        // 0x29ba730(self)
  virtual const uint8_t* Entity(uint32_t id) = 0;                       // 0x28a8970(&id)
  virtual const uint8_t* FindComp(const uint8_t* e, uint32_t cls) = 0;  // 0x29bd860 / 0x29bea20 by the +0x88 selector
  virtual const uint8_t* HeroConfig() = 0;                              // 0x10b7370([[cache]+0x178])
  virtual uint8_t* Graph() = 0;                                         // [[cache]+0x50] (the graph component; flags at +0xa0 / +0xa8)
  virtual float StateClock(const uint8_t* stateValue) = 0;              // the StateValue's time source (see state_web_yank_and_throw_local.h)
  virtual Vec3 SelfPosition() = 0;                                      // Driver_ActorPosition 0x29ba760(self)
  virtual Vec3 EntityPosition(const uint8_t* e) = 0;                    // 0x378800(e)
  virtual uint32_t LocEntityAt(size_t off) = 0;                         // *0x11602a0(self+off, &tmp)
  // ---- the graph (every call takes [[cache]+0x50])
  virtual float GraphTime(uint32_t layer) = 0;                          // 0x28cc750
  virtual float GraphRate(uint32_t layer) = 0;                          // 0x28cc700
  virtual float GraphLength(uint32_t layer) = 0;                        // 0x28cc330
  virtual const uint8_t* GraphClip(uint32_t cls) = 0;                   // 0x28cc1a0
  virtual void GraphSetRate(float rate, uint8_t flag) = 0;              // 0x28ce590(graph, rate, flag)
  virtual void GraphSetTime(float t, uint32_t layer) = 0;               // 0x28ce660(graph, t, layer)
  virtual void GraphReset() = 0;                                        // 0x28cb150(graph, 0)
  virtual void GraphTag(uint32_t hash, uint32_t v) = 0;                 // 0x28ce990
  virtual bool GraphReady() = 0;                                        // 0x28cd810
  virtual uint32_t GraphRequest(uint32_t cls, float rate) = 0;          // 0x28c7080(graph, &out, cls, 0, rate, 0): the handle
  virtual uint32_t GraphHandle() = 0;                                   // 0x28d2480(graph+0x70, &out, 0): the current clip handle
  virtual uint8_t* ClipLookup(uint32_t handle) = 0;                     // 0x28b6720(.data 0xba9da60, handle): the clip (+8 flags, +0x1e, +0x3f0, +0x3f4, +0x400, +0x404)
  virtual float ConfigRange(const uint8_t* clip, uint32_t hash) = 0;    // 0x3257000(actor, clip, hash)
  virtual float ConfigValue(uint32_t hash) = 0;                         // 0x3256ed0(actor, hash, 0)
  virtual void ClipEvents(const uint8_t* clip, uint32_t cls, float f2ac) = 0;  // 0xfc5430 + the entry (cls, clip +0x400, f2ac) + 0x3b5da0(actor, buffer)
  virtual void Call11609d0(const uint8_t* clip, float* a, float* b) = 0;  // 0x11609d0(actor, clip, a, b)
  virtual float TimeInPhase(uint32_t layer) = 0;                        // State_TimeInPhase 0x3673d20(self, layer)
  virtual float TimeInState() = 0;                                      // State_TimeInState 0x3673d70(self)
  // ---- buttons and messages
  virtual bool Pressed(uint32_t hash, float window, uint8_t flag) = 0;  // HeroButtonCache_Pressed 0x1056720([[cache]+0x68], hash, window, 0, flag)
  virtual void Consume(uint32_t hash, uint8_t flag) = 0;                // HeroButtonCache_Consume 0x1056b90([[cache]+0x68], hash, 0.0, 0, flag)
  virtual uint32_t ButtonHash(uint32_t slot) = 0;                       // 0x381260(.data 0xac3d400, slot)
  virtual uint8_t* PostMsg(const AtPost& a) = 0;                        // the message
  // ---- engine objects
  virtual void EventBus() = 0;                                          // 0x103a110([[cache]+0x110])
  virtual void CacheObjF0Vf68() = 0;                                    // [[cache]+0xf0] vf +0x68()
  virtual void Call1161800() = 0;                                       // 0x1161800([[cache]+0x1f8], rdx unset, self+0x100)
  virtual void Lines12a7180() = 0;                                      // WebYankBaseLines 0x12a7180(self)
  virtual void Call145a610(uint32_t code, const uint8_t* e) = 0;       // 0x145a610(actor, code, e)
  virtual uint8_t* Cache228() = 0;                                      // [[cache]+0x228]
  virtual void Call1053810(const uint8_t* o, uint32_t a, uint32_t b, uint32_t c, uint8_t flag) = 0;  // 0x1053810(o, a, b, c, flag)
  virtual void Call1053990(const uint8_t* o) = 0;                       // 0x1053990(o)
  virtual bool HasPose() = 0;                                           // [[cache]+0x60] != 0
  virtual void Pose50(uint32_t a, uint32_t b) = 0;                      // the pose object's vf +0x50(a, b, 0.0)
  virtual void Pose58(uint32_t a, uint32_t b) = 0;                      // vf +0x58(a, b)
  virtual void ReleaseHandle(size_t off) = 0;                           // 0x29bd730(&self+off)
  virtual void Call2bd6bc0(const uint8_t* e) = 0;                       // 0x2bd6bc0(0x2be4170(actor), e)
  virtual void Call609b20(const uint8_t* o, uint32_t a) = 0;            // 0x609b20(o, a, 0)
  virtual void Call609a40(const uint8_t* o, const uint8_t* v) = 0;      // 0x609a40(o, v, 0)
  virtual void CallAffda0(const uint8_t* mi, uint32_t a, uint32_t b) = 0;  // 0xaffda0(mi, a, b)
  virtual void CallAffd00(const uint8_t* mi, const Vec3& dir) = 0;      // 0xaffd00(mi, quaternion-from-direction buffer)
  virtual void Call129a0f0() = 0;                                       // 0x129a0f0(self)
  virtual void Call129a670() = 0;                                       // 0x129a670(self)
  virtual void WamCarry(const uint8_t* wam, float t, float blend) = 0;  // 0x102f710(wam, 0, t, blend)
  virtual float WamValue(const uint8_t* wam) = 0;                       // 0x102e770(wam)
  virtual uint32_t PerkClip(const uint8_t* perk, uint8_t air) = 0;      // 0x15a08d0(perk, air)
  virtual float PerkRate(const uint8_t* perk) = 0;                      // 0x15a0890(perk)
  virtual const uint8_t* ConfigEntry(const uint8_t* cfg, uint32_t i) = 0;  // 0x1f487a0(cfg + 0xd08, i)
  virtual void Call298d3f0(uint32_t id) = 0;                            // 0x298d3f0(id)
  virtual const uint8_t* Call37030(const uint8_t* pickup) = 0;          // 0xc37030(pickup)
  // line events and the reaction manager objects (cache +0x130 / +0x138)
  virtual bool ObjHas(uint32_t id) = 0;                                 // 0x10de410([[cache]+0x138], id)
  virtual uint8_t ObjFlags(uint32_t id) = 0;                            // 0x10ddde0([[cache]+0x138], id)
  virtual const uint8_t* ObjFind(uint32_t id) = 0;                      // 0x10d2f20([[cache]+0x130], id, -1)
  virtual uint8_t* AddLineMgr(size_t locOffset, uint8_t mode) = 0;      // 0x28a42c0(actor, .data 0xb21ea90, 0), 0x1033900(mgr, loc), 0x1034080(mgr, mode): the new manager
  virtual uint8_t* AddIntroMgr() = 0;                                   // 0x1032080(&tmp), 0x28a42c0(actor, .data 0xb21e980, &tmp), 0x1032f00(mgr, self+0x100): the new manager
  virtual void* HandleObject(uint32_t h) = 0;                           // 0x29bd7b0(&h)
  virtual float LineProgress(const void* line) = 0;                     // 0x10338e0(line)
  // ---- virtuals of the instance that are not ported here
  virtual bool SelfVf30(AndThrowProc& p) = 0;                           // vf +0x30
  virtual uint32_t SelfVfB8(AndThrowProc& p, uint8_t v) = 0;            // vf +0xb8(v): the graph state hash
  virtual void SelfVfC0(AndThrowProc& p, const uint8_t* clip) = 0;      // vf +0xc0(clip)
  virtual void SelfVfC8(AndThrowProc& p, uint32_t v) = 0;               // vf +0xc8(v)
  virtual bool SelfVfE0(AndThrowProc& p, const uint8_t* o) = 0;         // vf +0xe0(o)
  virtual void SelfVfE8(AndThrowProc& p) = 0;                           // vf +0xe8
  virtual bool SelfVfF8(AndThrowProc& p, uint32_t i) = 0;               // vf +0xf8(i): AndThrow 0x1299360, the line event's hit test
  virtual void SelfVf100(AndThrowProc& p, uint8_t a, uint8_t b) = 0;    // vf +0x100(a, b)
  virtual void SelfVf120(AndThrowProc& p) = 0;                          // vf +0x120 (AtEnd for AndThrow; called by the base)
  virtual void SelfVf138(AndThrowProc& p) = 0;                          // vf +0x138
  virtual void SelfVf140(AndThrowProc& p, uint32_t i, uint8_t v) = 0;   // vf +0x140(i, v)
  virtual void SelfVf148(AndThrowProc& p, uint32_t i, uint8_t v) = 0;   // vf +0x148(i, v)
  virtual void SelfVf150(AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b) = 0;  // vf +0x150(i, a, b)
  virtual void SelfVf158(AndThrowProc& p, const uint8_t* line) = 0;     // vf +0x158(line)
};

// AndThrow's own.
void AtPhaseStep(AndThrowProc& p, float dt, const AtPhaseGlobals& g, AtPhaseEnv& env);   // vf26 +0xd0 0x12991d0
void AtResetPhase(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);                                     // vf34 +0x110 0x1299820
void AtBeginYank(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);             // vf35 +0x118 0x1299860 (to phase 2)
void AtEnd(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);                   // vf36 +0x120 0x1299c90 (to phase 5)
void AtStartIntro(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);            // 0x129aa50 (to phase 1)
void AtYankStep(AndThrowProc& p, float dt, const AtPhaseGlobals& g, AtPhaseEnv& env);    // 0x129be90 (phase 2)
void AtBeginSpin(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);             // 0x129ab90 (to phase 3)
void AtSpinStep(AndThrowProc& p, float dt, const AtPhaseGlobals& g, AtPhaseEnv& env);    // 0x129b420 (phase 3)
void AtBeginThrow(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);            // 0x129ae30 (to phase 4)
void AtThrowStep(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);             // 0x129b9d0 (phase 4)
// The yank base's (every yank state).
void WebYankBaseVfD8(AndThrowProc& p, AtPhaseEnv& env);                                   // vf27 +0xd8 0x12a5e70
void WebYankBaseVfF0(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);          // vf30 +0xf0 0x12a6070
void WebYankBaseVf108(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);         // vf33 +0x108 0x12a6310
void WebYankBaseVf34(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);                                   // vf34 0x12a6780
void WebYankBaseVf36(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env);          // vf36 0x12a6a30
// Its small virtuals (the line events' end and the pose hand-back); AndThrow's vtable holds these.
bool WebYankBaseVfE0(const uint8_t* o);                                                   // vf28 +0xe0 0x12a6040
void WebYankBaseVfE8(AndThrowProc& p, AtPhaseEnv& env);                                   // vf29 +0xe8 0x12a6060
void WebYankBaseVf100(AndThrowProc& p, uint8_t a, AtPhaseEnv& env);                       // AndThrow vf32 +0x100 0x1299810
void WebYankBaseVf138(AndThrowProc& p, AtPhaseEnv& env);                                  // vf39 +0x138 0x12a6bc0
void WebYankBaseVf148(AndThrowProc& p, uint32_t i, uint8_t v, AtPhaseEnv& env);           // vf41 +0x148 0x12a6cd0

}  // namespace msm2::state

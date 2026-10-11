// HeroStateWebYankGeneric (ClassInfo 0xb2418a0, 0x330 bytes, vtable 0x5451248): the web pull (yank kind 0x5c / 0x5d), and its Local (0xb2419a0, 0x3f8 bytes, vtable
// 0x5451410), ported from the disassembly: the processor's vf10 0x12b0940, OnEnter vf11 0x12b09b0, OnExit vf13 0x12b0ea0 and its batch 0x12b2090, the Local's vf10
// 0x12b22e0, OnEnter vf11 0x12b2300, OnExit vf13 0x12b23c0, CheckTransitions vf12 0x12b2490 (the largest: it asks the hero machine for the whip, kind 0x13, one frame
// after the pull) and its batch 0x12b2d70. The Local's second batch 0x12b2e30 is AtlBatchB (msm2/state_web_yank_and_throw_local.h; the same body without prefetch).
// The yank base it derives from (WebYankBaseInit, WebYankBaseOnEnter, WebYankBaseSetup, WebYankBaseExit, WylInit / WylOnEnter / WylOnExit, AtBaseStep) is ported in
// the other web_yank files; here those are virtuals of WygEnv that the host binds to them. Every other engine call is one virtual of WygEnv.
// Processor fields (0x330 bytes; the base's are in state_web_yank_and_throw_phase.h): +0x100 + i * 0x50 the target locations, +0x144 / +0x148 line event handles, +0x290
// count of locations, +0x2ec flags, +0x2ee bit 0, +0x2f0 ground mode (0..3, from the data's stance), +0x2f6 flags, +0x2fc the hero id, +0x300 / +0x304 clip classes, +0x308 + 4 i
// the BotStateWebYankMarker handles, +0x31c kind (0x5c pull, 0x5d), +0x31d dword, +0x321 dword, +0x325 byte, +0x328 dword, +0x32c bit 0 (the target's lines are reached).
// Local fields (0x3f8 bytes): +0x10 actor, +0x48 the driver, +0x110 the hero state machine (HTM +0x268 is its vf +0x268), +0x128 cache, +0x140 the target location,
// +0x344 float block, +0x348 / +0x350 / +0x360 floats (the pull's times), +0x36c float, +0x340 count, +0x384 byte, +0x3e8 ground mode, +0x3ec kind, +0x3ed dword,
// +0x3f1 flags (bit 1 whip requested, bit 2 pose held, bit 3 asked once).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"
#include "msm2/state_web_yank_and_throw_phase.h"

namespace msm2::state {

struct GenericLocal {
  uint8_t b[0x3f8];
};

struct WygGlobals {
  float one;             // 0x52f5cb8 (1.0)
  float minusOne;        // 0x52f5cbc (-1.0)
  float markerLead;      // 0x544e838 (0.133)
  float lineWait;        // 0x52f9954 (0.05)
  float farDistance;     // 0x530cc5c (7.0)
  float defaultTiming;   // 0x5451520 (0.2666)
  float defaultSpan;     // 0x53678d0 (0.0334)
  float half;            // 0x52f7df0 (0.5)
  float timeCap;         // 0x5308774 (0.4)
  uint8_t noPerkDebug;   // .data 0x99e8081 (a debug byte, 1 in the exe image and in the takes: the Generic asks for the whip)
  uint8_t pullDebug;     // .data 0xb23f384 (a debug byte, 0 in the exe image)
  uint8_t zeroVec[16];   // 0x53281b0 (0, 1, 0, 0)
};

// The BotStateWebYankMarker descriptor (28a42c0's third argument; the stack block rsp+0x30 .. rsp+0x100).
inline constexpr size_t kWygMarkerDescSize = 0xd0;

struct WygEnv {
  virtual ~WygEnv() = default;
  // ---- the world
  virtual uint32_t HeroId(const uint8_t* self) = 0;                                  // 0x29ba730(self)
  virtual const uint8_t* Entity(uint32_t id) = 0;                                    // 0x28a8970(&id)
  virtual const uint8_t* FindComp(const uint8_t* e, uint32_t cls) = 0;               // 0x29bd860 / 0x29bea20 by the +0x88 selector
  virtual uint32_t LocEntityAt(const uint8_t* self, size_t off) = 0;                 // *0x11602a0(self + off, &tmp)
  virtual const uint8_t* HeroConfig(const uint8_t* cache) = 0;                       // 0x10b7370([cache+0x178])
  virtual Vec3 ActorPosition(const uint8_t* self) = 0;                               // Driver_ActorPosition 0x29ba760(self)
  virtual Vec3 EntityPosition(const uint8_t* e) = 0;                                 // 0x378800(e)
  virtual void* HandleObject(const uint8_t* handle) = 0;                             // 0x29bd7b0(handle)
  // ---- the processor
  virtual void BaseInit(uint8_t* p) = 0;                                                       // WebYankBaseInit 0x12a4ef0
  virtual void SetProcFlags(uint8_t* p, uint32_t v) = 0;                                         // HeroState_SetProcFlags 0x119e120(self, v)
  virtual void BaseEnter(uint8_t* p, const uint8_t* data) = 0;                                   // WebYankBaseOnEnter 0x12a4f70
  virtual void BaseSetup(uint8_t* p, const uint8_t* entity, uint32_t kind) = 0;                  // WebYankBaseSetup 0x12a7530(self, entity, kind)
  virtual void SelfVfA8(uint8_t* p) = 0;                                                       // self vf +0xa8
  virtual void SelfVfB0(uint8_t* p) = 0;                                                       // self vf +0xb0 (tail call)
  virtual void BaseExit(uint8_t* p, uint64_t next, uint64_t r8) = 0;                             // WebYankBaseExit 0x12a57c0(self, next, r8)
  virtual void Call1160c30(const uint8_t* look) = 0;                                 // 0x1160c30(look)
  virtual int32_t Call1160290(const uint8_t* look) = 0;                              // 0x1160290(look): the count
  virtual int32_t ShotVf328(const uint8_t* shot) = 0;                                // shot vf +0x328()
  virtual void Call1053810(const uint8_t* c228, uint32_t a, uint32_t b, uint32_t c, uint8_t flag) = 0;  // 0x1053810(c228, a, b, c, flag)
  virtual uint8_t* AddMarker(const uint8_t* e, const uint8_t* desc) = 0;             // 0x28a42c0(e, .data 0xae3dbd0, desc): the marker component
  virtual void Call29ba570(const uint8_t* c) = 0;                                    // 0x29ba570(c, 0)
  virtual void Call1033770(void* o) = 0;                                             // 0x1033770(o)
  virtual void Call10537b0(const uint8_t* c228) = 0;                                 // 0x10537b0(c228)
  virtual void* Call9d89b0(const uint8_t* actor) = 0;                                // 0x9d89b0(actor)
  virtual void Call9d87f0(void* o) = 0;                                              // 0x9d87f0(o)
  virtual void* Call10395c0(const uint8_t* bus) = 0;                                 // 0x10395c0(bus)
  virtual void Call9c83b0(void* o) = 0;                                              // 0x9c83b0(o)
  // ---- the Local
  virtual void LocalBaseInit(GenericLocal& l) = 0;                                                  // WylInit 0x12a79b0
  virtual void LocalBaseEnter(GenericLocal& l, const uint8_t* data) = 0;                              // WylOnEnter 0x12a7a40
  virtual void LocalBaseExit(GenericLocal& l, uint64_t next, uint64_t r8) = 0;                        // WylOnExit 0x12a7f10
  virtual void Pose50(const uint8_t* pose, uint32_t a, uint32_t b) = 0;              // the pose object's vf +0x50(a, b, 0.0)
  virtual void Pose58(const uint8_t* pose, uint32_t a, uint32_t b) = 0;              // vf +0x58(a, b)
  virtual void Lock26e90(const uint8_t* lock, uint32_t v) = 0;                       // 0xf26e90(lock, v)
  virtual bool IsA(uint64_t cls, uint32_t classRva) = 0;                             // ClassInfo_IsA 0x29ba530(cls, .data rva)
  virtual const uint8_t* Processor(GenericLocal& l) = 0;                                            // 0x36743a0([self+0x48], 0): the paired processor
  virtual uint64_t ObjClass(const uint8_t* proc) = 0;                                // proc vf +0x48
  virtual void Call12a78b0(const uint8_t* proc, uint8_t v) = 0;                      // 0x12a78b0(proc, v)
  virtual float TimeInPhase(GenericLocal& l, uint32_t layer) = 0;                                     // State_TimeInPhase 0x3673d20(self, layer)
  virtual float TimeInState(GenericLocal& l) = 0;                                                   // State_TimeInState 0x3673d70(self)
  virtual void Call113a470(GenericLocal& l, float v) = 0;                                             // 0x113a470([self+0x110], v)
  virtual void PlatformStep(GenericLocal& l, float dt) = 0;                                           // AtlPlatformStep 0x12a9050(self, dt)
  virtual void Call12a92d0(GenericLocal& l) = 0;                                                    // 0x12a92d0(self)
  virtual void Call12a8ec0(GenericLocal& l, float v) = 0;                                             // 0x12a8ec0(self, v)
  virtual bool SelfVfD8(GenericLocal& l) = 0;                                                       // self vf +0xd8
  virtual bool Fc35d0(const uint8_t* camObj, uint32_t v) = 0;                        // 0xfc35d0([[cache]+0x200], v)
  virtual bool WamQuery(const uint8_t* wam, uint8_t* q, const uint8_t* e) = 0;       // 0xfc5590(q), 0xfc7740(wam, q, 8, 0xf, e, 0xa90, 0)
  virtual const uint8_t* QueryResult(uint8_t* q) = 0;                                // 0xfbe2c0(q)
  virtual bool WamTiming(const uint8_t* wam, uint8_t* t, uint32_t qid) = 0;          // 0xfc9250(wam, t, qid): t is the 0x30-byte WAMAttackTiming (vtable 0xfc9220 + 32 zero bytes)
  virtual bool Vf168(GenericLocal& l, uint8_t* q) = 0;                                                // [self+0x110] vf +0x168(q)
  virtual bool Call3471140(const uint8_t* e) = 0;                                    // 0x3471140(e)
  virtual uint32_t GraphTagValue() = 0;                                              // 0x28f3ac0([[cache]+0x50] + 0x158, 0x4548da6)
  virtual bool Call12a6f60(const uint8_t* proc) = 0;                                 // 0x12a6f60(proc, 0): both line events reached
  virtual void ConsumeW(uint32_t hash, float window, uint32_t r9, uint8_t flag) = 0;  // HeroButtonCache_Consume 0x1056b90([[cache]+0x68], hash, window, r9, flag)
  virtual void* Call10481a0() = 0;                                                   // 0x10481a0([[cache]+0x128] +0x128, 1, 1)
  virtual void Call145fcc0(uint8_t* buf) = 0;                                        // 0x145fcc0(buf): the request block (0x10 bytes at rsp+0x70)
  virtual void Call1460790(uint8_t* buf, float cap, uint32_t dir, const uint8_t* e) = 0;  // 0x1460790(buf, cache, cap, dir, e)
  virtual bool Request268(GenericLocal& l, const uint8_t* e, uint32_t kind, uint32_t flags, const uint8_t* loc, uint32_t extra) = 0;  // [self+0x110] vf +0x268 (HTM TransitionWebYank)
  virtual void Call1460d00(uint32_t v) = 0;                                          // 0x1460d00([[cache]+0x68], v)
  virtual uint32_t Call1460560(const uint8_t* e) = 0;                                // 0x1460560(cache, e): the kind for the whip
  virtual bool Transition1(GenericLocal& l, uint32_t mask) = 0;                                                    // 0x11a0420(self, &self+0x344, mask, 0)  (ground mode 1)
  virtual bool Transition2(GenericLocal& l, uint32_t mask) = 0;                                                    // 0x119fb80(self, &self+0x344, mask, 0)
  virtual bool Vf68(GenericLocal& l) = 0;                                              // [self+0x110] vf +0x68(1, 0, 0, false, -1, 0, 1.0, 0, false x4, 0.0, false)
};

uint32_t WygGroundMode(uint32_t stance);                                                       // 0x12886f0
void WygInit(uint8_t* p, WygEnv& env);                                                         // vf10 0x12b0940
void WygOnEnter(uint8_t* p, const uint8_t* data, const WygGlobals& g, WygEnv& env);            // vf11 0x12b09b0
void WygOnExit(uint8_t* p, uint64_t next, uint64_t r8, WygEnv& env);                           // vf13 0x12b0ea0
void WyglInit(GenericLocal& l, WygEnv& env);                                                   // vf10 0x12b22e0
void WyglOnEnter(GenericLocal& l, const uint8_t* data, const WygGlobals& g, WygEnv& env);      // vf11 0x12b2300
void WyglOnExit(GenericLocal& l, uint64_t next, uint64_t r8, WygEnv& env);                     // vf13 0x12b23c0
bool WyglCheckTransitions(GenericLocal& l, const WygGlobals& g, WygEnv& env);                  // vf12 0x12b2490
void WyglBatchA(GenericLocal** list, int count, float dt, const WygGlobals& g, WygEnv& env);   // 0x12b2d70 (env bound to each instance)

}  // namespace msm2::state

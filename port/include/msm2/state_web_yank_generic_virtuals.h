// The instance virtuals of HeroStateWebYankGeneric (vtable 0x5451248) that its per-frame and entry work calls through the object, and the yank base's
// functions it shares (vtable slots in brackets; "+0x.." is the byte offset), from the disassembly:
//   vf20 +0xa0 0x12b0fb0 (WgVf20: a line event of the target arrived), vf21 +0xa8 0x12b10c0 (WgVf21), vf22 +0xb0 0x12b1160 (WgVf22) with the base's vf22 0x12a5a10
//   (WebYankBaseVf22), vf23 +0xb8 0x12b1780 (WgVfB8), vf28 +0xe0 0x12b1700 (WgVfE0), vf29 +0xe8 0x12b1730 (WgVfE8), vf31 +0xf8 0x12b17c0 (WgVfF8: the hit test, the
//   target's reaction event), vf32 +0x100 0x12b1c90 (WgVf100), vf34 +0x110 0x12b11a0 (WgVf110), vf35 +0x118 0x12b1ce0 (WgVf118) with the base's vf35 0x12a6910
//   (WebYankBaseVf35), vf37 +0x128 0x12b11f0 (WgVf128: the clip's event list), vf42 +0x150 0x12b1cc0 (WgVf150), vf43 +0x158 0x12b1520 (WgVf158), vf44 +0x160 0x12b1cb0
//   (WgVf160); the base's vf26 +0xd0 0x12a5d60 (WebYankBaseVfD0) and the line check 0x12a6f60 (WebYankLinesReached). vf24 / vf25 / vf36 are jumps to the base's
//   ported 0x12a5c10 / 0x12a5c90 / 0x12a6a30, vf38 +0x130 0x12b1ca0 is `ret 0`, vf27 / vf30 / vf33 / vf39 / vf40 / vf41 are the base's own (ported).
// Per-location bytes of the processor: +0x31c + i the target's yank kind (0x5c pull, 0x5d, 0x87 a marker kind), +0x321 + i the "line event arrived" flags.
// Every engine call is one virtual of WgvEnv with its RVA in the comment; calls between the ported functions are Env virtuals (the vtable slots of the object).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw_phase.h"

namespace msm2::state {

struct WgvGlobals {
  float one;             // 0x52f5cb8 (1.0)
  float minusOne;        // 0x52f5cbc (-1.0)
  float lineWait;        // 0x52f9954 (0.05)
  float negDegToRad;     // 0x531efc4 (-0.0174533)
  float degToRad;        // 0x52f850c (0.0174533)
  float quarter;         // 0x52f8510 (0.25)
  float halfPi;          // 0x52f8518 (1.5708)
  float negHalfPi;       // 0x52f8520 (-1.5708)
  float pointThree;      // 0x52f7dec (0.3)
  float half;            // 0x52f7df0 (0.5)
  uint8_t axes[64];      // 0x52f7e20 / 0x52f7e40: 1,0,0,0, 0,1,0,0 and 0,0,1,0, 0,0,0,1 (the identity the clip event call is given)
  uint8_t noPerkDebug;   // .data 0x99e8081 (a debug byte, 1 in the exe image and in the takes: the Generic asks for the whip)
};

// A list of up to eight entries of 0x20 bytes after an 8-byte header (id at +0, count at +4): the buffer of 0xfc5430 / 0x3b5da0. The record n starts at +8 + 0x20 n.
struct WgList {
  uint8_t b[0x108];
};

void WgListInit(WgList& l);  // 0xfc5430(&list)

struct WgvEnv {
  virtual ~WgvEnv() = default;
  // ---- the world
  virtual uint32_t HeroId(const uint8_t* self) = 0;                                  // 0x29ba730(self)
  virtual const uint8_t* Entity(uint32_t id) = 0;                                    // 0x28a8970(&id)
  virtual const uint8_t* FindComp(const uint8_t* e, uint32_t cls) = 0;               // 0x29bd860 / 0x29bea20 by the +0x88 selector
  virtual uint32_t LocEntityAt(const uint8_t* self, size_t off) = 0;                 // *0x11602a0(self + off, &tmp)
  virtual const uint8_t* HeroConfig(const uint8_t* cache) = 0;                       // 0x10b7370([cache+0x178])
  virtual Vec3 ActorPosition(const uint8_t* self) = 0;                               // Driver_ActorPosition 0x29ba760(self)
  virtual Vec3 EntityPosition(const uint8_t* e) = 0;                                 // 0x378800(e)
  virtual const uint8_t* ActorMatrix(const uint8_t* self) = 0;                       // [[actor]]: the transform record, null for none
  virtual const uint8_t* ActorBasis(const uint8_t* self) = 0;                        // [[actor]], or .data 0xa019980 without one
  virtual void* HandleObject(const uint8_t* handle) = 0;                             // 0x29bd7b0(handle)
  // ---- the object's own virtuals and the base's functions
  virtual bool SelfVf30(uint8_t* p) = 0;                                             // vf +0x30
  virtual uint32_t SelfVfB8(uint8_t* p, uint8_t v) = 0;                              // vf +0xb8(v): the graph state hash
  virtual void SelfVfC8(uint8_t* p, const uint8_t* clip) = 0;                        // vf +0xc8(clip)
  virtual void SelfVf110(uint8_t* p) = 0;                                            // vf +0x110
  virtual void SelfVf118(uint8_t* p) = 0;                                            // vf +0x118
  virtual void SelfVf120(uint8_t* p) = 0;                                            // vf +0x120
  virtual void SelfVf128(uint8_t* p, const uint8_t* clip) = 0;                       // vf +0x128(clip)
  virtual void BaseLook(uint8_t* p) = 0;                                             // HeroStateWebYankBase::vf21 0x12a5990
  virtual uint32_t BaseVfB8(uint8_t* p, uint8_t v) = 0;                              // base vf23 0x12a5a50
  virtual void BaseVf34(uint8_t* p) = 0;                                             // base vf34 0x12a6780
  virtual void BaseVf35(uint8_t* p) = 0;                                             // base vf35 0x12a6910 (WebYankBaseVf35)
  virtual void BaseVf150(uint8_t* p, uint32_t i, uint8_t a, uint8_t b) = 0;          // base vf42 0x12a6d20
  virtual void BaseLines(uint8_t* p) = 0;                                            // WebYankBaseLines 0x12a7180
  virtual void EntryMessage(uint8_t* p) = 0;                                         // 0x12a76f0
  virtual void EntryLines(uint8_t* p) = 0;                                           // 0x12a6fe0
  // ---- the anim graph and the clip
  virtual void GraphTag(const uint8_t* graph, uint32_t hash, uint32_t v) = 0;        // 0x28ce990(graph, hash, v)
  virtual uint32_t GraphRequest(const uint8_t* graph, uint32_t cls, float rate) = 0;  // 0x28c7080(graph, &out, cls, 0, rate, 0): the handle
  virtual uint32_t GraphHandle(const uint8_t* graph) = 0;                            // 0x28d2480(graph + 0x70, &out, 0): the current clip handle
  virtual const uint8_t* ClipLookup(uint32_t handle) = 0;                            // 0x28b6720(.data 0xba9da60, handle)
  virtual float ClipRange(const uint8_t* actor, const uint8_t* clip, uint32_t hash) = 0;  // 0x3257000(actor, clip, hash)
  virtual bool AnimNearEnd(uint8_t* p, float t, uint32_t layer) = 0;                 // 0x3673e50(self, t, layer)
  virtual void StateSet(uint8_t* sv, uint8_t v) = 0;                                 // StateValue_Set 0x3676910(sv, v)
  virtual void EventBus(const uint8_t* bus) = 0;                                     // 0x103a110(bus)
  virtual void LookUpdate(const uint8_t* look, uint8_t* locs, float dt) = 0;         // 0x1161800(look, rdx unset, locs): the look-at object's update
  // ---- messages, camera and the hit
  virtual void HitPauseInit(uint8_t* msg) = 0;                                       // 0x9d7660(msg): the 0x5c-byte camera hit pause message
  virtual void HitPausePost(void* sink, const uint8_t* msg) = 0;                     // 0x9d9390(sink, msg)
  virtual void* Sink(const uint8_t* bus) = 0;                                        // 0x10395c0(bus)
  virtual void PostTransition(void* sink, uint32_t hash, uint32_t heroId, const char* name) = 0;  // 0x9cc870(sink, hash, {heroId, 4, 0, name})
  virtual void GroupSet(void* sink, uint32_t v) = 0;                                 // 0x9ce460(sink, v)
  virtual void Call1053990(const uint8_t* c) = 0;                                    // 0x1053990(c)
  virtual uint8_t* AttackBegin(uint32_t id, uint32_t kind, uint32_t hero, const Vec3& dir, const Vec3& pos, const Vec3& neg) = 0;  // 0xbe0e90(id, kind, hero, &dir, &pos, &neg)
  virtual uint8_t* AttackBegin2(uint32_t id, uint32_t kind, uint32_t hero) = 0;      // 0xbe0df0(id, kind, hero)
  virtual void AttackSetMove(uint8_t* a, uint32_t v) = 0;                            // 0xbe0110(a, v)
  virtual void AttackCustom(uint8_t* a, uint64_t w1, uint64_t w2, uint64_t w3, uint64_t w4, uint32_t w5) = 0;  // 0x3425ec0(a, &CustomDamageOverrideAwarenessResult{vtable 0x538d988 (slot 0 is 0xa45f00), w1..w5})
  virtual uint8_t* PostEventEea0(const AtPost& a) = 0;                               // 0x2a3eea0(.data 0xbb51c20, key, hero, r9, ...): the message buffer
  virtual uint8_t* PostEventF080(const AtPost& a) = 0;                               // 0x2a3f080(.data 0xbb51c20, key, hero, r9, ...): the message buffer
  virtual void Call145a610(const uint8_t* actor, uint32_t code, const uint8_t* e) = 0;  // 0x145a610(actor, code, e)
  virtual uint8_t* AddComponent(const uint8_t* e, uint32_t cls) = 0;                 // 0x28a42c0(e, .data cls, 0): the component
  virtual void Call_f18880(uint8_t* c, uint32_t id) = 0;                             // 0xf18880(c, id)
  // ---- the clip's event list, the line object and the swing config
  virtual void ListSend(const uint8_t* actor, const WgList& l) = 0;                  // 0x3b5da0(actor, &list)
  virtual const uint8_t* SwingConfig(const uint8_t* obj) = 0;                        // GetHeroSwingConfig 0x107dd00(obj)
  virtual void Call_ab3060(const uint8_t* mgr, uint32_t id, float v) = 0;            // 0xab3060(mgr, id, v)
  virtual void Call_ab3010(const uint8_t* mgr, uint32_t id, float v) = 0;            // 0xab3010(mgr, id, v)
  virtual void Call_ab30b0(const uint8_t* mgr, uint32_t id, uint8_t flag) = 0;       // 0xab30b0(mgr, id, flag)
  virtual void LineSetDir(const uint8_t* line, const Vec3& v) = 0;                   // 0x10337c0(line, &v)
  // ---- the clip's event scope (vf35)
  virtual void ScopeBegin() = 0;                                                     // 0x2af35f0(&scope)
  virtual uint64_t ScopeToken() = 0;                                                 // 0x2af4760()
  virtual void ScopeEnd() = 0;                                                       // 0x2af3660(&scope)
  virtual void ClipEventCall(const uint8_t* clip, const uint8_t* axes, const uint8_t* tr, float range, uint32_t hash, uint64_t token) = 0;  // 0x28da620(clip, axes, tr, range, hash, token)
  virtual void MarkerSetVec(const uint8_t* marker, const Vec3& v) = 0;               // 0x8a4470(marker, &v)
};

void WgVf20(uint8_t* p, const uint8_t* msg, WgvEnv& env);                                        // vf20 0x12b0fb0
void WgVf21(uint8_t* p, WgvEnv& env);                                                            // vf21 0x12b10c0
void WgVf22(uint8_t* p, const WgvGlobals& g, WgvEnv& env);                                       // vf22 0x12b1160
uint32_t WgVfB8(uint8_t* p, uint8_t v, WgvEnv& env);                                             // vf23 0x12b1780
bool WgVfE0(const uint8_t* p, const uint8_t* o, const WgvGlobals& g);                            // vf28 0x12b1700
void WgVfE8(uint8_t* p, const WgvGlobals& g, WgvEnv& env);                                       // vf29 0x12b1730
bool WgVfF8(uint8_t* p, uint32_t i, const WgvGlobals& g, WgvEnv& env);                           // vf31 0x12b17c0
void WgVf100(uint8_t* p, uint8_t a);                                                             // vf32 0x12b1c90
void WgVf110(uint8_t* p, WgvEnv& env);                                                           // vf34 0x12b11a0
void WgVf118(uint8_t* p, const WgvGlobals& g, WgvEnv& env);                                      // vf35 0x12b1ce0
void WgVf128(uint8_t* p, const uint8_t* clip, const WgvGlobals& g, WgvEnv& env);                 // vf37 0x12b11f0
void WgVf150(uint8_t* p, uint32_t i, uint8_t a, uint8_t b, WgvEnv& env);                         // vf42 0x12b1cc0
void WgVf158(uint8_t* p, const uint8_t* line, const WgvGlobals& g, WgvEnv& env);                 // vf43 0x12b1520
bool WgVf160(const uint8_t* p);                                                                  // vf44 0x12b1cb0
void WebYankBaseVf22(uint8_t* p, WgvEnv& env);                                                   // base vf22 0x12a5a10
void WebYankBaseVfD0(uint8_t* p, float dt, const WgvGlobals& g, WgvEnv& env);                    // base vf26 0x12a5d60
void WebYankBaseVf35(uint8_t* p, const WgvGlobals& g, WgvEnv& env);                              // base vf35 0x12a6910
bool WebYankLinesReached(const uint8_t* p, uint32_t i, WgvEnv& env);                             // 0x12a6f60(self, i)

}  // namespace msm2::state

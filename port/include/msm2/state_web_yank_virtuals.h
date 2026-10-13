// The instance virtuals of the Web Whip (HeroStateWebYankAndThrow and the yank base) that its phase machine calls through the object
// (AtPhaseEnv::SelfVf* in msm2/state_web_yank_and_throw_phase.h), and the yank duration they share. From the disassembly.
//   base vf23 +0xb8 0x12a5a50 (WebYankBaseVfB8: the graph state hash of the approach direction), base vf24 +0xc0 0x12a5c10 (WebYankBaseVfC0: the line event
//   times), base vf25 0x12a5c90 (the clip's event times and the yank speed +0x2b0) and AndThrow vf25 +0xc8 0x1298fa0 (AtVfC8: the same plus +0x370), AndThrow vf31 +0xf8
//   0x1299360 (AtVfF8: the line event's hit test, with the weapon-hit event of kind 0x13), its helper 0x1299f50 (AtWeaponHit) and 0x129a2d0 (AtYankDuration:
//   writes +0x344), base vf40 +0x140 0x12a6c00 (WebYankBaseVf140) and vf42 +0x150 0x12a6d20 (WebYankBaseVf150). vf20 +0xa0 0x1295a00 is `ret 0`: no port.
// Every engine call is one virtual of WyvEnv, with its RVA in the comment.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"
#include "msm2/state_web_yank_and_throw_phase.h"

namespace msm2::state {

struct WyvGlobals {
  int32_t graphMode;     // .data int 0x99e80d0 (0..3 select a fixed graph state, anything else the approach direction)
  float toDegrees;       // 0x530c2a0 (57.2958)
  float deg135;          // 0x5364b60 (135.0)
  float degMinus45;      // 0x5364b64 (-45.0)
  float degMinus135;     // 0x5364b68 (-135.0)
  float deg45;           // 0x531efb4 (45.0)
  float lineTime;        // 0x53059a0 (0.2)
  float defaultTime;     // 0x544fd1c (0.23333)
  float minusOne;        // 0x52f5cbc (-1.0)
  float one;             // 0x52f5cb8 (1.0)
  float noEvent;         // 0x52f96c0 (1e30)
  float defaultRate;     // 0x532a1e8 (0.36)
  float epsilon;         // 0x52f7dd4 (0.0001)
  float half;            // 0x52f7df0 (0.5)
};

struct WyvEnv {
  virtual ~WyvEnv() = default;
  virtual uint32_t HeroId(AndThrowProc& p) = 0;                          // 0x29ba730(self)
  virtual const uint8_t* Entity(uint32_t id) = 0;                        // 0x28a8970(&id)
  virtual const uint8_t* FindComp(const uint8_t* e, uint32_t cls) = 0;   // 0x29bd860 / 0x29bea20 by the +0x88 selector
  virtual uint32_t LocEntityAt(size_t off) = 0;                          // *0x11602a0(self + off, &tmp)
  virtual Vec3 ActorPosition(AndThrowProc& p) = 0;                       // Driver_ActorPosition 0x29ba760(self)
  virtual Vec3 EntityPosition(const uint8_t* e) = 0;                     // 0x378800(e)
  virtual const uint8_t* ActorTransform(AndThrowProc& p) = 0;            // [[actor]], or .data 0xa019980 without one (+0x20 qword, +0x28 dword)
  virtual const uint8_t* HeroConfig(AndThrowProc& p) = 0;                // 0x10b7370([[cache]+0x178])
  // ---- the target locations (self + 0x100 + i * 0x50)
  virtual uint8_t LocQuery(size_t locOff, uint8_t idx) = 0;              // 0x1160220(loc, idx)
  virtual uint32_t LocHandle(size_t locOff, uint8_t idx) = 0;            // *0x1160100(loc, &tmp, idx)
  virtual Vec3 LocPosition(AndThrowProc& p, size_t locOff, const Vec3& init) = 0;  // 0x1160530(actor, loc, &v): v starts as init
  // ---- the clip and the config
  virtual void ClipTimes(AndThrowProc& p, const uint8_t* clip, float* a, float* b) = 0;       // 0x1160790(actor, clip, a, b)
  virtual void Call11609d0(AndThrowProc& p, const uint8_t* clip, float* a, float* b) = 0;      // 0x11609d0(actor, clip, a, b)
  virtual float ConfigRange(AndThrowProc& p, const uint8_t* clip, uint32_t hash) = 0;          // 0x3257000(actor, clip, hash)
  virtual float ConfigValue(AndThrowProc& p, uint32_t hash) = 0;                               // 0x3256ed0(actor, hash, 0)
  virtual uint32_t GraphClipHandle(AndThrowProc& p, uint32_t cls) = 0;                         // 0x28ce180(graph, &out, cls, 1): the handle
  virtual uint8_t* ClipLookup(uint32_t handle) = 0;                                            // 0x28b6720(.data 0xba9da60, handle)
  virtual void GraphCall28cc150(AndThrowProc& p, uint32_t handle) = 0;                         // 0x28cc150(graph, handle)
  virtual float Angle(const Vec3& a, const Vec3& b) = 0;                                       // 0x3127b50(&a, &b): radians
  // ---- the melee target and the events
  virtual bool MiReady(const uint8_t* mi) = 0;                                                 // 0xafe010(mi)
  virtual void MiSetF(const uint8_t* mi, float v) = 0;                                         // 0xaffde0(mi, v)
  virtual void MiStart(const uint8_t* mi, uint32_t hero, float dur, uint32_t cls) = 0;         // 0xb00530(mi, &out, hero, 0, dur, cls, 1)
  virtual void Call323de00(const uint8_t* c) = 0;                                              // 0x323de00(c, 1)
  virtual uint8_t* AddComponent(const uint8_t* e, uint32_t cls, const uint32_t* data, int words) = 0;  // 0x28a42c0(e, .data cls, data): the component
  virtual void Call29ba570(const uint8_t* c) = 0;                                              // 0x29ba570(c, 0)
  virtual void Call_be0e90(uint32_t id, uint32_t kind, uint32_t hero, const Vec3& dir, const Vec3& pos, const Vec3& neg) = 0;  // 0xbe0e90(id, kind, hero, &dir, &pos, &neg)
  virtual void Call_be0df0(uint32_t id, uint32_t kind, uint32_t hero) = 0;                     // 0xbe0df0(id, kind, hero)
  virtual uint8_t* EventBegin() = 0;                                                           // 0x212e7d0(&ev), 0x2137da0(&ev): the event buffer
  virtual void EventPost(uint8_t* ev, uint32_t target) = 0;                                    // 0x2a3f450(.data 0xbb51c20, ev, target id)
  virtual void EventEnd(uint8_t* ev) = 0;                                                      // 0x212f360(ev)
  // ---- the line event messages
  virtual uint8_t* PostMsg(const AtPost& a) = 0;                                               // 0x2a3eea0 (AtPhaseEnv::PostMsg)
  virtual void* HandleObject(uint32_t h) = 0;                                                  // 0x29bd7b0(&h)
  virtual void Call1034720(void* obj) = 0;                                                     // 0x1034720(obj)
  virtual void BaseVf148(AndThrowProc& p, uint32_t i, uint8_t v) = 0;                          // WebYankBaseVf148 0x12a6cd0(self, i, v)
  virtual void Call1032fc0(void* obj) = 0;                                                     // 0x1032fc0(obj)
  virtual const uint8_t* SwingConfig(const uint8_t* obj) = 0;                                  // GetHeroSwingConfig 0x107dd00(obj)
  virtual void Call_ab3060(const uint8_t* mgr, uint32_t id, float v) = 0;                      // 0xab3060(mgr, id, v)
  virtual void Call_ab3010(const uint8_t* mgr, uint32_t id, float v) = 0;                      // 0xab3010(mgr, id, v)
  virtual void Call_ab30b0(const uint8_t* mgr, uint32_t id, uint8_t flag) = 0;                 // 0xab30b0(mgr, id, flag)
};

float AtYankDuration(AndThrowProc& p, const WyvGlobals& g, WyvEnv& env);                         // 0x129a2d0: returns and stores +0x344
bool AtWeaponHit(AndThrowProc& p, const uint8_t* target, const uint8_t* second, const WyvGlobals& g, WyvEnv& env);  // 0x1299f50
bool AtVfF8(AndThrowProc& p, uint32_t i, const WyvGlobals& g, WyvEnv& env);                      // vf31 +0xf8 0x1299360
void AtVfC8(AndThrowProc& p, const uint8_t* clip, const WyvGlobals& g, WyvEnv& env);             // vf25 +0xc8 0x1298fa0
void WebYankBaseVfC8(AndThrowProc& p, const uint8_t* clip, const WyvGlobals& g, WyvEnv& env);    // base vf25 0x12a5c90
uint32_t WebYankBaseVfB8(AndThrowProc& p, uint8_t v, const WyvGlobals& g, WyvEnv& env);          // base vf23 +0xb8 0x12a5a50
void WebYankBaseVfC0(AndThrowProc& p, const uint8_t* clip, const WyvGlobals& g, WyvEnv& env);    // base vf24 +0xc0 0x12a5c10
void WebYankBaseVf140(AndThrowProc& p, uint32_t i, uint8_t v, WyvEnv& env);                      // base vf40 +0x140 0x12a6c00
void WebYankBaseVf150(AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b, WyvEnv& env);           // base vf42 +0x150 0x12a6d20
void AtVf148(AndThrowProc& p, uint32_t i, uint8_t v, WyvEnv& env);                               // AndThrow vf41 +0x148 0x1299190: the base's 0x12a6cd0, then the intro line manager's 0x1032fc0
void AtVf158(AndThrowProc& p, const uint8_t* line, WyvEnv& env);                                 // AndThrow vf43 +0x158 0x12990f0: the swing config's two times for the line

}  // namespace msm2::state

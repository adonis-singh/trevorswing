// HeroStateWebYankAndThrowLocal (ClassInfo 0xb240360, 0x438 bytes): OnEnter 0x12a28c0 (vf11), OnExit 0x12a2c60 (vf13), the per-frame update
// 0x12a3070 (vf22) and the Local's two batches 0x12a3920 / 0x12a3ae0 with their per-instance steps 0x12a9050 (the platform-corrected position
// and the "Direction" message) and 0x12a91e0 (the keep-alive message). The second part of the Web Whip port (msm2/state_web_yank_and_throw.h,
// docs/re/web-yank.md "The Web Whip, call list"). Every engine call is one virtual of AtRunEnv; the env is not bound to an instance (the batch
// loops pass the instance), the world the instances share (actor, cache, graph, target) is the env's.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_yank_and_throw.h"

namespace msm2::state {

// Local fields (0x438 bytes) used here; see the header of the processor for 0x10 (actor), 0x128 (cache), 0xf0 / 0xf8 (message classes).
//   +0x10 actor ptr   +0x18 float dt scale (list entry)   +0x25 flags (bit 0 live, bit 1 skip)   +0x3e8 handle (released at exit)
//   +0x140 WebLineLocation (0x28 bytes, the target's location; set by OnEnter)  +0x3ec target entity handle  +0x3f0 second handle
//   +0x37c float: the spin's duration  +0x381 byte: zero the displacement  +0x388 vec3: the throw target velocity  +0x394 vec3: the corrected position
//   +0x410 StateValue (phase mirror: 0 / 1 intro, 3 spin, 4 throw, 5 after)  +0x41c data +0x88  +0x420 StateValue  +0x430 flags:
//     bit 0 cleared at entry, bit 2 = data +0x7d bit 2, bit 3 = the data's +0x64 is not 0x28320e0e, bit 4 = the target messages were sent, bit 5 = !bit 2.
inline constexpr size_t kAtlTargetHandle = 0x3ec, kAtlSecondHandle = 0x3f0, kAtlPhase = 0x410, kAtlFlags = 0x430, kAtlPos = 0x394, kAtlThrowVel = 0x388;

// .rdata / .data floats the functions read from the install (offsets in the oracle's loader): checkWindow 0x53059a0 is AtGlobals'.
struct AtRunGlobals {
  float one;            // 0x52f5cb8 (1.0)
  float minusOne;       // 0x52f5cbc (-1.0)
  float minusZero;      // 0x531efc0 (-0.0)
  float effectDelay;    // 0x5367be0 (0.04)
  float sinceMessage;   // 0x52f7de8 (0.1)
  float keepAliveTime;  // 0x52f9954 (0.05)
  float facingScale;    // 0x534d6a0 (100000.0)
  float noEvent;        // 0x52f96c0 (the bits 0x7149f2ca: "no time")
  float minRemain;      // 0x52f7dd4 (0.0001)
  float nearSq;         // 0x5326b18 (2.25)
  float pushSpeed;      // 0x52f7e00 (3.0)
};

struct AtMsg;  // a message under construction: the env's (0x3133b60 buffer + class pointer, see MsgNew)

// The motion the animation graph reports for the frame (0x425ee0): 0x20 bytes on the stack.
struct AtGraphMotion {
  uint32_t w0;   // +0x00 not read here
  Quat rot;      // +0x04 the rotation (RotateVector's third argument)
  Vec3 delta;    // +0x14 the root motion delta
};
static_assert(sizeof(AtGraphMotion) == 0x20);

// The request 0x28c8f30(graph, &facing, &desc) takes (stack bytes at rbp-0x60 .. -0x46).
struct AtFacingDesc {
  Vec3 pos;      // +0x00 the Local's +0x394
  float scale;   // +0x0c 100000.0 (0x534d6a0)
  float f10;     // +0x10 0
  float f14;     // +0x14 0x7149f2ca
  uint8_t sign;  // +0x18 1 when facing . (+0x394) > 0
  uint8_t zero;  // +0x19
  uint8_t one;   // +0x1a
};

struct AtRunEnv : AndThrowEnv {
  // ---- shared
  virtual float StateClock(const uint8_t* stateValue) = 0;  // the StateValue's time source (flags +2 bit 1: 0x34588b0, bit 2: .data 0xc10e6f8, bit 3: the entity at +8 via 0x28a5340)
  virtual const float* ActorMatrix() = 0;                   // [[actor]+0x0] (4 x 4 floats), the static default .data 0xa019980 without one
  virtual Vec3 ActorPosition(AndThrowLocal& l) = 0;          // Driver_ActorPosition 0x29ba760(self)
  // The message under construction: 0x3133b60(&msg+0x410, 0, 0x20), the class word at +0, +0x430 = 0 (cls from MessageClass 0x3505f00, in AndThrowEnv).
  virtual AtMsg* MsgNew(uint64_t cls) = 0;
  // 0x3093b20(class+0x10, hash) then 0x3505730(&msg, index or -1, value, size)
  virtual void MsgField(AtMsg* m, uint32_t hash, const void* value, uint32_t size) = 0;
  virtual void MsgSend(AndThrowLocal& l, AtMsg* m) = 0;       // 0x3678e20(self, &msg)
  virtual void MsgSendA(AndThrowLocal& l, AtMsg* m) = 0;      // StateDriver_SendMessageA 0x3678bf0(self, &msg)
  virtual void MsgTarget(AndThrowLocal& l, AtMsg* m) = 0;    // 0x3536d00(&msg, [self+0x10], 0)
  virtual void MsgKeepAlive(AndThrowLocal& l, AtMsg* m, float t) = 0;  // 0x3678d40(self, &msg, t)
  virtual void DriverUpdate(AndThrowLocal& l, float dt) = 0;  // 0x29ba030(self, .data 0xb2405a0, 3, dt)
  virtual float TimeSinceMessage(AndThrowLocal& l) = 0;       // StateDriver_TimeSinceMessage 0x3678de0(self)
  virtual float TimeInState(AndThrowLocal& l) = 0;            // State_TimeInState 0x3673d70(self)
  // ---- Local virtuals
  virtual void SelfVf98(AndThrowLocal& l, bool v) = 0;       // self vf +0x98(v)
  virtual void SelfVfA0(AndThrowLocal& l) = 0;               // self vf +0xa0()
  virtual void SelfVfA8(AndThrowLocal& l) = 0;               // self vf +0xa8()
  virtual void SelfVfB0(AndThrowLocal& l, float dt, AtMsg* m) = 0;  // self vf +0xb0(dt, &msg)
  // ---- the batch
  virtual void FxStop(AndThrowLocal& l) = 0;                 // 0x17f7f60(.data 0x9a84050, actor, 8, 0.0)
  virtual void FxStart(AndThrowLocal& l) = 0;                // 0x17f98f0(.data 0x9a84050, actor, 8)
  virtual void WamRelease() = 0;                             // 0x10478d0 then 0x1047850 on [[cache]+0x128] (the order of the batch)
  virtual Vec3 PlatformPos(const uint8_t* rider, const Vec3& pos, const Vec3& prev) = 0;  // 0x3533ae0(&out, rider, &pos, &prev)
  // ---- OnEnter
  virtual void LocalBaseEnter(AndThrowLocal& l, const uint8_t* data) = 0;  // HeroStateWebYankBaseLocal::vf11 0x12a7a40
  virtual void LocSetAttached(AndThrowLocal& l, uint8_t side) = 0;         // 0x1161030(self+0x140, 0, side)
  virtual uint32_t LocId1160180(AndThrowLocal& l) = 0;                     // *0x1160180(self+0x140, &tmp, 1)
  virtual uint32_t LocEntity(AndThrowLocal& l) = 0;                        // *0x11602a0(self+0x140, &tmp)
  virtual void Call_afa480(AndThrowLocal& l) = 0;                          // 0xafa480(actor)
  virtual void Lock271f0(float v) = 0;                                     // 0xf271f0([[cache]+0x1a8], v)
  virtual void Lock26ea0(uint32_t mask) = 0;                               // 0xf26ea0([[cache]+0x1a8], mask)
  virtual void Wam104a980(uint32_t v) = 0;                                 // 0x104a980([[cache]+0x128], v)
  virtual void Wam1047b20(uint32_t v) = 0;                                 // 0x1047b20([[cache]+0x128], v)
  virtual uint64_t EventSink() = 0;                                        // 0x10395c0([[cache]+0x110])
  virtual bool HasEventBus() = 0;                                          // [[cache]+0x110] != 0
  virtual void PostTransition(uint64_t sink, uint32_t hash, uint32_t heroId, const char* name) = 0;  // 0x9cc870(sink, hash, {id, 4, 0, name})
  // ---- OnExit
  virtual void LocalBaseExit(AndThrowLocal& l) = 0;                        // HeroStateWebYankBaseLocal::vf13 0x12a7f10
  virtual void Call_afa4a0(AndThrowLocal& l) = 0;                          // 0xafa4a0(actor)
  virtual bool HasCamObj() = 0;                                            // [[cache]+0x138] != 0
  virtual void CamEnd() = 0;                                               // 0x10dab70 then 0x10e3490 on [[cache]+0x138]
  virtual bool HasWam() = 0;                                               // [[cache]+0x128] != 0
  virtual void WamEnd() = 0;                                               // 0x1047850, 0x10478d0, 0x1047870 on [[cache]+0x128]
  virtual bool HasLock() = 0;                                              // [[cache]+0x1a8] != 0
  virtual void LockEnd() = 0;                                              // 0xf26f10([[cache]+0x1a8], 0)
  virtual const uint8_t* Processor(AndThrowLocal& l) = 0;                  // 0x119f3f0(self): the paired processor
  virtual void ReleaseLocalHandle(size_t offset) = 0;                      // 0x29bd730(&self+offset)
  virtual void ProcCall129a0f0(const uint8_t* proc) = 0;                   // 0x129a0f0(proc)
  virtual Vec3 ComponentPosition(const uint8_t* comp) = 0;                 // Driver_ActorPosition 0x29ba760(component)
  // 0xafea50(melee, hero id, 0, -1, &a, &b, 0, 0): the launch of the target along b (a is the zero vector)
  virtual void Launch(const uint8_t* melee, uint32_t heroId, const Vec3& a, const Vec3& b) = 0;
  virtual void Call14595b0(uint32_t handle, float v) = 0;                  // 0x14595b0(handle, v)
  virtual void PostDeinit(uint64_t sink, uint32_t heroId, const char* name) = 0;  // 0x9c86b0(sink, {id, 4, 0x101, name})
  // ---- update
  virtual float GraphTime() = 0;                                           // 0x28cc750(graph, 0)
  virtual float GraphRate() = 0;                                           // 0x28cc700(graph, 0)
  virtual AtGraphMotion GraphMotion() = 0;                                 // 0x425ee0(graph, &out)
  virtual void GraphFacing(const Vec3& facing, const AtFacingDesc& d) = 0;  // 0x28c8f30(graph, &facing, &desc)
  virtual float ProcCall129a670(const uint8_t* proc) = 0;                  // 0x129a670(proc)
  virtual bool AirCombatBoost(const uint8_t* comp, float* out) = 0;        // 0xfaa950(comp, out)
  virtual Vec3 Cushion(const uint8_t* comp, const Vec3& in, float dt, const Vec3& v) = 0;  // 0xafa230(comp, &in, dt, &v)
  virtual void MoveActor(const Vec3& v) = 0;                               // 0xf0cb50(actor, &v)
  virtual void BaseUpdate(AndThrowLocal& l, AtMsg* m, const Vec3& a, const Vec3& b) = 0;  // 0x119fa30(self, &msg, &a, &b)
};

void AtlOnEnter(AndThrowLocal& l, const uint8_t* data, const AtRunGlobals& g, AtRunEnv& env);      // vf11 0x12a28c0
void AtlOnExit(AndThrowLocal& l, const AtRunGlobals& g, AtRunEnv& env);                            // vf13 0x12a2c60
void AtlUpdate(AndThrowLocal& l, float dt, AtMsg* out, const AtRunGlobals& g, AtRunEnv& env);      // vf22 0x12a3070
void AtlPlatformStep(AndThrowLocal& l, float dt, AtRunEnv& env);                                   // 0x12a9050
void AtlKeepAliveStep(AndThrowLocal& l, float dt, const AtRunGlobals& g, AtRunEnv& env);            // 0x12a91e0
void AtlBatchA(AndThrowLocal** list, int count, float dt, const AtRunGlobals& g, AtRunEnv& env);    // 0x12a3920
void AtlBatchB(AndThrowLocal** list, int count, float dt, const AtRunGlobals& g, AtRunEnv& env);    // 0x12a3ae0

}  // namespace msm2::state

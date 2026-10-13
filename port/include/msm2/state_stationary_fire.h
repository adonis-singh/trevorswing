// HeroStateStationaryFire (processor ClassInfo 0xb2523b0, vtable 0x5460d10) and HeroStateStationaryFireLocal (0xb2524a0, vtable
// 0x5460e10): the hero's pose while the RB web shooter / a gadget fires on the ground. Recon: docs/re/web-shooter.md. Ported here: the
// processor's OnEnter 0x13710e0, OnExit 0x13715a0, vf15 0x1371660, the clip test 0x1371980 and batch 0x13717b0, and the Local's vf10 0x1371ed0, OnEnter 0x1371fb0, OnExit
// 0x1371f30 and CheckTransitions 0x13720e0. The processor's OnEnter 0x13710e0 is ported too. The Local's batches 0x1372400 / 0x13726d0 are ported too.
// Every MSM2 call is a virtual on the *Env interfaces, the MSM2 function in the comment.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

#pragma pack(push, 1)
struct StationaryFireProc {
  uint8_t pad0[0x18];
  float dtScale;        // +0x18 (0x29ba820: driver dt = frame dt x this)
  uint8_t pad1c[0x25 - 0x1c];
  uint8_t stateFlags;   // +0x25 bit 0 running, bit 1 finished
  uint8_t pad26[0x100 - 0x26];
  uint32_t anim;        // +0x100 the fire clip class (the request's +0x23, else the slot's +0x74 or a default)
  float clipLimit;      // +0x104 the weapon config's clip progress limit (0x3bff28c9 range)
  uint8_t restore;      // +0x108 1: the default clip is requested again once the graph is idle
  uint8_t pad109[3];
  uint32_t graphHandle; // +0x10c the handle AnimGraph_Request returned
};
#pragma pack(pop)
static_assert(sizeof(StationaryFireProc) == 0x110 && offsetof(StationaryFireProc, anim) == 0x100 &&
              offsetof(StationaryFireProc, graphHandle) == 0x10c);

// 0x1371980(proc): the clip entity (registry 0xba9da60, handle +0x10c) has played far enough: f400 x f3f4 >= +0x104.
struct StationaryClipEnv {
  virtual ~StationaryClipEnv() = default;
  virtual bool HasGraph() = 0;  // [[this+0xf0]+0x50] != null
  // 0x28b6720(0xba9da60, handle): the entity's +0x400 and +0x3f4, false when it does not resolve.
  virtual bool ClipEntity(uint32_t handle, float* f400, float* f3f4) = 0;
};
bool StationaryClipReached(const StationaryFireProc& p, StationaryClipEnv& env);

struct StationaryProcEnterEnv {
  virtual ~StationaryProcEnterEnv() = default;
  virtual void StateOnEnter() = 0;                         // State::OnEnter 0x3673ab0(this, request)
  virtual void OwnerMode(uint32_t m) = 0;                  // 0x115ca20([cache+0xd0], m)
  virtual void OwnerMode1() = 0;                           // 0x115cbb0([cache+0xd0], 1)
  virtual uint64_t WeaponOf(uint32_t handle) = 0;          // 0x3747290(owner, handle): the weapon object or 0
  virtual void ActorFrame(Vec3* forward, Vec3* position) = 0;  // rows 2 and 3 of [[this+0x10]] (0xa019980 without a transform)
  // weapon vf+0x418(weapon, &out, slot, &position): the aim from the hero's position to the weapon's target.
  virtual Vec3 WeaponAim(uint64_t weapon, uint32_t slot, const Vec3& position) = 0;
  // 0x28d2480([cache+0x50]+0x70, &h, 0), 0x28b6720(0xba9da60, h): the graph layer's entity or 0.
  virtual uint64_t GraphEntity() = 0;
  virtual void EntityPin(uint64_t entity, uint32_t var) = 0;  // 0x28daca0(entity, var, 1)
  virtual void SetTag(uint32_t var, uint32_t tag) = 0;     // 0x28ce990([cache+0x50], var, tag)
  virtual void DirectionTag(const Vec3& dir) = 0;          // 0x119ed90(this, &dir, 0, 1, 0.707, 0)
  virtual void SetStance(uint32_t stance) = 0;             // 0xfbb0a0([cache+0x1f0], stance)
  virtual uint32_t StanceValue() = 0;                      // 0xfb9780([cache+0x1f0])
  virtual void StanceSet2(uint32_t v) = 0;                 // 0xfbb0e0([cache+0x1f0], v)
  virtual bool WeaponSlotF74(uint64_t weapon, uint32_t slot, uint32_t* f74) = 0;  // 0x185a9b0(weapon, slot)+0x74, false without
  virtual uint32_t CharacterF50() = 0;                     // the actor's component 0xb1f0610 +0x50
  virtual uint32_t GraphVar(uint32_t var) = 0;             // 0x28cc260([cache+0x50], var)
  virtual uint32_t RequestClip(uint32_t clip) = 0;         // AnimGraph_Request 0x28c7080(graph, &out, clip, 0, -1.0, 0): the handle
  virtual bool ClipRange(uint32_t handle, float* range) = 0;  // 0x28b6720 then 0x3257000(actor, entity, 0x3bff28c9): false without an entity
  virtual bool HasCache98() = 0;                           // [cache+0x98] != null
  virtual void Cache98Set() = 0;                           // [[cache+0x98]+0x6c] = 0x63e3d5e8
  virtual bool Cache2c8Test() = 0;                         // [cache+0x2c8] != null ? 0x1098170(it) : false
  virtual bool HasIk() = 0;                                // [cache+0x318] != null
  // 0x325e780([cache+0x318], target, on, flag, 0, a, b, tail)
  virtual void IkBlend(uint32_t target, uint8_t on, uint8_t flag, float a, float b, uint32_t tail) = 0;
  virtual void IkEnable() = 0;                             // 0x3260820(c318), +0x68 = 1, +0x9d = 1
  virtual void IkDisable() = 0;                            // 0x3260850(c318)
  virtual bool HasIk2() = 0;                               // [cache+0x310] != null
  virtual void Ik2Target(uint32_t target, uint32_t on) = 0;  // 0x3260310(c310, target, on)
};
// vf11 0x13710e0. request: +0x23 anim, +0x27 weapon handle, +0x2b slot.
void StationaryProcOnEnter(StationaryFireProc& p, const uint8_t* request, StationaryProcEnterEnv& env);

struct StationaryProcExitEnv {
  virtual ~StationaryProcExitEnv() = default;
  virtual void StateOnExit() = 0;                  // StateProcessorBase vf13 0x3674a80
  virtual bool HasIk() = 0;                        // [cache+0x318] != null (the chain target component)
  virtual void IkTarget(uint32_t target, uint32_t on) = 0;  // 0x325e720(c318, target, on)
  virtual void IkReset() = 0;                      // 0x32607f0(c318), +0x68 = 0, +0x9d = 0
  virtual bool HasIk2() = 0;                       // [cache+0x310] != null
  virtual void Ik2Target(uint32_t target, uint32_t on) = 0;  // 0x3260310(c310, target, on)
  virtual bool HasOwner() = 0;                     // [cache+0xd0] != null
  virtual void OwnerClear() = 0;                   // 0x115b440
};
// vf13 0x13715a0.
void StationaryProcOnExit(StationaryProcExitEnv& env);

struct StationaryProcMsgEnv {
  virtual ~StationaryProcMsgEnv() = default;
  virtual void BaseMessage() = 0;                  // HeroStateBase vf15 0x119dfd0
  // 0x3093b20(msg desc + 0x10, hash) then 0x35051c0(msg, index, &out, 4): the message's float field, false when it has none.
  virtual bool MessageFloat(uint32_t hash, float* out) = 0;
  virtual void SetGraphVar(uint32_t var, float v) = 0;  // 0x28cebc0([cache+0x50], var, v)
};
// vf15 0x1371660: aim pitch (message field 0x3ecc7218) and yaw (0x3cb31d7d) to the graph's blend vars 0x9de5bef1 / 0xb9381d66.
void StationaryProcMessage(StationaryProcMsgEnv& env);

struct StationaryBatchEnv : StationaryClipEnv {
  virtual void DriverUpdate(float dt) = 0;         // 0x29ba030(this, 0xb2523b0, 0, dt)
  virtual uint8_t GraphFlagsA0() = 0;              // [[cache+0x50]+0xa0]
  virtual uint8_t GraphFlagsA8() = 0;              // [[cache+0x50]+0xa8]
  virtual uint32_t RequestClip(uint32_t clip) = 0; // AnimGraph_Request 0x28c7080(graph, &out, clip, 0, -1.0, 0): the handle
  virtual bool HasMover() = 0;                     // [cache+0xf8] != null
  virtual uint8_t MoverF150() = 0;                 // [mover+0x150]
  virtual void MoverUpdate() = 0;                  // 0x3514aa0(mover)
  virtual float TimeInState() = 0;                 // 0x3673d70(this)
  virtual bool OwnerFlag() = 0;                    // 0x115c720([cache+0xd0])
  virtual uint8_t OwnerState() = 0;                // 0x115bf00 = [owner+0x888]
  virtual void OwnerSetMode(uint32_t m) = 0;       // 0x115cb90(owner, m)
};
// The body of batch 0x13717b0 for one running instance (dt: frame dt x +0x18).
void StationaryProcBatchStep(StationaryFireProc& p, float dt, StationaryBatchEnv& env);
// Batch 0x13717b0(list, n, dt).
void StationaryProcBatch(StationaryFireProc* const* list, int n, float dt, StationaryBatchEnv& env);

#pragma pack(push, 1)
struct StationaryFireLocal {
  uint8_t pad0[0xf0];
  uint64_t updateMsg;   // +0xf0 0x3505f00("HeroStateStationaryFireUpdate")
  uint64_t actionMsg;   // +0xf8 0x3505f00("HeroStateStationaryFireAction")
  uint8_t pad100[0x40];
  uint8_t timer[0x30];  // +0x140 the fire animation timer object (0x1456b20 / 0x14563e0)
  Vec3 aim;             // +0x170 the horizontal facing at enter (x, 0, z)
  uint32_t weapon;      // +0x17c the request's weapon handle
  uint32_t slot;        // +0x180 the request's slot
  uint32_t anim;        // +0x184 the processor's clip class last seen
  double f188;          // +0x188 (batch B: the weapon manager's float time)
};
#pragma pack(pop)
static_assert(sizeof(StationaryFireLocal) == 0x190 && offsetof(StationaryFireLocal, aim) == 0x170 &&
              offsetof(StationaryFireLocal, anim) == 0x184);

struct StationaryLocalEnv {
  virtual ~StationaryLocalEnv() = default;
  // vf10
  virtual void InitDriver() = 0;                          // HeroStateLocal_InitDriver 0x119f2a0
  virtual uint64_t MessageClass(const char* name) = 0;    // 0x3505f00(name)
  virtual void TimerSet(float v) = 0;                     // 0x1456b20(this+0x140, v)
  // vf11 OnEnter
  virtual void DriverOnEnter() = 0;                       // StateDriverBase vf11 0x3678b70(this, request)
  virtual void WeaponLookup(uint32_t handle) = 0;         // 0x3747290([cache+0xd8], handle), result unused
  virtual Vec3 ActorForward() = 0;                        // row 2 of [[this+0x10]] (0xa019980 without a transform)
  virtual void PickerSet() = 0;                           // 0xfc6630([cache+0x208], 1, 0, 0)
  virtual void GraphFlagsClear() = 0;                     // [[cache+0x50]+0x48] &= ~2
  // vf13 OnExit
  virtual void BaseOnExit() = 0;                          // HeroStateBaseLocal_OnExit 0x119f330(this, next)
  virtual bool HasCache208() = 0;
  virtual void Cache208Exit() = 0;                        // 0xfc5da0
  virtual bool HasManager() = 0;                          // [cache+0xd8] != null
  virtual void ManagerExit() = 0;                         // 0x115d990
  virtual bool HasGraph() = 0;                            // [cache+0x50] != null
  virtual void GraphFlagsSet() = 0;                       // [[cache+0x50]+0x48] |= 2
  // vf12 CheckTransitions
  virtual uint8_t WeaponState() = 0;                      // 0x115bf00([cache+0xd8]) = [mgr+0x888]
  virtual uint32_t ProcAnim() = 0;                        // 0x119f3f0(this) +0x100
  virtual bool TimerStart() = 0;                          // 0x14563e0(actor, this+0x140, 0); true: skip the timer set
  virtual bool TmVf6f8() = 0;                             // TM +0x6f8(0x85a6f299, 0)
  virtual bool TmVf700() = 0;                             // TM +0x700(0, 0, 0)
  virtual void ProcessorLookup() = 0;                     // 0x119f3f0(this) again (its result is the processor the tests read)
  virtual bool ManagerA() = 0;                            // 0x115dfb0(mgr)
  virtual bool ManagerOver() = 0;                         // 0x115e000(mgr)
  virtual bool GroundChecks(uint32_t mode, const uint8_t* query) = 0;  // 0x11a0420(this, this+0x140, mode, &query)
  virtual void GadgetConfig() = 0;                        // 0x107db70([cache+0x80]), unused
  virtual bool ProcRestore() = 0;                         // processor +0x108 != 0
  virtual bool AnimDone() = 0;                            // 0x3673dc0(this, 0)
  virtual bool ClipReached() = 0;                         // 0x1371980(processor)
  virtual bool HasCache128() = 0;                         // [cache+0x128] != null
  virtual uint32_t Cache128F68() = 0;                     // [[cache+0x128]+0x68]
  virtual bool TmVf6f0(const uint8_t* request) = 0;       // TM +0x6f0(&request)
  virtual uint32_t CharacterF50() = 0;                    // the actor's component 0xb1f0610 +0x50
  // TM +0x68(0, 0, 0, a, b, 0, 1.0f, 0, 1, 0, 0, 0.0f): the idle transition with fire flags.
  virtual bool TmIdle(bool a, uint32_t b) = 0;
  // batches 0x1372400 / 0x13726d0 (the Action message to the graph)
  // [[this+0x10]]: the actor's transform rows (the rows at 0xa019980 without one: false) and its +0x78 scale.
  virtual bool ActorTransform(Mat4* rows, float* scaleZ) = 0;
  virtual Vec3 GraphAim() = 0;                            // [[cache+0x50]+0x54c]
  virtual void MessageBegin() = 0;                        // 0x3133b60(buffer, 0, 0x20) and the Action message class [this+0xf8]
  virtual uint32_t MessageIndex(uint32_t hash) = 0;       // 0x3093b20(class+0x10, hash): the field index, 0xffffffff without
  virtual void MessageSet(uint32_t index, const void* data, uint32_t size) = 0;  // 0x3505730(&msg, index, data, size)
  virtual void MessageSend() = 0;                         // StateDriver_SendMessageA 0x3678bf0(this, &msg)
  virtual double ManagerTime() = 0;                       // the f64 global 0xc10e6e0
  virtual void TrackerPrep() = 0;                         // 0xf68eb0([cache+0x118], 0)
  virtual float TrackerVf58() = 0;                        // [cache+0x118] vf +0x58
  virtual float TrackerVf50() = 0;                        // [cache+0x118] vf +0x50
  virtual void GraphCall28ce350() = 0;                    // 0x28ce350([cache+0x50], 1)
  virtual void DriverTail() = 0;                          // 0x119fae0(this)
};
// Batch A 0x1372400 for one running instance: the actor's forward (row 2 / scale) and the graph's aim in the actor frame as message fields
// 0xb37847ee and 0xcb86ef8f. Batch B 0x13726d0: +0x188, then the tracker's pitch / yaw (fields 0x3ecc7218 / 0x3cb31d7d), the graph's +0x48 bit 1 around the send.
void StationaryLocalBatchAStep(StationaryFireLocal& l, StationaryLocalEnv& env);
void StationaryLocalBatchBStep(StationaryFireLocal& l, StationaryLocalEnv& env);
// The batches' loops: the running instances (+0x25 bit 0 set, bit 1 clear).
void StationaryLocalBatchA(StationaryFireLocal* const* list, int n, StationaryLocalEnv& env);
void StationaryLocalBatchB(StationaryFireLocal* const* list, int n, StationaryLocalEnv& env);

// vf10 0x1371ed0.
void StationaryLocalInit(StationaryFireLocal& l, StationaryLocalEnv& env);
// vf11 0x1371fb0 (request +0x27 weapon handle, +0x2b slot).
void StationaryLocalOnEnter(StationaryFireLocal& l, const uint8_t* request, StationaryLocalEnv& env);
// vf13 0x1371f30. next: ClassInfo RVA of the next state (0 none).
void StationaryLocalOnExit(uint64_t next, StationaryLocalEnv& env);
// vf12 0x13720e0.
bool StationaryLocalCheck(StationaryFireLocal& l, StationaryLocalEnv& env);

}  // namespace msm2::state

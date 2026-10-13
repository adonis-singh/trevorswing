// HeroStateJumpToAirTarget, the jump up to a launched enemy: processor HeroStateJumpToAirTarget (ClassInfo 0xb23ab90,
// vtable 0x5448df8, 0x118 bytes, parent HeroStateJumpBase 0xb245fb0) and driver HeroStateJumpToAirTargetLocal
// (ClassInfo 0xb23ac90, vtable 0x5448ef0, 0x1a8 bytes). HeroStateMeleeBaseLocal's CheckTransitions 0x1249e80 asks
// TM +0x138 0x1107fd0 for it when jump is pressed inside a move whose clip has EnableJumpToAirTargetEvent
// (0x6552220d), after that event's message reached the driver (0x124bad0: +0x180 bit 0, +0x17c the event's class),
// and the one target's WAMTarget has bit 3 (BotStateKnockUp sets it). The class (0x40a66ef2 unless the event names
// one) plays; from its 0xf7b9026f time (0 without) the hero flies a ballistic arc that ends, at the clip's 0x4ca735f3
// time, 1 m short of the target's BotStateKnockUpCommunicator point (0xae3caf0 +0x6c) and 1 m under its centre; the
// arc is re-aimed every frame, the clip's rate follows the time left, and the communicator is told when he arrives.
//   processor: OnEnter vf11 0x1241480, OnExit vf13 0x1241580, message vf15 0x1241650 (then HeroStateBase 0x119dfd0);
//              vf10 / vf20 / vf21 are HeroStateJumpBase's (0x12dfad0, 0x12dfb60, 0x12dfbc0). No batch.
//   driver:    OnEnter vf11 0x12418d0, CheckTransitions vf12 0x1241d10, OnExit vf13 0x1241cd0, batch +0x00 0x1241ed0
//              -> 0x1242560 (the action message), the target point 0x1242c70. 0x1241f40, 0x1241fd0, 0x1242160,
//              0x1242340, 0x1242440 and 0x1242b00 are out-of-line copies of pieces inlined in these (no caller); the
//              arc 0x1242340 and its re-aim 0x1242b00 are functions of the port too.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_wall_attach_jump.h"
#include "msm2/transition_window.h"

namespace msm2::state {

inline constexpr uint32_t kJumpToAirTargetAnim = 0x40a66ef2;  // 0x12417a0's class
inline constexpr uint32_t kJumpToAirTravelStart = 0xf7b9026f;  // clip range: the arc starts (0 without)
inline constexpr uint32_t kJumpToAirArrive = 0x4ca735f3;       // clip range: the arc ends (the clip's length without)

// HeroStateJumpToAirTarget transition data (0x12417a0 on 0x119e0f0, 0x2f bytes).
#pragma pack(push, 1)
struct JumpToAirTargetRequest {
  uint32_t typeId;       // +0x00 global 0xb23ac0c
  uint8_t size;          // +0x04 0x2f
  uint8_t base05[0x1e];  // +0x05 TransitionData base
  uint64_t target;       // +0x23 EntityHandle of the launched enemy
  uint32_t anim;         // +0x2b
};
static_assert(offsetof(JumpToAirTargetRequest, target) == 0x23 && offsetof(JumpToAirTargetRequest, anim) == 0x2b &&
              sizeof(JumpToAirTargetRequest) == 0x2f);
JumpToAirTargetRequest JumpToAirTargetRequestBase(uint32_t typeId);

struct JumpToAirTargetProc {
  uint8_t state[0x108];  // HeroStateJumpBase processor (+0x10 actor, +0xf0 HeroPointerCache)
  uint64_t target;       // +0x108 request +0x23
  uint8_t pad110[8];
};
static_assert(offsetof(JumpToAirTargetProc, target) == 0x108 && sizeof(JumpToAirTargetProc) == 0x118);

struct JumpToAirTargetDriver {
  uint8_t local[0xf8];      // StateDriverLocal (+0x10 actor, +0x110 TM, +0x128 cache)
  uint64_t actionTag;       // +0xf8 'HeroStateJumpToAirTargetAction'
  uint8_t local100[0x40];
  uint32_t f140;            // +0x140 [[cache+0x178] +0x1c] at the enter
  uint64_t target;          // +0x144 request +0x23
  Vec3 point;               // +0x14c where the arc ends (0: not found yet)
  TransitionWindow window;  // +0x158 the clip's (0.2 without)
  float start;              // +0x188 the clip's 0xf7b9026f time, at least 0
  float arrive;             // +0x18c the clip's 0x4ca735f3 time, else its length
  float accel;              // +0x190 vertical acceleration
  Vec3 vel;                 // +0x194
  float time;               // +0x1a0 time left to the point
  uint8_t pad1a4[4];
};
#pragma pack(pop)
static_assert(offsetof(JumpToAirTargetDriver, target) == 0x144 && offsetof(JumpToAirTargetDriver, point) == 0x14c &&
              offsetof(JumpToAirTargetDriver, window) == 0x158 && offsetof(JumpToAirTargetDriver, start) == 0x188 &&
              offsetof(JumpToAirTargetDriver, vel) == 0x194 && offsetof(JumpToAirTargetDriver, time) == 0x1a0 &&
              sizeof(JumpToAirTargetDriver) == 0x1a8);

struct JumpToAirTargetProcEnv {
  virtual void StateOnEnter() = 0;                 // State_OnEnter 0x3673ab0
  virtual void GraphRequest(uint32_t anim) = 0;    // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, 0, -1.0, 0)
  virtual void MacroSet(uint32_t bits) = 0;        // [cache+0xa8] vf+0x50
  virtual uint8_t* ProcMover() = 0;                // [cache+0xf8]: +0x77c bits 0xa0, +0x154 bit 0x10 (null: OnExit only)
  virtual void EnterEvent() = 0;                   // 0x2a3eea0(0xbb51c20, 0xdefc3ae9, *0x29ba730(this), 0, 0, 0, 0, 0, 1, 0, 0, 0, 0)
  virtual void JumpBaseDeactivate() = 0;           // HeroStateJumpBase_Deactivate 0x12dfb20
  virtual void MacroClear(uint32_t bits) = 0;      // [cache+0xa8] vf+0x58 when it exists
  virtual bool NextIsMeleeAir() = 0;               // the next state's class is a HeroStateMeleeAir 0xb23ada0
  // The target (0x34d2d20(+0x108)) resolves and has a BotStateKnockUpCommunicator 0xae3caf0: 0x848ef0 (its state 4,
  // +0x58 = -1e30). False when either is missing.
  virtual bool CommunicatorRelease() = 0;
  virtual bool MessageFloat(uint32_t hash, float* v) = 0;  // 0x3093b20 finds the field and 0x35051c0 reads it
  virtual void SetGraphRate(float rate) = 0;       // 0x28ce590([cache+0x50], rate, 0)
  // The target resolves: its communicator (0x28a42c0 adds one when missing) takes 0x848f50(comm, *0x29ba730(this),
  // time): while its state is at most 2, state 2, +0x58 = time, +0x48 = the hero.
  virtual void CommunicatorArrival(float time) = 0;
  virtual void BaseMessage() = 0;                  // HeroStateBase vf15 0x119dfd0
};
void JumpToAirTargetProcOnEnter(JumpToAirTargetProc& p, const JumpToAirTargetRequest& r, JumpToAirTargetProcEnv& env);  // vf11
void JumpToAirTargetProcOnExit(JumpToAirTargetProcEnv& env);    // vf13 0x1241580
void JumpToAirTargetProcMessage(JumpToAirTargetProcEnv& env);   // vf15 0x1241650

// The action message 0x1242560 sends (drv +0xf8).
struct JumpToAirTargetAction {
  Vec3 move;    // 0xcb86ef8f
  Vec3 facing;  // 0xb37847ee
  float rate;   // 0xef7cff89 the clip's rate
  float time;   // 0x5f0458f5 time left to the point, before this frame's step
};

struct JumpToAirTargetDriverEnv {
  // ---- the target
  virtual bool Target() = 0;                       // 0x34d2d20(drv +0x144) non-null
  virtual Vec3 TargetPosition() = 0;               // *0x378800(target)
  virtual bool TargetFlag8() = 0;                  // 0xfdd430(target, 8): WAMTarget (+0x108 | +0x10c) bit 3
  // BotStateKnockUpCommunicator 0xae3caf0 on the target: +0x5c active, +0x6c its point. False without the component.
  virtual bool Communicator(uint8_t* active, Vec3* point) = 0;
  // [target]: the transform (+0x30 position) and, behind it, the local centre +0x40..+0x48; null without.
  virtual const float* TargetTransform() = 0;
  // The target's 0xc22cdf0 component: *0x3533c10(comp, &pos, &point). False without the component.
  virtual bool TargetPlatform(const Vec3& pos, const Vec3& point, Vec3* out) = 0;
  // ---- the hero
  virtual Vec3 Position() = 0;                     // *Driver_ActorPosition 0x29ba760
  virtual const Mat4& Transform() = 0;             // [actor], the identity 0xa019980 without
  virtual float GraphTime() = 0;                   // 0x28cc750([cache+0x50], 0)
  virtual Vec3 GraphRoot() = 0;                    // [cache+0x50] +0x54c: this frame's root translation
  virtual void SendAction(const JumpToAirTargetAction& a) = 0;  // 0x3133b60, four 0x3505730, StateDriver_SendMessageA
  // ---- OnEnter
  virtual void BaseOnEnter() = 0;                  // StateDriverBase vf11 0x3678b70
  virtual uint64_t ActionTag() = 0;                // 0x3505f00('HeroStateJumpToAirTargetAction')
  virtual uint32_t Cache178F1c() = 0;              // [[cache+0x178] +0x1c]
  virtual bool Clip(uint32_t anim) = 0;            // 0x28ce180([cache+0x50], &h, anim, 0), 0x28b6720(0xba9da60, h) non-null
  virtual float ClipRange(uint32_t key) = 0;       // EntityConfig_Range 0x3257000(actor, clip, key)
  virtual float ClipLength() = 0;                  // clip +0x400
  virtual bool ClipWindow(TransitionWindow& w) = 0;  // 0x14563e0(actor, &w, clip)
  virtual void ClipRelease() = 0;                  // 0x28cc150([cache+0x50], h)
  virtual void Cache108() = 0;                     // [cache+0x108] +0x80 = 1, +0x84 = 2
  virtual void CameraTargetId() = 0;               // 0x103b120([cache+0x110], *0x34d2e50(drv +0x144))
  virtual JumpMotionConfig MotionConfig() = 0;     // 0xf3c0d0(actor, 3)
  virtual void ActorFb8ca0() = 0;                  // 0xfb8ca0(actor, 4)
  virtual void CameraTarget() = 0;                 // 0x103b1a0([cache+0x110], 0x34d2d20(drv +0x144))
  virtual void JumpEvent() = 0;                    // 0x2a3eea0(0xbb51c20, 0x6bfa3f0c, the hero): +0x138 the target, bits 0x200
  virtual void CombatD8() = 0;                     // 0x115cb90([cache+0xd8], 3)
  virtual void TargetLock() = 0;                   // 0xf272a0([cache+0x1a8], target, 0x10000, -1.0, 4)
  // ---- CheckTransitions
  virtual bool GraphA0() = 0;                      // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                      // graph +0xa8 bit 0
  virtual const uint8_t* Mover() = 0;              // [cache+0xf8]: +0x461, +0x448
  virtual bool Window(const TransitionWindow& w, uint32_t mask) = 0;  // 0x119fb80(drv, &w, mask, 0)
  virtual bool Fall(const Vec3& vel) = 0;          // TM +0xb0 0x1103dc0(&vel, 0, 0)
  virtual bool Land() = 0;                         // TM +0x68(1, 0, 1, 0, -1, null, 1.0, 0, 0, 0, 0, 0.0, 0)
  // ---- OnExit
  virtual void BaseOnExit() = 0;                   // HeroStateBaseLocal_OnExit 0x119f330
  virtual void TargetUnlock() = 0;                 // 0xf26f10([cache+0x1a8], 0) when [cache+0x1a8] exists
};

void JumpToAirTargetPoint(JumpToAirTargetDriver& d, JumpToAirTargetDriverEnv& env);                       // 0x1242c70
void JumpToAirTargetTrajectory(JumpToAirTargetDriver& d, JumpToAirTargetDriverEnv& env);                  // 0x1242340
void JumpToAirTargetRetarget(JumpToAirTargetDriver& d, JumpToAirTargetDriverEnv& env);                    // 0x1242b00
void JumpToAirTargetDriverOnEnter(JumpToAirTargetDriver& d, const JumpToAirTargetRequest& r,
                                  JumpToAirTargetDriverEnv& env);                                          // vf11 0x12418d0
// f7a94: .data 0x99e7a94 (2.2), the mover +0x448 limit HeroStateJumpLocal's CheckTransitions shares.
bool JumpToAirTargetCheckTransitions(JumpToAirTargetDriver& d, float f7a94, JumpToAirTargetDriverEnv& env);  // vf12 0x1241d10
void JumpToAirTargetDriverOnExit(JumpToAirTargetDriverEnv& env);                                           // vf13 0x1241cd0
void JumpToAirTargetUpdate(JumpToAirTargetDriver& d, float dt, JumpToAirTargetDriverEnv& env);             // 0x1242560

// HeroTransitionManager vf39 (+0x138) 0x1107fd0(tm, target, force, anim).
struct TmJumpToAirTargetEnv {
  virtual bool JumpPressed(float window) = 0;      // HeroButtonCache_Pressed([tm+0x60], 0xd69724b0, window, 0, 0)
  // Without a target argument: the picker's current target ([[tm+0x658]+0x1e8] 0xfaf800 with a zero direction, its
  // entry resolved by 0x28a8970). 0 when there is none.
  virtual uint64_t PickedTarget() = 0;
  virtual bool Request(const JumpToAirTargetRequest& r) = 0;  // [tm+0x50] vf+0x50(0xb23ab90, &r)
  virtual bool F50E38() = 0;                       // [tm+0x50] +0xe38
  virtual void JumpConsume() = 0;                  // HeroButtonCache_Consume([tm+0x60], 0xd69724b0, 0.0, 0, 0)
};
// tm7c0: tm +0x7c0 (bits 3 and 5 refuse). target: the EntityHandle of the argument, 0 for a null argument.
bool TmJumpToAirTarget(uint32_t tm7c0, uint64_t target, bool force, uint32_t anim, uint32_t typeId, TmJumpToAirTargetEnv& env);

}  // namespace msm2::state

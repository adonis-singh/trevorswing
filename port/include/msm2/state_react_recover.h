// HeroStateReactRecover, the get-up after a knockdown: processor HeroStateReactRecover (ClassInfo 0xb231c00, vtable
// 0x543fb58... 0x108 bytes) and driver HeroStateReactRecoverLocal (ClassInfo 0xb231d00, 0x198 bytes). HeroStateHitReact's
// knockdown and HeroStateAirHitReact's landing request it with the recovery class (React_Recover 0x77cee457,
// React_Popup_Recover 0x3db9b0e3, React_Knockback_Inair_Ground 0x191b2679). The class plays (at once, or once the
// current clip is within 0.05 s of its end when the request says the reaction's clip continues); the hero moves by
// the clip's root motion, or by the request's velocity off the ground plane fading out until the clip's 0xfaac5e2
// actor value; the exits are the clip's transition window. RE notes: docs/re/hit-react.md.
//   processor: vf10 0x11cae70, OnEnter vf11 0x11cae90, OnExit vf13 0x11caf50, vf15 HeroStateBase 0x119dfd0, batch
//              +0x00 0x11caff0 (0x11cb170 starts the clip).
//   driver:    vf10 0x11cb300, OnEnter vf11 0x11cb360, CheckTransitions vf12 0x11cb4f0, OnExit HeroStateBaseLocal
//              0x119f330, batch +0x00 0x11cb5c0 -> motion 0x11cb9b0 (the action message), batch +0x18 0x11cb6b0.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_hit_react_state.h"
#include "msm2/transition_window.h"

namespace msm2::state {

// HeroStateReactRecover transition data (0x11cb0f0 on 0x119e0f0, 0x44 bytes).
#pragma pack(push, 1)
struct ReactRecoverRequest {
  uint32_t typeId;       // +0x00 global 0xb231c7c
  uint8_t size;          // +0x04 0x44
  uint8_t base05[0x1f];  // +0x05 TransitionData base: zero, except +0x1d..+0x20 and +0x23 not written
  uint32_t anim;         // +0x24 the recovery class
  Vec3 vel;              // +0x28 the velocity the recovery starts with (0: the clip's root motion)
  Vec3 facing;           // +0x34 (0: the actor's forward)
  uint8_t flags;         // +0x40 bit 0: the reaction's clip continues; the class starts near its end
  uint8_t pad41[3];
};
#pragma pack(pop)
static_assert(offsetof(ReactRecoverRequest, anim) == 0x24 && offsetof(ReactRecoverRequest, vel) == 0x28 &&
              offsetof(ReactRecoverRequest, flags) == 0x40 && sizeof(ReactRecoverRequest) == 0x44);
// 0x11cb0f0: the defaults (+0x24..+0x43 zero).
ReactRecoverRequest ReactRecoverRequestBase(uint32_t typeId);

struct ReactRecoverProc {
  uint8_t state[0x100];  // HeroState processor (+0x10 actor, +0xf0 HeroPointerCache)
  uint32_t anim;         // +0x100 request +0x24 (0 once the class was found playing)
  uint8_t continues;     // +0x104 request +0x40 bit 0
  uint8_t started;       // +0x105 the class was requested (or was playing)
  uint8_t pad106[2];
};
static_assert(offsetof(ReactRecoverProc, anim) == 0x100 && offsetof(ReactRecoverProc, started) == 0x105 &&
              sizeof(ReactRecoverProc) == 0x108);

struct ReactRecoverProcEnv {
  virtual void InitProcessor() = 0;                 // HeroState_InitProcessor 0x119deb0
  virtual void ProcFlags(uint32_t flags) = 0;       // HeroState_SetProcFlags 0x119e120
  virtual void StateOnEnter() = 0;                  // State_OnEnter 0x3673ab0
  virtual void SetGraphRate(float rate) = 0;        // 0x28ce590([cache+0x50], rate, 0)
  virtual bool GraphPlaying(uint32_t anim) = 0;     // 0x28cc1a0([cache+0x50], anim) != null
  virtual void MacroSet(uint32_t bits) = 0;         // [cache+0xa8] vf+0x50
  virtual void BaseOnExit() = 0;                    // StateProcessorBase vf13 0x3674a80
  virtual void MacroClear(uint32_t bits) = 0;       // [cache+0xa8] vf+0x58 when it exists
  virtual void CameraGroupLeave() = 0;              // 0x103c310([cache+0x110], 1, 0, -1.0) when it exists
  virtual uint32_t GraphRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, 0, -1.0, 0)
  virtual void ClipDirection(uint32_t handle) = 0;  // the clip (0x28b6720) found: 0x28daca0(clip, kDirection, 1)
  // 0x103bb90([cache+0x110], 0, *0x29ba730(this), anim, 0, 1, 0, 0) when the camera group exists.
  virtual void CameraGroupEnter(uint32_t anim) = 0;
  virtual void Clock(float dt) = 0;                 // 0x29ba030(this, 0xb231c00, 0, dt)
  virtual bool NearEnd(float window) = 0;           // 0x28cb900([cache+0x50], window, 0)
  virtual bool MoverF150() = 0;                     // [cache+0xf8] +0x150
  virtual void MoverStop() = 0;                     // 0x3514aa0([cache+0xf8])
  // HeroStateBase vf15 0x119dfd0
  virtual bool MessageDirty(uint32_t hash) = 0;
  virtual bool MessageField(uint32_t hash, void* dst, uint32_t size) = 0;
  virtual void MessageBase(uint8_t turn) = 0;       // 0x3674ba0(this, msg, turn)
};

void ReactRecoverProcReset(ReactRecoverProcEnv& env);                                               // vf10 0x11cae70
void ReactRecoverProcOnEnter(ReactRecoverProc& p, const ReactRecoverRequest& r, ReactRecoverProcEnv& env);  // vf11
void ReactRecoverProcOnExit(ReactRecoverProcEnv& env);                                              // vf13 0x11caf50
void ReactRecoverProcMessage(ReactRecoverProcEnv& env);                                             // vf15 0x119dfd0
void ReactRecoverProcStart(ReactRecoverProc& p, ReactRecoverProcEnv& env);                          // 0x11cb170
void ReactRecoverProcBatch(ReactRecoverProc& p, float dt, ReactRecoverProcEnv& env);                // 0x11caff0's body

struct ReactRecoverDriver {
  uint8_t local[0xf0];      // StateDriverLocal (+0x10 actor, +0x48 the processor's state, +0x110 TM, +0x128 cache)
  uint64_t updateTag;       // +0xf0
  uint64_t actionTag;       // +0xf8
  uint8_t local100[0x40];
  TransitionWindow window;  // +0x140 (vf10 0x1456b20(1e30); the batch resets it from the clip, 0x14563e0)
  Vec3 vel;                 // +0x170 request +0x28, its horizontal speed at most 8; cleared at +0x18c
  Vec3 facing;              // +0x17c request +0x34, else the actor's forward
  float start;              // +0x188 the graph time the velocity starts at (-1)
  float end;                // +0x18c actor value 0xfaac5e2, else the clip's length (1e30)
  uint32_t clip;            // +0x190 the clip the velocity belongs to (0)
  uint8_t started;          // +0x194 +0x188..+0x190 are set
  uint8_t pad195[3];
};
static_assert(offsetof(ReactRecoverDriver, window) == 0x140 && offsetof(ReactRecoverDriver, vel) == 0x170 &&
              offsetof(ReactRecoverDriver, start) == 0x188 && offsetof(ReactRecoverDriver, started) == 0x194 &&
              sizeof(ReactRecoverDriver) == 0x198);

struct ReactRecoverDriverEnv {
  virtual void InitDriver() = 0;                    // HeroStateLocal_InitDriver 0x119f2a0
  virtual void Combat744() = 0;                     // [cache+0xd8] +0x744 |= 0x44
  virtual void BaseOnEnter() = 0;                   // StateDriverBase vf11 0x3678b70
  virtual const Mat4& Transform() = 0;              // [actor], the identity 0xa019980 without
  virtual bool Fall() = 0;                          // TM +0xb0 0x1103dc0(&(0, 0, 0), 0, 0)
  virtual bool AnimTransition(const TransitionWindow& w, uint32_t allow) = 0;  // 0x11a0420(drv, &w, allow, null)
  virtual void Clock(int32_t kind, float dt) = 0;   // 0x29ba030(this, 0xb231d00, kind, dt)
  virtual const ReactRecoverProc& Proc() = 0;       // 0x3674340(drv +0x48)
  virtual void WindowReset() = 0;                   // 0x14563e0(actor, drv +0x140, 0)
  // motion
  virtual uint32_t CurrentClip() = 0;               // the graph's current clip (+0x70 handle's instance) id, 0 without
  virtual GraphRootMotion RootMotion() = 0;         // [cache+0x50] +0x4c0: +0x04 rotation, +0x14 move
  virtual float GraphTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  virtual float ActorValue(uint32_t hash) = 0;      // 0x3256ed0(actor, hash, 0)
  virtual float ClipLength() = 0;                   // 0x28cc330([cache+0x50], 0)
  virtual const uint8_t* Mover() = 0;               // [cache+0xf8]: +0x24c the ground normal is set, +0x1cc the normal
  virtual float TimeInState() = 0;                  // State_TimeInState 0x3673d70
  virtual bool HasTracker() = 0;                    // [cache+0x250]
  virtual void TrackFacing(Vec3* vel, Vec3* facing) = 0;  // 0xf31e30(actor, vel, facing, 0, 0, 0, 0, 0.7, 0)
  virtual void DropoffDirection(const Vec3& v) = 0;  // 0xf0cb50(actor, &v)
  virtual bool DropEdge() = 0;                      // 0xf0c660(actor, ..., .data 0x99e7e04, .data 0x99e7e00)
  // The action message (drv +0xf8): fields 0xcb86ef8f move, 0xb37847ee facing; StateDriver_SendMessageA.
  virtual void SendAction(const Vec3& move, const Vec3& facing) = 0;
  virtual float TimeSinceMessage() = 0;             // StateDriver_TimeSinceMessage 0x3678de0
  virtual void SendUpdate() = 0;                    // 0x3536d00 / 0x3678d40(0.05) / 0x3678e20
};

void ReactRecoverDriverReset(ReactRecoverDriver& d, ReactRecoverDriverEnv& env);                    // vf10 0x11cb300
void ReactRecoverDriverOnEnter(ReactRecoverDriver& d, const ReactRecoverRequest& r, ReactRecoverDriverEnv& env);  // vf11
bool ReactRecoverCheckTransitions(ReactRecoverDriver& d, ReactRecoverDriverEnv& env);               // vf12 0x11cb4f0
void ReactRecoverMotion(ReactRecoverDriver& d, float dt, ReactRecoverDriverEnv& env);               // 0x11cb9b0
void ReactRecoverDriverAction(ReactRecoverDriver& d, float dt, ReactRecoverDriverEnv& env);         // 0x11cb5c0's body
void ReactRecoverDriverUpdate(ReactRecoverDriverEnv& env, float dt);                                // 0x11cb6b0's body

}  // namespace msm2::state

// JumpDodgeLand's Idle-derived overrides: processor5456250 (180 B),
// driver5456378 (1d8 B).
#pragma once
#include "msm2/state_idle.h"
#include "msm2/state_jump_dodge.h"
#include "msm2/transition_window.h"

namespace msm2::state {

struct JumpDodgeLandProc {
  IdleProc idle;
  uint8_t type, pad171[3];
  uint32_t anim, target;
  uint8_t activeTarget, focusTarget, pad17e[2];
};
static_assert(sizeof(JumpDodgeLandProc) == 0x180 &&
              offsetof(JumpDodgeLandProc, target) == 0x178);

struct JumpDodgeLandDriver {
  IdleDriver idle;
  TransitionWindow window;
  Quat align;
  Vec3 dir;
  uint8_t f1cc, type, alignOn, hold;
  float landEnd;
  uint8_t pad1d4[4];
};
static_assert(sizeof(JumpDodgeLandDriver) == 0x1d8 &&
              offsetof(JumpDodgeLandDriver, align) == 0x1b0 &&
              offsetof(JumpDodgeLandDriver, landEnd) == 0x1d0);

struct JumpDodgeLandProcEnv {
  virtual void IdleOnEnter(
      const JumpDodgeLandRequest &) = 0; // 1360320: same base request bytes
  virtual void IdleOnExit() = 0;         // 1360860
  virtual uint32_t HandleValue(const uint8_t *handle) = 0; // 34d2e50
  virtual uint8_t *Traversal2d8() = 0;       // optional component; +240 cleared
  virtual uint32_t Anim(int32_t mode) = 0;   // processor vf25
  virtual void ActorAnim(uint32_t anim) = 0; // 3b5ec0
  virtual void SetMacro(uint32_t flag) = 0;
  virtual void ClearMacro(uint32_t flag) = 0;        // optional macro component
  virtual void MoverLimits(float, float, float) = 0; // 3514e50
  virtual uint32_t Layer0Class() = 0;           // 28d2480 + 28b6720, 0 without
  virtual uint32_t ComponentHandle() = 0;       // 29ba730
  virtual uint64_t Entity(uint32_t handle) = 0; // 28a8970
  virtual bool TargetStart(uint64_t entity, uint32_t self,
                           uint32_t anim) = 0;   // 103bb90, trailing args0
  virtual void TargetFocus(uint32_t handle) = 0; // 103a7f0
  virtual void DodgeContinue() = 0;              // 1089220, optional manager
  virtual uint8_t *
  TargetComponent(uint64_t entity) = 0; // optional WAMTarget b2173d0
  virtual void TargetMode(uint8_t *component,
                          uint32_t mode) = 0; // 29bd7b0(component+68), fc36d0
  virtual bool HasTargetControl() = 0;
  virtual void TargetUnfocus() = 0;                      // 103a800
  virtual void TargetEnd() = 0;                          // 103c310(0,0,-1)
  virtual const DodgeJumpEntry &Entry(uint8_t type) = 0; // 1086810
};
void JumpDodgeLandProcOnEnter(JumpDodgeLandProc &, const JumpDodgeLandRequest &,
                              JumpDodgeLandProcEnv &); // 12e11e0
void JumpDodgeLandProcOnExit(JumpDodgeLandProc &,
                             JumpDodgeLandProcEnv &); // 12e13a0
uint32_t JumpDodgeLandProcAnim(const JumpDodgeLandProc &,
                               JumpDodgeLandProcEnv &); // 12e14a0

struct JumpDodgeLandDriverEnv {
  virtual void IdleOnEnter(const JumpDodgeLandRequest &) = 0; // 1363450
  virtual void IdleOnExit() = 0;                              // 13635d0
  virtual const DodgeJumpEntry &Entry(uint8_t type) = 0;      // 1086810
  virtual uint64_t ResolveEntity(const uint8_t *handle) = 0;  // 34d2d20
  virtual void
  AimTarget(uint64_t entity) = 0; // f272a0(aim,entity,10000,-1,-1,8)
  virtual float GraphTime() = 0;  // 28cc750
  virtual bool BeamMove() = 0;    // TM6d0(1)
  virtual bool
  AnimTransition(const TransitionWindow &,
                 uint32_t mask) = 0; // 11a0420(driver,window,mask,null)
  virtual void EndCache208() = 0;    // fc5da0, optional component
  virtual void ReleaseAim() = 0;     // f26f10(0), f26f00(8), optional component
  virtual uint8_t *Mark138() = 0;    // optional component +1000c bit0 cleared
  virtual const Mat4 *ActorMatrix() = 0;       // identity a019980 without
  virtual RootMotion FrameRoot() = 0;          // graph+538
  virtual void RequestDirection(const Vec3 &) = 0; // f0cb30: DropoffHunter +438/+444
  virtual bool MotionBlocked() = 0;            // 1458ce0(actor,-1,-1)
  virtual int32_t
  MessageField(uint32_t hash) = 0; // 3093b20: byte index, -1 without
  virtual void MessageSet(int32_t index, const Vec3 &) = 0; // 3505730(...,12)
};
void JumpDodgeLandDriverOnEnter(JumpDodgeLandDriver &,
                                const JumpDodgeLandRequest &,
                                JumpDodgeLandDriverEnv &); // 12e1670
bool JumpDodgeLandDriverCheck(const JumpDodgeLandDriver &,
                              JumpDodgeLandDriverEnv &);  // 12e1750
void JumpDodgeLandDriverOnExit(JumpDodgeLandDriverEnv &); // 12e17f0
void JumpDodgeLandDriverMotion(const JumpDodgeLandDriver &,
                               JumpDodgeLandDriverEnv &); // vf19 12e1870

struct JumpDodgeLandFrameEnv {
  virtual void SetMinTime(float) = 0;              // 113a470(TM, minTime)
  virtual void FillWindow(TransitionWindow &) = 0; // 14563e0(actor,w,0)
  virtual float ActorValue(uint32_t hash) = 0;     // 3256ed0(actor,hash,0)
  virtual float LayerLength() = 0;                 // 28cc330(graph,0)
  virtual void IdlePhaseA(float dt) = 0;           // 1364850
  virtual void IdlePhaseB(float dt) = 0;           // 13649f0
};
// Constructor 12e1e30 invokes 1456350 on the window; other derived bytes are
// kept.
void JumpDodgeLandInitWindow(JumpDodgeLandDriver &);
void JumpDodgeLandLoadWindow(JumpDodgeLandDriver &,
                             JumpDodgeLandFrameEnv &); // 12e1e80
void JumpDodgeLandPhaseA(JumpDodgeLandDriver &, float dt, float minTime,
                         JumpDodgeLandFrameEnv &); // 12e1f00
// Per-instance bodies of the batch loops: component +25 gate, +18 clock scale.
void JumpDodgeLandBatchA(JumpDodgeLandDriver &, float dt, float minTime,
                         JumpDodgeLandFrameEnv &); // 12e1c90
void JumpDodgeLandBatchB(JumpDodgeLandDriver &, float dt,
                         JumpDodgeLandFrameEnv &); // 12e1dc0

} // namespace msm2::state

// MSM2 HeroStateLedgeVault: the vault up onto a ledge that ScaledAnimToLedge's CheckTransitions 0x121f7b0 requests
// when the hero lands below a low ledge. The processor (HeroStateLedgeVault 0xb2388e0, 0x128, vtable 0x5446188,
// parent HeroStateLedgePathBase) plays one of two clips facing into the ledge and bends the clip's vertical root
// motion so the hero ends at the vault height. The driver (HeroStateLedgeVaultLocal 0xb2389e0, 0x150, vtable
// 0x5446260, parent HeroStateLedgePathBaseLocal) leaves at the clip's exit event for ground jump, run or idle.
// RE notes: docs/re/swing-state-machine.md (LedgeVault).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_air_crest.h"
#include "msm2/state_beam.h"

namespace msm2::state {

#pragma pack(push, 1)
// Transition data, 0x48 (ctor 0x1219c50 over the LedgePath base 0x1218770; 0x12189b0 copies the ledge ref).
struct LedgeVaultData {
  LedgeRequestHead head;  // typeId global 0xb23895c, size 0x48
  Vec3 vault;             // +0x3c landing point; all zero: the ledge point's height
};
static_assert(sizeof(LedgeVaultData) == 0x48);
#pragma pack(pop)

struct LedgeVaultProc {
  uint8_t base[0x100];  // HeroStateBase
  LedgeRef* ledge;      // +0x100
  uint8_t pad108[0x10];
  float tEnd;           // +0x118 clip event 0xafea2dde, else tExit: the vertical bend ends here
  float tStart;         // +0x11c clip event 0x3425fd39: the vertical bend starts after it
  float tExit;          // +0x120 clip event 0x3bff28c9, else the clip length
  float targetY;        // +0x124
};
static_assert(sizeof(LedgeVaultProc) == 0x128 && offsetof(LedgeVaultProc, tEnd) == 0x118);

// The processor's callees; graph = [cache+0x50], cache = [proc+0xf0], actor = [proc+0x10].
struct LedgeVaultWorld {
  virtual void LedgePathOnEnter(const LedgeVaultData& d) = 0;  // 0x12182b0: proc +0x100 from the request
  virtual void Request(uint32_t anim) = 0;  // AnimGraph_Request(graph, &out, anim, 0, -1.0, 0)
  virtual float Event(uint32_t hash) = 0;   // 0x3256ed0(actor, hash, 0): negative without the event
  virtual float ClipLength() = 0;           // 0x28cc330(graph, 0)
  virtual void Message(uint32_t hash) = 0;  // 0x2a3eea0(0xbb51c20, hash, actor handle 0x29ba730, ...)
  virtual void LedgePathOnExit() = 0;       // 0x12183f0
  virtual void BaseUpdate(float dt) = 0;    // 0x29ba030(proc, 0xb2388e0, 0, dt)
  virtual Mat4 ActorMatrix() = 0;           // [actor], identity 0xa019980 when null
  virtual Vec3 RootStep() = 0;              // graph +0x54c: layer 0's root translation this frame
  virtual float LayerTime() = 0;            // 0x28cc750(graph, 0)
  virtual Vec3 RootDelta(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1): out +0x14
  virtual void MoverRelease() = 0;          // mover [cache+0xf8] +0x77c &= ~0xa0
  virtual void Move(const Vec3& step, const Vec3& facing) = 0;  // MoverStandard_Move(mover, &step, &facing, 0, 0)
};

// OnEnter vf11 0x1219650: clip 0x8c7f1aae when the ledge is more than 0.5 above the target height, else 0x49a6a98c.
void LedgeVaultOnEnter(LedgeVaultProc& p, const LedgeVaultData& d, LedgeVaultWorld& w);
// OnExit vf13 0x1219810.
void LedgeVaultOnExit(LedgeVaultWorld& w);
// One processor of batch 0x12198d0 (flags +0x25 bit 1 clear, bit 0 set; dt already scaled by +0x18): the root step
// turned to face -normal; between tStart and tEnd its height is bent toward targetY.
void LedgeVaultUpdate(const LedgeVaultProc& p, float dt, LedgeVaultWorld& w);

struct LedgeVaultDriver {
  uint8_t base[0x148];  // HeroStateLedgePathBaseLocal
  float exit;           // +0x148 1e30 until batch A reads the exit event
  uint8_t pad14c[4];
};
static_assert(sizeof(LedgeVaultDriver) == 0x150);

// The driver's callees; cache = [drv+0x128], TM = [drv+0x110].
struct LedgeVaultDriverWorld {
  virtual void BaseOnEnter() = 0;        // 0x1218fe0
  virtual void CameraEnter() = 0;        // camera [cache+0x108] +0xd0 |= 0xa0, +0x80 = 1, +0x84 = 2
  virtual void BaseUpdateA(float dt) = 0;  // 0x1219370
  virtual void BaseUpdateB(float dt) = 0;  // 0x12193c0
  virtual float ExitEvent() = 0;         // 0x3256ed0(actor, 0x3bff28c9, 0)
  virtual float LayerTime() = 0;         // 0x28cc750(graph, 0)
  virtual bool LayerDone() = 0;          // !(graph +0xa0 & 1) || (graph +0xa8 & 1)
  virtual bool GroundJump() = 0;         // TM +0x2a8 TransitionGroundJump 0x110f620(0, 0, 0, 0, 0.2)
  virtual bool Run() = 0;    // TM +0x70 0x1103340(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool HasAttitude() = 0;        // [cache+0x2a8] Hero::Attitude
  virtual void AttitudeTimer(float t) = 0;  // 0xf09eb0(attitude, t, 0): +0x7c = max(t, 0), level +0x50 again
  virtual bool Idle() = 0;   // TM +0x68 0x1103080(1, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual void BaseOnExit() = 0;         // 0x1219040
  virtual bool HasCamera() = 0;          // [cache+0x108]
  virtual void CameraExit() = 0;         // camera +0xd0 &= 0x5f
};

void LedgeVaultDriverOnEnter(LedgeVaultDriver& d, LedgeVaultDriverWorld& w);     // vf11 0x121a030
void LedgeVaultDriverUpdateA(LedgeVaultDriver& d, float dt, LedgeVaultDriverWorld& w);  // batch 0x121a270
void LedgeVaultDriverUpdateB(float dt, LedgeVaultDriverWorld& w);                // batch 0x121a360
bool LedgeVaultCheckTransitions(const LedgeVaultDriver& d, LedgeVaultDriverWorld& w);  // vf12 0x121a080
void LedgeVaultDriverOnExit(LedgeVaultDriverWorld& w);                          // vf13 0x121a200

}  // namespace msm2::state

// MSM2 HeroStateScaledAnimToLedge: the clip that carries the hero from a jump or wall run onto a ledge path point.
// The processor (HeroStateScaledAnimToLedge 0xb238de0, 0x2d8, vtable 0x5446570, parent HeroStateLedgePathBase)
// plays the request's clip and warps its root motion onto a target basis at the ledge point: the clip's bone
// 0xbc899af4 pose at the sample time is mapped onto the basis, so that bone lands on the ledge. The heading to the
// target goes to graph variable 0xb9381d66 at entry. The driver (HeroStateScaledAnimToLedgeLocal 0xb2390e0, 0x190)
// and the Jump variant (0xb238ee0) decide the exits.
// Requested by TransitionLedgeGrab 0x1110150 (HTM +0x2b0) and the point launch.
// RE notes: docs/re/swing-state-machine.md (ScaledAnimToLedge).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

#pragma pack(push, 1)
// Transition data, 0x6c (ctor 0x121c460 over the LedgePath base 0x1218770; the Jump variant is 0x70 with +0x6c = 0).
struct ScaledLedgeData {
  uint32_t typeId;       // +0x00 global 0xb238e5c
  uint8_t base04[0x1f];
  uint8_t handle[8];     // +0x23 ledge path entity handle (0x1218970)
  Vec3 offset;           // +0x2b ledge ref +0x28
  float t;               // +0x37 ledge path parameter
  uint8_t flag;          // +0x3b ledge ref +0x40
  Vec3 localDir;         // +0x3c target direction in the ledge basis (default -0, -0, -1)
  Vec3 localPos;         // +0x48 target point in the ledge basis
  uint32_t anim;         // +0x54 clip hash
  uint32_t hash2;        // +0x58
  float rate;            // +0x5c playback rate scale (1)
  uint8_t ledgeBasis;    // +0x60 0: target from localPos/localDir; else the ledge point facing away from the hero
  uint8_t f61, f62;
  uint8_t activate;      // +0x63 activate the ledge path entity at entry (0xf1be40)
  uint8_t scaleRate;     // +0x64 scale the playback rate by root distance / target distance
  uint8_t f65, f66;
  uint8_t f67;           // +0x67 1: skip the early phase
  uint8_t f68;
  uint8_t grab;          // +0x69 nonzero: run the grab sweeps (proc +0x144 = 0)
  uint8_t f6a;
  uint8_t pad6b;
};
static_assert(sizeof(ScaledLedgeData) == 0x6c && offsetof(ScaledLedgeData, t) == 0x37 &&
              offsetof(ScaledLedgeData, localDir) == 0x3c && offsetof(ScaledLedgeData, ledgeBasis) == 0x60);
#pragma pack(pop)

#pragma pack(push, 4)
// The ledge reference the LedgePath states own ([state+0x100]), set at entry by 0xfaa0a0 from the request.
struct LedgeRef {
  uint32_t f0;
  Vec3 point;            // +0x04
  Vec3 dir;              // +0x10
  uint8_t pad1c[0xc];
  Vec3 offset;           // +0x28 request +0x2b
  uint64_t path;         // +0x34 ledge path entity handle
  float t;               // +0x3c
  uint8_t flag;          // +0x40
};
static_assert(offsetof(LedgeRef, dir) == 0x10 && offsetof(LedgeRef, path) == 0x34 && offsetof(LedgeRef, flag) == 0x40);
#pragma pack(pop)

struct ScaledLedgeProc {
  uint8_t base[0x100];   // HeroStateBase
  LedgeRef* ledge;       // +0x100
  float hand;            // +0x108 hand probe blend (0x1218a00)
  float handL, handR;    // +0x10c / +0x110 hand probe results
  uint8_t pad114[4];
  uint32_t sweep[2];     // +0x118 grab sweep handles
  uint32_t anim;         // +0x120 clip hash
  uint32_t fx[2];        // +0x124
  uint32_t fxType;       // +0x12c reswing event +0x138
  uint64_t fxId;         // +0x130 reswing event +0x164
  Vec3 grab;             // +0x138 offset found by the grab sweeps
  uint8_t grabDone;      // +0x144
  uint8_t f145;          // +0x145 request +0x6a
  uint8_t pad146[2];
  Vec3 localPos;         // +0x148 request +0x48
  Vec3 localDir;         // +0x154 request +0x3c
  Mat4 bone;             // +0x160 clip bone 0xbc899af4 at the sample time
  Mat4 boneInv;          // +0x1a0 Inverse(bone)
  Vec3 boneOff;          // +0x1e0 height of the actor above the bone's start target (y only)
  uint8_t sampleStart;   // +0x1ec
  uint8_t pad1ed[3];
  Vec3 awayDir;          // +0x1f0 cached xz direction from the actor to the ledge point
  uint8_t warp[0x9e];    // +0x1fc clip warper (0x32d1340)
  uint8_t f29a;          // +0x29a
  uint8_t f29b;
  uint8_t ledgeTarget;   // +0x29c request +0x60 != 0
  uint8_t activate;      // +0x29d request +0x63 != 0
  uint8_t pathFlag9;     // +0x29e 0xf9b220(path component, 9)
  uint8_t localTarget;   // +0x29f request +0x60 == 0
  uint8_t f2a0;          // +0x2a0 request +0x65 != 0
  uint8_t f2a1;          // +0x2a1
  uint8_t pathAdjust;    // +0x2a2 path component vf+0x58: the component moves the target point (vf+0x60)
  uint8_t pad2a3;
  float tGrab;           // +0x2a4 clip event 0x3425fd39
  float tMid;            // +0x2a8 clip event 0x4ca735f3
  float tEnd;            // +0x2ac max(tSample, event 0xafea2dde, else tSample, else clip length)
  float tSample;         // +0x2b0 clip event 0x2bb08463 (-1 when <= 1e-4)
  float yAcc;            // +0x2b4
  float fxStart;         // +0x2b8 reswing event time (1e30 when negative)
  float fxStop;          // +0x2bc clip event 0x430d2232 (1e30 when negative)
  float rootLen;         // +0x2c0 length of the clip's root motion
  float clipLen;         // +0x2c4 clip +0x400
  float rateScale;       // +0x2c8 request +0x5c
  float rate;            // +0x2cc playback rate
  float hspeed;          // +0x2d0
  uint8_t scaleRate;     // +0x2d4 request +0x64 != 0
  uint8_t noEarly;       // +0x2d5 request +0x67 == 1
  uint8_t f2d6;
  uint8_t f2d7;          // +0x2d7 request +0x68 != 0
};
static_assert(sizeof(ScaledLedgeProc) == 0x2d8 && offsetof(ScaledLedgeProc, sweep) == 0x118 &&
              offsetof(ScaledLedgeProc, grab) == 0x138 && offsetof(ScaledLedgeProc, bone) == 0x160 &&
              offsetof(ScaledLedgeProc, awayDir) == 0x1f0 && offsetof(ScaledLedgeProc, f29a) == 0x29a &&
              offsetof(ScaledLedgeProc, tGrab) == 0x2a4 && offsetof(ScaledLedgeProc, scaleRate) == 0x2d4);

// The clip is the one 0x28ce180(graph, &h, anim, 0) returns for the processor's anim, looked up with
// 0x28b6720(0xba9da60, h); its config is read through EntityConfig_Begin(actor, clip, 0, 1e30).
struct ScaledLedgeWorld {
  virtual Mat4 ActorMatrix() = 0;   // [actor], identity 0xa019980 when null
  virtual Vec3 ActorPosition() = 0; // 0x29ba760
  // Resolve ledge +0x34 (0x34d2d20) and its component 0xb1f8b70; false without. Then component
  // vf+0x60(&point, &dir) moves the target point and direction.
  virtual bool PathAdjust(Vec3& point, Vec3& dir) = 0;
  // Same component: *flag9 = 0xf9b220(c, 9), *adjust = vf+0x58(); both false without.
  virtual void PathFlags(bool* flag9, bool* adjust) = 0;
  virtual void LedgePathOnEnter(const ScaledLedgeData& d) = 0;  // 0x12182b0
  virtual bool Clip(uint32_t anim) = 0;  // false when the lookup gives no clip
  virtual float ClipLength() = 0;        // clip +0x400
  // EntityConfig_FindReswing(0xc2b52c3b): false without; else its time (+8) and the StartWebLineEvent fields.
  virtual bool Reswing(float* time, uint32_t* fxType, uint64_t* fxId) = 0;
  virtual float Config(uint32_t hash) = 0;  // EntityConfig_Float
  // 0x28da300(clip, out, actor (null unless its +0x5f is 0), t, 0xbc899af4, 0x2af4760()).
  virtual Mat4 SampleBone(float t) = 0;
  virtual Vec3 RootMotion() = 0;         // 0x28cbd40(graph, h, &out): out +0x14
  virtual void ClipDone() = 0;           // 0x28cc150(graph, h)
  virtual void Activate() = 0;           // 0xf1be40([cache+0xa8], path entity)
  virtual void GraphReset() = 0;         // 0x28cb150(graph, 0)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0
  // AnimGraph_Request(graph, &h, anim, 0, -1, 0); 0x32d1340(proc +0x1fc, actor, clip of h, 0, 0);
  // 0x28ce590(graph, rate, 0).
  virtual void StartClip(uint32_t anim, float rate) = 0;
  virtual void Enter() = 0;              // HeroState_SetProcFlags(1), 0x119e8f0(1, 1, 1)
  // 0x29b9ef0 with callback 0x121d150, then event 0x2a3eea0(0xbb51c20, 0x632ba14b, [0x29ba730()], ...).
  virtual void Callbacks() = 0;
};

Mat4 ScaledLedgeTargetBasis(ScaledLedgeProc& p, ScaledLedgeWorld& w);  // 0x121cd20
Mat4 ScaledLedgeTargetWorld(ScaledLedgeProc& p, ScaledLedgeWorld& w);  // 0x121cc80
void ScaledLedgeClipSetup(ScaledLedgeProc& p, ScaledLedgeWorld& w);    // 0x121c520
void ScaledLedgeOnEnter(ScaledLedgeProc& p, const ScaledLedgeData& d, ScaledLedgeWorld& w);  // 0x121bc90

}  // namespace msm2::state

// HeroStateZipToPointLaunch processor OnEnter vf11 0x1399e70 with its parts: entity references vf26
// 0x139b260, plant transform vf44 0x139e040, target transform vf43 0x139d5d0, world refresh vf27 0x139b4d0,
// clip setup 0x139ed80 (vf29 0x139b950, 0x139e770), intro start 0x13a1060, facing setup vf30 0x139baf0.
// docs/re/pointlaunch.md section 6.
#pragma once

#include <cstdint>

#include "msm2/launch.h"
#include "msm2/launch_tm.h"
#include "msm2/ledge.h"

namespace msm2::launch {

struct Entity;  // engine entity (0x28a8970 result)

// Graph clip handle and its anim instance: h = 0x28ce180(g, clip, 0), instance 0x28b6720(h).
struct ClipInst {
  uint32_t Handle;
  bool Live;        // instance non-null
  uint32_t Id;      // instance +0
  float Duration;   // instance +0x400
};

// Payload of event 0xc2b52c3b (type 0x20defa0, defaults without a payload).
struct ZipEventPayload {
  uint8_t Mode;     // +0x138
  uint8_t Data[8];  // +0x164
};

// Engine state and calls of the processor OnEnter outside the processor and the hero graph, in call order.
struct EnterEngine {
  virtual void StateEnter() = 0;                          // State_OnEnter 0x3673ab0
  virtual uint32_t HandleId(const EntHandle& h) = 0;      // 0x34d2e50
  virtual uint32_t HeroComp1c() = 0;                      // hero component 0xb262970 +0x1c, 0 without
  virtual const Entity* Resolve(uint32_t handle) = 0;     // 0x28a8970, null without an entity
  virtual Mat4 EntityWorld(const Entity* ent) = 0;        // 0x3967b0
  // Actor_FindComponent 0x29bd860 (word +0x88 > 0) or 0x29bea20(+0x58, classInfo): non-null.
  virtual bool HasComponent(const Entity* ent, uint64_t classInfo) = 0;
  virtual const ledge::CurveXform* Curve(const Entity* ent) = 0;  // [ent] when its byte +0x5f is 4, else null
  virtual Vec3 CurvePoint(const ledge::CurveXform& x, float t) = 0;   // 0x394bc0
  virtual float CurveLength(const ledge::CurveXform& x) = 0;          // 0x310ec80(x+0x80)
  virtual Vec3 CurveTangent(const ledge::CurveXform& x, float t) = 0;  // 0x310f410(x+0x80)
  virtual Vec3 ActorPosition() = 0;                       // Driver_ActorPosition 0x29ba760(p)
  // Bone locator: component 0xc24ffc0 with 0x36a8730(comp, bone, 1) non-null.
  virtual bool BoneLocator(const Entity* ent, uint8_t bone) = 0;
  // CustomPointLaunch: component 0xb1f88f0 with 0xf98190(comp) non-null.
  virtual bool CustomLaunch(const Entity* ent) = 0;
  virtual void PlatformAttach(uint32_t handle) = 0;       // 0x119f190(p, &out, +0x300)
  virtual uint64_t Mover(const Entity* ent) = 0;          // 0x35357e0, 0 without
  virtual void SetObjFlags(uint32_t flags) = 0;           // [[p+0xf0]+0xa8] vf+0x50(flags)
  virtual void HeroSignal() = 0;                          // [[p+0xf0]+0x60] vf+0x50(0x27, 2, 0.0)
  virtual void MoverFlags() = 0;                          // 0x119e1c0(hero): mover +0x77c |= 0xa0
  virtual bool TakeMoverBit18() = 0;                      // [[p+0xf0]+0xf8] +0x154 bit 18, cleared when set
  virtual void TrackerFlag() = 0;                         // 0xf32d80(hero): tracker +0x76f |= 0x80, HeroMoverManager +0xf12 = 1 (0x10baf20)
  // Component 0xb1f88f0 actor 0xf981d0 (non-null): attached with 0x2bd6bc0(hero component 0xbe27550
  // +0x3bc, actor); *id = (word +8 & 0x7ff) << 20 | dword +0xc & 0xfffff.
  virtual bool CustomActor(const Entity* ent, uint32_t* id) = 0;
  virtual void Effect230() = 0;                           // [[p+0xf0]+0x230] 0xb633e0(x, 4) when non-null
  // Message 0xd95f02d8 to the hero (entity id, position 0x378800, distance, ledge component 0xb1f8b70
  // +0x87), then 0x80ed63d4 to the entity of ent +0x14.
  virtual void EnterMessages(const Entity* ent) = 0;
  // +0x500: hero component 0xc22b210 LiftFeet, 0x350d2f0, 0x350d030, 0x350d4b0 with its +0xd24 vector.
  virtual void LiftFeet() = 0;
  virtual void ClearTracker8() = 0;                       // +0x501: [[p+0xf0]+0x2a8] +0x88 &= ~8
  virtual void PathNotify(const Entity* ent) = 0;         // component 0xae9d900: 0xba4e20(comp, hero id)
  virtual void HeroCompA0() = 0;                          // hero component 0xb255cb0 vf+0xa0
  // Clips.
  virtual ClipInst Clip(uint32_t clip) = 0;
  virtual float ClipRange(const ClipInst& c, uint32_t tag) = 0;  // EntityConfig_Range 0x3257000(hero, inst, tag)
  // EntityConfig_FindWingsuit 0x3256dd0(hero, inst, tag): *time = event +8. False without the event.
  virtual bool ClipEvent(const ClipInst& c, uint32_t tag, float* time) = 0;
  virtual ZipEventPayload ZipPayload() = 0;               // payload of the last event 0xc2b52c3b
  virtual uint32_t PlantPayload() = 0;                    // payload +0x144 (type 0x23cb450) of the last 0x9716c2cb
  virtual Vec3 ClipRoot(const ClipInst& c) = 0;           // 0x28cbd40(g, handle, out): out +0x14..+0x1c
  virtual void GraphBool(uint32_t hash, bool v) = 0;      // 0x28ceaf0
};

// vf26: TargetWorld/TargetInv and PlantWorld/PlantInv from the entities (identity without); with the
// path component 0xae9d900 on the target, LocalPoint = path point at LedgeT * TargetInv rotation.
void EntityRefs(ZipToPointLaunch& p, EnterEngine& e);
// vf44: PlantedWorld = PlantedHero * PlantInv.
void PlantTransform(ZipToPointLaunch& p);
// vf43: Target and TargetLocal from LocalPoint, ForcedFacing, the ledge point and the target entity. The
// bone locator and CustomPointLaunch branches are not ported and abort.
void TargetTransform(ZipToPointLaunch& p, ProcEngine& pe, EnterEngine& e);
// vf27: WorldPoint, WorldFacing, Target, PlantedHero and ExitDir from the stored local values.
void WorldRefresh(ZipToPointLaunch& p);
// Batch B 0x139e220 for one processor, with +0x25 bit 0 set and bit 1 clear: AirSlingValidation(dt * TimeScale)
// with IntroMoved and !F511, WindowDetach and Planted = 0 when planted, vf26 EntityRefs, vf27 WorldRefresh, vf36.
void ProcBatchB(ZipToPointLaunch& p, float dt, ProcEngine& pe, EnterEngine& e);
// vf29: event and range clip of one instance.
void ClipEvents(ZipToPointLaunch& p, const ClipInst& c, EnterEngine& e);
// 0x13a1060: request PhaseIntro and set the intro yaw and surface angle graph variables.
void IntroStart(ZipToPointLaunch& p, anim::AnimGraph& g);
// 0x139ed80: phase clip times, ranges and events, the first phase and PlayRate.
void ClipSetup(ZipToPointLaunch& p, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e);
// vf30: ledge-facing setup (+0x510, +0x512, LedgeFacing, UseTargetForward) and the downward-target check.
void FacingSetup(ZipToPointLaunch& p, ProcEngine& pe, EnterEngine& e);
// vf11.
void ProcOnEnter(ZipToPointLaunch& p, const PointLaunchTD& td, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e);

}  // namespace msm2::launch

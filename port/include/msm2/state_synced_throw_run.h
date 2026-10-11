// HeroStateSyncedThrow, third part (msm2/state_synced_throw.h, state_synced_throw_move.h): the processor's event step 0x1276d30,
// the throw-direction step of batch B 0x12767b0 (with its loop), SetThrow 0x1276a60 (+ the facing request 0x1276f10) and the Local's
// per-instance step 0x1277da0. Every engine call is one virtual of SyncedThrowRunEnv; the SyncedAnimManager questions (0x36a1040
// WindowOpen) go to the ported port/syncanim functions through it.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_synced_throw.h"

namespace msm2::state {

// .data / .rdata floats the functions read from the install: 0x99e7ab4 (the blend ceiling, 0.4), 0x5311d7c (the facing blend, 0.707)
// and 10.0 (0x52f9bec: the point along the throw direction).
struct StRunGlobals {
  float blendMax, faceBlend, pointDistance;
  float releaseFraction;  // 0x52f7df0 (0.5): the share of the jump window after which the mover's bit 7 drops
};

struct SyncedThrowRunEnv {
  virtual ~SyncedThrowRunEnv() = default;
  // ---- processor
  virtual float TimeInPhase() = 0;                                   // State_TimeInPhase 0x3673d20(self, 0)
  virtual const uint8_t* Entity(uint32_t id) = 0;                    // 0x28a8970(&id): the entity record
  virtual uint32_t HeroId() = 0;                                     // 0x29ba730(self): the hero's id
  virtual void AddHit(uint32_t target, uint32_t kind, uint32_t hero) = 0;  // 0xbe0df0(target, kind, hero)
  virtual void Call145a610(const uint8_t* entity) = 0;               // 0x145a610(actor, 0xe, entity)
  virtual uint8_t* PostMessage(uint32_t key, uint32_t hero) = 0;     // 0x2a3eea0(.data 0xbb51c20, key, hero, 0, ...): the message
  virtual bool Vf6() = 0;                                            // self vf +0x30
  virtual uint64_t CombatComp() = 0;                                 // 0x10395b0([[cache]+0x110])
  virtual void Call995b20(uint64_t comp, uint32_t target) = 0;       // 0x995b20(comp, target, 1.0)
  virtual Vec3 ActorPosition() = 0;                                  // Driver_ActorPosition 0x29ba760(self)
  virtual Vec3 PlatformDir(const Vec3& from, const Vec3& dir) = 0;   // 0x3533ae0([[cache]+0x100], .., from, dir)
  virtual uint64_t Modifier() = 0;                                   // 0x29bd7b0(&self+0x108): the SyncedAnim modifier component
  virtual bool ModifierIsA(uint64_t comp, uint32_t cls) = 0;         // comp vf +0x48 then ClassInfo_IsA 0x29ba530(.., cls)
  virtual void SetTravelDir(uint64_t comp, const Vec3& dir) = 0;     // 0x369bbf0
  virtual void SetAlignPos(uint64_t comp, const Vec3& point) = 0;    // 0x369a930
  virtual void FaceEntity(const uint8_t* entity, float blend) = 0;   // 0x119eb30(self, entity, 0, 0, blend, 0)
  virtual void FaceDir(const uint8_t* dir, float blend) = 0;      // 0x119ed90(self, &self+0x114, 0, 0, blend, 0): dir is the 12 bytes at +0x114
  virtual uint64_t Manager() = 0;                                    // 0x29bd7b0(&self+0x100): the SyncedAnimManagerGame
  virtual void FaceManager(uint64_t manager) = 0;                    // 0xfb9900([[cache]+0x1f0], manager, 0, 0)
  virtual void ManagerOr2(uint64_t manager) = 0;                     // [manager+0xc8c] |= 2
  // ---- Local
  virtual float TimeInState() = 0;                                   // 0x3673d70(self)
  virtual void Blend(float v) = 0;                                   // 0x113a470([self+0x110], v): +0x9c = max(0.2, v)
  virtual void Call14563e0() = 0;                                    // 0x14563e0(actor, &self+0x148, 0)
  virtual float EventTime(uint32_t hash) = 0;                        // 0x3256ed0(actor, hash, 0)
  virtual void Call10def50() = 0;                                    // 0x10def50([[cache]+0x138])
  virtual const uint8_t* TargetOf() = 0;                             // 0x10481a0([[cache]+0x128], 4, 1): the target's entity record
  virtual Vec3 TargetDir() = 0;                                      // 0x1048170([[cache]+0x128], &out, 4)
  virtual Vec3 EntityPosition(const uint8_t* entity) = 0;            // 0x378800(entity)
  virtual Vec3 ActorFacing() = 0;                                    // [[actor]+0x20 ..] (the static default 0xa019980 without an object)
  virtual SyncedThrowProc* ThrowState() = 0;                         // the actor's component 0xb23e310 (the processor)
  virtual uint64_t Sam() = 0;                                        // the actor's component 0xb87e080 (SyncedAnimManagerGame)
  virtual bool WindowOpen(uint64_t sam, uint32_t hero) = 0;          // 0x36a1040 (port/syncanim WindowOpen)
  virtual void Call10478d0() = 0;                                    // 0x10478d0([[cache]+0x128])
  // ---- processor step 0x1277180
  virtual float GraphTime() = 0;                                     // 0x28cc750([[cache]+0x50], 0)
  virtual float ClipLength() = 0;                                    // 0x28cc330([[cache]+0x50], 0)
  virtual void MoverOr(uint32_t bits) = 0;                           // [[cache]+0xf8]+0x77c |= bits
  virtual void MoverAnd(uint32_t keep) = 0;                          // [[cache]+0xf8]+0x77c &= keep
  virtual void PoseAttach() = 0;                                     // [[cache]+0xa8] vf +0x50(0x20)
  virtual void PoseRelease() = 0;                                    // [[cache]+0xa8] vf +0x58(0x20)
  virtual bool IsPlaying(uint64_t sam, uint32_t id) = 0;             // 0x36a0d30 (port/syncanim IsPlaying)
  virtual uint32_t CreateModifier(uint32_t cls, const uint8_t* desc, uint32_t size) = 0;  // 0x28a42c0(actor, cls, desc) -> +0x1c
  virtual void SamClearBa8(uint64_t sam) = 0;                        // [sam+0xba8] = 0
  virtual void Motion(uint64_t sam, uint32_t id, Vec3* disp, Vec3* heading) = 0;  // 0x369f210(sam, id, disp, heading, 0) (port/syncanim Motion)
  virtual void Call0f0cb50(const Vec3& disp) = 0;                    // 0xf0cb50(actor, &disp)
  virtual bool Check1458ce0() = 0;                                   // 0x1458ce0(actor, -1.0, -1.0)
  virtual void MoverMove(const Vec3& disp, const Vec3& heading) = 0; // MoverStandard_Move 0x35145b0(mover, &disp, &heading, 1, 0)
  // ---- manager setup 0x1276ab0
  virtual void Call29ba570(uint64_t sam) = 0;                        // 0x29ba570(sam, 0)
  // SyncedAnimManagerGamePrius descriptor: ctor 0x1c6c910, vf10 0x1c6c9e0, fields +0x08 anim, +0x20 f13c, +0x28 f140, +0x2c 1,
  // AddGuest 0x369cf80(desc, target, anim, 0), then 0x28a42c0(actor, 0xb87e080, desc): the manager; its handle (+0x1c) in *handle.
  virtual uint64_t CreateManager(uint32_t anim, uint32_t f13c, uint32_t f140, uint32_t target, uint32_t* handle) = 0;
  virtual void DestroyDescriptor() = 0;                              // desc vf12 0x1c6c9d0 and 0x1c6c950 (after the config reads)
  virtual uint64_t AnimController() = 0;                             // the actor's component 0xba9e3a0
  virtual void GraphRequest(uint64_t comp, uint32_t anim) = 0;       // AnimGraph_Request 0x28c7080(comp, &h, anim, 0, -1.0, 0)
  virtual void StartManager(uint64_t manager, uint32_t hero) = 0;    // 0x369cc80 (port/syncanim Start)
  virtual uint64_t OwnerRecord(uint64_t comp) = 0;                   // Handle_Get 0x28d2480(comp + 0x70) then EntityRegistry_Lookup 0x28b6720
  virtual void ConfigBegin(uint64_t owner) = 0;                      // EntityConfig_Begin 0x3256630(&cfg, actor, owner, 0, 1e30)
  virtual float ConfigFloat(uint32_t hash) = 0;                      // EntityConfig_Float 0x3256e90(&cfg, hash)
  virtual float ClipLengthOf(uint64_t comp) = 0;                     // 0x28cc330(comp, 0)
};

void StStepEvent(SyncedThrowProc& p, SyncedThrowRunEnv& env);                           // 0x1276d30
void StThrowDirection(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env);  // one instance of batch B 0x12767b0
// Batch B's loop: instances whose byte +0x25 has bit 0 and not bit 1 and whose +0x110 is zero.
void StBatchB(SyncedThrowProc** list, int count, const StRunGlobals& g, SyncedThrowRunEnv& env);
void StSetThrow(SyncedThrowProc& p, const uint8_t* entity, const float dir[3], const StRunGlobals& g, SyncedThrowRunEnv& env);  // 0x1276a60
// The processor's per-frame step 0x1277180 (batch A calls it after StStepEvent).
void StStep(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env);
void StSetupManager(SyncedThrowProc& p, const StRunGlobals& g, SyncedThrowRunEnv& env);  // 0x1276ab0 (with 0x1276f10)
// Batch A 0x1276710: StStepEvent and StStep of the instances whose byte +0x25 has bit 0 and not bit 1.
void StBatchA(SyncedThrowProc** list, int count, const StRunGlobals& g, SyncedThrowRunEnv& env);
// The Local's batch 0x1277b90: StlStep with dt times the instance's +0x18.
void StlBatch(SyncedThrowLocal** list, int count, float dt, const StRunGlobals& g, SyncedThrowRunEnv& env);
void StlStep(SyncedThrowLocal& l, float dt, const StRunGlobals& g, SyncedThrowRunEnv& env);  // 0x1277da0

}  // namespace msm2::state

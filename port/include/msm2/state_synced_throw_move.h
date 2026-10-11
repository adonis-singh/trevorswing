// HeroStateSyncedThrowLocal's OnEnter 0x12776b0 and its four message handlers (0x1277c80, 0x1277c60, 0x1277cc0, 0x1277d00),
// the second part of the HeroStateSyncedThrow port (msm2/state_synced_throw.h). Every engine call is one virtual.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_synced_throw.h"

namespace msm2::state {

// The message handlers' ids: the u64 .data words 0xba46220, 0xba46230, 0xba46240 and 0xba45db8 (set at startup).
struct StlHandlerKeys {
  uint64_t key[4];
};
// The handlers registered by OnEnter, in order (RVAs of the lambdas).
inline constexpr uint32_t kStlHandlerRva[4] = {0x1277c80, 0x1277c60, 0x1277cc0, 0x1277d00};

struct SyncedThrowMoveEnv {
  virtual ~SyncedThrowMoveEnv() = default;
  virtual void EnterDriverBase(const uint8_t* data) = 0;      // StateDriverBase::vf11 0x3678b70
  virtual uint32_t HandleId(const uint8_t* handle) = 0;       // 0x34d2e50
  virtual Vec3 ActorFacing() = 0;                             // [[actor]+0x20 ..] (the static default 0xa019980 without an object)
  virtual uint64_t Entity(uint32_t id) = 0;                   // 0x28a8970(&id)
  virtual Vec3 ActorPosition() = 0;                           // Driver_ActorPosition 0x29ba760(self)
  virtual Vec3 EntityPosition(uint64_t entity) = 0;           // 0x378800(entity)
  virtual bool CameraBusy() = 0;                              // [[cache+0x138]+0xa194] bit 4
  virtual void CameraThrow(const Vec3& dir, uint32_t target, uint32_t mode) = 0;  // 0x10dacc0([[cache]+0x138], &dir, target, mode)
  virtual void Call104a980() = 0;                             // 0x104a980([[cache]+0x128], 4)
  virtual void LockEntity(uint64_t entity) = 0;               // 0xf272a0([[cache]+0x1a8], entity, 0x200000, -1.0, 4)
  virtual void CacheSetBit() = 0;                             // [[cache]+0x188]+0xd8 |= 1
  virtual void CacheSetByte() = 0;                            // [[cache]+0x160]+0x94 = 1
  virtual void RegisterHandler(uint32_t fnRva, uint64_t key) = 0;  // 0x29b9ef0(self, {fn, 0, ?, key, 0, 0x10101})
  // handlers
  virtual void DodgeStart() = 0;                              // HeroDodgeManager_Start([[cache]+0x168], 0x12, 0, 0, 1)
  virtual void DodgeContinue() = 0;                           // HeroDodgeManager_Continue([[cache]+0x168])
  virtual void CacheVf50() = 0;                               // [[cache]+0x60] vf +0x50(1, 3, 0.0)
  virtual void CacheVf58() = 0;                               // [[cache]+0x60] vf +0x58(1, 3)
};

void StlOnEnter(SyncedThrowLocal& l, const uint8_t* data, const StlHandlerKeys& keys, SyncedThrowMoveEnv& env);  // vf11 0x12776b0
void StlHandlerDodgeStart(SyncedThrowLocal& l, SyncedThrowMoveEnv& env);     // 0x1277c80
void StlHandlerDodgeContinue(SyncedThrowLocal& l, SyncedThrowMoveEnv& env);  // 0x1277c60
void StlHandlerCameraOn(SyncedThrowLocal& l, SyncedThrowMoveEnv& env);       // 0x1277cc0
void StlHandlerCameraOff(SyncedThrowLocal& l, SyncedThrowMoveEnv& env);      // 0x1277d00

}  // namespace msm2::state

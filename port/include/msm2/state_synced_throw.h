// HeroStateSyncedThrow (ClassInfo 0xb23e310, 0x148 bytes, vtable 0x544d648) and HeroStateSyncedThrowLocal (0xb23e410,
// 0x188 bytes, vtable 0x544d708): the web yank into a synced throw (docs/re/web-yank.md). The processor registers the
// target, starts the hero's synced animation manager for the move and holds the throw direction; the Local steers the
// hero. Ported here: the processor's vf10 0x1276370, OnEnter 0x12763c0 and OnExit 0x12765a0 and the Local's vf10 0x1277670,
// CheckTransitions 0x1277a40 and OnExit 0x1277a70. Every engine call is one virtual of SyncedThrowEnv (RVA in its comment).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

// Processor fields (offsets as the exe has them).
inline constexpr size_t kStActor = 0x10, kStCache = 0xf0, kStManager = 0x100, kStWebLines = 0x104, kStModifier = 0x108,
                        kStTarget = 0x10c, kStThrowDir = 0x114, kStStarted = 0x120, kStAttached = 0x122,
                        kStAnim = 0x124, kStKind = 0x128, kStEventTime = 0x12c, kStJumpStart = 0x130,
                        kStJumpStop = 0x134, kStJumpEnd = 0x138, kStMode = 0x13c, kStF140 = 0x140, kStF144 = 0x144;
struct SyncedThrowProc {
  uint8_t b[0x148];
};
// HeroStateSyncedThrow's transition data (0x50 bytes, 0x12769a0): +0x24 the target handle, +0x2c the throw direction
// (zero: the actor's facing), +0x38 the hero's anim class, +0x3c the yank kind, +0x40 / +0x44 / +0x48 the move's modes.
inline constexpr size_t kStdHandle = 0x24, kStdDir = 0x2c, kStdAnim = 0x38, kStdKind = 0x3c, kStdMode = 0x40,
                        kStdF44 = 0x44, kStdF48 = 0x48;

// Local fields.
inline constexpr size_t kStlCache = 0x128, kStlTarget = 0x140, kStlKind = 0x144, kStlTransitions = 0x148,
                        kStlCamera = 0x179;
struct SyncedThrowLocal {
  uint8_t b[0x188];
};

struct SyncedThrowEnv {
  virtual ~SyncedThrowEnv() = default;
  // ---- processor
  virtual void InitProcessorBase() = 0;                          // HeroState_InitProcessor 0x119deb0
  virtual void EnterBase(const uint8_t* data) = 0;               // State_OnEnter 0x3673ab0
  virtual uint32_t HandleId(const uint8_t* handle) = 0;          // 0x34d2e50(handle): the handle's 32-bit id
  virtual Vec3 ActorFacing() = 0;                                // [[actor]+0x20 ..] (the static default 0xa019980 without an object)
  virtual uint64_t Entity(uint32_t id) = 0;                      // 0x28a8970(&id)
  virtual void RegisterTarget(uint64_t entity) = 0;              // 0x351f9a0(actor, entity)
  virtual uint32_t AddWebLineManager(uint32_t id) = 0;           // 0x1032080 list of {id}, 0x28a42c0(actor, 0xb21e980, list) -> +0x1c
  virtual void TrackingSenseOn() = 0;                            // the actor's 0xb21c650: 0x1013280
  virtual void SturdyOn() = 0;                                   // the actor's 0xb6b7610: 0x1595e50
  virtual void SetupManager() = 0;                               // 0x1276ab0 (not ported)
  virtual bool Vf6() = 0;                                        // self vf +0x30
  virtual void CombatCamera(bool on) = 0;                        // 0x103a110 / 0x103c0f0([[cache]+0x110])
  virtual void AbilityLock() = 0;                                // 0x10baf60([[cache]+0xf0], 1)
  virtual void SetAnim(uint32_t anim) = 0;                       // 0x3b5ec0(actor, anim)
  virtual void ExitBase(uint64_t next) = 0;                      // StateProcessorBase::vf13 0x3674a80
  virtual void UnregisterTarget(uint64_t entity) = 0;            // 0x3520050(actor, entity)
  virtual bool HasWebLines() = 0;                                // [[cache]+0x2e8] != 0
  virtual void WebLineEnd(uint32_t kind, uint32_t flag) = 0;     // 0xab2650([[cache]+0x2e8], kind, flag)
  virtual void ReleaseHandle(size_t offset) = 0;                 // 0x29bd730(&self+offset)
  virtual bool HasMover() = 0;                                   // [[cache]+0xf8] != 0
  virtual void MoverClearBits(uint32_t keep) = 0;                // [mover+0x77c] &= keep
  virtual bool HasPose() = 0;                                    // [[cache]+0xa8] != 0
  virtual void PoseCall(uint32_t arg) = 0;                       // that object's vf +0x58(arg)
  virtual void SturdyOff() = 0;                                  // the actor's 0xb6b7610: 0x1595d30
  // ---- Local
  virtual void InitDriverBase() = 0;                             // HeroStateLocal_InitDriver 0x119f2a0
  virtual bool Transitions() = 0;                                // 0x11a0420(self, &self+0x148, -1, 0) != 0
  virtual void ExitLocalBase() = 0;                              // HeroStateBaseLocal_OnExit 0x119f330
  virtual bool Has(uint32_t cacheOffset) = 0;                    // [[local+0x128]+offset] != 0 (0x138, 0x128, 0x1a8, 0x60, 0x168, 0x188, 0x160)
  virtual void CacheCall(uint32_t cacheOffset) = 0;              // 0x10dab70 (0x138), 0x10478d0 (0x128), 0x1089220 (0x168)
  virtual void CacheCall0(uint32_t cacheOffset) = 0;             // 0xf26f10(obj, 0) on 0x1a8
  virtual void CacheVf58() = 0;                                  // [[cache]+0x60] vf +0x58(1, 3)
  virtual void CacheClearBit() = 0;                              // [[cache]+0x188]+0xd8 &= 0xfe
  virtual void CacheClearByte() = 0;                             // [[cache]+0x160]+0x94 = 0
};

void StInit(SyncedThrowProc& p, SyncedThrowEnv& env);                                  // vf10 0x1276370
void StOnEnter(SyncedThrowProc& p, const uint8_t* data, SyncedThrowEnv& env);          // vf11 0x12763c0
void StOnExit(SyncedThrowProc& p, uint64_t next, SyncedThrowEnv& env);                 // vf13 0x12765a0
void StlInit(SyncedThrowLocal& l, SyncedThrowEnv& env);                                // vf10 0x1277670
bool StlCheckTransitions(SyncedThrowLocal& l, SyncedThrowEnv& env);                    // vf12 0x1277a40
void StlOnExit(SyncedThrowLocal& l, SyncedThrowEnv& env);                              // vf13 0x1277a70

}  // namespace msm2::state

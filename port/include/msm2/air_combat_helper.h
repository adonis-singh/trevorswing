// The hero's air combat helper ([cache+0x228], 0x90 bytes; 0x1052b40 .. 0x1053dd0): the object that decides which curves the AirCombatMotion component
// (msm2/air_combat_motion.h) gets for a hit, from the entries of configs\hero\hero_air_combat.config (HeroAirCombatConfig). Read from the disassembly and
// checked against the take dev/aircombat-1 (docs/log/claude-combatfix.md "Round eight"). The helper is kept as its 0x90-byte image:
//   +0x10 the hero's actor, +0x1c the helper's handle (params +0), +0x48 the owner (its +0x80 finds the config, 0x107d240)
//   +0x50 the component's handle, +0x58 a handle whose object lists override entries (0xfe1060), +0x5c the hit record's handle, +0x60 (-1 at a hit)
//   +0x64 the target's handle, +0x68 the hit count, +0x6c the move count, +0x70 / +0x74 the picked entry / count entry's index (-1: none)
//   +0x78 (the builder runs only above 0), +0x7c a counter of moves with no target, +0x80 f32 (the config's +0x34, set by the processor's enter)
//   +0x84 flags: bit 0 a hit is held, bit 2 the target is flagged (0x1053210)
// Engine callees (handles, components, the hit record, the character component, the config) are the Env's.
#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "msm2/air_combat_motion.h"

namespace msm2 {

constexpr uint32_t kAirCombatMoveWAM = 0x5cee4230;       // AirCombatMoveWAM (a WAM selector: the record decides, 0xfbd800)
constexpr uint32_t kAirCombatMoveNamed = 0xe04e6c2f;     // AirCombatMoveNamed (MoveName at +8)
constexpr uint32_t kAirCombatCushionBase = 0x6b5f93c6;   // AirCombatGroundCushionBase: the entry takes the config's default cushion
constexpr uint32_t kAirCombatMotionBase = 0xa717598b;    // AirCombatMotionBase: no curve

struct AirCombatMoveNode {
  uint32_t type;      // vf1: kAirCombatMoveWAM, kAirCombatMoveNamed
  uint32_t key = 0;   // the Named kind's MoveName (+8)
  uintptr_t wam = 0;  // the WAM kind's selector: the Env's (0xfbd800 reads it)
};
// AirCombatMoveMotionEntry (0x90 bytes in the exe): the field defaults are its vf10 0x1ee38f0 (the install's values override them).
struct AirCombatMoveEntry {
  bool enabled = true;                      // +0x18
  bool applyMoveCount = true;               // +0x19 ApplyMoveCountMotion: the flag bit 2 (curve C) survives only when set
  int32_t count1c = -1;                     // +0x1c the exe's pick: negative or at least the hit count (the install's name for it: MinMoveCount)
  int32_t count20 = -1;                     // +0x20 negative or at most the hit count (MaxMoveCount)
  bool ignoreVsFlyers = false;              // +0x24
  int32_t moveCount = 1;                    // +0x28 what the processor's enter adds to the hit count
  float maxFallSpeed = -1000.0f;            // +0x2c
  bool fallOverride = true;                 // +0x38 the end phase (AirCombatStandardFallStateOverride.ApplyDuringStandardFallState)
  float fallHold = 0.0f, fallBlend = 0.5f;  // +0x3c MaxDuration, +0x40 BlendOutDuration
  std::optional<AirCombatMoveNode> move;    // +0x48
  std::optional<AirCombatCurveNode> moveMotion;    // +0x58 curve A
  std::optional<AirCombatCurveNode> impactMotion;  // +0x68 curve B
  uint32_t cushionType = kAirCombatCushionBase;    // +0x80's type hash (0: none)
  std::optional<AirCombatRampNode> cushion;        // +0x78
};
// AirCombatMoveCountEntry (0x38 bytes): the second entry, the first whose MaxHitCount reaches the hit count (or the last).
struct AirCombatCountEntry {
  int32_t maxHitCount = 0;                      // +0x18
  std::optional<AirCombatCurveNode> moveMotion;  // +0x20 curve C
};
// HeroAirCombatConfig (vf10 0x1ee3a50).
struct AirCombatConfig {
  bool resetMoveCountForFlyers = false;  // +0x30
  float noMeleeResetTime = 2.0f;         // +0x34
  std::vector<AirCombatMoveEntry> moves;       // +0x38 MoveMotionData
  std::vector<AirCombatCountEntry> counts;     // +0x48 MoveCountData
  std::optional<AirCombatRampNode> defaultCushion;  // +0x58 DefaultGroundCuhsionData
};
// The hit record 0xfbe2c0(handle) finds, and what the helper reads of it.
struct AirCombatRecord {
  uint32_t target;    // +0x60, read when count is above 0
  int32_t count;      // +0x68
  uint32_t flags;     // +0xd0 (bit 0: the hit's own lift)
  uint8_t noEnter;    // [+0x90]+0x1f2
  uint8_t noTarget;   // [+0x90]+0x451
};

struct AirCombatHelperEnv {
  virtual ~AirCombatHelperEnv() = default;
  virtual const AirCombatConfig* Config() = 0;                                       // 0x107d240 on the owner's +0x80
  virtual const std::vector<AirCombatMoveEntry>* Overrides(uint32_t handle) = 0;     // 0x29bd7b0(handle) and 0xfe1060: the object's entry list (null: none)
  virtual const AirCombatRecord* Record(uint32_t handle) = 0;                        // 0xfbe2c0
  virtual bool WamMatches(const AirCombatRecord& record, const AirCombatMoveEntry& entry) = 0;  // 0xfbd800(record, the entry's selector)
  virtual float HeroFallSpeed() = 0;                                                 // 0xf2fd50(the hero): the tracker's +0x154, 50 without
  virtual void RemoveComponent(uint32_t handle) = 0;                                 // 0x29bd7b0(handle); found: 0x29ba570(it, 0)
  virtual uint32_t AddComponent(const uint8_t* params) = 0;                          // 0x28a42c0(the hero's actor, 0xb215ce0, params): its handle
  virtual bool TargetHasCharacter(uint32_t target) = 0;                              // 0x28a8970(target) and 0xad6ec60 found on it
  virtual void CopyToTarget(uint32_t target) = 0;                                    // 0x28a8970(target), 0xfaa600(the hero, it, 1)
  virtual bool TargetFlags(uint32_t target, uint32_t* f108, uint32_t* f10c) = 0;     // 0x28a8970, component 0xb2173d0's +0x108 / +0x10c (false: none)
  virtual bool ComponentStep(uint32_t handle, float* step) = 0;                      // 0x29bd7b0, 0xfaa950: the component's +0xd8 (false: none)
  virtual void EndComponent(uint32_t handle) = 0;                                    // 0x29bd7b0, found: 0xfaac80
  virtual void ReleaseCurveB(uint32_t handle) = 0;                                   // 0x29bd7b0, found: 0xfaaca0
  virtual void ReleaseTargetCurveB(uint32_t target) = 0;                             // 0x28a8970, component 0xb215ce0 found: 0xfaaca0
  virtual float MoverField6dc() = 0;                                                 // [[owner+0xf8]+0x6dc]
};

// The picks decide which entry a record takes: 0x1052a90 (the WAM kind through the record, others do not match).
struct AirCombatMatcher {
  virtual ~AirCombatMatcher() = default;
  virtual bool Matches(const AirCombatMoveEntry& entry) = 0;
};
struct AirCombatRecordMatcher final : AirCombatMatcher {
  AirCombatRecordMatcher(const AirCombatRecord& r, AirCombatHelperEnv& e) : record(r), env(e) {}
  bool Matches(const AirCombatMoveEntry& entry) override;
  const AirCombatRecord& record;
  AirCombatHelperEnv& env;
};

// 0x1052b40 (params): the 0x90 bytes (padding zero: the exe leaves its stack's) from the entries; helper = the image.
void AirCombatBuildParams(const uint8_t* helper, const AirCombatMoveEntry* entry, const AirCombatCountEntry* entry2, uint32_t owner, uint32_t flags,
                          uint8_t* params, AirCombatHelperEnv& env);
// 0x1052b40 (the builder): only above helper +0x78 > 0; the old component removed, the new one added (its handle to +0x50), copied to a target that has the
// character component.
void AirCombatSet(uint8_t* helper, const AirCombatMoveEntry* entry, const AirCombatCountEntry* entry2, uint32_t target, uint32_t owner, uint32_t flags,
                  AirCombatHelperEnv& env);
// 0x1052f30: the first enabled entry (the override list first) whose counts bracket the hit count (+0x68), whose flag bit 2 / IgnoreVsFlyers agree and that the
// matcher takes. Its index goes to the 4 bytes at indexSlot (-1: none; not written without a config), which may be null.
const AirCombatMoveEntry* AirCombatPick(const uint8_t* helper, uint8_t* indexSlot, AirCombatMatcher& matcher, AirCombatHelperEnv& env);
// The count entry walk of 0x10533b0 / 0x1053560: the first whose MaxHitCount reaches the hit count, or the last; -1: none.
int32_t AirCombatCountIndex(const AirCombatConfig& config, int32_t hitCount);
// 0x1053210: the target's flag (bit 29 of its character component's +0x108 or +0x10c).
bool AirCombatTargetFlag(uint32_t target, AirCombatHelperEnv& env);
// 0x10533b0(helper, record, target, owner, byteArg): a hit.
void AirCombatHit(uint8_t* helper, uint32_t record, uint32_t target, uint32_t owner, uint8_t byteArg, AirCombatHelperEnv& env);
// 0x1053560(helper, owner, byteArg): the processor's enter (curves A and C; flags 6 or 0x16 with a byte, scaled <<4).
void AirCombatEnterA(uint8_t* helper, uint32_t owner, uint8_t byteArg, AirCombatHelperEnv& env);
// 0x10536a0(helper, record): the processor's enter (the hit held, the target, the move count).
void AirCombatEnterB(uint8_t* helper, uint32_t record, AirCombatHelperEnv& env);
// 0x1053dd0(helper, n): the hit and move counts grow by n (the hit count zeroed for a flagged target of a config that resets for flyers).
void AirCombatAddMoves(uint8_t* helper, int32_t n, AirCombatHelperEnv& env);
// 0x10537b0: the exit.
void AirCombatExit(uint8_t* helper, AirCombatHelperEnv& env);
// 0x1053150: the hero's component's height step (0 without).
float AirCombatStep(const uint8_t* helper, AirCombatHelperEnv& env);
// 0x1053990: curve B's hold off on the hero's component and the target's.
void AirCombatReleaseB(const uint8_t* helper, AirCombatHelperEnv& env);

}  // namespace msm2

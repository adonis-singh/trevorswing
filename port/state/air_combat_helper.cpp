// The hero's air combat helper (msm2/air_combat_helper.h): 0x1052b40, 0x1052f30, 0x1053210, 0x10533b0, 0x1053560, 0x10536a0, 0x10537b0, 0x1053150,
// 0x1053990, 0x1053dd0. Read from the disassembly.
#include "msm2/air_combat_helper.h"

#include <cstring>

#include "msm2/math.h"

namespace msm2 {
namespace {
const float kNone = FloatFromBits(0x7149f2ca);  // 1e30: no limit
uint32_t Get32(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
void Put32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }
void PutF(uint8_t* p, float v) { std::memcpy(p, &v, 4); }
const AirCombatCurveNode* Ptr(const std::optional<AirCombatCurveNode>& n) { return n ? &*n : nullptr; }
const AirCombatRampNode* Ptr(const std::optional<AirCombatRampNode>& n) { return n ? &*n : nullptr; }

// The loop of 0x1052f30 over one list: 0x1052fbb .. 0x1053014. The entry must be enabled, the hit count must be within its two counts and a
// flagged target (helper +0x84 bit 2) must not be one it ignores; then the matcher decides.
const AirCombatMoveEntry* PickFrom(const std::vector<AirCombatMoveEntry>& list, int32_t hits, bool flagged, uint8_t* indexSlot, AirCombatMatcher& matcher) {
  for (size_t i = 0; i < list.size(); ++i) {
    const AirCombatMoveEntry& e = list[i];
    if (!e.enabled) continue;
    if (!(e.count1c < 0 || e.count1c >= hits)) continue;
    if (!(e.count20 < 0 || e.count20 <= hits)) continue;
    if (flagged && e.ignoreVsFlyers) continue;
    if (!matcher.Matches(e)) continue;
    if (indexSlot) Put32(indexSlot, uint32_t(i));
    return &e;
  }
  return nullptr;
}
// The tail the hit and the enter share (0x1053477 .. 0x10534e4): the count entry for the hit count, its index to +0x74 (only with a config).
const AirCombatCountEntry* PickCount(uint8_t* helper, AirCombatHelperEnv& env) {
  const AirCombatConfig* config = env.Config();
  if (!config) return nullptr;
  const int32_t index = AirCombatCountIndex(*config, int32_t(Get32(helper + 0x68)));
  Put32(helper + 0x74, uint32_t(index));
  return index < 0 ? nullptr : &config->counts[size_t(index)];
}
}  // namespace

bool AirCombatRecordMatcher::Matches(const AirCombatMoveEntry& entry) {  // 0x1052a90
  return entry.move && entry.move->type == kAirCombatMoveWAM && env.WamMatches(record, entry);
}

void AirCombatBuildParams(const uint8_t* helper, const AirCombatMoveEntry* entry, const AirCombatCountEntry* entry2, uint32_t owner, uint32_t flags,
                          uint8_t* params, AirCombatHelperEnv& env) {
  std::memset(params, 0, 0x90);
  Put32(params, Get32(helper + 0x1c));
  Put32(params + 4, owner);
  PutF(params + 0x78, -1.0f);
  PutF(params + 0x80, -kNone);  // 0x52fb464: -1e30
  uint8_t* const curveA = params + 8;
  uint8_t* const curveB = params + 0x2c;
  uint8_t* const curveC = params + 0x50;
  const AirCombatRampNode* ramp = nullptr;
  if (entry) {
    // the entry's ApplyMoveCountMotion off drops the flag bit 2 (curve C)
    if (!entry->applyMoveCount) flags &= ~4u;
    if (flags & 1) {
      AirCombatCurveFromNode(curveB, Ptr(entry->impactMotion));
      if (flags & 8) params[0x4d] = 1;
    }
    if (flags & 2) AirCombatCurveFromNode(curveA, Ptr(entry->moveMotion));
    PutF(params + 0x80, fmax_sse(-env.HeroFallSpeed(), entry->maxFallSpeed));
    if (!(flags & 0x10) && entry->fallOverride) {
      PutF(params + 0x88, entry->fallHold);
      PutF(params + 0x8c, entry->fallBlend);
      params[0x84] = 1;
    }
    // 0x1052cac: the cushion of the entry unless its type is the base's: then the config's default
    if (entry->cushionType != kAirCombatCushionBase) ramp = Ptr(entry->cushion);
  }
  if (!entry || entry->cushionType == kAirCombatCushionBase) {
    const AirCombatConfig* config = env.Config();
    ramp = config ? Ptr(config->defaultCushion) : nullptr;
  }
  AirCombatRampFromNode(params + 0x74, ramp);
  if (entry2 && (flags & 4)) AirCombatCurveFromNode(curveC, Ptr(entry2->moveMotion));
}

void AirCombatSet(uint8_t* helper, const AirCombatMoveEntry* entry, const AirCombatCountEntry* entry2, uint32_t target, uint32_t owner, uint32_t flags,
                  AirCombatHelperEnv& env) {
  if (int32_t(Get32(helper + 0x78)) <= 0) return;
  uint8_t params[0x90];
  AirCombatBuildParams(helper, entry, entry2, owner, flags, params, env);
  env.RemoveComponent(Get32(helper + 0x50));
  Put32(helper + 0x50, env.AddComponent(params));
  if (env.TargetHasCharacter(target)) env.CopyToTarget(target);
}

const AirCombatMoveEntry* AirCombatPick(const uint8_t* helper, uint8_t* indexSlot, AirCombatMatcher& matcher, AirCombatHelperEnv& env) {
  const AirCombatConfig* config = env.Config();
  if (!config) return nullptr;
  const int32_t hits = int32_t(Get32(helper + 0x68));
  const bool flagged = helper[0x84] & 4;
  if (const auto* overrides = env.Overrides(Get32(helper + 0x58)))
    if (const AirCombatMoveEntry* e = PickFrom(*overrides, hits, flagged, indexSlot, matcher)) return e;
  if (indexSlot) Put32(indexSlot, 0xffffffffu);
  if (const AirCombatMoveEntry* e = PickFrom(config->moves, hits, flagged, indexSlot, matcher)) return e;
  if (indexSlot) Put32(indexSlot, 0xffffffffu);
  return nullptr;
}

int32_t AirCombatCountIndex(const AirCombatConfig& config, int32_t hitCount) {
  const size_t n = config.counts.size();
  for (size_t i = 0; i < n; ++i)
    if (hitCount <= config.counts[i].maxHitCount || i + 1 == n) return int32_t(i);
  return -1;
}

bool AirCombatTargetFlag(uint32_t target, AirCombatHelperEnv& env) {
  uint32_t f108, f10c;
  if (!env.TargetFlags(target, &f108, &f10c)) return false;
  return ((f10c >> 29) | (f108 >> 29)) & 1;
}

void AirCombatHit(uint8_t* helper, uint32_t record, uint32_t target, uint32_t owner, uint8_t byteArg, AirCombatHelperEnv& env) {
  const AirCombatRecord* rec = env.Record(record);
  if (!rec) return;
  if (!(helper[0x84] & 1)) {
    helper[0x84] |= 1;
    Put32(helper + 0x5c, record);
    Put32(helper + 0x60, 0xffffffffu);
  }
  Put32(helper + 0x64, target);
  helper[0x84] = uint8_t((helper[0x84] & 0xfb) | (AirCombatTargetFlag(target, env) << 2));
  AirCombatRecordMatcher matcher(*rec, env);
  const AirCombatMoveEntry* entry = AirCombatPick(helper, helper + 0x70, matcher, env);
  const AirCombatCountEntry* entry2 = PickCount(helper, env);
  const uint32_t flags = !byteArg && (rec->flags & 1) ? 3 : 7;
  AirCombatSet(helper, entry, entry2, target, owner, flags, env);
}

void AirCombatEnterA(uint8_t* helper, uint32_t owner, uint8_t byteArg, AirCombatHelperEnv& env) {
  if (!(helper[0x84] & 1)) return;
  const AirCombatRecord* rec = env.Record(Get32(helper + 0x5c));
  if (!rec || rec->noEnter) return;
  AirCombatRecordMatcher matcher(*rec, env);
  const AirCombatMoveEntry* entry = AirCombatPick(helper, helper + 0x70, matcher, env);
  const AirCombatCountEntry* entry2 = PickCount(helper, env);
  AirCombatSet(helper, entry, entry2, 0, owner, (uint32_t(byteArg) << 4) + 6, env);
}

void AirCombatEnterB(uint8_t* helper, uint32_t record, AirCombatHelperEnv& env) {
  const AirCombatRecord* rec = env.Record(record);
  if (!rec) return;
  helper[0x84] |= 1;
  Put32(helper + 0x5c, record);
  Put32(helper + 0x60, 0xffffffffu);
  Put32(helper + 0x64, rec->count > 0 ? rec->target : 0);
  helper[0x84] = uint8_t((helper[0x84] & 0xfb) | (AirCombatTargetFlag(Get32(helper + 0x64), env) << 2));
  if (Get32(helper + 0x64) == 0 && rec->noTarget == 0) {
    Put32(helper + 0x7c, Get32(helper + 0x7c) + 1);
    const AirCombatConfig* config = env.Config();
    PutF(helper + 0x80, config->noMeleeResetTime);
  } else {
    Put32(helper + 0x7c, 0);
  }
  AirCombatRecordMatcher matcher(*rec, env);
  const AirCombatMoveEntry* entry = AirCombatPick(helper, nullptr, matcher, env);
  AirCombatAddMoves(helper, entry ? entry->moveCount : 1, env);
}

void AirCombatAddMoves(uint8_t* helper, int32_t n, AirCombatHelperEnv& env) {
  const AirCombatConfig* config = env.Config();
  if ((helper[0x84] & 4) && config->resetMoveCountForFlyers) {
    Put32(helper + 0x6c, Get32(helper + 0x6c) + uint32_t(n));
    Put32(helper + 0x68, 0);
    return;
  }
  const int32_t hits = int32_t(Get32(helper + 0x68) + uint32_t(n)), moves = int32_t(Get32(helper + 0x6c) + uint32_t(n));
  Put32(helper + 0x68, hits > 0 ? uint32_t(hits) : 0);
  Put32(helper + 0x6c, moves > 0 ? uint32_t(moves) : 0);
}

void AirCombatExit(uint8_t* helper, AirCombatHelperEnv& env) {
  helper[0x84] &= 0xfa;
  Put32(helper + 0x64, 0);
  Put32(helper + 0x5c, 0);
  env.EndComponent(Get32(helper + 0x50));
  if (!(0.0f > env.MoverField6dc())) {
    std::memset(helper + 0x68, 0, 8);
    std::memset(helper + 0x7c, 0, 8);
  }
}

float AirCombatStep(const uint8_t* helper, AirCombatHelperEnv& env) {
  float step = 0.0f;
  if (!env.ComponentStep(Get32(helper + 0x50), &step)) return 0.0f;
  return step;
}

void AirCombatReleaseB(const uint8_t* helper, AirCombatHelperEnv& env) {
  if (!(helper[0x84] & 1)) return;
  env.ReleaseCurveB(Get32(helper + 0x50));
  env.ReleaseTargetCurveB(Get32(helper + 0x64));
}

}  // namespace msm2

// Oracle for the zoom-to-fit rules of Camera2::CombatCameraMover (port/camera/combat_camera.cpp: RuleApplies, RuleAct, ConditionShape): the exe's
// 0x996760 (a rule's conditions, each through 0x995bf0) and 0x993500 (its action, with 0x994d50) run on rule, condition and action objects built
// here, against the port on the same rule as msm2::combatcam::FitRule. The objects' vf1 (the class's name hash) is a function of this file; the
// arrays' getters 0x1ec60e0 / 0x1ec6220 / 0x3098730 and the distance type's getter 0x9876d0 are the exe's own.
// Stubs, each answering from the case and logging its call (what the port asks of msm2::combatcam::RuleFacts in the same order): the shape's
// setting 0x993c20 and its test 0x2af2570 (not ported), the handle lookups 0x29bd7b0 / 0x28a8970, the component lookups 0x29bd860 / 0x29bea20,
// 0xf6cb90 (ranged bias), 0x9918b0 (aerial move), 0x16ed3a0 (grabbed) and the CloseMode condition 0x9962a0 (not ported: the stub shortens the
// list and writes the mover's close words as the case says). ScaleByEnemyDistance (0x8bf90039) is not ported and not among the cases.
// Not among the cases: more than 32 targets (the exe's index list is 32 words on its stack and the fill runs over its count).
//   combat_camera_rules_oracle [recordings dir] [test set] [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr int kConds = 6;
alignas(16) uint8_t g_mover[2][kMoverSize], g_rule[0x78], g_containers[kConds][0x30], g_cond[kConds][0x60], g_action[0x60], g_names[kConds][8][0x10];
alignas(16) uint8_t g_node[0x40], g_heroActor[0x100], g_rage[0x100], g_blender[0x100], g_comp[32][0x60], g_prius[32][0x20], g_priusData[32][0x10], g_ranged[32][0x10], g_actor[32][0x100], g_shade[0x10];
uint64_t g_vtable[16], g_base;
uint32_t g_kind[kConds + 1];  // the conditions' classes, then the action's
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct Case {
  uint8_t inShape[kConds + 1][32];  // by shape (a condition's, or the action's own) and target
  uint8_t comp[32], ranged[32], rangedYes[32], actor[32], shade[32], aerial[32], rage, rageSet, grabbed, close, closeDrop;
  float closeDistance;
} Z;
struct Log {
  uint32_t id, a, b;
  bool operator==(const Log&) const = default;
};
std::vector<Log> g_log[2];
enum : uint32_t { kLShape = 1, kLComp, kLRanged, kLGrab, kLClose };

int ShapeOwner(const uint8_t* shape) {  // which object's shape: a condition's (+0x10, or +0x18 in the distance types' class) or the action's (+0x18)
  for (int i = 0; i < kConds; i++)
    if (shape == g_cond[i] + (g_kind[i] == kCondDistanceType ? 0x18 : 0x10)) return i;
  return shape == g_action + 0x18 ? kConds : -1;
}
int TargetOf(const uint8_t* p, size_t at) {
  const ptrdiff_t d = p - (g_mover[0] + kTargets + at);
  return d >= 0 && d % 0x24 == 0 && d / 0x24 < 32 ? int(d / 0x24) : -1;
}
MSABI uint32_t s_kind(const uint8_t* self) {
  for (int i = 0; i < kConds; i++)
    if (self == g_cond[i]) return g_kind[i];
  if (self != g_action) ERR;
  return g_kind[kConds];
}
MSABI void s_shape(uint8_t* mover, uint8_t* out, uint8_t*, uint8_t* shape, uint8_t* node) {  // 0x993c20: the shape's owner is left in its first word
  const int owner = ShapeOwner(shape);
  if (mover != g_mover[0] || owner < 0 || node != g_node) ERR;
  put<int32_t>(out, 0, owner);
}
MSABI uint8_t s_inShape(const uint8_t* shape, const uint8_t*, const uint8_t* point) {  // 0x2af2570 behind 0x2af2560
  const int owner = get<int32_t>(shape, 0), t = TargetOf(point, 0xc);
  if (owner < 0 || owner > kConds || t < 0) return ERR, 0;
  g_log[0].push_back({kLShape, uint32_t(owner), uint32_t(t)});
  return Z.inShape[owner][t];
}
MSABI uint8_t* s_resolve(const uint8_t* handle) {  // 0x29bd7b0: the blender, a target's framing target component (+0) or its other component (+4)
  if (handle == g_mover[0] + 0x1008) return g_blender;
  if (const int t = TargetOf(handle, 0); t >= 0) return g_log[0].push_back({kLComp, uint32_t(t), 0}), Z.comp[t] ? g_comp[t] : nullptr;
  if (const int t = TargetOf(handle, 4); t >= 0) return Z.ranged[t] ? g_ranged[t] : (g_log[0].push_back({kLRanged, uint32_t(t), 0}), nullptr);
  ERR;
  return nullptr;
}
MSABI uint8_t s_rangedBias(const uint8_t* comp, uint32_t biases) {  // 0xf6cb90
  const ptrdiff_t t = (comp - g_ranged[0]) / 0x10;
  if (t < 0 || t >= 32) return ERR, 0;
  g_log[0].push_back({kLRanged, uint32_t(t), biases});
  return Z.rangedYes[t];
}
MSABI uint8_t* s_actorOf(const uint8_t* handle) {  // 0x28a8970: a target's actor (+8)
  const int t = TargetOf(handle, 8);
  if (t < 0) return ERR, nullptr;
  return Z.actor[t] ? g_actor[t] : nullptr;
}
uint8_t* Lookup(const uint8_t* at, const void* cls, size_t offset) {  // 0x29bd860 on an actor's +0x80, 0x29bea20 on its +0x58
  const uint64_t id = reinterpret_cast<uint64_t>(cls) - g_base;
  const bool wide = offset == 0x80;
  if (at == g_heroActor + offset) {
    if (id != 0xb222270 || (get<uint16_t>(g_heroActor, 0x88) != 0) != wide) ERR;
    return Z.rage ? g_rage : nullptr;
  }
  const ptrdiff_t t = (at - offset - g_actor[0]) / 0x100;
  if (t < 0 || t >= 32 || id != 0xae55f20 || (get<uint16_t>(g_actor[t], 0x88) != 0) != wide) return ERR, nullptr;
  return Z.shade[t] ? g_shade : nullptr;
}
MSABI uint8_t* s_look80(const uint8_t* at, const void* cls) { return Lookup(at, cls, 0x80); }
MSABI uint8_t* s_look58(const uint8_t* at, const void* cls) { return Lookup(at, cls, 0x58); }
MSABI uint8_t* s_aerial(const uint8_t* actor, uint8_t one) {  // 0x9918b0(actor, 1)
  const ptrdiff_t t = (actor - g_actor[0]) / 0x100;
  if (t < 0 || t >= 32 || one != 1) return ERR, nullptr;
  return Z.aerial[t] ? g_shade : nullptr;
}
MSABI uint8_t* s_grab(uint32_t id, uint32_t zero, uint32_t four, int32_t minus) {  // 0x16ed3a0(the hero's id, 0, 4, -1)
  if (id != ((uint32_t(get<uint16_t>(g_heroActor, 8)) & 0x7ffu) << 20 | (get<uint32_t>(g_heroActor, 0xc) & 0xfffffu)) || zero != 0 || four != 4 || minus != -1) ERR;
  g_log[0].push_back({kLGrab, 0, 0});
  return Z.grabbed ? g_shade : nullptr;
}
// What the CloseMode condition does to the list and the mover in a case (the exe's stub and the port's fact do the same).
uint8_t CloseStep(int which, uint8_t* mover, uint32_t* list, int32_t& count) {
  g_log[which].push_back({kLClose, uint32_t(count), count > 0 ? list[count - 1] : 0u});
  put<float>(mover, kCloseDistance, Z.closeDistance);
  put<uint32_t>(mover, kCloseCount, uint32_t(count));
  if (Z.closeDrop && count > 0) --count;
  return Z.close;
}
MSABI uint8_t s_close(uint8_t* mover, const uint8_t* cond, const uint8_t* node, uint32_t* list) {  // 0x9962a0
  if (mover != g_mover[0] || node != g_node || cond < g_cond[0] || cond >= g_cond[0] + sizeof g_cond) ERR;
  int32_t count = int32_t(list[32]);
  const uint8_t yes = CloseStep(0, mover, list, count);
  list[32] = uint32_t(count);
  return yes;
}

struct PortFacts final : RuleFacts {
  const FitRule* rule = nullptr;
  int Owner(const FitShape& shape) const {
    for (size_t i = 0; i < rule->conditions.size(); i++)
      if (&shape == &rule->conditions[i].shape) return int(i);
    return kConds;
  }
  bool InShape(const FitShape& shape, uint32_t t) override {
    const int owner = Owner(shape);
    g_log[1].push_back({kLShape, uint32_t(owner), t});
    return Z.inShape[owner][t] != 0;
  }
  bool Component(uint32_t t, uint8_t& botType, bool& shooter, uint32_t& distanceType) override {
    g_log[1].push_back({kLComp, t, 0});
    if (!Z.comp[t]) return false;
    botType = g_comp[t][0x5d], shooter = (g_comp[t][0x5e] & 1) != 0, distanceType = get<uint32_t>(g_priusData[t], 8);
    return true;
  }
  bool RangedBias(uint32_t t, uint32_t biases) override {
    g_log[1].push_back({kLRanged, t, Z.ranged[t] ? biases : 0u});
    return Z.ranged[t] && Z.rangedYes[t];
  }
  bool SymbioteShade(uint32_t t) override { return Z.actor[t] && Z.shade[t]; }
  bool AerialMove(uint32_t t) override { return Z.actor[t] && Z.aerial[t]; }
  bool RageMode() override { return Z.rage && Z.rageSet; }
  bool Grabbed() override {
    g_log[1].push_back({kLGrab, 0, 0});
    return Z.grabbed != 0;
  }
  uint32_t BaseContext() override { return get<uint32_t>(g_blender, 0x70); }
  bool CloseMode(uint8_t* mover, const FitCondition&, uint32_t* list, int32_t& count) override { return CloseStep(1, mover, list, count) != 0; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_camera_rules_oracle"};
  Rng r(71);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x993c20, (const void*)&s_shape);
  e.patch_jump(0x2af2570, (const void*)&s_inShape);
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  e.patch_jump(0xf6cb90, (const void*)&s_rangedBias);
  e.patch_jump(0x28a8970, (const void*)&s_actorOf);
  e.patch_jump(0x29bd860, (const void*)&s_look80);
  e.patch_jump(0x29bea20, (const void*)&s_look58);
  e.patch_jump(0x9918b0, (const void*)&s_aerial);
  e.patch_jump(0x16ed3a0, (const void*)&s_grab);
  e.patch_jump(0x9962a0, (const void*)&s_close);
  const auto oApplies = o.fn<MSABI uint8_t (*)(void*, void*, void*)>(0x996760);
  const auto oAct = o.fn<MSABI uint8_t (*)(void*, float*, void*, void*)>(0x993500);
  for (auto& slot : g_vtable) slot = reinterpret_cast<uint64_t>(&s_kind);
  const uint32_t conds[] = {kCondAllWithinShape, kCondSomeWithinShape, kCondGrabbed, kCondRageMode, kCondCloseMode, kCondRangedBias, kCondDistanceType, kCondBaseContext,
                            kCondGiant,          kCondAerialMove,      kCondFlying,  kCondSymbioteShade, 0x12345678u};
  const uint32_t acts[] = {kActScaleByEnemyCount, kActClampMinimum, kActClampMaximum, kActSetDistance, kActCloseMode, 0x12345678u};
  const uint32_t pool[] = {0x9987cd0fu, 0xb085c380u, 0x7310f4c8u, 0x96359132u, 0x11111111u};  // Ground, AirWithGroundBias, GroundWithAirBias, Air, another
  const float eps = __builtin_bit_cast(float, 0x38d1b717u);
  int applied = 0, acted = 0, byKind[13] = {}, heldKind[13] = {}, actKind[6] = {}, actYes[6] = {}, excluded = 0, shapeCounts = 0, edges = 0;
  const auto f = [&](float scale) { return r.chance(15) ? r.f(scale) : r.uni(-scale, scale); };
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    for (size_t at = 0; at < kMoverSize; at += 8) put<uint64_t>(m, at, r.next());
    std::memset(g_rule, 0, sizeof g_rule);
    for (size_t at = 0; at < sizeof g_cond; at += 8) put<uint64_t>(g_cond, at, r.next());
    for (size_t at = 0; at < sizeof Z; at++) reinterpret_cast<uint8_t*>(&Z)[at] = uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next());
    Z.closeDistance = r.chance(10) ? 1.0e30f : f(25.0f);
    for (auto& l : g_log) l.clear();
    const uint32_t targets = r.chance(8) ? 0 : r.chance(6) ? 32 : uint32_t(r.next() % 33);
    put<uint32_t>(m, kTargetCount, targets);
    put<uint32_t>(m, kTargetAir, r.chance(25) ? 0 : uint32_t(r.next()));
    for (uint32_t t = 0; t < 32; t++) {
      m[kTargets + 0x24 * size_t(t) + 0x20] = uint8_t(r.chance(60) ? 0 : r.chance(80) ? 1 : r.next());
      if (r.chance(50)) put<uint32_t>(m, kTargets + 0x24 * size_t(t) + 0x1c, get<uint32_t>(m, kTargets + 0x24 * size_t(t) + 0x1c) & ~0x4000000u);
      g_comp[t][0x5d] = uint8_t(r.chance(80) ? r.next() % 8 : r.next()), g_comp[t][0x5e] = uint8_t(r.next());
      put<uint64_t>(g_comp[t], 8, reinterpret_cast<uint64_t>(g_prius[t]) | (r.next() & 1));  // 0x9876d0 masks bit 0
      put<uint64_t>(g_prius[t], 0x10, reinterpret_cast<uint64_t>(g_priusData[t]));
      put<uint32_t>(g_priusData[t], 8, uint32_t(r.next() % 4));
      put<uint16_t>(g_actor[t], 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
    }
    put<uint64_t>(g_node, 0x10, reinterpret_cast<uint64_t>(g_heroActor));
    put<uint16_t>(g_heroActor, 0x88, uint16_t(r.chance(50) ? 0 : r.next())), put<uint16_t>(g_heroActor, 8, uint16_t(r.next())), put<uint32_t>(g_heroActor, 0xc, uint32_t(r.next()));
    g_rage[0x90] = uint8_t((r.next() & 0xfe) | (Z.rageSet ? 1 : 0));
    Z.rageSet = Z.rageSet != 0;
    put<uint32_t>(g_blender, 0x70, pool[r.next() % 5]);
    // The rule: its conditions and its action.
    FitRule rule;
    const uint32_t count = r.chance(15) ? 0 : uint32_t(1 + r.next() % kConds);
    put<uint64_t>(g_rule, 0x18, reinterpret_cast<uint64_t>(g_containers)), put<uint32_t>(g_rule, 0x20, count), put<uint64_t>(g_rule, 0x28, reinterpret_cast<uint64_t>(g_action));
    const auto small = [&]() { return r.chance(25) ? -1 : int32_t(r.next() % 6) - (r.chance(10) ? 3 : 0); };
    for (uint32_t q = 0; q < kConds; q++) {
      uint8_t* c = g_cond[q];
      put<uint64_t>(g_containers[q], 0x18, reinterpret_cast<uint64_t>(c));
      put<uint64_t>(c, 0, reinterpret_cast<uint64_t>(g_vtable));
      FitCondition pc;
      const int which = r.chance(55) ? int(r.next() % 13) : int(r.next() % 2);  // the two counting classes more often
      pc.kind = g_kind[q] = conds[which];
      if (q < count) byKind[which]++;
      switch (pc.kind) {
        case kCondSomeWithinShape:
          c[0x38] = uint8_t(r.chance(60) ? 0 : r.chance(85) ? 1 : r.next()), c[0x39] = uint8_t(r.chance(70) ? 0 : r.chance(85) ? 1 : r.next());
          put<uint32_t>(c, 0x3c, r.chance(50) ? 0 : r.chance(80) ? 1u << (r.next() % 8) : uint32_t(r.next()));
          put<int32_t>(c, 0x40, small()), put<int32_t>(c, 0x44, small()), put<int32_t>(c, 0x48, r.chance(60) ? -1 : int32_t(r.next() % 34) - 1), put<int32_t>(c, 0x4c, r.chance(60) ? -1 : int32_t(r.next() % 34) - 1);
          if (r.chance(10)) put<int32_t>(c, r.chance(50) ? 0x48 : 0x4c, int32_t(targets) + int32_t(r.next() % 3) - 1), ++edges;  // at the total
          pc.exclude = c[0x38] != 0, pc.onlyShooters = c[0x39] != 0, pc.botTypes = get<uint32_t>(c, 0x3c);
          pc.minInShape = get<int32_t>(c, 0x40), pc.maxInShape = get<int32_t>(c, 0x44), pc.minTotal = get<int32_t>(c, 0x48), pc.maxTotal = get<int32_t>(c, 0x4c);
          break;
        case kCondAllWithinShape:
          put<int32_t>(c, 0x38, r.chance(40) ? -1 : int32_t(targets) + int32_t(r.next() % 3) - 1), put<int32_t>(c, 0x3c, r.chance(40) ? -1 : int32_t(targets) + int32_t(r.next() % 3) - 1);
          pc.minInShape = get<int32_t>(c, 0x38), pc.maxInShape = get<int32_t>(c, 0x3c);
          for (uint32_t t = 0; t < 32; t++) Z.inShape[q][t] = r.chance(93);
          break;
        case kCondDistanceType:
          put<uint32_t>(c, 0x10, uint32_t(r.next() % 4)), pc.distanceType = get<uint32_t>(c, 0x10);
          break;
        case kCondRangedBias:
          pc.biases = get<uint32_t>(c, 0x38);
          break;
        case kCondBaseContext: {
          c[0x10] = uint8_t(r.chance(40) ? 0 : r.chance(85) ? 1 : r.next());
          const uint32_t names = r.chance(15) ? 0 : uint32_t(1 + r.next() % 4);
          put<uint64_t>(c, 0x18, reinterpret_cast<uint64_t>(g_names[q])), put<uint32_t>(c, 0x20, names);
          pc.allowNames = c[0x10] != 0;
          for (uint32_t s = 0; s < names; s++) put<uint32_t>(g_names[q][s], 0xc, pool[r.next() % 5]), pc.names.push_back(get<uint32_t>(g_names[q][s], 0xc));
          break;
        }
        default:
          break;
      }
      if (q < count) rule.conditions.push_back(pc);
    }
    // The action.
    {
      uint8_t* a = g_action;
      for (size_t at = 8; at < sizeof g_action; at += 4) put<uint32_t>(a, at, uint32_t(r.next()));
      put<uint64_t>(a, 0, reinterpret_cast<uint64_t>(g_vtable));
      const int which = int(r.next() % 6);
      FitAction& pa = rule.action;
      pa.kind = g_kind[kConds] = acts[which];
      actKind[which]++;
      const auto dist = [&]() { return r.chance(12) ? r.f(12.0f) : r.uni(0.0f, 12.0f); };
      switch (pa.kind) {
        case kActScaleByEnemyCount: {
          a[8] = uint8_t(r.chance(40) ? 0 : r.chance(85) ? 1 : r.next()), a[0x10] = uint8_t(r.chance(70) ? 0 : r.chance(85) ? 1 : r.next());
          put<uint32_t>(a, 0xc, r.chance(85) ? uint32_t(r.next() % (kConds + 1)) : uint32_t(r.next()));
          const int32_t lo = int32_t(r.next() % 34) - 1, hi = r.chance(30) ? lo : int32_t(r.next() % 34) - 1;
          put<int32_t>(a, 0x40, r.chance(15) ? int32_t(targets) : lo), put<int32_t>(a, 0x44, r.chance(15) ? get<int32_t>(a, 0x40) : hi);
          put<float>(a, 0x48, dist()), put<float>(a, 0x4c, dist());
          pa.useShapeFromCondition = a[8] != 0, pa.conditionIndex = get<uint32_t>(a, 0xc), pa.useShape = a[0x10] != 0;
          pa.countForMin = get<int32_t>(a, 0x40), pa.countForMax = get<int32_t>(a, 0x44), pa.setMin = get<float>(a, 0x48), pa.setMax = get<float>(a, 0x4c);
          break;
        }
        case kActCloseMode: {
          const float lo = dist();
          put<float>(a, 8, dist()), put<float>(a, 0xc, r.chance(40) ? (r.chance(50) ? -1.0f : -0.0f) : dist());
          put<float>(a, 0x10, lo), put<float>(a, 0x14, r.chance(25) ? (r.chance(50) ? lo : r.chance(50) ? lo + eps : lo - eps) : dist());
          if (r.chance(8)) put<float>(a, 0x10, 0.0f), put<float>(a, 0x14, r.chance(50) ? eps : __builtin_bit_cast(float, 0x38d1b718u)), ++edges;  // a span of the epsilon, and an ulp more
          if (r.chance(20)) Z.closeDistance = r.chance(50) ? get<float>(a, 0x10) : get<float>(a, 0x14);
          put<float>(m, kCloseDistance, Z.closeDistance);
          pa.value = get<float>(a, 8), pa.maxCamDist = get<float>(a, 0xc), pa.enemyDistForMin = get<float>(a, 0x10), pa.enemyDistForMax = get<float>(a, 0x14);
          break;
        }
        default:
          put<float>(a, 8, dist()), pa.value = get<float>(a, 8);
          break;
      }
    }
    put<float>(m, kRuleFit, r.chance(20) ? -1.0f : r.chance(12) ? r.f(12.0f) : r.uni(0.0f, 12.0f));
    std::memcpy(g_mover[1], m, kMoverSize);
    PortFacts facts;
    facts.rule = &rule;
    // The conditions.
    const uint8_t want = oApplies(m, g_rule, g_node);
    std::vector<uint32_t> states;
    const bool got = RuleApplies(g_mover[1], rule, facts, &states);
    applied += want != 0;
    k.eq_u32(got, want, "0x996760 answer", uint64_t(i));
    for (uint32_t q = 0; q < count; q++) {
      k.eq_u32(states[q], get<uint32_t>(g_cond[q], 0xc), "0x996760 condition state", uint64_t(i));
      for (int w = 0; w < 13; w++) heldKind[w] += conds[w] == g_kind[q] && states[q] == 1;
      excluded += g_kind[q] == kCondSomeWithinShape && g_cond[q][0x38] && states[q] != 0;
    }
    k.eq_u32(g_log[0] == g_log[1], 1, "0x996760 calls out", uint64_t(i));
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x996760 mover", uint64_t(i));
    // The action, on the same mover.
    for (auto& l : g_log) l.clear();
    float fitWant = r.chance(25) ? -1.0f : r.chance(15) ? r.f(12.0f) : r.uni(0.0f, 12.0f), fitGot = fitWant;
    if (rule.action.kind == kActClampMinimum || rule.action.kind == kActClampMaximum)
      if (r.chance(15)) fitWant = fitGot = rule.action.value;
    const uint8_t actWant = oAct(m, &fitWant, g_rule, g_node);
    const bool actGot = RuleAct(g_mover[1], rule, fitGot, facts);
    acted += actWant != 0;
    for (int w = 0; w < 6; w++) actYes[w] += acts[w] == rule.action.kind && actWant;
    shapeCounts += rule.action.kind == kActScaleByEnemyCount && !g_log[0].empty();
    k.eq_u32(actGot, actWant, "0x993500 answer", uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&fitGot), 4}, {reinterpret_cast<const uint8_t*>(&fitWant), 4}, "0x993500 fit distance", uint64_t(i));
    k.eq_u32(g_log[0] == g_log[1], 1, "0x993500 calls out", uint64_t(i));
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x993500 mover", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: the rule applied in %d, the action said yes in %d; cases at a threshold %d; Some with exclusion asked %d, ScaleByEnemyCount counted in a shape %d\n", n, applied, acted, edges, excluded, shapeCounts);
  const char* names[] = {"All", "Some", "Grabbed", "RageMode", "CloseMode", "RangedBias", "DistanceType", "BaseContext", "Giant", "AerialMove", "Flying", "SymbioteShade", "unknown"};
  for (int w = 0; w < 13; w++) std::fprintf(stderr, "  condition %s: %d in rules, held %d\n", names[w], byKind[w], heldKind[w]);
  const char* actNames[] = {"ScaleByEnemyCount", "ClampMinimum", "ClampMaximum", "SetDistance", "CloseMode", "unknown"};
  for (int w = 0; w < 6; w++) std::fprintf(stderr, "  action %s: %d, yes %d\n", actNames[w], actKind[w], actYes[w]);
  return k.report();
}

// Oracle for the zoom-to-fit rules of Camera2::CombatCameraMover (port/camera/combat_camera.cpp: RuleApplies, RuleAct, ConditionShape, ShapeHolds,
// FitShapeAt, CloseModeHolds).
// First, with their callees real (ShapeCases): the shape test 0x2af2560 (0x2af2570: a sphere, a sector, a cylinder, a type past the table; the types
// 1, 2, 3, 5, 7, 8 are not ported and not among the cases), the shape's frame 0x993c20 (0x36b03d0, 0x311dec0) and the CloseMode condition 0x9962a0
// (0x311dad0, 0x2af2560, 0x3117860) on a condition object, a node (its vf10 gives the place) and targets built here; only the handle lookup
// 0x29bd7b0 (a target's framing target component, for its stamp) is a stub.
// Then the exe's 0x996760 (a rule's conditions, each through 0x995bf0) and 0x993500 (its action, with 0x994d50) run on rule, condition and action
// objects built here, against the port on the same rule as msm2::combatcam::FitRule. The objects' vf1 (the class's name hash) is a function of this
// file; the arrays' getters 0x1ec60e0 / 0x1ec6220 / 0x3098730 and the distance type's getter 0x9876d0 are the exe's own.
// Stubs there, each answering from the case and logging its call (what the port asks of msm2::combatcam::RuleFacts in the same order): the shape's
// setting 0x993c20 and its test 0x2af2570 (the test must get the matrix the setting filled), the handle lookups 0x29bd7b0 / 0x28a8970, the component
// lookups 0x29bd860 / 0x29bea20, 0xf6cb90 (ranged bias), 0x9918b0 (aerial move), 0x16ed3a0 (grabbed) and the CloseMode condition 0x9962a0 (the stub
// shortens the list and writes the mover's close words as the case says). ScaleByEnemyDistance (0x8bf90039) is not ported and not among the cases.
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
const uint8_t* g_shapeFrame;  // the matrix 0x993c20 was given to fill: the one the shape's tests must get
MSABI void s_shape(uint8_t* mover, uint8_t* out, uint8_t* frame, uint8_t* shape, uint8_t* node) {  // 0x993c20: the shape's owner is left in its first word
  const int owner = ShapeOwner(shape);
  if (mover != g_mover[0] || owner < 0 || node != g_node) ERR;
  put<int32_t>(out, 0, owner);
  g_shapeFrame = frame;
}
MSABI uint8_t s_inShape(const uint8_t* shape, const uint8_t* frame, const uint8_t* point) {  // 0x2af2570 behind 0x2af2560
  const int owner = get<int32_t>(shape, 0), t = TargetOf(point, 0xc);
  if (frame != g_shapeFrame) ERR;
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


// ---- the shape test, the shape's frame and the CloseMode condition against the exe's own, their callees real ----------------------------------
// 0x2af2560 (a sphere, a sector, a cylinder; a type past the table), 0x993c20 with 0x36b03d0 and 0x311dec0, and 0x9962a0 with 0x311dad0, 0x2af2560
// and 0x3117860. Only the node's vf10 (its place) and the handle lookup 0x29bd7b0 (a target's framing target component) are this file's.
msm2::Vec3 g_place;
uint64_t g_nodeVtable[16];
MSABI float* s_place(const uint8_t* node, float* out) {  // the node's vf10
  if (node != g_node) ERR;
  std::memcpy(out, &g_place, 12);
  return out;
}
struct CloseFacts final : ShapeFacts {
  bool Stamp(uint32_t t, double& stamp) override {
    g_log[1].push_back({kLComp, t, 0});
    if (!Z.comp[t]) return false;
    stamp = get<double>(g_comp[t], 0x48);
    return true;
  }
  bool Component(uint32_t, uint8_t&, bool&, uint32_t&) override { return false; }
  bool RangedBias(uint32_t, uint32_t) override { return false; }
  bool SymbioteShade(uint32_t) override { return false; }
  bool AerialMove(uint32_t) override { return false; }
  bool RageMode() override { return false; }
  bool Grabbed() override { return false; }
  uint32_t BaseContext() override { return 0; }
};

void ShapeCases(ts::Oracle& o, ts::Checker& k, int n) {
  using msm2::Mat4;
  using msm2::Vec3;
  Rng r(72);
  const auto& e = o.exe;
  for (int j = 0; j < 16; j++) e.ref<float>(0xa019980 + 4 * j) = (j % 5 == 0) ? 1.0f : 0.0f;  // the engine's identity matrix, filled in at boot
  double& clock = e.ref<double>(0xc10e6e0);
  const auto oHolds = o.fn<MSABI uint8_t (*)(const void*, const void*, const void*)>(0x2af2560);
  const auto oShape = o.fn<MSABI void (*)(void*, void*, void*, void*, void*)>(0x993c20);
  const auto oClose = o.fn<MSABI uint8_t (*)(void*, void*, void*, void*)>(0x9962a0);
  for (auto& slot : g_nodeVtable) slot = reinterpret_cast<uint64_t>(&s_place);
  put<uint64_t>(g_node, 0, reinterpret_cast<uint64_t>(g_nodeVtable));
  const float eps = __builtin_bit_cast(float, 0x38d1b717u);
  const auto unit = [&](bool level) {
    const float yaw = r.uni(-3.1415927f, 3.1415927f), pitch = level ? 0.0f : r.uni(-1.5f, 1.5f);
    return Vec3{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
  };
  const auto near = [&](float x) { return r.chance(50) ? x : __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) + uint32_t(int32_t(r.next() % 5) - 2)); };  // x, or a few ulps off
  // (1) 0x2af2560.
  int held[4] = {}, made[4] = {}, edges = 0;
  for (int i = 0; i < n; ++i) {
    Shape s;
    const int which = r.chance(4) ? 3 : int(r.next() % 3);
    s.type = which == 0 ? 0 : which == 1 ? 4 : which == 2 ? 6 : r.chance(50) ? -1 : int32_t(9 + r.next() % 100);
    const bool edge = r.chance(20), simple = edge || r.chance(15);
    Mat4 m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    if (!simple) {
      m = msm2::BasisFromDirPos({r.uni(-50.0f, 50.0f), r.uni(-50.0f, 50.0f), r.uni(-50.0f, 50.0f)}, unit(r.chance(60)), {0.0f, 1.0f, 0.0f});
      if (r.chance(25))
        for (auto& row : m.r) {
          const float by = r.uni(0.3f, 3.0f);
          if (&row != &m.r[3]) row.x *= by, row.y *= by, row.z *= by;
        }
      if (r.chance(6)) reinterpret_cast<float*>(&m)[r.next() % 16] = r.f(3.0f);
      if (r.chance(3)) m.r[r.next() % 3] = {0, 0, 0, 0};
    } else if (!edge && r.chance(50)) {
      m.r[3] = {float(int(r.next() % 9) - 4), float(int(r.next() % 9) - 4), float(int(r.next() % 9) - 4), 1.0f};
    }
    const auto v = [&](float lo, float hi) { return r.chance(6) ? r.f(hi) : r.uni(lo, hi); };
    s.v[0] = v(0.0f, 6.0f), s.v[1] = which == 1 ? v(0.1f, 1.6f) : v(0.0f, 6.0f), s.v[2] = v(0.0f, 4.0f), s.v[3] = v(-4.0f, 0.5f);
    Vec3 local{};  // the point in the frame's axes
    if (which == 0 || which == 3) {
      const Vec3 d = unit(false);
      const float far = r.chance(40) ? near(s.v[0] + eps) : r.uni(0.0f, 2.0f * std::fabs(s.v[0]) + 0.1f);
      local = {d.x * far, d.y * far, d.z * far};
      if (edge) local = {float(msm2::sf(eps) + s.v[0]), 0.0f, 0.0f}, ++edges;
    } else if (which == 1) {
      const float a = r.chance(30) ? near(s.v[1]) * (r.chance(50) ? 1.0f : -1.0f) : r.uni(-1.5f, 1.5f) * s.v[1], far = r.chance(30) ? near(s.v[0]) : r.uni(0.0f, 1.3f * std::fabs(s.v[0]) + 0.1f);
      local = {far * std::sin(a), r.chance(30) ? near(r.chance(50) ? s.v[2] : s.v[3]) : r.uni(s.v[3] - 0.5f, s.v[2] + 0.5f), far * std::cos(a)};
      if (edge) {
        ++edges;
        switch (r.next() % 4) {
          case 0: local = {0.0f, s.v[2], r.uni(0.0f, 1.0f) * s.v[0]}; break;                      // at the height up
          case 1: local = {0.0f, s.v[3], r.uni(0.0f, 1.0f) * s.v[0]}; break;                      // at the height down
          case 2: local = {0.0f, r.uni(s.v[3], s.v[2]), s.v[0]}; break;                           // at the radius
          default: local.y = r.uni(s.v[3], s.v[2]), s.v[0] = 100.0f, s.v[1] = msm2::fabs_bits(msm2::Atan2(local.x, local.z)); break;  // at the half angle
        }
      }
    } else {
      const Vec3 d = unit(true);
      const float far = r.chance(40) ? s.v[0] + r.uni(-3.0f, 3.0f) * eps : r.uni(0.0f, 1.3f * std::fabs(s.v[0]) + 0.1f);
      local = {d.x * far, r.chance(40) ? (r.chance(50) ? s.v[2] : s.v[3]) + r.uni(-3.0f, 3.0f) * eps : r.uni(s.v[3] - 0.5f, s.v[2] + 0.5f), d.z * far};
      if (edge) {
        ++edges;
        const float tolerance = msm2::Len(Vec3{eps, 0.0f, 0.0f});
        s.v[2] = s.v[3] = 0.0f;
        local = r.chance(50) ? Vec3{r.uni(0.0f, 0.9f) * s.v[0], r.chance(50) ? tolerance : -tolerance, 0.0f} : Vec3{s.v[0], tolerance, 0.0f};  // at the tolerance over the height; and on the rim
      }
    }
    const Vec3 p = edge ? local : Vec3{m.r[3].x + local.x * m.r[0].x + local.y * m.r[1].x + local.z * m.r[2].x, m.r[3].y + local.x * m.r[0].y + local.y * m.r[1].y + local.z * m.r[2].y, m.r[3].z + local.x * m.r[0].z + local.y * m.r[1].z + local.z * m.r[2].z};
    const uint8_t want = oHolds(&s, &m, &p);
    const bool got = ShapeHolds(s, m, p);
    made[which]++, held[which] += want != 0;
    k.eq_u32(got, want, which == 0 ? "0x2af2560 sphere" : which == 1 ? "0x2af2560 sector" : which == 2 ? "0x2af2560 cylinder" : "0x2af2560 another type", uint64_t(i));
  }
  std::fprintf(stderr, "0x2af2560: %d cases, %d at a threshold; inside: a sphere %d of %d, a sector %d of %d, a cylinder %d of %d, a type past the table %d of %d\n", n, edges, held[0], made[0], held[1], made[1], held[2], made[2], held[3], made[3]);
  // (2) 0x993c20.
  alignas(16) static uint8_t zshape[0x28], tshape[0x30], tclass[0x10];
  int moved = 0, kinds[4] = {};
  for (int i = 0; i < n / 4; ++i) {
    uint8_t* m = g_mover[0];
    for (size_t at = 0x1000; at < 0x1080; at += 8) put<uint64_t>(m, at, r.next());
    const Vec3 forward = r.chance(8) ? Vec3{0.0f, r.chance(50) ? 1.0f : -1.0f, 0.0f} : r.chance(6) ? Vec3{r.f(1.0f), r.f(1.0f), r.f(1.0f)} : unit(r.chance(50));
    std::memcpy(m + kFrameMatrix + 0x20, &forward, 12);
    g_place = {r.uni(-100.0f, 100.0f), r.uni(-100.0f, 100.0f), r.uni(-100.0f, 100.0f)};
    FitShape f;
    const int which = int(r.next() % 10);
    f.kind = which < 4 ? 0x8d3ae645u : which < 8 ? 0xcea9a73au : which == 8 ? 0x12345678u : 0u;
    kinds[which < 4 ? 0 : which < 8 ? 1 : which == 8 ? 2 : 3]++;
    f.radius = r.chance(10) ? r.f(5.0f) : r.uni(0.0f, 20.0f), f.heightUp = r.chance(10) ? r.f(5.0f) : r.uni(0.0f, 5.0f), f.heightDown = r.chance(10) ? r.f(5.0f) : r.uni(-5.0f, 5.0f);
    f.heightOffset = r.chance(30) ? 0.0f : r.chance(10) ? r.f(3.0f) : r.uni(-3.0f, 3.0f), f.forwardOffset = r.chance(35) ? 0.0f : r.chance(15) ? r.f(3.0f) : r.uni(-6.0f, 6.0f);
    for (size_t at = 0; at < sizeof tshape; at += 8) put<uint64_t>(tshape, at, r.next());
    put<float>(tshape, 0x20, f.radius), put<float>(tshape, 0x24, f.heightUp), put<float>(tshape, 0x28, f.heightDown);
    put<uint64_t>(zshape, 8, reinterpret_cast<uint64_t>(tshape)), put<uint64_t>(zshape, 0x10, which == 9 ? 0 : reinterpret_cast<uint64_t>(tclass));
    put<uint32_t>(tclass, 8, f.kind), put<float>(zshape, 0x18, f.heightOffset), put<float>(zshape, 0x1c, f.forwardOffset);
    alignas(16) uint8_t shapeWant[0x18] = {};
    Mat4 frameWant{}, frameGot{};
    oShape(m, shapeWant, &frameWant, zshape, g_node);
    const Shape got = FitShapeAt(m, f, g_place, frameGot);
    moved += std::memcmp(&frameGot.r[3], &g_place, 12) != 0;
    k.eq_u32(uint32_t(got.type), get<uint32_t>(shapeWant, 0x10), "0x993c20 shape type", uint64_t(i));
    if (got.type >= 0) k.eq_bytes({reinterpret_cast<const uint8_t*>(got.v), got.type == 0 ? 4u : 16u}, {shapeWant, got.type == 0 ? 4u : 16u}, "0x993c20 shape", uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&frameGot), 0x40}, {reinterpret_cast<const uint8_t*>(&frameWant), 0x40}, "0x993c20 frame", uint64_t(i));
  }
  std::fprintf(stderr, "0x993c20: %d cases (a sphere %d, a cylinder %d, an unknown class %d, none %d); the frame's place not the node's on %d\n", n / 4, kinds[0], kinds[1], kinds[2], kinds[3], moved);
  // (3) 0x9962a0.
  int yes = 0, withClose = 0, capped = 0, exact = 0, stale = 0, modeOn = 0, yesOn = 0, attackNo = 0, full = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    for (size_t at = 0; at < kMoverSize; at += 8) put<uint64_t>(m, at, r.next());
    uint8_t* c = g_cond[0];
    for (size_t at = 0; at < 0x60; at += 8) put<uint64_t>(c, at, r.next());
    for (auto& l : g_log) l.clear();
    const bool edge = r.chance(15), crowd = !edge && r.chance(4), benign = crowd || r.chance(50);  // crowd: all 32 targets in the start sector
    FitCondition pc;
    pc.kind = kCondCloseMode;
    const auto v = [&](float lo, float hi) { return r.chance(4) ? r.f(hi) : r.uni(lo, hi); };
    pc.close[0] = v(2.5f, 9.0f), pc.close[1] = r.chance(4) ? r.f(9.0f) : pc.close[0] + r.uni(0.0f, 3.0f), pc.close[2] = v(0.5f, 4.0f), pc.close[3] = v(-4.0f, 4.0f);
    pc.close[4] = v(0.0f, 6.0f), pc.close[5] = v(0.0f, 4.0f), pc.close[6] = v(-4.0f, 4.0f);
    if (benign) pc.close[4] = r.uni(0.0f, 0.3f);
    pc.requireAttack = (c[0x10] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next())) != 0;
    pc.maxCloseEnemies = crowd || (benign && r.chance(80)) ? int32_t(r.next() % 2) - 1 : r.chance(10) ? int32_t(r.next()) : int32_t(r.next() % 8) - 1;
    put<int32_t>(c, 0x14, pc.maxCloseEnemies);
    for (int q = 0; q < 7; q++) put<float>(c, 0x18 + 4 * size_t(q), pc.close[q]);
    m[kCloseMode] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
    // The frame matrix's forward row and the node's place.
    Vec3 forward = unit(r.chance(70));
    if (r.chance(20)) forward = forward * r.uni(0.1f, 10.0f);
    if (r.chance(3)) forward = {0.0f, r.chance(50) ? 1.0f : 0.0f, 0.0f};
    if (r.chance(4)) forward = {r.f(1.0f), r.f(1.0f), r.f(1.0f)};
    g_place = {r.uni(-50.0f, 50.0f), r.uni(-50.0f, 50.0f), r.uni(-50.0f, 50.0f)};
    if (edge) {  // along an axis from the origin: the sectors' apex is the origin and their axes the world's
      const int axis = int(r.next() % 3);
      forward = axis == 0 ? Vec3{0, 0, 1} : axis == 1 ? Vec3{1, 0, 0} : Vec3{0, 0, -1};
      g_place = forward * 3.0f;
    }
    std::memcpy(m + kFrameMatrix + 0x20, &forward, 12);
    const float flat = std::sqrt(forward.x * forward.x + forward.z * forward.z);
    const Vec3 along = flat > 0.0f ? Vec3{forward.x / flat, 0.0f, forward.z / flat} : Vec3{0, 0, 1}, side{along.z, 0.0f, -along.x};
    const Vec3 apex{g_place.x - 3.0f * along.x, g_place.y, g_place.z - 3.0f * along.z};
    const float down = -std::fabs(pc.close[3]);
    // The targets.
    const double now = r.uni(10.0f, 5000.0f);
    const bool exactAge = r.chance(10);
    clock = exactAge ? double(int(now)) + double(0.1f) : now;
    exact += exactAge;
    for (uint32_t t = 0; t < 32; t++) {
      const size_t at = kTargets + 0x24 * size_t(t);
      Vec3 p;
      const int kind = crowd ? 0 : benign ? int(r.next() % 55) : int(r.next() % 100);
      float far = r.uni(2.65f, pc.close[0]), a = r.uni(-0.6f, 0.6f), h = r.uni(down, pc.close[2]);
      if (kind >= 35 && kind < 45) far = r.uni(0.0f, 2.65f);
      if (kind >= 45 && kind < 55) (r.chance(50) ? far = r.uni(pc.close[0], pc.close[1]) : a = r.uni(0.611f, 0.663f) * (r.chance(50) ? 1.0f : -1.0f));
      if (kind >= 55 && kind < 67) {
        const float radii[] = {2.65f, 1.5f, pc.close[0], pc.close[1]}, angles[] = {0.610865f, 0.663225f}, heights[] = {down, pc.close[2]};
        switch (r.next() % 3) {
          case 0: far = radii[r.next() % 4] + r.uni(-1.0e-5f, 1.0e-5f); break;
          case 1: a = (angles[r.next() % 2] + r.uni(-1.0e-5f, 1.0e-5f)) * (r.chance(50) ? 1.0f : -1.0f); break;
          default: h = heights[r.next() % 2] + r.uni(-1.0e-5f, 1.0e-5f); break;
        }
      }
      p = {apex.x + along.x * far * std::cos(a) + side.x * far * std::sin(a), apex.y + h, apex.z + along.z * far * std::cos(a) + side.z * far * std::sin(a)};
      if (kind >= 67 && kind < 80) {  // round the node: the danger cylinder
        const Vec3 d = unit(true);
        const float out = r.uni(0.0f, 1.3f) * pc.close[4];
        p = {g_place.x + d.x * out, g_place.y + r.uni(-1.2f, 1.2f) * (r.chance(50) ? pc.close[5] : pc.close[6]), g_place.z + d.z * out};
      }
      if (kind >= 80 && kind < 96) p = {g_place.x + r.uni(-30.0f, 30.0f), g_place.y + r.uni(-10.0f, 10.0f), g_place.z + r.uni(-30.0f, 30.0f)};
      if (kind >= 96) p = {r.f(10.0f), r.f(10.0f), r.f(10.0f)};
      if (edge && r.chance(60)) {  // exactly on a sector's bound, in the sectors' own axes
        const float radii[] = {2.65f, 1.5f, pc.close[0], pc.close[1], 3.0f}, heights[] = {down, pc.close[2], 0.0f};
        const float z = radii[r.next() % 5], y = heights[r.next() % 3];
        p = forward.z != 0.0f ? Vec3{0.0f, y, z * forward.z} : Vec3{z, y, 0.0f};
      }
      std::memcpy(m + at + 0xc, &p, 12);
      Z.comp[t] = r.chance(85);
      const double age = crowd ? 0.0 : r.chance(70) ? r.uni(0.0f, 0.1f) : r.uni(0.0f, 0.3f);
      put<double>(g_comp[t], 0x48, exactAge && r.chance(60) ? double(int(now)) + (r.chance(30) ? 1.0e-9 : 0.0) : clock - age);
      if (r.chance(20)) put<uint32_t>(m, at + 8, uint32_t(r.next() % 4));
    }
    alignas(16) uint32_t list[2][33];
    const int32_t count = crowd ? 32 : r.chance(3) ? -int32_t(r.next() % 3) : r.chance(25) ? int32_t(r.next() % 4) : int32_t(r.next() % 33);
    for (int q = 0; q < 32; q++) list[0][q] = uint32_t(r.next() % 32);
    if (crowd || r.chance(85))  // no target twice
      for (int q = 0; q < 32; q++) list[0][q] = uint32_t(q);
    for (int q = 31; q > 0; q--) std::swap(list[0][q], list[0][r.next() % uint64_t(q + 1)]);
    list[0][32] = uint32_t(count);
    std::memcpy(list[1], list[0], sizeof list[0]);
    put<uint32_t>(m, kTargetActor, count > 0 && r.chance(60) ? get<uint32_t>(m, kTargets + 0x24 * size_t(list[0][r.next() % uint64_t(count)]) + 8) : uint32_t(r.next() % 4));
    std::memcpy(g_mover[1], m, kMoverSize);
    const uint8_t want = oClose(m, c, g_node, list[0]);
    CloseFacts facts;
    facts.mover = g_mover[1], facts.place = g_place, facts.now = clock;
    const bool got = CloseModeHolds(g_mover[1], pc, list[1], count, g_place, clock, facts);
    full += get<uint32_t>(m, kCloseCount) == 32;
    yes += want != 0, withClose += get<uint32_t>(m, kCloseCount) != 0, capped += pc.maxCloseEnemies > 0 && get<int32_t>(m, kCloseCount) > pc.maxCloseEnemies;
    modeOn += m[kCloseMode] != 0, yesOn += want && m[kCloseMode], attackNo += !want && pc.requireAttack && !m[kCloseMode] && get<uint32_t>(m, kCloseCount) != 0;
    stale += int(g_log[0].size());
    k.eq_u32(got, want, "0x9962a0 answer", uint64_t(i));
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x9962a0 mover", uint64_t(i));
    k.eq_u32(std::memcmp(list[0], list[1], sizeof list[0]) == 0, 1, "0x9962a0 list kept", uint64_t(i));
    k.eq_u32(g_log[0] == g_log[1], 1, "0x9962a0 component lookups", uint64_t(i));
    if (g_err) std::fprintf(stderr, "close case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "0x9962a0: %d cases, yes in %d (with the close mode's byte set %d of %d); a close target listed in %d (32 of them in %d), more than MaxCloseEnemies in %d, no with close targets under RequireAttackToStart %d; the clock exactly 0.1 s past stamps in %d; %d component lookups\n",
               n, yes, yesOn, modeOn, withClose, full, capped, attackNo, exact, stale);
}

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
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  ShapeCases(o, k, n);  // before the shape functions and 0x9962a0 become stubs
  e.patch_jump(0x993c20, (const void*)&s_shape);
  e.patch_jump(0x2af2570, (const void*)&s_inShape);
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

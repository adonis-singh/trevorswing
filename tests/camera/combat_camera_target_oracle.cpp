// Oracle for the main target's place of Camera2::CombatCameraMover (port/camera/combat_camera.cpp: TargetPlace): the exe's 0x9952d0 on a mover, an
// actor, a StaticStateMachine, three bot states and a MoverStandard built here, against the port given the same facts as msm2::combatcam::PlaceIn.
// Real in the exe's run: 0x378800 (the actor's place), the three state classes 0x3f5600 / 0x3f5ba0 / 0x3f68c0, the state lookup 0x3675a90 with its
// class test 0x367bc40 (the fake states' vf14 returns a class of the test's: the exe's own, one derived from it, or another), the states' getters
// 0x8333d0 / 0x833130 / 0x848400 / 0x8483f0 / 0x8a3230, 0x55a600, the predictor's reset 0x1456130 and the landing predictor 0x1455380 with its issue
// 0x1454d00 and quadratic 0x46bbf0. Stubs: the component lookups 0x29bd860 / 0x29becd0 / 0x29bea20 (by the actor's +0x88, as the exe picks; their
// arguments are checked) and the predictor's world as tests/predict/landing_oracle.cpp has it (the collision filters, Coll_GetResult and the hit's
// getters, the probe permission, the sweep and ray issue), which answer from one fake world and log every call; the port's PredictEnv answers from
// a copy and must log the same calls.
//   combat_camera_target_oracle [recordings dir] [test set] [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;
using msm2::Vec3;
namespace predict = msm2::predict;

#define MSABI __attribute__((ms_abi))

namespace {

alignas(16) uint8_t g_mover[2][kMoverSize], g_actor[0x100], g_node[0x40], g_machine[0x100], g_state[0x400], g_body[0x500], g_class[2][0x70];
uint64_t g_vtable[32], g_base;
const uint8_t* g_stateClass;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct FakeHit {
  predict::Hit h;
  bool hasRec;
  alignas(8) uint8_t rec[16];
};
struct Call {
  uint32_t op, v[8];
  bool operator==(const Call& o) const { return std::memcmp(this, &o, sizeof o) == 0; }
};
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
Call CastCall(uint32_t op, const Vec3& from, const Vec3& to, float radius, uint32_t profile) {
  return {op, {Bits(from.x), Bits(from.y), Bits(from.z), Bits(to.x), Bits(to.y), Bits(to.z), Bits(radius), profile}};
}
struct World {
  std::map<uint32_t, FakeHit> hits;
  bool machine, body;
  uint8_t allowed;
  uint32_t next;
  std::vector<Call> log;
} g_w, g_w2;

MSABI uint8_t* s_look80(const uint8_t* at, const void* cls) {  // 0x29bd860 on the actor's +0x80
  const uint64_t id = reinterpret_cast<uint64_t>(cls) - g_base;
  if (at != g_actor + 0x80 || get<uint16_t>(g_actor, 0x88) == 0) return ERR, nullptr;
  if (id == 0xc247f40) return g_w.machine ? g_machine : nullptr;
  if (id == 0xc22b320) return g_w.body ? g_body : nullptr;
  return ERR, nullptr;
}
MSABI uint8_t* s_lookMachine(const uint8_t* at, const void* cls) {  // 0x29becd0 on the actor's +0x58
  if (at != g_actor + 0x58 || get<uint16_t>(g_actor, 0x88) != 0 || reinterpret_cast<uint64_t>(cls) - g_base != 0xc247f40) return ERR, nullptr;
  return g_w.machine ? g_machine : nullptr;
}
MSABI uint8_t* s_lookBody(const uint8_t* at, const void* cls) {  // 0x29bea20 on the actor's +0x58
  if (at != g_actor + 0x58 || get<uint16_t>(g_actor, 0x88) != 0 || reinterpret_cast<uint64_t>(cls) - g_base != 0xc22b320) return ERR, nullptr;
  return g_w.body ? g_body : nullptr;
}
MSABI const uint8_t* s_classOf(const uint8_t* state) {  // the state's vf14
  if (state != g_state) ERR;
  return g_stateClass;
}
MSABI uint64_t s_zero() { return 0; }
MSABI void* s_memset(void* d, int v, size_t n) { return std::memset(d, v, n); }  // the import thunk 0x506fc05
MSABI void o_filter(uint32_t* f, uint32_t profile) { *f = profile; }
MSABI const FakeHit* o_result(uint32_t* h) {
  g_w.log.push_back({2, {*h}});
  auto it = g_w.hits.find(*h);
  *h = 0xffff;
  return it == g_w.hits.end() ? nullptr : &it->second;
}
MSABI const Vec3* o_hitpos(const FakeHit* r, uint32_t i) { return i ? nullptr : &r->h.pos; }
MSABI uint32_t o_hitflags(const FakeHit* r, uint32_t i) { return i ? 0xdead : r->h.flags; }
MSABI float o_hitt(const FakeHit* r, uint32_t i) { return i ? -1.0f : r->h.t; }
MSABI const Vec3* o_hitnormal(const FakeHit* r, uint32_t i) { return i ? nullptr : &r->h.normal; }
MSABI const uint8_t* o_hitrec(const FakeHit* r, uint32_t i) { return i || !r->hasRec ? nullptr : r->rec; }
MSABI const FakeHit* o_raynow(void*, const uint32_t*, const Vec3*, const Vec3*, const char*) { return ERR, nullptr; }  // flags 6: no steep-hit ray
MSABI uint8_t o_allowed(const uint8_t* actor) {
  if (actor != g_actor) ERR;
  g_w.log.push_back({4, {1}});
  return g_w.allowed;
}
MSABI uint32_t* o_sweep(void*, uint32_t* out, const uint32_t* filter, const Vec3* from, const Vec3* to, float radius, uint8_t, const char*) {
  g_w.log.push_back(CastCall(5, *from, *to, radius, *filter));
  *out = ++g_w.next;
  return out;
}
MSABI uint32_t* o_ray(void*, uint32_t* out, const uint32_t* filter, const Vec3* from, const Vec3* to, uint8_t, uint8_t, const char*) {
  g_w.log.push_back(CastCall(6, *from, *to, 0.0f, *filter));
  *out = ++g_w.next;
  return out;
}

struct PortEnv final : predict::PredictEnv {
  World& w;
  predict::MoverClamp clamp;
  explicit PortEnv(World& world) : w(world) {
    clamp.f380 = get<float>(g_body, 0x380), clamp.point = get<Vec3>(g_body, 0x394), clamp.f45f = g_body[0x45f], clamp.active = g_body[0x460];
  }
  const predict::MoverClamp* Clamp() override { return w.body ? &clamp : nullptr; }
  const predict::Hit* Result(uint32_t h) override {
    w.log.push_back({2, {h}});
    auto it = w.hits.find(h);
    return it == w.hits.end() ? nullptr : &it->second.h;
  }
  const predict::Hit* RayNow(const Vec3&, const Vec3&, uint32_t) override { return ERR, nullptr; }
  bool CastsAllowed() override {
    w.log.push_back({4, {1}});
    return w.allowed;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t profile) override {
    w.log.push_back(CastCall(5, from, to, radius, profile));
    return ++w.next;
  }
  uint32_t Ray(const Vec3& from, const Vec3& to, uint32_t profile) override {
    w.log.push_back(CastCall(6, from, to, 0.0f, profile));
    return ++w.next;
  }
};

Vec3 Unit(Rng& r) {
  Vec3 d{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
  return l < 1e-3f ? Vec3{0, 1, 0} : Vec3{d.x / l, d.y / l, d.z / l};
}
float Quarter(Rng& r, float scale) { return float(int(r.uni(-scale, scale) * 4.0f)) * 0.25f; }
constexpr float kEps = __builtin_bit_cast(float, 0x38d1b717u);

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_camera_target_oracle"};
  Rng r(91);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x29bd860, (const void*)&s_look80);
  e.patch_jump(0x29becd0, (const void*)&s_lookMachine);
  e.patch_jump(0x29bea20, (const void*)&s_lookBody);
  e.patch_jump(0x506fc05, (const void*)&s_memset);
  e.patch_jump(0x2bcdee0, (const void*)&o_filter);
  for (uint64_t rva : {0x2be4170, 0x2bd6cd0, 0x2bd6bc0, 0x2bd6b90}) e.patch_jump(rva, (const void*)&s_zero);
  e.patch_jump(0x2beea10, (const void*)&o_result);
  e.patch_jump(0x2bf1a40, (const void*)&o_hitpos);
  e.patch_jump(0x2bf1880, (const void*)&o_hitflags);
  e.patch_jump(0x2bf1a80, (const void*)&o_hitt);
  e.patch_jump(0x2bf1960, (const void*)&o_hitnormal);
  e.patch_jump(0x2bf1720, (const void*)&o_hitrec);
  e.patch_jump(0x2c00720, (const void*)&o_raynow);
  e.patch_jump(0x28a5b60, (const void*)&o_allowed);
  e.patch_jump(0x2c00900, (const void*)&o_sweep);
  e.patch_jump(0x2c006d0, (const void*)&o_ray);
  const auto oPlace = o.fn<MSABI float* (*)(uint8_t*, float*, uint8_t*, const float*)>(0x9952d0);
  const uint8_t* classes[3] = {reinterpret_cast<const uint8_t*>(e.base + 0xad6f470), reinterpret_cast<const uint8_t*>(e.base + 0xad6f670),
                               reinterpret_cast<const uint8_t*>(e.base + 0xad6fa70)};  // BotStateFlung, BotStateKnockUp, BotStateWebYank
  for (auto& slot : g_vtable) slot = reinterpret_cast<uint64_t>(&s_zero);
  g_vtable[14] = reinterpret_cast<uint64_t>(&s_classOf);
  int flung = 0, predicted = 0, reset = 0, hits = 0, lowered = 0, level = 0, first = 0, knocked = 0, rising = 0, yanked = 0, plain = 0, derived = 0, several = 0;
  int edgeOver = 0, edgeTangent = 0, edgeRise = 0, edgePast = 0, edgeTiny = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    for (size_t at = 0; at < kMoverSize; at += 8) put<uint64_t>(m, at, r.next());
    const bool grid = r.chance(30);  // dyadic numbers: sums and products are exact, so the tests' equalities are reached
    const auto num = [&](float scale) { return grid ? Quarter(r, scale) : r.f(scale); };
    PlaceIn in;
    in.position = grid && r.chance(50) ? Vec3{Quarter(r, 20), 0.0f, Quarter(r, 20)} : Vec3{num(100), num(100), num(100)};
    for (size_t at = 0; at < sizeof g_actor; at += 8) put<uint64_t>(g_actor, at, r.next());
    put<uint64_t>(g_actor, 0, reinterpret_cast<uint64_t>(g_node));
    put<uint16_t>(g_actor, 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
    put<Vec3>(g_node, 0x30, in.position);
    in.id = (uint32_t(get<uint16_t>(g_actor, 8)) & 0x7ffu) << 20 | (get<uint32_t>(g_actor, 0xc) & 0xfffffu);
    put<uint32_t>(m, kTargetHold, r.chance(60) ? in.id : r.chance(50) ? 0u : uint32_t(r.next()));
    // The machine and its state of layer 0.
    World& w = g_w;
    w.hits.clear(), w.log.clear();
    w.machine = r.chance(93), w.body = r.chance(93), w.allowed = r.chance(85);
    w.next = 0x10000 + uint32_t(r.next() % 0x1000) * 0x40;
    for (size_t at = 0; at < sizeof g_machine; at += 8) put<uint64_t>(g_machine, at, r.next());
    const int kind = r.chance(8) ? -1 : int(r.next() % 100) < 55 ? 0 : r.chance(65) ? 1 : 2;  // none, flung, knocked up, yanked
    g_machine[0x70] = uint8_t(r.chance(6) ? 0 : r.chance(80) ? 1 : r.next() | 1);
    put<uint64_t>(g_machine, 0x78, kind < 0 && r.chance(50) ? 0 : reinterpret_cast<uint64_t>(g_state));
    for (auto& c : g_class)
      for (size_t at = 0; at < 0x70; at += 8) put<uint64_t>(c, at, r.next());
    const int how = kind < 0 ? 2 : r.chance(70) ? 0 : r.chance(75) ? 1 : 2;  // the class itself, one derived from it, another class
    const uint8_t bases = uint8_t(1 + r.next() % 6);
    g_class[0][0x62] = bases, g_class[1][0x62] = uint8_t(r.next() % 4);
    for (int b = 0; b < 3; b++) put<uint64_t>(g_class[1], 0x18 + 8 * size_t(b), reinterpret_cast<uint64_t>(g_class[0]));
    bool is[3] = {kind == 0, kind == 1, kind == 2};
    for (int c = 0; how == 1 && bases >= 3 && c < 3; c++)  // a derived class of two or three of them: a later state's answer replaces an earlier one's
      if (r.chance(25)) is[c] = true;
    for (int c = 0, slot = int(r.next() % bases); c < 3; c++)
      if (is[c]) put<uint64_t>(g_class[0], 0x18 + 8 * size_t(slot++ % bases), reinterpret_cast<uint64_t>(classes[c]));
    g_stateClass = how == 0 ? classes[kind] : how == 1 ? g_class[0] : g_class[1];
    const bool state = g_machine[0x70] != 0 && get<uint64_t>(g_machine, 0x78) != 0 && how != 2;
    in.states = w.machine;
    in.flung = state && is[0], in.knockUp = state && is[1], in.yank = state && is[2];
    several += w.machine && state && is[0] + is[1] + is[2] > 1;
    derived += w.machine && state && how == 1;
    for (size_t at = 0; at < sizeof g_state; at += 8) put<uint64_t>(g_state, at, r.next());
    put<uint64_t>(g_state, 0, reinterpret_cast<uint64_t>(g_vtable));
    for (size_t at = 0; at < sizeof g_body; at += 8) put<uint64_t>(g_body, at, r.next());
    in.body = w.body;
    // Flung: the velocity and gravity, the body's up, point and radius; the predictor's block with last frame's casts.
    in.flungVelocity = r.chance(10) ? Vec3{num(0.5f), num(0.5f), num(0.5f)} : Vec3{num(25), num(25), num(25)};
    in.flungGravity = r.chance(12) ? r.f(30) : grid ? float(1 << (r.next() % 6)) * (r.chance(50) ? -1.0f : 1.0f) : r.uni(5, 40) * (r.chance(50) ? -1.0f : 1.0f);
    const bool upright = grid || r.chance(55);
    in.bodyUp = upright ? Vec3{0, 1, 0} : r.chance(85) ? Unit(r) : Vec3{r.f(1), r.f(1), r.f(1)};
    const float height = grid ? float(1 + r.next() % 12) * 0.125f : r.chance(10) ? r.f(3) : r.uni(0, 2);
    in.bodyPoint = {in.position.x + (r.chance(60) ? 0.0f : num(3)), in.position.y + height, in.position.z + (r.chance(60) ? 0.0f : num(3))};
    in.bodyRadius = grid ? float(r.next() % 12) * 0.125f : r.chance(10) ? r.f(1) : r.uni(0, 0.6f);
    int edge = 0;
    if (upright && r.chance(12)) {  // the body point's height over the place less the radius exactly 0.0001, or a step either side
      in.position.y = 0.0f, put<Vec3>(g_node, 0x30, in.position);
      const float rise = r.chance(50) ? 0.0002f : r.uni(0.00011f, 0.00019f);
      in.bodyPoint.y = rise;
      const float at = rise - kEps;  // exact (Sterbenz)
      edge = 1 + int(r.next() % 3);
      in.bodyRadius = edge == 1 ? at : edge == 2 ? std::nextafter(at, 1.0f) : std::nextafter(at, -1.0f);
    }
    // The back step's discriminant exactly 0 (a landing 1 s ahead, 1 m under the arc's start, at 2 m/s2; the body point 1 m more than the radius
    // over the place): its one root is the landing's time itself. With the radius a step either side the discriminant leaves 0.
    const int tangent = r.chance(4) ? 1 + int(r.next() % 3) : 0;
    if (tangent) {
      in.position = {Quarter(r, 20), 0.0f, Quarter(r, 20)}, put<Vec3>(g_node, 0x30, in.position);
      in.bodyUp = {0, 1, 0}, in.bodyPoint = {in.position.x, 1.5f, in.position.z};
      in.bodyRadius = tangent == 1 ? 0.5f : tangent == 2 ? std::nextafter(0.5f, 1.0f) : std::nextafter(0.5f, 0.0f);
      in.flungGravity = r.chance(50) ? 2.0f : -2.0f, in.flungVelocity = {Quarter(r, 8), 0.0f, Quarter(r, 8)};
    }
    put<Vec3>(g_state, 0xc0, in.flungVelocity), put<float>(g_state, 0xcc, in.flungGravity);
    put<Vec3>(g_body, 0x104, in.bodyUp), put<Vec3>(g_body, 0x190, in.bodyPoint), put<float>(g_body, 0x78, in.bodyRadius);
    put<float>(g_body, 0x380, in.position.y + r.f(5)), put<Vec3>(g_body, 0x394, Vec3{r.f(50), in.position.y + r.f(20), r.f(50)});
    g_body[0x45f] = uint8_t(r.chance(60) ? 0 : r.next()), g_body[0x460] = uint8_t(r.chance(60) ? 0 : r.next());
    // The predictor's own world (last frame's arc and hits) is finite: tests/predict/landing_oracle.cpp is its test. (port/predict/landing.cpp sums a hit
    // place's products along up in another order than the exe: the sign of the NaN differs when the place has an infinity and a NaN.)
    const auto fin = [&](float scale) { return grid ? Quarter(r, scale) : r.uni(-scale, scale); };
    const Vec3 near{std::isfinite(in.position.x) ? in.position.x : 0.0f, std::isfinite(in.position.y) ? in.position.y : 0.0f, std::isfinite(in.position.z) ? in.position.z : 0.0f};
    predict::TrajectoryResult block;
    std::memcpy(&block, m + kLanding, sizeof block);
    for (int q = 0; q < 16; q++) block.mid[q] = {near.x + fin(20), near.y + fin(20), near.z + fin(20)};
    for (int q = 0; q < 17; q++) block.arc[q] = r.chance(10) ? Vec3{0, 0, 0} : Vec3{near.x + fin(20), near.y + fin(20), near.z + fin(20)};
    const int segPct = r.chance(25) ? 0 : int(r.next() % 30), sidePct = int(r.next() % 60);
    uint32_t handle = uint32_t(r.next() % 0xfff0000);
    for (int q = 0; q < 48; q++) {
      const uint32_t v = r.chance(5) ? 0xffffu : r.chance(3) ? 0u : (handle += 1 + uint32_t(r.next() % 3));
      std::memcpy(reinterpret_cast<uint8_t*>(&block) + 0x18c + 4 * size_t(q), &v, 4);
      if (v == 0xffff || !r.chance(q < 16 ? segPct : sidePct)) continue;
      FakeHit f{};
      f.h.t = r.chance(5) ? fin(1) : grid ? float(r.next() % 9) * 0.125f : r.uni(0, 1);
      const uint32_t flags[] = {0u, 1u, 0x100u, 0x101u, uint32_t(r.next())};
      f.h.flags = flags[r.next() % 5];
      f.h.normal = upright && r.chance(70) ? Vec3{0, 1, 0} : grid ? Vec3{Quarter(r, 1), Quarter(r, 1), Quarter(r, 1)} : r.chance(92) ? Unit(r) : Vec3{fin(1), fin(1), fin(1)};
      f.h.pos = {block.mid[q % 16].x + fin(3), block.mid[q % 16].y + fin(3), block.mid[q % 16].z + fin(3)};
      f.hasRec = r.chance(70);
      for (auto& b : f.rec) b = uint8_t(r.next());
      f.h.key = f.hasRec ? ((get<uint16_t>(f.rec, 8) & 0x7ffu) << 20) | (get<uint32_t>(f.rec, 0xc) & 0xfffff) : 0;
      w.hits[v] = f;
    }
    if (tangent) {
      FakeHit f{};
      f.h.t = 0.5f, f.h.flags = 1, f.h.normal = {0, 1, 0}, f.h.pos = {in.position.x + fin(3), 0.5f, in.position.z + fin(3)};
      block.seg[0] = ++handle, w.hits[handle] = f;
      block.arc[0].y = block.arc[1].y = 0.5f;
      g_body[0x45f] = 0, g_body[0x460] = 0;
    }
    std::memcpy(m + kLanding, &block, sizeof block);
    // Knocked up: the velocity, the rise, gravity; the hero's place. Yanked: the state's place.
    in.knockVelocity = {num(25), r.chance(15) ? (r.chance(50) ? 0.0f : -0.0f) : num(25), num(25)};
    in.knockRise = r.chance(40) ? 0.0f : num(10);
    in.knockGravity = r.chance(12) ? r.f(30) : grid ? float(1 << (r.next() % 6)) * (r.chance(50) ? -1.0f : 1.0f) : r.uni(5, 40) * (r.chance(50) ? -1.0f : 1.0f);
    in.hero = r.chance(6) ? in.position : Vec3{in.position.x + num(6), in.position.y + num(3), in.position.z + num(6)};
    int knockEdge = 0;
    if (is[1] && r.chance(25)) {
      knockEdge = 1 + int(r.next() % 4);
      const float pull = float(1 << (r.next() % 6));
      in.knockGravity = r.chance(50) ? pull : -pull, in.knockRise = 0.0f;
      if (knockEdge == 1) {  // the time to the top exactly 0.35 s, or a step either side
        const float at = 0.35f * pull;
        in.knockVelocity.y = r.chance(34) ? at : r.chance(50) ? std::nextafter(at, 100.0f) : std::nextafter(at, 0.0f);
      } else {  // the hero along +x from a place at x 0: the offset toward him exactly the distance, a step either side, or a tiny offset past him
        in.position = {0.0f, Quarter(r, 20), Quarter(r, 20)}, put<Vec3>(g_node, 0x30, in.position);
        in.knockVelocity = {knockEdge == 4 ? kEps * 4.0f * float(1 + r.next() % 3) * 0.5f : float(1 + r.next() % 40) * 0.25f, pull * 0.25f, r.chance(50) ? 0.0f : Quarter(r, 8)};
        const float reach = in.knockVelocity.x * 0.25f;  // exact: the time to the top is 0.25 s
        in.hero = {knockEdge == 2 ? reach : knockEdge == 3 ? (r.chance(50) ? std::nextafter(reach, 0.0f) : std::nextafter(reach, 100.0f)) : reach * 0.5f, in.position.y, in.position.z};
      }
    }
    put<Vec3>(g_state, 0x13c, in.knockVelocity), put<float>(g_state, 0x138, in.knockRise), put<float>(g_state, 0x160, in.knockGravity);
    in.yankPlace = {num(100), num(100), num(100)};
    put<Vec3>(g_state, 0x314, in.yankPlace);

    g_w2.hits = w.hits, g_w2.machine = w.machine, g_w2.body = w.body, g_w2.allowed = w.allowed, g_w2.next = w.next, g_w2.log.clear();
    std::memcpy(g_mover[1], m, kMoverSize);
    const uint32_t held = get<uint32_t>(m, kTargetHold);
    alignas(16) float out[4] = {7, 7, 7, 7};
    const float* ret = oPlace(m, out, g_actor, &in.hero.x);
    PortEnv env(g_w2);
    const Vec3 got = TargetPlace(g_mover[1], in, env);

    const bool ranFlung = w.machine && in.flung, ranPredict = ranFlung && w.body;
    const auto* after = reinterpret_cast<const predict::TrajectoryResult*>(m + kLanding);
    flung += ranFlung, predicted += ranPredict, reset += ranFlung && held != in.id;
    hits += ranPredict && after->hit;
    if (ranPredict && after->hit) {
      const float rise = in.bodyPoint.y - in.position.y;
      const float over = std::fabs(rise * after->normal.y) - in.bodyRadius;
      lowered += upright && over > kEps;
      edgeOver += edge != 0 && after->normal.y == 1.0f;
      edgeTangent += tangent != 0 && after->timeToLand == 1.0f;
    }
    level += ranPredict && !after->hit && held == in.id, first += ranPredict && !after->hit && held != in.id;
    knocked += w.machine && in.knockUp, rising += w.machine && in.knockUp && in.knockRise + in.knockVelocity.y >= 0.0f;
    edgeRise += w.machine && in.knockUp && knockEdge == 1, edgePast += w.machine && in.knockUp && (knockEdge == 2 || knockEdge == 3), edgeTiny += w.machine && in.knockUp && knockEdge == 4;
    yanked += w.machine && in.yank, plain += !(w.machine && (in.flung || in.knockUp || in.yank));

    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x9952d0 mover", uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {reinterpret_cast<const uint8_t*>(out), 12}, "0x9952d0 place", uint64_t(i));
    k.eq_u32(ret == out && out[3] == 7.0f, 1, "0x9952d0 returns its out", uint64_t(i));
    k.eq_u32(g_w2.log == w.log, 1, "the predictor's calls", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr,
               "0x9952d0: %d cases: flung in %d (the predictor reset in %d and ran in %d: a landing in %d, upright and more than the radius over it in %d; none in %d with "
               "the word his and %d with it cleared), "
               "knocked up in %d (rising in %d), yanked in %d, none of the three in %d; a state of a derived class in %d, of more than one of the three classes in %d; at a threshold: the height "
               "over the landing %d, the back step's discriminant at 0 %d, the time to the top %d, the offset against the hero's distance %d, a tiny offset %d\n",
               n, flung, reset, predicted, hits, lowered, level, first, knocked, rising, yanked, plain, derived, several, edgeOver, edgeTangent, edgeRise, edgePast, edgeTiny);
  return k.report();
}

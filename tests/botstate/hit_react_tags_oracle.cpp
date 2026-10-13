// Oracle test of port/botstate/hit_react_tags.cpp: the originals 0x69cb80 (the bot hit react component's pose tags), 0x69cfd0 (its direction tags), 0x69acb0 (the
// orientation joint) and 0x32577b0 (the latest event of a type) from Spider-Man2.exe next to the port on one random component, object, mover, instance and event
// list. The original's own code runs for the turn about x 0x3129480, EngineSinCos, EngineAtan2, Handle_Get, the registry lookup 0x28b6720 (over the test's own
// entries), the reader's init 0x309fe10 and the event object's destructors; the joint lookups 0x2b16f20 / 0x2b15dc0, the mover's vf27, the graph's handle
// 0x29bd7b0, the event query 0x32566c0 (which fills the case's records and moves the time), the event object's constructor 0x20dd9b0, its SetDefaults 0x20f4080
// and its read 0x30a38f0 (which sets the case's enum index; the value table [[0x9e9ba70] + 0x20] is the test's own), 0x30a47d0 and the tag writers 0x28ce990 /
// 0x28cebc0 / 0x28f3b50 are logging stubs over the same answers.
// Compared: the call logs (every argument, floats by bits) and the returned values.
// Usage: botstate_hit_react_tags_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/hit_react_tags.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2;

namespace {

struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
  float nan() { return __builtin_bit_cast(float, 0x7fc00000u); }
  float gate() {  // a value around a sign gate: 0, -0, NaN, tiny either way, negative, positive
    switch (u(8)) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return nan();
      case 3: return -1.0f;
      case 4: return uni(-1e-6f, 1e-6f);
      default: return uni(0.5f, 2.0f);
    }
  }
  // a value at a threshold: on it, one step either side, near it, or anywhere in the range
  float around(float at, float lo, float hi) {
    switch (u(8)) {
      case 0: return at;
      case 1: return std::nextafter(at, hi);
      case 2: return std::nextafter(at, lo);
      case 3: return at + uni(-1e-4f, 1e-4f);
      case 4: return nan();
      default: return uni(lo, hi);
    }
  }
  Vec3 vec(float k) { return {uni(-k, k), uni(-k, k), uni(-k, k)}; }
  Vec3 unit() {
    for (;;) {
      const Vec3 v = vec(1.0f);
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f) return {v.x / l, v.y / l, v.z / l};
    }
  }
};
enum Call : uint32_t { kHas = 1, kJoint, kSpeed, kGraph, kQuery, kOverride, kSetTag, kSetFloat, kPut };
constexpr int kEvents = 8, kValues = 8;
constexpr uint64_t kReadToken = 0x1234;

std::vector<uint32_t> g_log[2];
alignas(32) uint8_t g_c[0x400], g_slot[8], g_obj[0x100], g_owner[0x100], g_mover[0x20], g_config[0x100], g_graph[0x200], g_inst[0x480], g_tags[0x40], g_records[kEvents * 0x20],
    g_payload[kEvents][0x20], g_tableHead[0x40];
uint64_t g_moverVt[32];
uint32_t g_handles[4], g_values[kValues];
struct Entry {
  uint64_t ptr;
  uint16_t pad, gen;
  uint32_t pad2;
} g_entries[16];
struct World {
  bool has[2], playing;
  Mat4 joint[2];
  Vec3 dir;
  float speed, timeAfter;
  int32_t events, index;
  int hasCalls[2];
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

// The answers (side 0 the original's stubs, 1 the port's env).
bool Has(int side, const uint8_t* object, uint32_t joint) {
  if (object && object != g_obj) std::abort();
  Put(side, {kHas, object != nullptr, joint});
  return g.has[g.hasCalls[side]++ ? 1 : 0];
}
Mat4 Joint(int side, const uint8_t* object, uint32_t joint) {
  if (object && object != g_obj) std::abort();
  Put(side, {kJoint, object != nullptr, joint});
  return g.joint[joint == botstate::kJointHead ? 1 : 0];
}
float Speed(int side, const uint8_t* mover, Vec3* out, float window, uint32_t flag, uint32_t fifth) {
  if (mover != g_mover) std::abort();
  Put(side, {kSpeed, Bits(window), flag, fifth});
  *out = g.dir;
  return g.speed;
}
uint8_t* Graph(int side, const uint8_t* handle) {
  if (handle != g_c + 0x354) std::abort();
  return Put(side, {kGraph}), g_graph;
}
void Query(int side, uint8_t* query, const uint8_t* slot, const uint8_t* instance, float* time) {
  if (slot != g_slot || (instance && instance != g_inst)) std::abort();
  Put(side, {kQuery, instance != nullptr, Bits(*time)});
  *time = g.timeAfter;
  Set<uint64_t>(query, 0, uint64_t(g_records));
  Set<uint64_t>(query, 8, uint64_t(uint32_t(g.events)));
}
uint32_t TagTarget(const uint8_t* tags) { return tags == g_inst + 0x58 ? 1 : tags == g_tags ? 2 : (std::abort(), 0); }

MSABI uint8_t s_has(const uint8_t* object, uint32_t joint) { return Has(0, object, joint); }
MSABI Mat4* s_joint(const uint8_t* object, Mat4* out, uint32_t joint) { return *out = Joint(0, object, joint), out; }
MSABI float s_speed(const uint8_t* mover, Vec3* out, float window, uint32_t flag, uint32_t fifth) { return Speed(0, mover, out, window, flag & 0xff, fifth & 0xff); }
MSABI uint8_t* s_graph(const uint8_t* handle) { return Graph(0, handle); }
MSABI uint8_t* s_query(uint8_t* query, const uint8_t* slot, const uint8_t* instance, float* time) { return Query(0, query, slot, instance, time), query; }
MSABI uint8_t* s_eventCtor(uint8_t* event) { return event; }
MSABI uint8_t s_eventDefaults(uint8_t* event) { return Set<uint32_t>(event, 0x138, 0), 1; }
MSABI uint64_t s_readToken() { return kReadToken; }
MSABI void s_eventRead(uint8_t* event, const uint8_t* reader, const uint8_t* type, uint64_t token) {
  if (type != reinterpret_cast<const uint8_t*>(ts::Oracle::get().exe.base + 0x9c88550) || token != kReadToken) std::abort();
  const uint8_t* payload = Get<const uint8_t*>(reader, 0);
  Put(0, {kOverride, uint32_t((payload - g_payload[0]) / 0x20), uint32_t((payload - g_payload[0]) % 0x20)});
  Set<int32_t>(event, 0x138, g.index);
}
MSABI void s_setTag(const uint8_t* graph, uint32_t tag, uint32_t value) { graph == g_graph ? Put(0, {kSetTag, tag, value}) : std::abort(); }
MSABI void s_setFloat(const uint8_t* graph, uint32_t var, float value) { graph == g_graph ? Put(0, {kSetFloat, var, Bits(value)}) : std::abort(); }
MSABI void s_tagPut(const uint8_t* tags, uint32_t tag, uint32_t value) { Put(0, {kPut, TagTarget(tags), tag, value}); }

struct PortEnv final : botstate::HitReactTagsEnv {
  bool HasJoint(const uint8_t* object, uint32_t joint) override { return Has(1, object, joint); }
  Mat4 JointMatrix(const uint8_t* object, uint32_t joint) override { return Joint(1, object, joint); }
  float MoverSpeed(const uint8_t* mover, Vec3* direction, float window, bool flag) override { return Speed(1, mover, direction, window, flag, 0); }
  uint8_t* Graph(const uint8_t* handle) override { return ::Graph(1, handle); }
  const uint8_t* PlayingInstance(const uint8_t* graph) override { return graph == g_graph ? (g.playing ? g_inst : nullptr) : (std::abort(), nullptr); }
  void EventQuery(uint8_t* query, const uint8_t* slot, const uint8_t* instance, float* time) override { Query(1, query, slot, instance, time); }
  uint32_t ChestFacingOverride(const uint8_t* payload) override {  // the event object's default index 0 without a payload body
    if (!payload) return g_values[0];
    Put(1, {kOverride, uint32_t((payload - g_payload[0]) / 0x20), uint32_t((payload - g_payload[0]) % 0x20)});
    return g_values[g.index];
  }
  void GraphSetTag(uint8_t* graph, uint32_t tag, uint32_t value) override { graph == g_graph ? Put(1, {kSetTag, tag, value}) : std::abort(); }
  void GraphSetFloat(uint8_t* graph, uint32_t var, float value) override { graph == g_graph ? Put(1, {kSetFloat, var, Bits(value)}) : std::abort(); }
  void TagSetPut(const uint8_t* tags, uint32_t tag, uint32_t value) override { Put(1, {kPut, TagTarget(tags), tag, value}); }
};

// A rotation with a translation; now and then an element at a sign gate.
Mat4 Matrix(Rng& r) {
  const Vec3 axis = r.unit();
  const float a = r.uni(-3.1f, 3.1f), c = std::cos(a), s = std::sin(a), t = 1.0f - c;
  Mat4 m{{{t * axis.x * axis.x + c, t * axis.x * axis.y + s * axis.z, t * axis.x * axis.z - s * axis.y, 0.0f},
          {t * axis.x * axis.y - s * axis.z, t * axis.y * axis.y + c, t * axis.y * axis.z + s * axis.x, 0.0f},
          {t * axis.x * axis.z + s * axis.y, t * axis.y * axis.z - s * axis.x, t * axis.z * axis.z + c, 0.0f},
          {r.uni(-2.0f, 2.0f), r.uni(0.0f, 2.0f), r.uni(-2.0f, 2.0f), 1.0f}}};
  if (r.chance(25)) m.r[2].y = r.gate() * (r.chance(50) ? 1.0f : -1.0f);
  if (r.chance(25)) m.r[1].z = r.gate() * (r.chance(50) ? 1.0f : -1.0f);
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x2b16f20, (const void*)&s_has);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_joint);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_graph);
  o.exe.patch_jump(0x32566c0, (const void*)&s_query);
  o.exe.patch_jump(0x20dd9b0, (const void*)&s_eventCtor);
  o.exe.patch_jump(0x20f4080, (const void*)&s_eventDefaults);
  o.exe.patch_jump(0x30a47d0, (const void*)&s_readToken);
  o.exe.patch_jump(0x30a38f0, (const void*)&s_eventRead);
  o.exe.patch_jump(0x28ce990, (const void*)&s_setTag);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_setFloat);
  o.exe.patch_jump(0x28f3b50, (const void*)&s_tagPut);
  // the tag value table [[0x9e9ba70] + 0x20] and the instance registry's entries [0xba9da60 + 0x2a0] are filled at run time in the game
  *reinterpret_cast<uint64_t*>(o.exe.base + 0x9e9ba70) = uint64_t(g_tableHead);
  Set<uint64_t>(g_tableHead, 0x20, uint64_t(g_values));
  *reinterpret_cast<uint64_t*>(o.exe.base + 0xba9da60 + 0x2a0) = uint64_t(g_entries);
  g_moverVt[0xd8 / 8] = uint64_t(&s_speed);
  Set<uint64_t>(g_mover, 0, uint64_t(g_moverVt));
  Set<uint64_t>(g_graph, 0x70 + 0xe0, uint64_t(g_handles));
  const auto jointOf = o.fn<MSABI uint32_t (*)(const uint8_t*)>(0x69acb0);
  const auto pose = o.fn<MSABI void (*)(const uint8_t*, uint32_t, uint32_t)>(0x69cb80);
  const auto direction = o.fn<MSABI void (*)(const uint8_t*, const Vec3*, const uint8_t*)>(0x69cfd0);
  const auto latest = o.fn<MSABI const uint8_t* (*)(const uint8_t*, uint32_t, float, float)>(0x32577b0);
  PortEnv env;
  long bad = 0, shown = 0, posed = 0, turned = 0, overridden = 0, style[2] = {}, facing[2] = {}, axis[2] = {}, dirs[4] = {}, fast = 0, onInstance = 0, found = 0;
  for (long i = 0; i < n; ++i) {
    for (auto& x : g_c) x = uint8_t(r.next());
    for (auto& x : g_obj) x = uint8_t(r.next());
    for (auto& x : g_inst) x = uint8_t(r.next());
    for (auto& x : g_config) x = uint8_t(r.next());
    g = {};
    // the component: its object slot, owner (with or without a mover), config, the instance's tag set
    const bool object = r.chance(93), mover = r.chance(80);
    Set<uint64_t>(g_c, 0x10, uint64_t(g_slot));
    Set<uint64_t>(g_slot, 0, object ? uint64_t(g_obj) : 0);
    Set<uint64_t>(g_c, 0x48, uint64_t(g_owner));
    Set<uint64_t>(g_owner, 0x98, mover ? uint64_t(g_mover) : 0);
    Set<uint64_t>(g_c, 0x310, r.chance(80) ? uint64_t(g_config) : 0);
    g_obj[0x5f] = r.chance(92) ? 0 : uint8_t(1 + r.u(255));
    const Vec3 forward = r.chance(8) ? Vec3{0.0f, 0.0f, 0.0f} : r.unit();
    Set<Vec3>(g_obj, 0x20, forward);
    Set<float>(g_obj, 0x78, r.chance(75) ? (r.chance(60) ? 1.0f : r.uni(0.5f, 2.0f)) : r.gate());
    // the joints: the spine anywhere, the head off it at a pitch around the 25 degrees under it, or straight over / under it
    g.has[0] = r.chance(92), g.has[1] = r.chance(88);
    g.joint[0] = Matrix(r), g.joint[1] = Matrix(r);
    {
      const float deg = r.chance(60) ? r.around(-25.0f, -90.0f, 90.0f) : r.uni(-90.0f, 90.0f), a = deg * 0.017453292f, yaw = r.uni(-3.2f, 3.2f), len = r.uni(0.05f, 1.0f);
      const float flat = r.chance(8) ? 0.0f : len * std::cos(a);
      Vec3 d{flat * std::sin(yaw), len * std::sin(a), flat * std::cos(yaw)};
      if (r.chance(6)) d.x = 0.0f;
      if (r.chance(6)) d.z = -0.0f;
      if (r.chance(3)) d.x = r.nan();
      const Vec4& sp = g.joint[0].r[3];
      g.joint[1].r[3] = {sp.x + d.x, sp.y + d.y, sp.z + d.z, 1.0f};
    }
    // the mover's answer: the speed around the pose tags' 3 .. 12 m/s along the forward and the direction tags' 2, 10 and 20 m/s
    g.dir = r.chance(25) ? forward : r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : r.unit();
    if (r.chance(30)) g.dir = {-g.dir.x, -g.dir.y, -g.dir.z};
    g.speed = r.chance(30) ? r.around(10.0f, 0.0f, 25.0f) : r.chance(30) ? r.around(3.0f, 0.0f, 14.0f) : r.chance(30) ? r.around(2.0f, 0.0f, 22.0f) : r.chance(50) ? r.around(20.0f, 0.0f, 30.0f) : r.around(12.0f, -5.0f, 14.0f);
    // the graph's playing instance through its handle and the registry
    const uint32_t slot = r.u(16), gen = 1 + r.u(100);
    g.playing = r.chance(85);
    g_handles[0] = g.playing ? (gen << 14) | slot : r.chance(40) ? 0 : r.chance(50) ? 0x80000007u : ((gen + 1) << 14) | slot;
    g_entries[slot] = {uint64_t(g_inst), 0, uint16_t(gen), 0};
    const float duration = r.uni(0.1f, 3.0f), phase = r.uni(0.0f, 1.0f);
    Set<float>(g_inst, 0x400, duration), Set<float>(g_inst, 0x3f4, phase);
    Set<uint32_t>(g_inst, 4, uint32_t(r.next()) & ~0x2000000u);
    if (r.chance(30)) Set<uint32_t>(g_inst, 4, Get<uint32_t>(g_inst, 4) | 0x2000000u);
    g_inst[0x36c] = r.chance(70) ? 0 : uint8_t(1 + r.u(255));
    Set<uint64_t>(g_inst, 0x50, uint64_t(g_tags));
    // the instance's events: the override, its clear and others at times round the instance's, some at the same time, some after it, now and then one before 0
    g.timeAfter = r.chance(70) ? duration * phase : r.uni(0.0f, 3.0f);
    g.events = int32_t(r.u(kEvents + 1));
    float last = r.chance(6) ? -0.05f : 0.0f;
    for (int k = 0; k < g.events; ++k) {
      const uint32_t type = r.chance(45) ? botstate::kChestFacingOverrideEvent : r.chance(60) ? botstate::kChestFacingClearOverrideEvent : uint32_t(r.next());
      Set<uint32_t>(g_payload[k], 0, uint32_t(r.next())), Set<uint32_t>(g_payload[k], 4, type);
      if (!r.chance(30)) last = r.chance(15) ? g.timeAfter : last + r.uni(0.0f, 0.8f);
      if (r.chance(2)) last = r.nan();
      Set<uint64_t>(g_records, size_t(k) * 0x20, uint64_t(g_payload[k]) | (r.chance(75) ? 1 : 0));
      Set<float>(g_records, size_t(k) * 0x20 + 8, last);
      if (last != last) last = 0.0f;
    }
    g.index = int32_t(r.u(kValues));
    for (auto& v : g_values) v = uint32_t(r.next());
    const uint32_t joint = r.chance(50) ? botstate::kJointSpine : uint32_t(r.next());
    const uint32_t motion = (uint32_t(r.next()) & ~0xffu) | (r.chance(35) ? 0 : 1 + r.u(255));
    Vec3 normal = r.unit();
    if (r.chance(35)) normal.y = r.around(r.chance(50) ? 0.9f : -0.9f, -1.0f, 1.0f);
    if (r.chance(15)) {  // across the forward: the South / North gate
      const Vec3 f = forward, k = r.unit();
      normal = {f.y * k.z - f.z * k.y, f.z * k.x - f.x * k.z, f.x * k.y - f.y * k.x};
    }
    const bool withInstance = r.chance(35);
    const float from = r.chance(60) ? 0.0f : r.uni(-0.2f, 1.5f), to = r.chance(50) ? g.timeAfter : r.uni(0.0f, 3.0f);
    const uint32_t type = r.chance(50) ? botstate::kChestFacingOverrideEvent : botstate::kChestFacingClearOverrideEvent;

    g_log[0].clear(), g_log[1].clear();
    const uint32_t wantJoint = jointOf(g_c), gotJoint = botstate::HitReactOrientationJoint(g_c);
    pose(g_c, joint, motion);
    botstate::HitReactPoseTags(g_c, joint, (motion & 0xff) != 0, env);
    g.hasCalls[0] = g.hasCalls[1] = 0;
    direction(g_c, &normal, withInstance ? g_inst : nullptr);
    botstate::HitReactDirectionTags(g_c, normal, withInstance ? g_inst : nullptr, env);
    alignas(8) uint8_t query[0x10];
    Set<uint64_t>(query, 0, uint64_t(g_records)), Set<uint64_t>(query, 8, uint64_t(uint32_t(g.events)));
    const uint8_t* wantEvent = latest(query, type, from, to);
    const uint8_t* gotEvent = botstate::LatestEvent(query, type, from, to);
    found += wantEvent != nullptr;

    static const size_t kWords[] = {0, 3, 3, 4, 1, 3, 3, 3, 3, 4};  // an entry's words by its Call
    for (size_t k = 0; k < g_log[0].size(); k += kWords[g_log[0][k]]) {
      const uint32_t* e = &g_log[0][k];
      const bool put = e[0] == kPut;
      const uint32_t tag = e[0] == kSetTag ? e[1] : put ? e[2] : 0, value = e[0] == kSetTag ? e[2] : put ? e[3] : 0;
      if (tag == botstate::kTagChestFacing) ++posed, ++facing[value == botstate::kChestFacingUp];
      if (tag == botstate::kTagZAxisFacing) ++axis[value == botstate::kZAxisTowardsHead];
      if (tag == botstate::kTagUprightStyle) ++style[value == botstate::kUpsideDown];
      if (tag == botstate::kTagDirection) ++dirs[value == botstate::kDirectionSouth ? 0 : value == botstate::kDirectionNorth ? 1 : value == botstate::kDirectionUp ? 2 : 3], onInstance += put;
      if (tag == botstate::kTagImpactSpeed) fast += value == botstate::kImpactSpeedFast;
      if (e[0] == kOverride) ++overridden;
      if (e[0] == kSpeed && e[2] == 1) ++turned;
    }
    if (wantJoint != gotJoint || wantEvent != gotEvent || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 5) {
        std::fprintf(stderr, "case %ld: joint orig %08x port %08x, event orig %p port %p\n", i, wantJoint, gotJoint, (const void*)wantEvent, (const void*)gotEvent);
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("hit react tags 0x69cb80 / 0x69cfd0 / 0x69acb0 / 0x32577b0: %ld cases, %ld mismatches\n", n, bad);
  std::printf("  pose tags set %ld times (the mover asked %ld): chest down / up %ld / %ld (overridden by an event %ld), z axis feet / head %ld / %ld, upright / upside down %ld / %ld\n", posed, turned,
              facing[0], facing[1], overridden, axis[0], axis[1], style[0], style[1]);
  std::printf("  direction South / North / Up / Down: %ld / %ld / %ld / %ld (on an instance's tags %ld), impact speed fast %ld; the latest event found %ld times\n", dirs[0], dirs[1], dirs[2],
              dirs[3], onInstance, fast, found);
  return bad ? 1 : 0;
}

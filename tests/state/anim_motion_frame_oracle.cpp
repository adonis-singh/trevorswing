// AnimMotionLocal/RollLandLocal phases 12c5ba0/12c62d0 against the executable; basis/rotation helpers stay native.
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "msm2/state_anim_motion.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
struct Rng {
  uint64_t s = 0x87ce149751;
  uint64_t next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ull; }
  float value() {
    static constexpr float edge[] = {0, -0.0f, 1, -1, INFINITY, -INFINITY, NAN, 1e-40f};
    const uint64_t n = next();
    return n % 12 == 0 ? edge[(n >> 16) % 8] : float(int(n >> 32)) * 0x1p-27f;
  }
} rng;
enum Call : uint32_t { Drop, Begin, Field, Send, Phase, Time, Since, Direction, TimeUpdate, UpdateSend, Current, Lookup };
struct Context {
  alignas(16) uint8_t driver[0x190]{}, graph[0x630]{}, cache[0x130]{}, actor[0x10]{}, clip[0x410]{};
  Mat4 matrix{};
  std::vector<uint8_t> log[2];
  bool drop;
  float distance, time, since;
  const uint8_t* base;
  uint8_t slots[3] = {0, 1, 2};
  uint32_t writes[2]{}, clocks[2]{}, phaseBMessages[2]{};
} c;
template<class T> void put(uint8_t* p, const T& v) { std::memcpy(p, &v, sizeof v); }
template<class T> T get(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
void bytes(int who, const void* p, size_t n) {
  const auto* b = static_cast<const uint8_t*>(p); c.log[who].insert(c.log[who].end(), b, b + n);
}
template<class T> void value(int who, const T& v) { bytes(who, &v, sizeof v); }
void call(int who, Call k) { value(who, uint32_t(k)); }
void need(bool b) { if (!b) std::abort(); }
void begin(int who, uint64_t type) { call(who, Begin); value(who, type); }
void field(int who, uint32_t hash, const void* v, uint32_t size) {
  call(who, Field); value(who, hash); value(who, size); bytes(who, v, size); ++c.writes[who];
}
constexpr uint32_t hashes[] = {0xcb86ef8f, 0xb37847ee, 0x7a248ff0};
MSABI bool nativeDrop(void* actor, float* distance, float* height, float a, float b) {
  need(actor == c.actor && a == 2 && b == 11.5f); call(1, Drop); *distance = c.distance; *height = 99; return c.drop;
}
MSABI void nativeBegin(uint8_t* buffer, uint32_t zero, uint32_t size) {
  need(zero == 0 && size == 0x20); begin(1, get<uint64_t>(buffer - 0x410));
}
MSABI const uint8_t* nativeField(void*, uint32_t hash) {
  for (int i = 0; i != 3; ++i) if (hash == hashes[i]) return &c.slots[i];
  std::abort();
}
MSABI void nativeSet(void*, uint32_t slot, const void* v, uint32_t size) {
  need(slot < 3); field(1, hashes[slot], v, size);
}
MSABI void nativeSend(void* driver, void*) { need(driver == c.driver); call(1, Send); }
MSABI void nativePhase(void* driver, void* type, uint32_t phase, float dt) {
  need(driver == c.driver && type == c.base + 0xb243260 && phase == 3); call(1, Phase); value(1, dt);
}
MSABI float nativeTime(void* driver) { need(driver == c.driver); call(1, Time); return c.time; }
MSABI float nativeSince(void* driver) { need(driver == c.driver); call(1, Since); return c.since; }
MSABI void nativeDirection(void*, void* actor, void* dir) { need(actor == c.actor && !dir); call(1, Direction); }
MSABI void nativeUpdateTime(void* driver, void*, float fallback) {
  need(driver == c.driver && fallback == .05f); call(1, TimeUpdate);
}
MSABI void nativeUpdateSend(void* driver, void*) { need(driver == c.driver); call(1, UpdateSend); ++c.phaseBMessages[1]; }
MSABI uint32_t* nativeCurrent(void* graph, uint32_t* h, uint32_t layer) {
  need(graph == c.graph + 0x70 && layer == 0); call(1, Current); *h = 123; return h;
}
MSABI const uint8_t* nativeLookup(void* registry, uint32_t h) {
  need(registry == c.base + 0xba9da60 && h == 123); call(1, Lookup); ++c.clocks[1]; return c.clip;
}
AnimMotionRoot root(uint32_t offset) {
  return {get<Quat>(c.graph + offset + 4), get<Vec3>(c.graph + offset + 0x14)};
}
struct Port final : AnimMotionFrameEnv {
  bool DropEdge(float* d) override { call(0, Drop); *d = c.distance; return c.drop; }
  const Mat4* ActorMatrix() override { return get<uint64_t>(c.actor) ? &c.matrix : nullptr; }
  AnimMotionRoot FrameRoot() override { return root(0x538); }
  AnimMotionRoot RootFromStart() override { return root(0x5b0); }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  void ClipClock(float* previous, float* phase, float* length) override {
    call(0, Current); call(0, Lookup); ++c.clocks[0];
    *previous = get<float>(c.clip + 0x3f0); *phase = get<float>(c.clip + 0x3f4); *length = get<float>(c.clip + 0x400);
  }
  void MessageBegin(uint64_t type) override { begin(0, type); }
  void MessageSet(uint32_t hash, const void* v, uint32_t size) override { field(0, hash, v, size); }
  void SendMessageA() override { call(0, Send); }
  void PhaseBegin(float dt) override { call(0, Phase); value(0, dt); }
  float TimeInState() override { call(0, Time); return c.time; }
  float TimeSinceMessage() override { call(0, Since); return c.since; }
  void UpdateDirection() override { call(0, Direction); }
  void UpdateTime() override { call(0, TimeUpdate); }
  void SendUpdate() override { call(0, UpdateSend); ++c.phaseBMessages[0]; }
} port;
}
int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get(); c.base = reinterpret_cast<const uint8_t*>(o.exe.base);
  // The file's a019980 is zero until MSM2's static initializer 294fa0 installs the actor fallback identity.
  o.fn<void(MSABI*)()>(0x294fa0)();
  const std::pair<uint32_t, const void*> patches[] = {
    {0xf0c660, (const void*)&nativeDrop}, {0x3133b60, (const void*)&nativeBegin},
    {0x3093b20, (const void*)&nativeField}, {0x3505730, (const void*)&nativeSet},
    {0x3678bf0, (const void*)&nativeSend}, {0x29ba030, (const void*)&nativePhase},
    {0x3673d70, (const void*)&nativeTime}, {0x3678de0, (const void*)&nativeSince},
    {0x3536d00, (const void*)&nativeDirection}, {0x3678d40, (const void*)&nativeUpdateTime},
    {0x3678e20, (const void*)&nativeUpdateSend}, {0x28d2480, (const void*)&nativeCurrent},
    {0x28b6720, (const void*)&nativeLookup},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  ts::Checker checker{"state_anim_motion_frame_oracle"};
  const int count = argc > 3 ? std::atoi(argv[3]) : 200000;
  uint32_t branches[4]{};
  uint32_t diagnostics = 0;
  for (int i = 0; i != count; ++i) {
    AnimMotionDriver d{};
    d.updateTag = 0x12345678654321ull; d.actionTag = 0x87654321234567ull;
    const int branch = i % 4; ++branches[branch];
    if (branch == 0) d.f140 = {rng.value(), rng.value(), rng.value()};
    if (branch == 0 || branch == 2) d.f14c = {rng.value(), rng.value(), rng.value()};
    if (branch == 3) d.f140 = {NAN, -0.0f, NAN}, d.f14c = {0, NAN, -0.0f};
    d.waitEnd = rng.next() & 1; d.f17d = rng.next() & 1; d.f17e = uint8_t(rng.next());
    c.matrix = {{{rng.value(), rng.value(), rng.value(), 0}, {rng.value(), rng.value(), rng.value(), 0},
                 {rng.value(), rng.value(), rng.value(), 0}, {rng.value(), rng.value(), rng.value(), 1}}};
    put(c.actor, rng.next() % 5 ? uint64_t(&c.matrix) : uint64_t(0));
    for (uint32_t off : {0x538u, 0x5b0u}) {
      put(c.graph + off + 4, Quat{rng.value(), rng.value(), rng.value(), rng.value()});
      put(c.graph + off + 0x14, Vec3{rng.value(), rng.value(), rng.value()});
    }
    c.graph[0xa0] = rng.next() & 1; c.graph[0xa8] = rng.next() & 1;
    put(c.clip + 0x3f0, rng.value()); put(c.clip + 0x3f4, rng.value()); put(c.clip + 0x400, rng.value());
    c.drop = rng.next() & 1;
    c.distance = i % 5 == 0 ? .4f : rng.value();
    c.time = i % 7 == 0 ? .005f : rng.value();
    c.since = i % 7 == 1 ? .15f : rng.value();
    const float dt = rng.value();
    std::memcpy(c.driver, &d, sizeof d);
    put(c.driver + 0x10, uint64_t(c.actor)); put(c.driver + 0x128, uint64_t(c.cache));
    put(c.cache + 0x50, uint64_t(c.graph));
    for (int phase = 0; phase != 2; ++phase) {
      c.log[0].clear(); c.log[1].clear();
      o.fn<void(MSABI*)(void*, float)>(phase ? 0x12c62d0 : 0x12c5ba0)(c.driver, dt);
      if (phase) AnimMotionPhaseB(d, dt, port); else AnimMotionPhaseA(d, dt, port);
      if (c.log[0] != c.log[1] && diagnostics++ < 3) {
        std::fprintf(stderr, "case%d phase%d branch%d wait%u drop%d distance%a, actor%d, scale%u dt%a\n",
                     i, phase, branch, d.waitEnd, c.drop, c.distance, bool(get<uint64_t>(c.actor)), d.f17d, dt);
        for (int who = 0; who != 2; ++who) {
          std::fprintf(stderr, "%s:", who ? "exe" : "port");
          for (uint8_t b : c.log[who]) std::fprintf(stderr, "%02x", b);
          std::fprintf(stderr, "\n");
        }
      }
      checker.eq_bytes(c.log[0], c.log[1], phase ? "phase B calls" : "phase A motion/calls", i);
      // Phases own no persistent writes; compare every driver byte, including its base and padding.
      AnimMotionDriver relocated = d;
      put(reinterpret_cast<uint8_t*>(&relocated) + 0x10, uint64_t(c.actor));
      put(reinterpret_cast<uint8_t*>(&relocated) + 0x128, uint64_t(c.cache));
      checker.eq_bytes({reinterpret_cast<const uint8_t*>(&relocated), sizeof relocated},
                       {c.driver, sizeof d}, "driver unchanged", i);
    }
  }
  std::fprintf(stderr, "%d cases; branches %u/%u/%u/%u; fields %u/%u, rescaled clocks %u/%u, updates %u/%u\n",
               count, branches[0], branches[1], branches[2], branches[3], c.writes[0], c.writes[1],
               c.clocks[0], c.clocks[1], c.phaseBMessages[0], c.phaseBMessages[1]);
  return checker.report();
}

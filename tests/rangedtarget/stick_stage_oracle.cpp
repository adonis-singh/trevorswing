// Oracle test of port/rangedtarget/stick_stage.cpp: stage 3 0x10e3bd0 (the move stick) from Spider-Man2.exe next to the port on random processors. The original's callees that
// reach into the engine (the stick reader 0x144e060, the button hold times 0x1056340, the actor lookup 0x28a8970, the actor position 0x378800, the clocks 0x34588b0 /
// 0x28a5340) are logging stubs patched into the executable, with answers derived from the case seed, the tag and the arguments; the hold timer helpers (0x3676910 /
// 0x3676890), the stick turn (0x10d9780) and the arithmetic run for real. The two image clock doubles (0xc10e6e0 / 0xc10e6f8) and the stick-turn class flag (0xb222651) are
// set per case. Compared: the whole processor image and the call logs. Usage: rangedtarget_stick_stage_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
constexpr int kActors = 4;
enum Tag : uint32_t { kStick = 1, kHold, kUnscaled, kActorOf, kActorClock, kPosition };
struct World {
  alignas(16) uint8_t actor[kActors][0x100], hero[0x100], cache[0x300], input[0x100], buttons[0x100];
  uint64_t seed;
  uint64_t base;
  Log log[2];
};
World w;

uint64_t Mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
uint64_t Ans(uint32_t tag, uint64_t a = 0, uint64_t b = 0) { return Mix(Mix(Mix(w.seed ^ tag) ^ a) ^ b); }
uint32_t Id(const void* p) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  if (!b) return 0;
  if (b >= w.actor[0] && b < w.actor[0] + sizeof w.actor) return 1 + uint32_t((b - w.actor[0]) / 0x100);
  if (b == w.hero) return 10;
  if (b == w.buttons) return 11;
  std::fprintf(stderr, "unknown object %p\n", p);
  std::abort();
}
template <class... A> void Log_(int s, uint32_t tag, A... args) {
  w.log[s].put(tag);
  (w.log[s].put(uint64_t(args)), ...);
}

Vec3 Stick(int s, const uint8_t* actor, float* mag, float* ang, uint32_t flag) {
  Log_(s, kStick, Id(actor), flag);
  Rng r(Ans(kStick, flag));
  *mag = r.chance(20) ? 0.0f : r.chance(15) ? 1.0f : r.f(0, 1, 4);
  *ang = r.f(-3.2f, 3.2f, 4);
  Log_(s, kStick, __builtin_bit_cast(uint32_t, *mag), __builtin_bit_cast(uint32_t, *ang));
  return r.chance(15) ? Vec3{0, 0, 0} : Vec3{r.f(-1, 1), r.f(-1, 1, 15), r.f(-1, 1)};
}
double Hold(int s, const uint8_t* buttons, uint32_t hash) {
  Log_(s, kHold, Id(buttons), hash);
  Rng r(Ans(kHold, hash));
  return r.chance(30) ? 0.0 : r.chance(40) ? r.uni(0.04f, 0.4f) : r.uni(0, 3);
}
float Unscaled(int s) {
  Log_(s, kUnscaled);
  return float(Ans(kUnscaled) % 1000) / 50.0f;
}
uint8_t* ActorOf(int s, uint32_t handle) {
  Log_(s, kActorOf, handle);
  const uint64_t h = Ans(kActorOf, handle);
  return (h & 3) == 0 ? nullptr : w.actor[(h >> 8) % kActors];
}
double ActorClock(int s, const uint8_t* actor) {
  Log_(s, kActorClock, Id(actor));
  return double(Ans(kActorClock, Id(actor)) % 1000) / 50.0;
}
const Vec3* Position(int s, const uint8_t* actor) {
  Log_(s, kPosition, Id(actor));
  return reinterpret_cast<const Vec3*>(actor + 0x80);
}

MSABI Vec3* s_stick(Vec3* out, const uint8_t* actor, float* mag, float* ang, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9, uint64_t a10, uint64_t a11, uint64_t a12,
                    uint64_t a13) {
  // the constant arguments of the stage's call
  if (uint8_t(a5) != 1 || uint32_t(a6) != 0 || uint32_t(a7) != 0x3dcccccd || a8 != 0 || uint32_t(a9) != 0x4453c00 || uint32_t(a10) != 0x73420c96 || uint8_t(a11) != 1 ||
      uint32_t(a13) != 0 || uint8_t(a12) > 1) {
    std::fprintf(stderr, "stick call arguments changed\n");
    std::abort();
  }
  *out = Stick(0, actor, mag, ang, uint8_t(a12));
  return out;
}
MSABI double s_hold(const uint8_t* buttons, uint32_t hash) { return Hold(0, buttons, hash); }
MSABI float s_unscaled() { return Unscaled(0); }
MSABI uint8_t* s_actorOf(const uint32_t* handle) { return ActorOf(0, *handle); }
MSABI double s_actorClock(const uint8_t* actor) { return ActorClock(0, actor); }
MSABI const Vec3* s_position(const uint8_t* actor) { return Position(0, actor); }

struct StickEngine : rt::Engine {
  rt::PickGlobals globals;
  Vec3 StickWorldDirection(uint64_t actor, float* mag, float* ang, bool flag) override { return Stick(1, reinterpret_cast<const uint8_t*>(actor), mag, ang, flag); }
  double ButtonHoldTime(uint64_t b, uint32_t hash) override { return Hold(1, reinterpret_cast<const uint8_t*>(b), hash); }
  float UnscaledClock() override { return Unscaled(1); }
  double ClockB() override { return get<double>(reinterpret_cast<const uint8_t*>(w.base + 0xc10e6f8)); }
  double GameClock() override { return get<double>(reinterpret_cast<const uint8_t*>(w.base + 0xc10e6e0)); }
  uint64_t ActorFromHandle(uint32_t h) override { return uint64_t(ActorOf(1, h)); }
  double ActorClock(uint64_t a) override { return ::ActorClock(1, reinterpret_cast<const uint8_t*>(a)); }
  Vec3 ActorPosition(uint64_t a) override { return *Position(1, reinterpret_cast<const uint8_t*>(a)); }
  uint32_t ComponentWord(uint64_t c, uint32_t off) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + off); }
  const rt::PickGlobals& Globals() override { return globals; }
};
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  w.base = o.exe.base;
  const std::pair<uint32_t, uint32_t> constants[] = {{0x52f7de8, 0x3dcccccd}, {0x53059a8, 0x3f666666}, {0x53059a0, 0x3e4ccccd}, {0x52f9bf0, 0x41c80000}, {0x52f7df0, 0x3f000000},
                                                      {0x5311d7c, 0x3f34fdf4}, {0x52f9be8, 0x40a00000}, {0x542e1c8, 0xa0000000}, {0x542e1cc, 0x3fa99999}, {0x542e1d0, 0x60000000},
                                                      {0x542e1d4, 0x3fd66666}, {0x5326520, 0}, {0x5326524, 0x3fe00000}, {0x52fb640, 0}, {0x52fb644, 0x3ff00000}, {0x52f5cb8, 0x3f800000}};
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  for (auto [rva, bits] : constants)
    if (get<uint32_t>(image + rva) != bits) {
      std::fprintf(stderr, "constant at 0x%x is %08x, not %08x\n", rva, get<uint32_t>(image + rva), bits);
      return 2;
    }
  o.exe.patch_jump(0x144e060, (const void*)&s_stick);
  o.exe.patch_jump(0x1056340, (const void*)&s_hold);
  o.exe.patch_jump(0x34588b0, (const void*)&s_unscaled);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actorOf);
  o.exe.patch_jump(0x28a5340, (const void*)&s_actorClock);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  const auto original = o.fn<MSABI void (*)(uint8_t*, float)>(0x10e3bd0);
  uint8_t& turnFlag = o.exe.ref<uint8_t>(0xb222651);
  StickEngine engine;
  Scene& scene = *new Scene;
  Tally t{"stage 3 stick 0x10e3bd0"};
  long held = 0, turning = 0, neutral = 0, latched = 0;
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, 4);
    uint8_t* p = scene.proc[0];
    w.seed = r.next();
    for (auto& a : w.actor) {
      for (size_t b = 0; b < sizeof a; b += 8) put<uint64_t>(a + b, r.next());
      put<Vec3>(a + 0x80, {r.f(-8, 8), r.f(-4, 4), r.f(-8, 8)});
      if (r.chance(15)) put<Vec3>(a + 0x80, get<Vec3>(p + 0x9ef0));
    }
    for (size_t b = 0; b < sizeof w.cache; b += 8) put<uint64_t>(w.cache + b, r.next());
    put64(w.cache + 0x68, w.buttons);
    put64(w.cache + 0x1a8, w.input);
    for (size_t b = 0; b < sizeof w.input; b += 8) put<uint64_t>(w.input + b, r.next());
    put64(p + 0x48, w.cache);
    put64(p + 0x10, w.hero);
    put<float>(scene.cfg + 0x100, r.chance(10) ? 0.0f : r.f(0, 2, 6));
    // the hold timer: state, previous state, flags (which clock), the stamp, the handle of the actor whose clock it may read
    uint8_t* timer = p + 0x9fe0;
    timer[0] = uint8_t(r.chance(85) ? r.u(3) : r.next());
    timer[1] = uint8_t(r.next());
    timer[2] = uint8_t(r.chance(40) ? 0 : r.next() & 0xf);
    put<float>(timer + 4, r.chance(50) ? 0.0f : r.uni(0, 20));
    put<uint32_t>(timer + 8, r.u(8));
    const double now = r.uni(0, 20);
    o.exe.ref<double>(0xc10e6e0) = now;
    o.exe.ref<double>(0xc10e6f8) = r.chance(50) ? now : r.uni(0, 20);
    if (r.chance(30)) put<float>(timer + 4, float(now));
    turnFlag = r.chance(60);
    engine.globals.stickTurnEnabled = turnFlag;
    p[0x9fd8] = uint8_t(r.chance(30) ? r.next() : r.next() & ~1);
    p[0x1000c] = uint8_t(r.next());
    put<uint32_t>(p + 0x9fa0, r.u(8));
    for (size_t o2 : {0x9fec, 0x9ff0, 0x9ff4, 0x9ff8}) put<float>(p + o2, r.f(-1, 1, 6));
    put<float>(p + 0x9fec, r.f(0, 1, 6));
    put<float>(p + 0x9f94, r.chance(15) ? 0.0f : r.f(0, 12, 6));
    for (size_t o2 : {0x9f88, 0x9f8c, 0x9f90}) put<float>(p + o2, r.f(-1, 1, 6));
    for (size_t o2 : {0x9ee0, 0x9ee4, 0x9ee8, 0x9f20, 0x9f24, 0x9f28}) put<float>(p + o2, r.f(-1, 1, 6));
    put<double>(p + 0xa000, r.chance(50) ? now - r.uni(0, 2) : r.uni(0, 20));
    for (size_t o2 : {0xa008, 0xa00c, 0xa010, 0xa014, 0xa018, 0xa01c}) put<float>(p + o2, r.chance(20) ? 0.0f : r.f(-1, 1, 6));
    std::memcpy(scene.proc[1], p, rt::kProcessorSize);
    const uint64_t latchedBefore = get<uint64_t>(p + 0xa058);
    w.log[0].clear(), w.log[1].clear();
    original(scene.proc[0], 0.0f);
    rt::StickStage(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    held += scene.proc[0][0x9fe0] == 1;
    turning += scene.proc[0][0x9fe0] == 2;
    neutral += scene.proc[0][0x9fe0] == 0;
    latched += get<uint64_t>(scene.proc[0] + 0xa058) != latchedBefore;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || w.log[0].v != w.log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 12;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (w.log[0].v != w.log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", w.log[0].v.size(), w.log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  final timer state: %ld held, %ld turning, %ld neutral; %ld cases latched a velocity direction\n", held, turning, neutral, latched);
  return t.bad ? 1 : 0;
}

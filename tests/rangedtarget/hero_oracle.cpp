// Oracle test of port/rangedtarget/hero.cpp: stage 1 0x10d99a0 (the hero's frame) from Spider-Man2.exe next to the port, on random processors and a fake hero world:
// the HeroPointerCache (processor +0x48) points at fake objects (arena blocks with a vtable at +0) whose every method / helper the original calls is a logging stub
// patched into the executable (the hash-derived answers depend only on the case seed, the call's tag and its arguments, so both sides get the same values). The port's
// Engine answers the same calls and writes the same log. Pure arithmetic (MatToQuat, NegElevation, Entity_WorldBounds) runs for real in the original.
// Compared: the whole processor image and the call logs. Usage: rangedtarget_hero_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
constexpr int kBlocks = 24, kActors = 6, kXf = 6, kCfg = 4, kMat = 4, kCam = 4;
enum Tag : uint32_t { kUserCfg = 1, kState, kAimSet, kButtons, kQueries, kHeld, kMacro, kCamFlag, kCamFloat, kCamMatrix, kCamId, kCamObj, kIsA, kStateTime, kProbe, kVelocity,
                      kTransFlag, kAimCur, kAimActor, kFind, kIgnore, kActive, kEntry40 };

struct HeroWorld {
  alignas(16) uint8_t block[kBlocks][0x800];
  alignas(16) uint8_t actor[kActors][0x100], xf[kXf][0x100], cfg[kCfg][0x200], mat[kMat][0x40], cam[kCam][0x100], cache[0x400];
  uint64_t vtable[0x40];
  uint64_t seed;
  int heldPct, macroPct;
  uint64_t base;
  Log log[2];
};
HeroWorld w;

uint64_t Mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
uint64_t Ans(uint32_t tag, uint64_t a = 0, uint64_t b = 0) { return Mix(Mix(Mix(w.seed ^ tag) ^ a) ^ b); }
float FloatAns(uint32_t tag, uint64_t a = 0, uint64_t b = 0) {
  Rng r(Ans(tag, a, b));
  return r.f(-2, 2, 8);
}
// An id for any fake object: 1 + its index in the arrays (0 for null).
uint32_t Id(const void* p) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  if (!b) return 0;
  const auto in = [&](const uint8_t* lo, size_t size, size_t n, uint32_t first) -> int {
    return b >= lo && b < lo + size * n ? int(first + (b - lo) / size) : -1;
  };
  int i;
  if ((i = in(w.block[0], 0x800, kBlocks, 1)) >= 0) return uint32_t(i);
  if ((i = in(w.actor[0], 0x100, kActors, 100)) >= 0) return uint32_t(i);
  if ((i = in(w.xf[0], 0x100, kXf, 200)) >= 0) return uint32_t(i);
  if ((i = in(w.cfg[0], 0x200, kCfg, 300)) >= 0) return uint32_t(i);
  if ((i = in(w.mat[0], 0x40, kMat, 400)) >= 0) return uint32_t(i);
  if ((i = in(w.cam[0], 0x100, kCam, 500)) >= 0) return uint32_t(i);
  std::fprintf(stderr, "unknown object %p\n", p);
  std::abort();
}
uint8_t* BlockAns(uint32_t tag, uint64_t a, bool maybeNull) {
  const uint64_t h = Ans(tag, a);
  return maybeNull && (h & 3) == 0 ? nullptr : w.block[(h >> 8) % kBlocks];
}
uint8_t* ActorAns(uint32_t tag, uint64_t a) {
  const uint64_t h = Ans(tag, a);
  return (h & 3) == 0 ? nullptr : w.actor[(h >> 8) % kActors];
}
uint32_t ActorHandleOf(const uint8_t* a) { return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu); }

// The answers (shared by both sides); `s` is the side whose log gets the call.
template <class... A> void Log_(int s, uint32_t tag, A... args) {
  w.log[s].put(tag);
  (w.log[s].put(uint64_t(args)), ...);
}
uint8_t* UserCfg(int s, const uint8_t* src) {
  Log_(s, kUserCfg, Id(src));
  const uint64_t h = Ans(kUserCfg, Id(src));
  return (h & 3) == 0 ? nullptr : w.cfg[(h >> 8) % kCfg];
}
uint8_t* StateOf(int s, const uint8_t* slot) {
  Log_(s, kState, Id(slot));
  return BlockAns(kState, Id(slot), true);
}
uint64_t AimSet(int s, const uint8_t* aim) {
  Log_(s, kAimSet, Id(aim));
  return Ans(kAimSet, Id(aim)) & ~uint64_t(0xf);
}
uint8_t* Buttons(int s, const uint8_t* tm) {
  Log_(s, kButtons, Id(tm));
  return BlockAns(kButtons, Id(tm), false);
}
uint32_t Queries(int s, const uint8_t* q) {
  Log_(s, kQueries, Id(q));
  return uint32_t(Ans(kQueries, Id(q)) % 4);
}
bool Held(int s, const uint8_t* b, uint32_t id) {
  Log_(s, kHeld, Id(b), id);
  return int(Ans(kHeld, Id(b), id) % 100) < w.heldPct;
}
bool Macro(int s, const uint8_t* m, uint32_t mask) {
  Log_(s, kMacro, Id(m), mask);
  return int(Ans(kMacro, Id(m), mask) % 100) < w.macroPct;
}
bool CamFlag(int s, const uint8_t* c, uint32_t arg) {
  Log_(s, kCamFlag, Id(c), arg);
  return Ans(kCamFlag, Id(c)) & 1;
}
float CamFloat(int s, const uint8_t* c) {
  Log_(s, kCamFloat, Id(c));
  return FloatAns(kCamFloat, Id(c));
}
const uint8_t* CamMatrix(int s, const uint8_t* c) {
  Log_(s, kCamMatrix, Id(c));
  return w.mat[Ans(kCamMatrix, Id(c)) % kMat];
}
uint32_t CamId(int s, const uint8_t* c) {
  Log_(s, kCamId, Id(c));
  return uint32_t(Ans(kCamId, Id(c)) % 8);
}
const uint8_t* CamObj(int s, uint32_t id) {
  Log_(s, kCamObj, id);
  return id >= 5 ? nullptr : w.cam[id % kCam];
}
bool IsA(int s, const uint8_t* state, uint32_t cls) {
  Log_(s, kIsA, Id(state), cls);
  return Ans(kIsA, Id(state), cls) % 3 != 0;
}
float StateTime(int s, const uint8_t* state) {
  Log_(s, kStateTime, Id(state));
  const uint64_t h = Ans(kStateTime, Id(state));
  Rng r(h);
  return r.chance(50) ? 0.25f : r.f(0, 1, 6);
}
uint32_t Probe(int s, const uint8_t* input, uint32_t second) {
  Log_(s, kProbe, Id(input), second);
  return uint32_t(Ans(kProbe, Id(input), second));
}
float Velocity(int s, const uint8_t* m, float* out, float window, uint32_t a, uint32_t b) {
  Log_(s, kVelocity, Id(m), __builtin_bit_cast(uint32_t, window), a, b);
  for (int k = 0; k < 3; ++k) out[k] = FloatAns(kVelocity, Id(m), uint64_t(k));
  return FloatAns(kVelocity, Id(m), 9);
}
bool TransFlag(int s, const uint8_t* tm) {
  Log_(s, kTransFlag, Id(tm));
  return Ans(kTransFlag, Id(tm)) & 1;
}
uint64_t AimCur(int s, const uint8_t* aim) {
  Log_(s, kAimCur, Id(aim));
  return Ans(kAimCur, Id(aim));
}
uint8_t* AimActor(int s, const uint8_t* aim, uint32_t arg) {
  Log_(s, kAimActor, Id(aim), arg);
  return ActorAns(kAimActor, Id(aim));
}
const uint8_t* Find(int s, const uint8_t* actor, uint32_t cls) {
  Log_(s, kFind, Id(actor), cls);
  return Ans(kFind, Id(actor), cls) % 3 == 0 ? nullptr : w.block[Ans(kFind, Id(actor), cls) % kBlocks];
}
bool Ignore(int s) {
  Log_(s, kIgnore);
  return Ans(kIgnore) & 1;
}
bool Active(int s, const uint8_t* actor, uint32_t arg) {
  Log_(s, kActive, Id(actor), arg);
  return Ans(kActive, Id(actor)) & 1;
}
void Entry40(int s, uint8_t* out) {
  Log_(s, kEntry40);
  put<uint64_t>(out, Ans(kEntry40, 1));
  put<uint32_t>(out + 8, uint32_t(Ans(kEntry40, 2)));
}

// ---- the original's side
MSABI const uint8_t* s_userCfg(const uint8_t* src) { return UserCfg(0, src); }
MSABI const uint8_t* s_state(const uint8_t* slot) { return StateOf(0, slot); }
MSABI uint64_t s_aimSet(const uint8_t* aim) { return AimSet(0, aim); }
MSABI const uint8_t* s_buttons(const uint8_t* tm) { return Buttons(0, tm); }
MSABI uint32_t s_queries(const uint8_t* q) { return Queries(0, q); }
MSABI uint8_t v_held(const uint8_t* self, uint32_t id) { return Held(0, self, id); }
MSABI uint8_t v_macro(const uint8_t* self, uint32_t mask) { return Macro(0, self, mask); }
MSABI uint8_t s_camFlag(const uint8_t* c, uint64_t arg) { return CamFlag(0, c, uint8_t(arg)); }
MSABI float v_camFloat(const uint8_t* self) { return CamFloat(0, self); }
MSABI const uint8_t* v_camMatrix(const uint8_t* self, float*) { return CamMatrix(0, self); }
MSABI uint32_t v_camId(const uint8_t* self) { return CamId(0, self); }
MSABI const uint8_t* s_camObj(const uint8_t* table, uint32_t id) {
  if (uint64_t(table) != w.base + 0xc0b50e0) std::abort();
  return CamObj(0, id);
}
MSABI const uint8_t* v_class(const uint8_t* self) { return self; }  // vf 0x48: the class stands for the state itself
MSABI uint8_t s_isA(const uint8_t* state, const uint8_t* cls) { return IsA(0, state, uint32_t(uint64_t(cls) - w.base)); }
MSABI float s_stateTime(const uint8_t* state) { return StateTime(0, state); }
MSABI const uint32_t* s_probe(const uint8_t* input, uint32_t* out, uint64_t second) {
  *out = Probe(0, input, uint8_t(second));
  return out;
}
MSABI float v_velocity(const uint8_t* self, float* out, float window, uint64_t a, uint64_t b) { return Velocity(0, self, out, window, uint8_t(a), uint8_t(b)); }
MSABI uint8_t s_transFlag(const uint8_t* tm) { return TransFlag(0, tm); }
MSABI uint64_t s_aimCur(const uint8_t* aim) { return AimCur(0, aim); }
MSABI const uint8_t* s_aimActor(const uint8_t* aim, uint64_t arg) { return AimActor(0, aim, uint32_t(arg)); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const uint8_t* cls) { return Find(0, p - 0x58, uint32_t(uint64_t(cls) - w.base)); }
MSABI const uint8_t* s_findFast(const uint8_t* p, const uint8_t* cls) { return Find(0, p - 0x80, uint32_t(uint64_t(cls) - w.base)); }
MSABI uint8_t s_ignore(const uint8_t* holder) {
  if (uint64_t(holder) != w.base + 0x99eeec0) std::abort();
  return Ignore(0);
}
MSABI uint8_t s_active(const uint8_t* actor, uint64_t arg) { return Active(0, actor, uint8_t(arg)); }
MSABI uint8_t* s_entry40(const uint8_t* table, uint8_t* out, uint32_t key) {
  if (uint64_t(table) != w.base + 0xc0bd340 || key != 40) std::abort();
  Entry40(0, out);
  return out;
}

// ---- the port's side
struct HeroEngine : rt::Engine {
  const uint8_t* UserConfigOf(uint64_t src) override { return UserCfg(1, reinterpret_cast<const uint8_t*>(src)); }
  const uint8_t* DefaultUserConfig() override { return reinterpret_cast<const uint8_t*>(w.base + 0xb222660); }
  uint64_t CurrentState(uint64_t tm) override { return uint64_t(StateOf(1, reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(tm) + 0x50)))); }
  uint64_t AimSet(uint64_t aim) override { return ::AimSet(1, reinterpret_cast<const uint8_t*>(aim)); }
  uint64_t AimCurrent(uint64_t aim) override { return AimCur(1, reinterpret_cast<const uint8_t*>(aim)); }
  uint64_t AimActor(uint64_t aim) override { return uint64_t(::AimActor(1, reinterpret_cast<const uint8_t*>(aim), 0)); }
  uint64_t AbilityLockOf(uint64_t tm) override { return uint64_t(Buttons(1, reinterpret_cast<const uint8_t*>(tm))); }
  uint32_t HeroQueryCount(uint64_t q) override { return Queries(1, reinterpret_cast<const uint8_t*>(q)); }
  bool AbilityLocked(uint64_t b, uint32_t id) override { return Held(1, reinterpret_cast<const uint8_t*>(b), id); }
  bool MacroBits(uint64_t m, uint32_t mask) override { return Macro(1, reinterpret_cast<const uint8_t*>(m), mask); }
  bool CameraFlag(uint64_t c) override { return CamFlag(1, reinterpret_cast<const uint8_t*>(c), 0); }
  float CameraFloat(uint64_t c) override { return CamFloat(1, reinterpret_cast<const uint8_t*>(c)); }
  const uint8_t* CameraMatrix(uint64_t c) override { return CamMatrix(1, reinterpret_cast<const uint8_t*>(c)); }
  uint32_t CameraId(uint64_t c) override { return CamId(1, reinterpret_cast<const uint8_t*>(c)); }
  const uint8_t* CameraObject(uint32_t id) override { return CamObj(1, id); }
  bool StateIsA(uint64_t state, uint32_t cls) override { return IsA(1, reinterpret_cast<const uint8_t*>(state), cls); }
  float StateTime(uint64_t state) override { return ::StateTime(1, reinterpret_cast<const uint8_t*>(state)); }
  double GameClock() override { return get<double>(reinterpret_cast<const uint8_t*>(w.base + 0xc10e6e0)); }
  const uint8_t* DefaultTransform() override { return reinterpret_cast<const uint8_t*>(w.base + 0xa019980); }
  uint32_t InputProbe(uint64_t input, bool second) override { return Probe(1, reinterpret_cast<const uint8_t*>(input), second); }
  float MoverVelocity(uint64_t m, Vec3* out) override {
    float v[3];
    const float f = Velocity(1, reinterpret_cast<const uint8_t*>(m), v, __builtin_bit_cast(float, 0x3e087fccu), 1, 0);
    *out = {v[0], v[1], v[2]};
    return f;
  }
  bool TransitionFlag(uint64_t tm) override { return TransFlag(1, reinterpret_cast<const uint8_t*>(tm)); }
  bool IgnoreViewCollision() override { return Ignore(1); }
  bool ActorActive(uint64_t actor) override { return Active(1, reinterpret_cast<const uint8_t*>(actor), 0); }
  rt::PoseEntry TableEntry40() override {
    uint8_t out[16];
    Entry40(1, out);
    return {get<uint64_t>(out), get<uint32_t>(out + 8)};
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override { return uint64_t(Find(1, reinterpret_cast<const uint8_t*>(actor), cls)); }
  uint32_t ActorHandle(uint64_t actor) override { return ActorHandleOf(reinterpret_cast<const uint8_t*>(actor)); }
  const uint8_t* ActorTransform(uint64_t actor) override { return reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(actor))); }
  uint32_t ComponentWord(uint64_t c, uint32_t off) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + off); }
};

// The stubs that need a vtable: slot offsets 0x48 class, 0x60 macro bits, 0x70 button held, 0x80 camera matrix, 0xb8 camera float, 0xd8 velocity, 0xf0 camera id.
void SetVtable() {
  w.vtable[0x48 / 8] = uint64_t(&v_class);
  w.vtable[0x60 / 8] = uint64_t(&v_macro);
  w.vtable[0x70 / 8] = uint64_t(&v_held);
  w.vtable[0x80 / 8] = uint64_t(&v_camMatrix);
  w.vtable[0xb8 / 8] = uint64_t(&v_camFloat);
  w.vtable[0xd8 / 8] = uint64_t(&v_velocity);
  w.vtable[0xf0 / 8] = uint64_t(&v_camId);
}

void RandomMatrix(Rng& r, uint8_t* m) {
  if (r.chance(75)) {  // a believable rotation (axis-angle) with a position row
    const Vec3 a = Scene::DirectionOf(r);
    const float ang = r.f(-3.2f, 3.2f);
    const float c = std::cos(ang), s = std::sin(ang);
    float len = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    if (!(len > 0)) len = 1;
    const float x = a.x / len, y = a.y / len, z = a.z / len;
    const float R[9] = {c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s, y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s,
                        z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)};
    for (int k = 0; k < 9; ++k) put<float>(m + 16 * (k / 3) + 4 * (k % 3), R[k]);
    for (int k = 0; k < 4; ++k) put<float>(m + 16 * k + 12, k == 3 ? 1.0f : 0.0f);
    for (int k = 0; k < 3; ++k) put<float>(m + 0x30 + 4 * k, r.f(-30, 30));
    if (r.chance(15)) put<float>(m + 0x28, r.f(-1, 1, 25));  // sometimes a vertical camera (the forward's XZ vanishes)
    if (r.chance(10)) put<float>(m + 0x20, 0.0f), put<float>(m + 0x28, 0.0f);
  } else {
    for (size_t o = 0; o < 0x40; o += 4) put<float>(m + o, r.f(-1, 1, 15));
  }
}

void RandomHeroWorld(Rng& r, Scene& scene) {
  w.seed = r.next();
  const int heldChoice[] = {0, 50, 95, 100, 100};
  w.heldPct = heldChoice[r.u(5)];
  w.macroPct = int(r.u(101));
  for (auto& b : w.block) {
    for (size_t o = 0; o < sizeof b; o += 8) put<uint64_t>(b + o, r.next());
    put<uint64_t>(b, uint64_t(w.vtable));
    put<uint64_t>(b + 0x50, uint64_t(w.block[r.u(kBlocks)]));
    put<uint32_t>(b + 0x68, r.u(5));
    put<uint32_t>(b + 0x48, r.chance(50) ? r.u(5) : uint32_t(r.next()));
    put<float>(b + 0x6dc, r.f(-2, 2, 15));
  }
  for (auto& c : w.cfg)
    for (size_t o = 0; o < sizeof c; o += 8) put<uint64_t>(c + o, r.next());
  for (auto& a : w.actor) {
    for (size_t o = 0; o < sizeof a; o += 8) put<uint64_t>(a + o, r.next());
    put<uint64_t>(a, r.chance(80) ? uint64_t(w.xf[r.u(kXf)]) : 0);
  }
  for (auto& x : w.xf) {
    for (size_t o = 0; o < 0x100; o += 4) put<float>(x + o, r.f(-3, 3, 6));
    for (size_t o : {0x70, 0x74, 0x78}) put<float>(x + o, r.chance(80) ? r.f(0.5f, 2) : r.f(-3, 3, 30));
  }
  for (auto& m : w.mat) RandomMatrix(r, m);
  for (auto& c : w.cam)
    for (size_t o = 0; o < sizeof c; o += 8) put<uint64_t>(c + o, r.next());
  // the cache: pointers to fake objects, as MSM2's components would be
  for (size_t o = 0; o < sizeof w.cache; o += 8) put<uint64_t>(w.cache + o, uint64_t(w.block[r.u(kBlocks)]));
  put<uint64_t>(w.cache + 0x80, r.chance(25) ? 0 : uint64_t(w.block[r.u(kBlocks)]));
  uint8_t* p = scene.proc[0];
  put64(p + 0x48, w.cache);
  put64(p + 0x10, w.actor[0]);
  w.actor[0][0] = 0;
  put<uint64_t>(w.actor[0], r.chance(80) ? uint64_t(w.xf[r.u(kXf)]) : 0);
  for (size_t o : {0x9ed0, 0x9ed4, 0x9ed8, 0x9ef0, 0x9ef4, 0x9ef8}) put<float>(p + o, r.f(-20, 20, 8));
  p[0x9fd8] = uint8_t(r.next()), p[0x9fd9] = uint8_t(r.next()), p[0x9fda] = uint8_t(r.next());
  // the global double and the other image globals
  w.base = ts::Oracle::get().exe.base;
  ts::Oracle::get().exe.ref<double>(0xc10e6e0) = r.chance(20) ? 0.0 : r.uni(0, 50);
  std::memcpy(scene.proc[1], p, rt::kProcessorSize);
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  w.base = o.exe.base;
  SetVtable();
  const std::pair<uint32_t, uint32_t> constants[] = {{0x542e088, 0x13}, {0x542e08c, 0x26}, {0x542e090, 0x2f}, {0x542e094, 0x30}, {0x542e098, 0x31}, {0x542e09c, 0x33},
                                                      {0x542e0a0, 0x34}, {0x542e0a4, 0x42}, {0x52f91cc, 0x3f400000}, {0x5326b14, 0x3fe00000}, {0x52f8510, 0x3e800000},
                                                      {0x53a7a40, 0x3e087fcc}, {0x52f5cb8, 0x3f800000}};
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  for (auto [rva, bits] : constants)
    if (get<uint32_t>(image + rva) != bits) {
      std::fprintf(stderr, "constant at 0x%x is %08x, not %08x\n", rva, get<uint32_t>(image + rva), bits);
      return 2;
    }
  o.exe.patch_jump(0x107df10, (const void*)&s_userCfg);
  o.exe.patch_jump(0x3674340, (const void*)&s_state);
  o.exe.patch_jump(0x1045390, (const void*)&s_aimSet);
  o.exe.patch_jump(0x1137b90, (const void*)&s_buttons);
  o.exe.patch_jump(0x1069280, (const void*)&s_queries);
  o.exe.patch_jump(0x105e100, (const void*)&s_camFlag);
  o.exe.patch_jump(0x2c97530, (const void*)&s_camObj);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x3673d70, (const void*)&s_stateTime);
  o.exe.patch_jump(0xf27050, (const void*)&s_probe);
  o.exe.patch_jump(0x11389b0, (const void*)&s_transFlag);
  o.exe.patch_jump(0x1047c70, (const void*)&s_aimCur);
  o.exe.patch_jump(0x1048650, (const void*)&s_aimActor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x160d3e0, (const void*)&s_ignore);
  o.exe.patch_jump(0x3362cb0, (const void*)&s_active);
  o.exe.patch_jump(0x2ce9b60, (const void*)&s_entry40);
  const auto original = o.fn<MSABI void (*)(uint8_t*)>(0x10d99a0);
  HeroEngine engine;
  Scene& scene = *new Scene;
  Tally t{"stage 1 hero 0x10d99a0"};
  long ran = 0, state = 0, vertical = 0;
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, 4);
    RandomHeroWorld(r, scene);
    w.log[0].clear(), w.log[1].clear();
    original(scene.proc[0]);
    rt::GatherHero(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    ran += (scene.proc[0][0x9fda] & 8) != 0;
    state += (scene.proc[0][0x9fd8] & 0x60) != 0;
    vertical += (scene.proc[0][0x9f54 + 8] == 0) && (get<uint32_t>(scene.proc[0] + 0x9f5c) == 0);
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
  std::printf("  %ld cases ran the pipeline's gather (bit 3), %ld set a state bit (5 / 6), %ld zero camera forwards\n", ran, state, vertical);
  return t.bad ? 1 : 0;
}

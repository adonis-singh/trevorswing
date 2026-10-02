// Oracle test of HeroStateLedgeVault (port/state/ledge_vault.cpp: processor OnEnter, OnExit and batch, driver
// OnEnter, batches A and B, CheckTransitions and OnExit) on random states, requests and callee answers. The
// originals run from Spider-Man2.exe with BasisFromDirection 0x311d2f0 real; every other callee is a logging stub.
// Compares call logs, results and the processor, driver, mover and camera bytes. Needs the game files.
// Usage: state_ledge_vault_oracle [recordings testset [cases]] (ctest passes the first two)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_ledge_vault.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

// No denormals: the game runs with flush-to-zero, so the values it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(3) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t {
  kPathEnter, kRequest, kEvent, kClipLen, kHandle, kMessage, kPathExit, kBaseUpdate, kLayerTime, kRootDelta, kMove,
  kDBaseEnter, kDUpdateA, kDUpdateB, kGroundJump, kRun, kAttitude, kIdle, kDBaseExit, kCount
};

constexpr uint32_t kEvents[] = {0x3bff28c9, 0xafea2dde, 0x3425fd39};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  float events[3], clipLen, layerTime;
  Vec3 rest;
  uint32_t handle;
  bool gj, run, idle;
  const void* tmVt[0x60] = {};
  alignas(16) uint8_t cache[0x300] = {}, holder[8] = {}, graph[0x600] = {}, mover[0x780] = {}, cam[0x200] = {},
                      tm[8] = {}, attitude[0x90] = {};
  alignas(16) Mat4 actor;
  alignas(16) LedgeRef ledge;
  const uint8_t* base = nullptr;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
float event(uint32_t hash) {
  for (int i = 0; i < 3; i++)
    if (kEvents[i] == hash) return c.events[i];
  return -1.0f;
}

// ---- stubs (the original's callees) ----
MSABI void s_pathEnter(void*, const void* d) { call(1, kPathEnter), put_bytes(1, d, sizeof(LedgeVaultData)); }
MSABI void* s_request(void* g, void* out, uint32_t anim, uint64_t a4, float a5, uint64_t a6) {
  call(1, kRequest), val(1, uint8_t(g == c.graph)), val(1, anim), val(1, a4), val(1, a5), val(1, a6);
  return out;
}
MSABI float s_event(void* at, uint32_t hash, uint32_t z) {
  call(1, kEvent), val(1, uint8_t(at == c.holder)), val(1, hash), val(1, z);
  return event(hash);
}
MSABI float s_clipLen(void* g, uint32_t layer) {
  call(1, kClipLen), val(1, uint8_t(g == c.graph)), val(1, layer);
  return c.clipLen;
}
MSABI uint32_t* s_handle(void*, uint32_t* out) {
  call(1, kHandle);
  *out = c.handle;
  return out;
}
MSABI void s_message(void* bus, uint32_t hash, uint32_t h, const uint32_t* hp, uint32_t one) {
  call(1, kMessage), val(1, uint8_t(bus == c.base + 0xbb51c20)), val(1, hash), val(1, h), val(1, *hp), val(1, one);
}
MSABI void s_pathExit(void*) { call(1, kPathExit); }
MSABI void s_baseUpdate(void*, const void* cls, uint32_t z, float dt) {
  call(1, kBaseUpdate), val(1, uint8_t(cls == c.base + 0xb2388e0)), val(1, z), val(1, dt);
}
MSABI float s_layerTime(void* g, uint32_t layer) {
  call(1, kLayerTime), val(1, uint8_t(g == c.graph)), val(1, layer);
  return c.layerTime;
}
MSABI void* s_rootDelta(void* g, uint8_t* out, float t0, float t1) {
  call(1, kRootDelta), val(1, uint8_t(g == c.graph)), val(1, t0), val(1, t1);
  put(out + 0x14, c.rest);
  return out;
}
MSABI void s_move(void* m, const Vec3* step, const Vec3* dir, uint64_t a4, uint8_t a5) {
  call(1, kMove), val(1, uint8_t(m == c.mover)), val(1, *step), val(1, *dir), val(1, a4), val(1, a5);
}
MSABI void s_dBaseEnter(void*, const void*) { call(1, kDBaseEnter); }
MSABI void s_dUpdateA(void*, float dt) { call(1, kDUpdateA), val(1, dt); }
MSABI void s_dUpdateB(void*, float dt) { call(1, kDUpdateB), val(1, dt); }
MSABI bool s_groundJump(void*, uint32_t a, uint64_t b, uint64_t d, uint64_t e, float f) {
  call(1, kGroundJump), val(1, a), val(1, b), val(1, d), val(1, e), val(1, f);
  return c.gj;
}
MSABI bool s_run(void*, uint8_t a, uint32_t b, uint32_t d, uint8_t e, uint32_t f, uint32_t g, uint32_t h, float i,
                 uint8_t j, uint32_t k, float l) {
  call(1, kRun), val(1, a), val(1, b), val(1, d), val(1, e), val(1, f), val(1, g), val(1, h), val(1, i), val(1, j),
      val(1, k), val(1, l);
  return c.run;
}
MSABI void s_attitude(void* a, float t, uint8_t z) { call(1, kAttitude), val(1, uint8_t(a == c.attitude)), val(1, t), val(1, z); }
MSABI bool s_idle(void*, uint8_t a, uint32_t b, uint32_t d, uint8_t e, uint32_t f, uint64_t g, float h, uint8_t i,
                  uint8_t j, uint8_t k, uint8_t l, float m, uint8_t n) {
  call(1, kIdle), val(1, a), val(1, b), val(1, d), val(1, e), val(1, f), val(1, g), val(1, h), val(1, i), val(1, j),
      val(1, k), val(1, l), val(1, m), val(1, n);
  return c.idle;
}
MSABI void s_dBaseExit(void*, const void*) { call(1, kDBaseExit); }

// ---- the port's side ----
struct ProcPort final : LedgeVaultWorld {
  void LedgePathOnEnter(const LedgeVaultData& d) override { call(0, kPathEnter), put_bytes(0, &d, sizeof d); }
  void Request(uint32_t anim) override {
    call(0, kRequest), val(0, uint8_t(1)), val(0, anim), val(0, uint64_t(0)), val(0, -1.0f), val(0, uint64_t(0));
  }
  float Event(uint32_t hash) override {
    call(0, kEvent), val(0, uint8_t(1)), val(0, hash), val(0, uint32_t(0));
    return event(hash);
  }
  float ClipLength() override {
    call(0, kClipLen), val(0, uint8_t(1)), val(0, uint32_t(0));
    return c.clipLen;
  }
  void Message(uint32_t hash) override {
    call(0, kHandle);
    call(0, kMessage), val(0, uint8_t(1)), val(0, hash), val(0, c.handle), val(0, c.handle), val(0, uint32_t(1));
  }
  void LedgePathOnExit() override { call(0, kPathExit); }
  void BaseUpdate(float dt) override { call(0, kBaseUpdate), val(0, uint8_t(1)), val(0, uint32_t(0)), val(0, dt); }
  Mat4 ActorMatrix() override {
    const void* m = get<void*>(c.holder);
    return *static_cast<const Mat4*>(m ? m : c.base + 0xa019980);
  }
  Vec3 RootStep() override { return get<Vec3>(c.graph + 0x54c); }
  float LayerTime() override {
    call(0, kLayerTime), val(0, uint8_t(1)), val(0, uint32_t(0));
    return c.layerTime;
  }
  Vec3 RootDelta(float t0, float t1) override {
    call(0, kRootDelta), val(0, uint8_t(1)), val(0, t0), val(0, t1);
    return c.rest;
  }
  void MoverRelease() override { put(c.mover + 0x77c, get<uint32_t>(c.mover + 0x77c) & ~0xa0u); }
  void Move(const Vec3& step, const Vec3& facing) override {
    call(0, kMove), val(0, uint8_t(1)), val(0, step), val(0, facing), val(0, uint64_t(0)), val(0, uint8_t(0));
  }
};

struct DriverPort final : LedgeVaultDriverWorld {
  uint8_t* cam() { return get<uint8_t*>(c.cache + 0x108); }
  void BaseOnEnter() override { call(0, kDBaseEnter); }
  void CameraEnter() override {
    cam()[0xd0] |= 0xa0;
    put(cam() + 0x80, 1u), put(cam() + 0x84, 2u);
  }
  void BaseUpdateA(float dt) override { call(0, kDUpdateA), val(0, dt); }
  void BaseUpdateB(float dt) override { call(0, kDUpdateB), val(0, dt); }
  float ExitEvent() override {
    call(0, kEvent), val(0, uint8_t(1)), val(0, 0x3bff28c9u), val(0, uint32_t(0));
    return event(0x3bff28c9);
  }
  float LayerTime() override {
    call(0, kLayerTime), val(0, uint8_t(1)), val(0, uint32_t(0));
    return c.layerTime;
  }
  bool LayerDone() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  bool GroundJump() override {
    call(0, kGroundJump), val(0, 0u), val(0, uint64_t(0)), val(0, uint64_t(0)), val(0, uint64_t(0)), val(0, 0.2f);
    return c.gj;
  }
  bool Run() override {
    call(0, kRun), val(0, uint8_t(1)), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u),
        val(0, 0xbc424c14u), val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return c.run;
  }
  bool HasAttitude() override { return get<void*>(c.cache + 0x2a8) != nullptr; }
  void AttitudeTimer(float t) override { call(0, kAttitude), val(0, uint8_t(1)), val(0, t), val(0, uint8_t(0)); }
  bool Idle() override {
    call(0, kIdle), val(0, uint8_t(1)), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xffffffffu),
        val(0, uint64_t(0)), val(0, 1.0f), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)),
        val(0, uint8_t(0)), val(0, 0.0f), val(0, uint8_t(0));
    return c.idle;
  }
  void BaseOnExit() override { call(0, kDBaseExit); }
  bool HasCamera() override { return cam() != nullptr; }
  void CameraExit() override { cam()[0xd0] &= 0x5f; }
};

void randomWorld(Rng& r) {
  for (float& e : c.events) e = r.chance(25) ? -1.0f : val(r, 0, 2);
  c.clipLen = val(r, 0, 2);
  c.layerTime = r.chance(10) ? c.events[r.next() % 3] : val(r, -0.2f, 2);
  c.rest = {val(r, -2, 2), r.chance(10) ? 0.0f : val(r, -2, 2), val(r, -2, 2)};
  c.handle = uint32_t(r.next());
  c.gj = r.chance(20), c.run = r.chance(30), c.idle = r.chance(50);
  for (int i = 0; i < 16; i++) (&c.actor.r[0].x)[i] = val(r, -10, 10);
  put(c.holder, r.chance(85) ? (void*)&c.actor : nullptr);
  c.ledge.point = {val(r, -10, 10), val(r, -3, 3), val(r, -10, 10)};
  const float a = r.uni(0, 6.2832f);
  c.ledge.normal = r.chance(5) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{std::sin(a), val(r, -0.1f, 0.1f), std::cos(a)};
  put(c.graph + 0x54c, Vec3{val(r, -0.3f, 0.3f), val(r, -0.3f, 0.3f), val(r, -0.3f, 0.3f)});
  c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
  if (r.chance(5)) {  // |step y + rest y| exactly at the 0.001 boundary
    c.ledge.normal.y = 0.0f;
    put(c.graph + 0x550, 0.0f);
    c.rest.y = r.chance(50) ? 0.001f : -0.001f;
  }
  for (uint32_t off = 0x770; off < 0x780; off += 4) put(c.mover + off, uint32_t(r.next()));
  for (uint32_t off = 0x80; off < 0xe0; off += 4) put(c.cam + off, uint32_t(r.next()));
  put(c.cache + 0x50, (void*)c.graph);
  put(c.cache + 0xf8, (void*)c.mover);
  put(c.cache + 0x108, r.chance(90) ? (void*)c.cam : nullptr);
  put(c.cache + 0x2a8, r.chance(70) ? (void*)c.attitude : nullptr);
}

void randomState(Rng& r, uint8_t* p, size_t n, bool proc) {
  for (uint32_t off = 0; off < n; off += 4) put(p + off, val(r, -3, 3));
  put(p + 0x10, (void*)c.holder);
  put(p + 0x18, r.chance(80) ? 1.0f : val(r, 0, 2));
  p[0x25] = r.chance(80) ? 1 : uint8_t(r.next());
  if (proc) {
    put(p + 0xf0, (void*)c.cache);
    put(p + 0x100, (void*)&c.ledge);
    if (r.chance(20)) put(p + 0x11c, c.layerTime);
    if (r.chance(20)) put(p + 0x118, sf(c.layerTime) - get<float>(p + 0x18) * 0.016f);
  } else {
    put(p + 0x128, (void*)c.cache);
    put(p + 0x110, (void*)c.tm);
    if (r.chance(30)) put(p + 0x148, 1e30f);
    if (r.chance(10)) put(p + 0x148, c.layerTime);
    if (r.chance(5)) put(p + 0x148, NAN);
  }
}

bool active(const uint8_t* p) { return !(p[0x25] & 2) && (p[0x25] & 1); }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_ledge_vault_oracle"};
  Rng r(1);
  c.base = &o.exe.ref<uint8_t>(0);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x12182b0, (const void*)&s_pathEnter},  {0x28c7080, (const void*)&s_request},
      {0x3256ed0, (const void*)&s_event},      {0x28cc330, (const void*)&s_clipLen},
      {0x29ba730, (const void*)&s_handle},     {0x2a3eea0, (const void*)&s_message},
      {0x12183f0, (const void*)&s_pathExit},   {0x29ba030, (const void*)&s_baseUpdate},
      {0x28cc750, (const void*)&s_layerTime},  {0x28cbd60, (const void*)&s_rootDelta},
      {0x35145b0, (const void*)&s_move},       {0x1218fe0, (const void*)&s_dBaseEnter},
      {0x1219370, (const void*)&s_dUpdateA},   {0x12193c0, (const void*)&s_dUpdateB},
      {0xf09eb0, (const void*)&s_attitude},    {0x1219040, (const void*)&s_dBaseExit},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.tmVt[0x2a8 / 8] = (const void*)&s_groundJump;
  c.tmVt[0x70 / 8] = (const void*)&s_run;
  c.tmVt[0x68 / 8] = (const void*)&s_idle;
  put(c.tm, (const void*)c.tmVt);

  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1219650);
  auto o_pExit = o.fn<MSABI void (*)(void*, const void*)>(0x1219810);
  auto o_pBatch = o.fn<MSABI void (*)(void**, int, float)>(0x12198d0);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x121a030);
  auto o_dA = o.fn<MSABI void (*)(void**, int, float)>(0x121a270);
  auto o_dB = o.fn<MSABI void (*)(void**, int, float)>(0x121a360);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x121a080);
  auto o_dExit = o.fn<MSABI void (*)(void*, const void*)>(0x121a200);

  enum Fn { kPEnter, kPExit, kPBatch, kDEnter, kDA, kDB, kCheck, kDExit, kFns };
  static const char* names[kFns] = {"proc OnEnter 0x1219650", "proc OnExit 0x1219810", "proc batch 0x12198d0",
                                    "OnEnter 0x121a030",      "batch A 0x121a270",     "batch B 0x121a360",
                                    "CheckTransitions 0x121a080", "OnExit 0x121a200"};
  constexpr size_t kProc = sizeof(LedgeVaultProc), kDrv = sizeof(LedgeVaultDriver);
  alignas(16) static uint8_t st[kDrv], stP[kDrv], mover0[sizeof c.mover], moverWant[sizeof c.mover],
      cam0[sizeof c.cam], camWant[sizeof c.cam];
  static ProcPort pport;
  static DriverPort dport;
  int bends = 0, releases = 0, highClips = 0, exits = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r);
      const bool proc = f <= kPBatch;
      const size_t sz = proc ? kProc : kDrv;
      randomState(r, st, sz, proc);
      std::memcpy(stP, st, sz);
      std::memcpy(mover0, c.mover, sizeof c.mover);
      std::memcpy(cam0, c.cam, sizeof c.cam);
      for (auto& l : c.log) l.clear();
      auto rewind = [&] {
        std::memcpy(moverWant, c.mover, sizeof c.mover);
        std::memcpy(c.mover, mover0, sizeof c.mover);
        std::memcpy(camWant, c.cam, sizeof c.cam);
        std::memcpy(c.cam, cam0, sizeof c.cam);
      };
      void* list[1] = {st};
      const float dt = r.chance(10) ? val(r, -1, 1) : r.uni(0.001f, 0.05f);
      const float scaled = float(sf(dt) * get<float>(st + 0x18));
      auto& p = *reinterpret_cast<LedgeVaultProc*>(stP);
      auto& d = *reinterpret_cast<LedgeVaultDriver*>(stP);
      switch (f) {
        case kPEnter: {
          alignas(16) LedgeVaultData req;
          auto* q = reinterpret_cast<uint8_t*>(&req);
          for (uint32_t off = 0; off < sizeof req; off += 4) put(q + off, uint32_t(r.next()));
          req.vault = r.chance(30) ? Vec3{r.chance(10) ? NAN : 0.0f, r.chance(10) ? -0.0f : 0.0f, 0.0f}
                                   : Vec3{val(r, -10, 10), c.ledge.point.y - val(r, -0.2f, 1.5f), val(r, -10, 10)};
          o_pEnter(st, &req);
          rewind();
          LedgeVaultOnEnter(p, req, pport);
          highClips += p.targetY < sf(c.ledge.point.y) - sf(0.5f);
          break;
        }
        case kPExit:
          o_pExit(st, nullptr);
          rewind();
          LedgeVaultOnExit(pport);
          break;
        case kPBatch: {
          const int before = c.cnt[kRootDelta];
          o_pBatch(list, 1, dt);
          bends += c.cnt[kRootDelta] - before;
          rewind();
          if (active(stP)) LedgeVaultUpdate(p, scaled, pport);
          releases += get<uint32_t>(moverWant + 0x77c) != get<uint32_t>(mover0 + 0x77c);
          break;
        }
        case kDEnter:
          put(c.cache + 0x108, (void*)c.cam);
          o_dEnter(st, nullptr);
          rewind();
          LedgeVaultDriverOnEnter(d, dport);
          break;
        case kDA:
          o_dA(list, 1, dt);
          rewind();
          if (active(stP)) LedgeVaultDriverUpdateA(d, scaled, dport);
          break;
        case kDB:
          o_dB(list, 1, dt);
          rewind();
          if (active(stP)) LedgeVaultDriverUpdateB(scaled, dport);
          break;
        case kCheck: {
          const bool want = o_check(st);
          rewind();
          const bool got = LedgeVaultCheckTransitions(d, dport);
          val(1, want), val(0, got);
          exits += want;
          break;
        }
        case kDExit:
          o_dExit(st, nullptr);
          rewind();
          LedgeVaultDriverOnExit(dport);
          break;
      }
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({stP, sz}, {st, sz}, names[f], i);
      k.eq_bytes({c.mover, sizeof c.mover}, {moverWant, sizeof moverWant}, names[f], i);
      k.eq_bytes({c.cam, sizeof c.cam}, {camWant, sizeof camWant}, names[f], i);
    }
  }
  std::fprintf(stderr, "calls: %d bends, %d mover releases, %d high clips, %d exits, %d ground jumps, %d idles\n",
               bends, releases, highClips, exits, c.cnt[kGroundJump], c.cnt[kIdle]);
  return k.report();
}

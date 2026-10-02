// Oracle test of the HeroStateParkourPivotToDismountJump overrides (port/state/pivot_dismount.cpp: processor OnEnter
// and OnExit, driver OnEnter, the motion step and CheckTransitions) on random states, requests, entities and callee answers. The
// originals run from Spider-Man2.exe; every callee is a logging stub. Compares call logs, results, the
// processor/driver bytes and the mover and cache objects they write. Needs the game files.
// Usage: state_pivot_dismount_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_pivot_dismount.h"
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
  kStateEnter, kHandle, kEntity, kSetVar, kRequest, kSetRate, kProcFlags, kC1f0Enter, kBaseExit, kC1f0Exit,
  kBaseEnter, kClass, kFreeRun, kAnimTime, kVf47, kVf223, kVf224, kJumpDown, kEvent, kPlatform, kActorPos, kFacing,
  kLookup, kMsgSet, kSend, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  bool entityOk, clipOk, vf47, vf223, vf224, jumpDown, turned, rewrite, slotNull;
  float eventTime;
  Vec3 platDelta, facingOut;
  alignas(16) float actorPos[4];
  uint8_t slot[7];
  uint32_t handle, clipHandle;
  float animTime;
  const void* tmVt[0x100] = {};
  alignas(16) uint8_t cache[0x300] = {}, graph[0x5d0] = {}, mover[0x780] = {}, c1f0[8] = {}, o108[0x88] = {},
                      oD8[0x748] = {}, c240[8] = {}, tm[8] = {}, holder[0x90] = {};
  alignas(16) uint8_t updateCls[8], actionCls[8];
  alignas(16) GraphStateEntity entity;
  alignas(16) Mat4 xf;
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
const void* entityOf(uint32_t h) {
  if (h == c.handle) return c.entityOk ? &c.entity : nullptr;
  return c.clipOk ? c.c240 : nullptr;
}

// ---- stubs (the original's callees) ----
MSABI void s_stateEnter(void*, const void*) { call(1, kStateEnter); }
MSABI uint32_t* s_handle(void* at, uint32_t* out, int) {
  call(1, kHandle), val(1, uint8_t(at == c.graph + 0x70));
  *out = c.handle;
  return out;
}
MSABI const void* s_entity(void* reg, uint32_t h) {
  call(1, kEntity), val(1, uint8_t(reg == c.base + 0xba9da60)), val(1, h);
  return entityOf(h);
}
MSABI void s_setVar(void* g, uint32_t hash, float v) { call(1, kSetVar), val(1, uint8_t(g == c.graph)), val(1, hash), val(1, v); }
MSABI uint32_t* s_request(void* g, uint32_t* out, uint32_t anim, uint64_t a4, float f, uint64_t a6) {
  call(1, kRequest), val(1, uint8_t(g == c.graph)), val(1, anim), val(1, a4), val(1, f), val(1, a6);
  *out = c.clipHandle;
  return out;
}
MSABI void s_setRate(void* g, float r, int z) { call(1, kSetRate), val(1, uint8_t(g == c.graph)), val(1, r), val(1, z); }
MSABI void s_procFlags(void*, int v) { call(1, kProcFlags), val(1, v); }
MSABI void s_c1f0Enter(void* o) { call(1, kC1f0Enter), val(1, uint8_t(o == c.c1f0)); }
MSABI void s_baseExit(void*, const void*) { call(1, kBaseExit); }
MSABI void s_c1f0Exit(void* o) { call(1, kC1f0Exit), val(1, uint8_t(o == c.c1f0)); }
MSABI void s_baseEnter(void*, const void*) { call(1, kBaseEnter); }
MSABI const void* s_class(const char* name) {
  call(1, kClass);
  return std::strcmp(name, "HeroSimpleMotionUpdate") == 0 ? c.updateCls
         : std::strcmp(name, "HeroSimpleMotionAction") == 0 ? c.actionCls
                                                             : nullptr;
}
MSABI void s_freeRun(void* o) { call(1, kFreeRun), val(1, uint8_t(o == c.c240)); }
MSABI float s_animTime(void* g, int z) { return call(1, kAnimTime), val(1, uint8_t(g == c.graph)), val(1, z), c.animTime; }
MSABI bool s_vf47(void*) { return call(1, kVf47), c.vf47; }
MSABI bool s_vf223(void*, uint32_t h, uint64_t z) { return call(1, kVf223), val(1, h), val(1, z), c.vf223; }
MSABI bool s_vf224(void*, uint64_t a, uint64_t b, uint64_t d) {
  return call(1, kVf224), val(1, a), val(1, b), val(1, d), c.vf224;
}
MSABI bool s_jumpDown(void*, const JumpDownParams* p) {
  call(1, kJumpDown), put_bytes(1, p, offsetof(JumpDownParams, pad1b));
  return c.jumpDown;
}
MSABI float s_event(void* actor, uint32_t ev, uint64_t z) {
  return call(1, kEvent), val(1, uint8_t(actor == c.holder)), val(1, ev), val(1, z), c.eventTime;
}
MSABI float* s_platform(void* m, float* out) {
  call(1, kPlatform), val(1, uint8_t(m == c.mover));
  std::memcpy(out, &c.platDelta, sizeof c.platDelta);
  return out;
}
MSABI const float* s_actorPos(void*) { return call(1, kActorPos), c.actorPos; }
MSABI bool s_facing(void* g, Vec3* facing, const wallrun::FacingRequest* q) {
  call(1, kFacing), val(1, uint8_t(g == c.graph)), put_bytes(1, facing, sizeof *facing), put_bytes(1, q, 0x1b);
  if (c.rewrite) *facing = c.facingOut;
  return c.turned;
}
MSABI const uint8_t* s_lookup(const uint8_t* desc, uint32_t key) {
  call(1, kLookup), val(1, key), val(1, uint8_t(desc == c.actionCls + 0x10));
  return c.slotNull ? nullptr : &c.slot[key % 7];
}
MSABI void s_msgSet(void* msg, uint32_t slot, const void* data, uint32_t size) {
  call(1, kMsgSet), val(1, uint8_t(get<void*>(static_cast<uint8_t*>(msg)) == c.actionCls)), val(1, slot), val(1, size);
  put_bytes(1, data, size);
}
MSABI void s_send(void*, void* msg) { call(1, kSend), val(1, uint8_t(get<void*>(static_cast<uint8_t*>(msg)) == c.actionCls)); }

// ---- the port's side ----
struct ProcPort final : PivotDismountProcCalls {
  void StateOnEnter() override { call(0, kStateEnter); }
  void MoverFlagsOn() override {
    put(c.mover + 0x154, get<uint32_t>(c.mover + 0x154) | 1u);
    put(c.mover + 0x77c, get<uint32_t>(c.mover + 0x77c) | 0xa0u);
  }
  bool HasMover() override { return get<void*>(c.cache + 0xf8) != nullptr; }
  void MoverFlagsOff() override {
    put(c.mover + 0x154, get<uint32_t>(c.mover + 0x154) & ~1u);
    put(c.mover + 0x77c, get<uint32_t>(c.mover + 0x77c) & ~0xa0u);
  }
  const GraphStateEntity* Entity() override {
    call(0, kHandle), val(0, uint8_t(1));
    call(0, kEntity), val(0, uint8_t(1)), val(0, c.handle);
    return static_cast<const GraphStateEntity*>(entityOf(c.handle));
  }
  double FrameDt() override { return *reinterpret_cast<const double*>(c.base + 0xc10e6e8); }
  void SetVar(uint32_t hash, float v) override { call(0, kSetVar), val(0, uint8_t(1)), val(0, hash), val(0, v); }
  uint32_t RequestClip(uint32_t anim) override {
    call(0, kRequest), val(0, uint8_t(1)), val(0, anim), val(0, uint64_t(0)), val(0, -1.0f), val(0, uint64_t(0));
    return c.clipHandle;
  }
  bool HasEntity(uint32_t h) override {
    call(0, kEntity), val(0, uint8_t(1)), val(0, h);
    return entityOf(h) != nullptr;
  }
  void SetRate(float r) override { call(0, kSetRate), val(0, uint8_t(1)), val(0, r), val(0, 0); }
  void SetProcFlags() override { call(0, kProcFlags), val(0, 1); }
  void Cache1f0Enter() override { call(0, kC1f0Enter), val(0, uint8_t(get<void*>(c.cache + 0x1f0) == c.c1f0)); }
  void BaseOnExit() override { call(0, kBaseExit); }
  bool HasCache1f0() override { return get<void*>(c.cache + 0x1f0) != nullptr; }
  void Cache1f0Exit() override { call(0, kC1f0Exit), val(0, uint8_t(1)); }
};

struct DriverPort final : PivotDismountDriverCalls, PivotDismountMotionCalls, PivotDismountCheckCalls {
  uint8_t* drv = nullptr;
  void BaseOnEnter() override { call(0, kBaseEnter); }
  const Mat4& ActorTransform() override {
    const Mat4* m = get<const Mat4*>(c.holder);
    return m ? *m : *reinterpret_cast<const Mat4*>(c.base + 0xa019980);
  }
  void Motion() override {
    call(0, kClass), call(0, kClass);
    put(drv + 0xf0, (const void*)c.updateCls);
    put(drv + 0xf8, (const void*)c.actionCls);
  }
  void Cache108Modes() override { put(c.o108 + 0x80, 1u), put(c.o108 + 0x84, 2u); }
  void CacheD8Flags() override { put(c.oD8 + 0x744, get<uint32_t>(c.oD8 + 0x744) | 0x45u); }
  void FreeRunEnter() override { call(0, kFreeRun), val(0, uint8_t(1)); }
  bool ClipPlaying() override { return (c.graph[0xa0] & 1) && !(c.graph[0xa8] & 1); }
  float AnimTime() override { return call(0, kAnimTime), val(0, uint8_t(1)), val(0, 0), c.animTime; }
  bool TmVf47() override { return call(0, kVf47), c.vf47; }
  bool TmVf223() override { return call(0, kVf223), val(0, 0x85a6f299u), val(0, uint64_t(0)), c.vf223; }
  bool TmVf224() override {
    return call(0, kVf224), val(0, uint64_t(0)), val(0, uint64_t(0)), val(0, uint64_t(0)), c.vf224;
  }
  bool JumpDown(const JumpDownParams& p) override {
    call(0, kJumpDown), put_bytes(0, &p, offsetof(JumpDownParams, pad1b));
    return c.jumpDown;
  }
  float EventTime(uint32_t ev) override {
    return call(0, kEvent), val(0, uint8_t(1)), val(0, ev), val(0, uint64_t(0)), c.eventTime;
  }
  Vec3 PlatformDelta() override {
    call(0, kPlatform), val(0, uint8_t(get<void*>(c.cache + 0xf8) == c.mover));
    return c.platDelta;
  }
  Vec3 ActorPosition() override { return call(0, kActorPos), Vec3{c.actorPos[0], c.actorPos[1], c.actorPos[2]}; }
  Vec3 GraphRootPos() override { return get<Vec3>(c.graph + 0x5c4); }
  bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& q) override {
    call(0, kFacing), val(0, uint8_t(1)), put_bytes(0, facing, sizeof *facing), put_bytes(0, &q, 0x1b);
    if (c.rewrite) *facing = c.facingOut;
    return c.turned;
  }
  void Send(const Vec3& disp, const Vec3& facing, bool turned) override {
    const uint8_t t = turned;
    const std::pair<uint32_t, std::pair<const void*, uint32_t>> fields[] = {
        {0xcb86ef8f, {&disp, 12}}, {0xb37847ee, {&facing, 12}}, {0x7a248ff0, {&t, 1}}};
    for (auto [key, d] : fields) {
      call(0, kLookup), val(0, key), val(0, uint8_t(1));
      call(0, kMsgSet), val(0, uint8_t(1)), val(0, c.slotNull ? 0xffffffffu : uint32_t(c.slot[key % 7])), val(0, d.second);
      put_bytes(0, d.first, d.second);
    }
    call(0, kSend), val(0, uint8_t(1));
  }
};

void randomXf(Rng& r) {
  for (int i = 0; i < 4; ++i) c.xf.r[i] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -100, 100)};
}

void randomWorld(Rng& r, ts::Oracle& o) {
  c.entityOk = r.chance(70), c.clipOk = r.chance(60);
  c.vf47 = r.chance(15), c.vf223 = r.chance(15), c.vf224 = r.chance(15), c.jumpDown = r.chance(50);
  c.turned = r.chance(50), c.rewrite = r.chance(50), c.slotNull = r.chance(10);
  c.eventTime = r.chance(20) ? -1.0f : val(r, -1, 3);
  c.platDelta = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  c.facingOut = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  for (int i = 0; i < 4; ++i) c.actorPos[i] = val(r, -100, 100);
  for (uint8_t& b : c.slot) b = uint8_t(r.next());
  for (uint32_t off = 0x5b0; off < 0x5d0; off += 4) put(c.graph + off, val(r, -5, 5));
  c.handle = uint32_t(r.next());
  c.clipHandle = c.handle + 1 + uint32_t(r.next() % 1000);
  c.entity.f3f4 = val(r, -0.5f, 2), c.entity.f400 = val(r, -1, 3), c.entity.f404 = val(r, -0.5f, 2);
  c.animTime = r.chance(10) ? -1.0f : val(r, -2, 2);
  const double fv = r.chance(10) ? 0.01 : r.chance(10) ? double(ext(r)) : double(r.uni(-0.02f, 0.1f));
  o.exe.ref<double>(0xc10e6e8) = fv;
  for (uint8_t* b : {c.mover, c.o108, c.oD8, c.graph})
    for (uint32_t off = 0; off + 4 <= 0x80; off += 4) put(b + off, uint32_t(r.next()));
  put(c.mover + 0x154, uint32_t(r.next())), put(c.mover + 0x77c, uint32_t(r.next()));
  put(c.o108 + 0x80, uint32_t(r.next())), put(c.o108 + 0x84, uint32_t(r.next()));
  put(c.oD8 + 0x744, uint32_t(r.next()));
  c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
  put(c.cache + 0x50, (void*)c.graph);
  put(c.cache + 0xf8, r.chance(85) ? (void*)c.mover : nullptr);
  put(c.cache + 0x108, (void*)c.o108);
  put(c.cache + 0xd8, (void*)c.oD8);
  put(c.cache + 0x1f0, r.chance(80) ? (void*)c.c1f0 : nullptr);
  put(c.cache + 0x240, (void*)c.c240);
  randomXf(r);
  put(c.holder, r.chance(10) ? nullptr : (void*)&c.xf);
}

void randomState(Rng& r, uint8_t* p, size_t n, bool proc) {
  for (uint32_t off = 0; off < n; off += 4) put(p + off, val(r, -3, 3));
  put(p + 0x10, (void*)c.holder);
  if (proc) {
    put(p + 0xf0, (void*)c.cache);
  } else {
    put(p + 0x110, (void*)c.tm);
    put(p + 0x128, (void*)c.cache);
    put(p + 0xf8, (const void*)c.actionCls);
    if (r.chance(10)) put(p + 0x18c, c.animTime);
  }
}

void reset() {
  for (auto& l : c.log) l.clear();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
  ts::Checker k{"state_pivot_dismount_oracle"};
  Rng r(1);
  c.base = &o.exe.ref<uint8_t>(0);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673ab0, (const void*)&s_stateEnter}, {0x28d2480, (const void*)&s_handle},
      {0x28b6720, (const void*)&s_entity},     {0x28cebc0, (const void*)&s_setVar},
      {0x28c7080, (const void*)&s_request},    {0x28ce590, (const void*)&s_setRate},
      {0x119e120, (const void*)&s_procFlags},  {0xfbadc0, (const void*)&s_c1f0Enter},
      {0x3674a80, (const void*)&s_baseExit},   {0xfbad50, (const void*)&s_c1f0Exit},
      {0x3678b70, (const void*)&s_baseEnter},  {0x3505f00, (const void*)&s_class},
      {0x10a3140, (const void*)&s_freeRun},    {0x28cc750, (const void*)&s_animTime},
      {0x3256ed0, (const void*)&s_event},      {0x35136a0, (const void*)&s_platform},
      {0x29ba760, (const void*)&s_actorPos},   {0x28c8f30, (const void*)&s_facing},
      {0x3093b20, (const void*)&s_lookup},     {0x3505730, (const void*)&s_msgSet},
      {0x3678bf0, (const void*)&s_send},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.tmVt[0x178 / 8] = (const void*)&s_vf47;
  c.tmVt[0x6f8 / 8] = (const void*)&s_vf223;
  c.tmVt[0x700 / 8] = (const void*)&s_vf224;
  c.tmVt[0x320 / 8] = (const void*)&s_jumpDown;
  put(c.tm, (const void*)c.tmVt);

  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12f63a0);
  auto o_pExit = o.fn<MSABI void (*)(void*, const void*)>(0x12f6520);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12f6730);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x12f6830);
  auto o_step = o.fn<MSABI void (*)(void*, float)>(0x12f6b30);

  enum Fn { kPEnter, kPExit, kDEnter, kCheck, kStep, kFns };
  static const char* names[kFns] = {"proc OnEnter 0x12f63a0", "proc OnExit 0x12f6520", "OnEnter 0x12f6730",
                                    "CheckTransitions 0x12f6830", "motion 0x12f6b30"};
  constexpr size_t kProc = 0x118, kDrv = 0x198;
  alignas(16) static uint8_t st[kDrv], stP[kDrv];
  alignas(16) static uint8_t mover0[sizeof c.mover], o1080[sizeof c.o108], oD80[sizeof c.oD8];
  alignas(16) static uint8_t moverW[sizeof c.mover], o108W[sizeof c.o108], oD8W[sizeof c.oD8];
  static ProcPort pport;
  static DriverPort dport;
  int jumps = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r, o);
      const bool proc = f == kPEnter || f == kPExit;
      const size_t sz = proc ? kProc : kDrv;
      randomState(r, st, sz, proc);
      std::memcpy(stP, st, sz);
      std::memcpy(mover0, c.mover, sizeof c.mover);
      std::memcpy(o1080, c.o108, sizeof c.o108);
      std::memcpy(oD80, c.oD8, sizeof c.oD8);
      reset();
      auto rewind = [&] {
        std::memcpy(moverW, c.mover, sizeof c.mover), std::memcpy(c.mover, mover0, sizeof c.mover);
        std::memcpy(o108W, c.o108, sizeof c.o108), std::memcpy(c.o108, o1080, sizeof c.o108);
        std::memcpy(oD8W, c.oD8, sizeof c.oD8), std::memcpy(c.oD8, oD80, sizeof c.oD8);
      };
      PivotDismountRequest req;
      auto* q = reinterpret_cast<uint8_t*>(&req);
      for (uint32_t off = 0; off < sizeof req; off += 4) put(q + off, val(r, -3, 30));
      switch (f) {
        case kPEnter:
          put(c.cache + 0xf8, (void*)c.mover);
          o_pEnter(st, &req);
          rewind();
          PivotDismountProcOnEnter(*reinterpret_cast<PivotDismountProcTail*>(stP + 0x100), req, pport);
          break;
        case kPExit:
          o_pExit(st, nullptr);
          rewind();
          PivotDismountProcOnExit(pport);
          break;
        case kDEnter:
          dport.drv = stP;
          o_dEnter(st, &req);
          rewind();
          PivotDismountOnEnter(*reinterpret_cast<PivotDismountTail*>(stP + 0x140), req, dport);
          break;
        case kCheck: {
          const int before = c.cnt[kJumpDown];
          val(1, o_check(st));
          jumps += c.cnt[kJumpDown] - before;
          rewind();
          val(0, PivotDismountCheck(*reinterpret_cast<const PivotDismountTail*>(stP + 0x140), dport));
          break;
        }
        case kStep:
          o_step(st, r.uni(0, 0.1f));
          rewind();
          PivotDismountMotion(*reinterpret_cast<PivotDismountTail*>(stP + 0x140), dport);
          break;
      }
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({stP, sz}, {st, sz}, names[f], i);
      k.eq_bytes({c.mover, sizeof c.mover}, {moverW, sizeof moverW}, names[f], i);
      k.eq_bytes({c.o108, sizeof c.o108}, {o108W, sizeof o108W}, names[f], i);
      k.eq_bytes({c.oD8, sizeof c.oD8}, {oD8W, sizeof oD8W}, names[f], i);
    }
  }
  std::fprintf(stderr, "calls: %d jump-down requests, %d rate sets, %d clip requests, %d 1f0 exits, %d event reads, %d sends\n",
               jumps, c.cnt[kSetRate], c.cnt[kRequest], c.cnt[kC1f0Exit], c.cnt[kEvent], c.cnt[kSend]);
  return k.report();
}

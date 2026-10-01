// Oracle test of TransitionLedgeGrab 0x1110150 (port/state/ledge_grab.cpp) against the original in
// Spider-Man2.exe, with BasisFromDirectionPos 0x311dad0, the query defaults 0xfa29b0, cosf and the request data
// constructors running for real and the engine calls (button cache, NoTraversalVolume, traversal config, hunter
// query, LedgeRef build and walkers, standing-ledge and hang tests, path flags, capsule tests, TM +0x300 / +0x610,
// RequestTransition) patched to logging stubs. The port runs on the same inputs with a LedgeGrabWorld that logs
// the same way. Compares the result, the TM object (the +0x7fe cache) and the ordered call logs with the query,
// mount and request data, on random states.
// Needs the game files. Usage: state_ledge_grab_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_ledge_grab.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr float kPi = 3.14159274f;
float F(uint32_t b) { return __builtin_bit_cast(float, b); }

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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(2) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(15)) return at;
  if (r.chance(8)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}

enum Call : uint32_t {
  kNtv, kPressed, kQuery, kFromHit, kWalk, kWalkOn, kResolve, kStanding, kHang, kFlag, kWallRunLedge, kCapsule,
  kHitPos, kEntityId, kMount, kRequest, kFromEntity, kConsume
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int who = 1;
  alignas(16) uint8_t tm[0xb20] = {}, cache[0x300] = {}, machine[0xe40] = {}, buttons[0x10] = {};
  alignas(16) uint8_t cfg[0x80] = {}, mover[0x480] = {}, path[0x80] = {}, ent[0x100] = {}, hunter[0x10] = {};
  alignas(16) uint8_t ntvComp[0x10] = {}, hangObj[0x10] = {}, f1c0[0x10] = {}, owner[0x10] = {}, dummy[0x40] = {};
  alignas(16) uint8_t res[8][0x10] = {};
  const void* tmVt[0xd0] = {};
  const void* machineVt[0x10] = {};
  const void* ntvCls = nullptr;
  const void* pathCls = nullptr;
  const void* cls[2] = {};
  bool ntv = false, pressed = false, qok[2] = {}, walkOk[2] = {}, standing = false, hang = false, wrl = false;
  bool capClear[3] = {}, capProbe[2] = {}, mountOk = false, reqOk = false;
  uint32_t pathFlags = 0, entityId = 0;
  uint64_t actorHandle = 0, actorEnt = 0;
  uint8_t h24[8] = {};
  float walked[2] = {};
  Vec3 walkMove[2]{}, probePos[2]{}, callPos[2][8]{};
  wallprobe::LedgeHit hit{};
  ledge::Entry ref0{};
  int nQuery[2] = {}, nCap[2] = {}, nClear[2] = {}, nProbe[2] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
int g_calls[32];
void call(int who, Call k) {
  val(who, uint32_t(k));
  g_calls[k] += who;
}
void need(bool ok) {
  if (!ok) std::abort();
}
void log_query(int who, const wallprobe::LedgeQuery& q) {
  uint8_t b[sizeof q];
  std::memcpy(b, &q, sizeof q);
  b[0x65] = b[0x66] = b[0x67] = 0;
  call(who, kQuery), put_bytes(who, b, sizeof b);
}
void walk(ledge::Entry& e, int dir, float dist, float* walked) {
  call(c.who, kWalk), val(c.who, dir), val(c.who, dist);
  e.point.x += c.walkMove[dir].x, e.point.y += c.walkMove[dir].y, e.point.z += c.walkMove[dir].z;
  *walked = c.walked[dir];
}
void walk_on(ledge::Entry& e, float dist) {
  call(c.who, kWalkOn), val(c.who, dist);
  e.t += dist;
}
// The behind probes (radius 0.2) and the clearance capsules have separate answers; a probe hit records the
// position HitPosition returns for that call. Returns 0 or the call index + 1.
int capsule(int who, const Vec3& from, const Vec3& to, float radius) {
  call(who, kCapsule), val(who, from), val(who, to), val(who, radius);
  const int i = c.nCap[who]++;
  bool hit;
  if (radius == F(0x3e4ccccd)) {
    const int p = c.nProbe[who]++;
    need(p < 2);
    hit = c.capProbe[p];
    c.callPos[who][i] = c.probePos[p];
  } else {
    const int p = c.nClear[who]++;
    need(p < 3);
    hit = c.capClear[p];
  }
  return hit ? i + 1 : 0;
}
void log_request(int who, int kind, const uint8_t* data) {
  call(who, kRequest), val(who, kind);
  put_bytes(who, data, 5);
  put_bytes(who, data + 0x23, 0x6b - 0x23);
  if (kind) put_bytes(who, data + 0x6c, 4);
}

// The original's side.
MSABI void* s_ntv(void* comp, const void* cls) {
  need(comp == c.ntvComp && cls == c.ntvCls);
  call(1, kNtv);
  return c.ntv ? c.dummy : nullptr;
}
MSABI bool s_pressed(void* b, uint32_t hash, float t, uint64_t r9, uint64_t b20) {
  need(b == c.buttons && hash == 0xd69724b0 && t == 0.2f && (r9 & 0xff) == 0 && (b20 & 0xff) == 0);
  call(1, kPressed);
  return c.pressed;
}
MSABI void s_consume(void* b, uint32_t hash, float t, uint64_t r9, uint64_t b20) {
  need(b == c.buttons && hash == 0xd69724b0 && t == 0.0f && (r9 & 0xff) == 0 && (b20 & 0xff) == 0);
  call(1, kConsume);
}
MSABI void* s_cfg(void* owner) {
  need(owner == c.owner);
  return c.cfg;
}
MSABI bool s_query(void* hunter, int list, const wallprobe::LedgeQuery* q, wallprobe::LedgeHit* hit, const void* skip,
                   int n) {
  need(hunter == c.hunter && list == 1 && skip == nullptr && n == 0);
  log_query(1, *q);
  *hit = c.hit;
  return c.qok[c.nQuery[1]++ & 1];
}
MSABI void* s_comp(uintptr_t list, const void* cls) {
  need(cls == c.pathCls);
  (void)list;
  return c.path;
}
MSABI void s_fromhit(ledge::Entry* e, const wallprobe::LedgeHit* h) {
  call(1, kFromHit), val(1, *h);
  *e = c.ref0;
}
MSABI bool s_walk0(ledge::Entry* e, const uint64_t* q, float dist, uint64_t b, float* walked, uint64_t z, float pi,
                   uint64_t z2, uint64_t z3) {
  need(*q == 1 && (b & 0xff) == 1 && z == 0 && pi == kPi && z2 == 0 && (z3 & 0xff) == 0);
  walk(*e, 0, dist, walked);
  return c.walkOk[0];
}
MSABI bool s_walk1(ledge::Entry* e, const uint64_t* q, float dist, uint64_t b, float* walked, uint64_t z, float pi,
                   uint64_t z2, uint64_t z3) {
  need(*q == 1 && (b & 0xff) == 1 && z == 0 && pi == kPi && z2 == 0 && (z3 & 0xff) == 0);
  walk(*e, 1, dist, walked);
  return c.walkOk[1];
}
MSABI void s_walkon(ledge::Entry* e, const uint64_t* q, float dist, uint64_t b, uint64_t z, float pi) {
  need(*q == 1 && (b & 0xff) == 1 && z == 0 && pi == kPi);
  walk_on(*e, dist);
}
MSABI void* s_resolve(const uint64_t* h) {
  need(*h == c.ref0.handle);
  call(c.who, kResolve);
  return c.ent;
}
MSABI uint64_t* s_actorent(uint64_t* out, const uint32_t* h) {
  need(*h == uint32_t(c.actorHandle));
  *out = c.actorEnt;
  return out;
}
MSABI bool s_standing(const ledge::Entry* e, const uint64_t* q, uint64_t handle, float radius, uint64_t b, uint64_t k) {
  need(*q == 1 && handle == c.actorEnt && (b & 0xff) == 1 && k == 0);
  call(1, kStanding), val(1, *e), val(1, radius);
  return c.standing;
}
MSABI bool s_hang(void* obj, const Vec3* point, const Vec3* side) {
  need(obj == c.hangObj);
  call(1, kHang), val(1, *point), val(1, *side);
  return c.hang;
}
MSABI bool s_flag(void* comp, uint32_t bit) {
  need(comp == c.path);
  call(1, kFlag), val(1, bit);
  return (c.pathFlags >> bit) & 1;
}
MSABI bool s_wrl(void* tm, const ledge::Entry* e, float radius, float height, uint64_t b4) {
  need(tm == c.tm);
  call(1, kWallRunLedge), val(1, *e), val(1, radius), val(1, height), val(1, uint8_t(b4));
  return c.wrl;
}
MSABI void* s_dummy() { return c.dummy; }
MSABI void* s_capsule(void* world, void* q, const Vec3* from, const Vec3* to, float radius, const char*) {
  (void)world, (void)q;
  const int i = capsule(1, *from, *to, radius);
  return i ? c.res[i - 1] : nullptr;
}
MSABI const Vec3* s_hitpos(uint8_t* res, int k) {
  need(k == 0 && res >= c.res[0] && res <= c.res[7]);
  const int i = int((res - c.res[0]) / 0x10);
  call(1, kHitPos), val(1, i);
  return &c.callPos[1][i];
}
MSABI uint32_t* s_entityid(const uint64_t* h, void*) {
  call(1, kEntityId), val(1, *h);
  return &c.entityId;
}
MSABI bool s_mount(void* tm, const uint8_t* d, uint64_t a, uint64_t b, uint64_t e) {
  need(tm == c.tm);
  call(1, kMount), put_bytes(1, d, 0x1c), put_bytes(1, d + 0x28, 4), put_bytes(1, d + 0x3c, 1), put_bytes(1, d + 0x44, 3);
  val(1, uint8_t(a)), val(1, uint8_t(b)), val(1, uint8_t(e));
  return c.mountOk;
}
MSABI bool s_request(void* m, const void* cls, const uint8_t* data) {
  need(m == c.machine && (cls == c.cls[0] || cls == c.cls[1]));
  log_request(1, cls == c.cls[1], data);
  return c.reqOk;
}
MSABI uint8_t* s_fromentity(uint8_t* out, void* ent) {
  call(c.who, kFromEntity), val(c.who, uint8_t(ent == c.ent));
  std::memcpy(out, c.h24, 8);
  return out;
}

ts::Oracle* g_o;

struct Port final : LedgeGrabWorld {
  bool InNoTraversalVolume() override {
    void* p;
    std::memcpy(&p, c.cache + 0x2f8, 8);
    if (!p) return false;
    call(0, kNtv);
    return c.ntv;
  }
  bool GrabPressed() override {
    call(0, kPressed);
    return c.pressed;
  }
  bool HasHunter() override {
    void* p;
    std::memcpy(&p, c.cache + 0x270, 8);
    return p;
  }
  bool HunterQuery(const wallprobe::LedgeQuery& q, wallprobe::LedgeHit* hit) override {
    log_query(0, q);
    *hit = c.hit;
    return c.qok[c.nQuery[0]++ & 1];
  }
  void FromHit(ledge::Entry& e, const wallprobe::LedgeHit& h) override {
    call(0, kFromHit), val(0, h);
    e = c.ref0;
  }
  bool Walk(ledge::Entry& e, int dir, float dist, float* walked) override {
    c.who = 0;
    walk(e, dir, dist, walked);
    c.who = 1;
    return c.walkOk[dir];
  }
  void WalkOn(ledge::Entry& e, float dist) override {
    c.who = 0;
    walk_on(e, dist);
    c.who = 1;
  }
  uint64_t Resolve(uint64_t handle) override {
    need(handle == c.ref0.handle);
    call(0, kResolve);
    return uint64_t(uintptr_t(c.ent));
  }
  const uint8_t* LedgePath(uint64_t entity) override {
    need(entity == uint64_t(uintptr_t(c.ent)));
    return c.path;
  }
  bool PathFlag(const uint8_t* path, uint32_t bit) override {
    need(path == c.path);
    call(0, kFlag), val(0, bit);
    return (c.pathFlags >> bit) & 1;
  }
  bool StandingLedge(const ledge::Entry& e, float radius) override {
    call(0, kStanding), val(0, e), val(0, radius);
    return c.standing;
  }
  bool HangValid(const Vec3& point, const Vec3& side) override {
    call(0, kHang), val(0, point), val(0, side);
    return c.hang;
  }
  bool WallRunLedge(const ledge::Entry& e, float radius, float height, bool b4) override {
    call(0, kWallRunLedge), val(0, e), val(0, radius), val(0, height), val(0, uint8_t(b4));
    return c.wrl;
  }
  int Capsule(const Vec3& from, const Vec3& to, float radius) override { return capsule(0, from, to, radius); }
  Vec3 HitPosition(int hit) override {
    call(0, kHitPos), val(0, hit - 1);
    return c.callPos[0][hit - 1];
  }
  bool HasF1c0() override {
    void* p;
    std::memcpy(&p, c.cache + 0x1c0, 8);
    return p;
  }
  uint32_t EntityId(uint64_t handle) override {
    call(0, kEntityId), val(0, handle);
    return c.entityId;
  }
  bool Mount(const LedgeMountData& m) override {
    call(0, kMount), val(0, m.id), val(0, m.side), val(0, m.point), val(0, m.t), val(0, m.flag);
    val(0, uint16_t(1)), val(0, uint8_t(0));
    val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0));
    return c.mountOk;
  }
  bool RequestScaledLedge(const LedgeGrabRequest& r) override {
    alignas(16) uint8_t d[0x70] = {};
    g_o->fn<MSABI void (*)(void*)>(r.jump ? 0x121ed20 : 0x121c460)(d);
    c.who = 0;
    g_o->fn<MSABI void (*)(void*, uint64_t, float, uint64_t)>(0x1218970)(d, r.entity, r.t, r.flag);
    c.who = 1;
    d[0x60] = 0, d[0x66] = 1;
    std::memcpy(d + 0x54, &r.anim, 4);
    d[0x65] = r.path5;
    if (r.jump) {
      std::memcpy(d + 0x6c, &r.second, 4);
      d[0x69] = d[0x6a] = 1;
    } else {
      std::memcpy(d + 0x58, &r.second, 4);
      d[0x69] = r.scale;
      if (r.f1c0) d[0x61] = 1, d[0x62] = 0;
    }
    log_request(0, r.jump, d);
    return c.reqOk;
  }
  bool KeepButton() override { return c.machine[0xe38]; }
  void ConsumeGrab() override { call(0, kConsume); }
};

Vec3 flat_dir(Rng& r) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), std::sin(a)};
}
template <class T>
void put(uint8_t* base, size_t off, T v) {
  std::memcpy(base + off, &v, sizeof v);
}
template <class T>
T get(const uint8_t* base, size_t off) {
  T v;
  std::memcpy(&v, base + off, sizeof v);
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_o = &o;
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_ledge_grab_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x33ddbe0, (const void*)&s_ntv},       {0x1056720, (const void*)&s_pressed},
      {0x1056b90, (const void*)&s_consume},   {0x107e070, (const void*)&s_cfg},
      {0xf9ede0, (const void*)&s_query},      {0x29becd0, (const void*)&s_comp},
      {0xfa51b0, (const void*)&s_fromhit},    {0xfa9000, (const void*)&s_walk0},
      {0xfa90f0, (const void*)&s_walk1},      {0xfa54e0, (const void*)&s_walkon},
      {0x34d2d20, (const void*)&s_resolve},   {0x34d2ae0, (const void*)&s_actorent},
      {0xfa9840, (const void*)&s_standing},   {0x10ba5a0, (const void*)&s_hang},
      {0xf9b220, (const void*)&s_flag},       {0x2bcdee0, (const void*)&s_dummy},
      {0x2be4170, (const void*)&s_dummy},     {0x2bd6cd0, (const void*)&s_dummy},
      {0x2bd6bc0, (const void*)&s_dummy},     {0x2bd6b90, (const void*)&s_dummy},
      {0x2c00950, (const void*)&s_capsule},   {0x2bf1a40, (const void*)&s_hitpos},
      {0x34d2e50, (const void*)&s_entityid},  {0x34d2ea0, (const void*)&s_fromentity},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.ntvCls = &o.exe.ref<uint8_t>(0xae930a0);
  c.pathCls = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.cls[0] = &o.exe.ref<uint8_t>(0xb238de0);
  c.cls[1] = &o.exe.ref<uint8_t>(0xb238ee0);
  c.tmVt[0x300 / 8] = (const void*)&s_mount;
  c.tmVt[0x610 / 8] = (const void*)&s_wrl;
  c.machineVt[0x50 / 8] = (const void*)&s_request;
  const void* p = c.machineVt;
  std::memcpy(c.machine, &p, 8);
  float& g181c = o.exe.ref<float>(0x99c181c);
  float& g7a90 = o.exe.ref<float>(0x99e7a90);
  const float g181c0 = g181c, g7a900 = g7a90;
  auto o_grab = o.fn<MSABI bool (*)(void*, uint32_t, uint64_t)>(0x1110150);

  static uint8_t tm0[sizeof c.tm];
  int n_true = 0, n_query2 = 0;
  for (int i = 0; i < n; ++i) {
    // Hero, TM fields and globals.
    std::memset(c.tm, 0, sizeof c.tm);
    p = c.tmVt, put(c.tm, 0, p);
    p = c.dummy, put(c.tm, 0x10, p);
    p = c.machine, put(c.tm, 0x50, p);
    p = c.buttons, put(c.tm, 0x60, p);
    p = c.cache, put(c.tm, 0x658, p);
    const float yaw = r.uni(-3.2f, 3.2f);
    Mat4 basis{{{std::cos(yaw), 0, -std::sin(yaw), 0}, {0, 1, 0, 0}, {std::sin(yaw), 0, std::cos(yaw), 0},
                {r.uni(-50, 50), r.chance(30) ? 0.0f : r.uni(-5, 30), r.uni(-50, 50), 1}}};
    put(c.tm, 0x6e0, basis);
    put(c.tm, 0x760, flat_dir(r));
    put(c.tm, 0x7c0, r.chance(85) ? 0u : uint32_t(r.next()));
    put(c.tm, 0x7c4, r.chance(85) ? 0u : uint32_t(r.next()));
    put(c.tm, 0x7d0, r.chance(85) ? 0u : uint32_t(r.next()));
    g181c = r.chance(80) ? g181c0 : pick(r, 0, 0.1f);
    g7a90 = r.chance(80) ? g7a900 : pick(r, 0, 4);
    put(c.tm, 0x7d4, near(r, g181c, 0, 1));
    c.tm[0x7fe] = uint8_t(r.next() % 3);
    c.tm[0x7ff] = uint8_t(r.next());
    c.tm[0x802] = uint8_t(r.next());
    c.actorHandle = r.next() & 0xffffffff;
    c.actorEnt = r.next();
    // Cache, config, mover.
    std::memset(c.cache, 0, sizeof c.cache);
    p = c.owner, put(c.cache, 0x80, p);
    p = c.hangObj, put(c.cache, 0xf0, p);
    p = c.mover, put(c.cache, 0xf8, p);
    p = r.chance(10) ? (void*)c.f1c0 : nullptr, put(c.cache, 0x1c0, p);
    p = r.chance(95) ? (void*)c.hunter : nullptr, put(c.cache, 0x270, p);
    p = r.chance(50) ? (void*)c.ntvComp : nullptr, put(c.cache, 0x2f8, p);
    for (int off = 0x38; off <= 0x64; off += 4) put(c.cfg, off, pick(r, 0, 6));
    put(c.cfg, 0x4c, pick(r, 1, 5)), put(c.cfg, 0x50, pick(r, 1, 5));
    // Finite: cosf of inf / NaN takes ucrtbase's error path through unbound imports.
    put(c.cfg, 0x58, r.chance(2) ? 1e30f : r.uni(0, 90)), put(c.cfg, 0x5c, r.chance(2) ? -1e30f : r.uni(0, 90));
    const float radius = r.chance(70) ? 0.35f : pick(r, 0.1f, 1);
    put(c.mover, 0x70, pick(r, 0.5f, 2)), put(c.mover, 0x78, radius);
    c.mover[0x45f] = r.chance(50) ? 0 : uint8_t(r.next());
    // Engine answers.
    c.ntv = r.chance(20), c.pressed = r.chance(60);
    c.qok[0] = r.chance(70), c.qok[1] = r.chance(60);
    for (size_t b = 0; b < sizeof c.hit; ++b) reinterpret_cast<uint8_t*>(&c.hit)[b] = uint8_t(r.next());
    c.hit.entity = r.next();
    // The ledge: height above the hero exactly at, around or away from the thresholds. In axis mode the hero
    // is at x = z = 0 and the ledge on an axis, for the exact front, tiny-distance and probe-distance boundaries.
    static const float marks[] = {1.1f, 2.25f, 3.0f, 3.5f, 1.2f};
    float dy = r.uni(-0.5f, 4.5f);
    const int mi = int(r.next() % 8);
    if (mi < 5) {
      dy = marks[mi];
      if (r.chance(40)) dy = std::nextafter(dy, r.chance(50) ? 10.0f : -10.0f);
      basis.r[3].y = 0.0f;
    }
    const int axis = r.chance(30) ? int(r.next() % 3) + 1 : 0;
    if (axis) basis.r[3].x = basis.r[3].z = 0.0f;
    put(c.tm, 0x6e0, basis);
    const Vec3 A{basis.r[3].x, basis.r[3].y, basis.r[3].z};
    Vec3 side = flat_dir(r);
    const float along = r.uni(-3, 3), lateral = r.uni(-1, 1);
    std::memset(&c.ref0, 0, sizeof c.ref0);
    c.ref0.f00 = uint32_t(r.next());
    c.ref0.point = {A.x + side.x * along - side.z * lateral, basis.r[3].y + dy, A.z + side.z * along + side.x * lateral};
    const float sgn = r.chance(50) ? 1.0f : -1.0f;
    if (axis == 1) {
      // ahead == radius * -0.25 (or one ulp off).
      side = {sgn, 0, 0};
      float x = sgn * (radius * -0.25f);
      if (r.chance(40)) x = std::nextafter(x, r.chance(50) ? 10.0f : -10.0f);
      c.ref0.point.x = x, c.ref0.point.z = lateral;
    } else if (axis == 2) {
      // dz^2 + dx^2 == 1e-15 (or around).
      c.ref0.point.x = sgn * F(0x32eaf8a3 + uint32_t(r.next() % 3) - 1u);
      c.ref0.point.z = (r.chance(50) ? 1.0f : -1.0f) * F(0x32884abd);
    } else if (axis == 3) {
      // Behind, along z.
      side = {0, 0, -sgn};
      c.ref0.point.x = 0.0f, c.ref0.point.z = sgn * r.uni(0.3f, 4.0f);
    }
    if (r.chance(3)) c.ref0.point = {ext(r), ext(r), ext(r)};
    c.ref0.side = side;
    c.ref0.tangent = {-side.z, 0, side.x};
    c.ref0.handle = r.next();
    c.ref0.t = pick(r, 0, 10);
    c.ref0.flag = r.chance(50) ? 0 : 1;
    put(c.mover, 0x380, r.chance(50) ? c.ref0.point.y - near(r, 1.2f, 0, 3) : pick(r, -5, 30));
    for (int d = 0; d < 2; ++d) {
      c.walkOk[d] = r.chance(60);
      c.walked[d] = pick(r, 0, 1);
      c.walkMove[d] = r.chance(70) ? Vec3{0, 0, 0} : Vec3{r.uni(-0.3f, 0.3f), 0, r.uni(-0.3f, 0.3f)};
    }
    c.standing = r.chance(15), c.hang = r.chance(85), c.wrl = r.chance(50);
    c.pathFlags = uint32_t(r.next());
    put(c.path, 0x78, uint32_t(r.next()));
    for (auto& h : c.capClear) h = r.chance(15);
    // Probe hits: random, or at a distance from the hero exactly at the clear (len + 0.6) or near (len - 0.33)
    // threshold, with len the hero-ledge XZ distance.
    const sf len = LenXZ_MaxZX(sf(c.ref0.point.x) - A.x, sf(c.ref0.point.z) - A.z);
    for (int j = 0; j < 2; ++j) {
      c.capProbe[j] = r.chance(70);
      c.probePos[j] = {A.x + pick(r, -6, 6), A.y + pick(r, -1, 4), A.z + pick(r, -6, 6)};
      if (r.chance(50) && len.v > 0.0f) {
        const float k = float(len) + r.uni(-0.5f, 0.8f), dx = c.ref0.point.x - A.x, dz = c.ref0.point.z - A.z;
        c.probePos[j].x = A.x + dx / float(len) * k, c.probePos[j].z = A.z + dz / float(len) * k;
      }
      if (axis == 3 && r.chance(60)) {
        const float T = r.chance(50) ? float(len + F(0x3f19999a)) : float(len - F(0x3ea8f5c3));
        float z = -T;
        for (int s = 0; s < 8 && float(LenXZ_MaxZX(sf(0.0f), sf(0.0f) - z)) != T; ++s)
          z = std::nextafter(z, float(LenXZ_MaxZX(sf(0.0f), sf(0.0f) - z)) < T ? -INFINITY : INFINITY);
        if (r.chance(30)) z = std::nextafter(z, r.chance(50) ? INFINITY : -INFINITY);
        c.probePos[j] = {0.0f, c.probePos[j].y, z};
      }
    }
    c.entityId = uint32_t(r.next());
    c.mountOk = r.chance(70), c.reqOk = r.chance(70);
    c.machine[0xe38] = r.chance(30) ? 1 : 0;
    for (auto& b : c.h24) b = uint8_t(r.next());
    const uint32_t flags = r.chance(60) ? 0u : uint32_t(r.next() & 0x1f);

    std::memcpy(tm0, c.tm, sizeof tm0);
    for (int who = 0; who < 2; ++who)
      c.log[who].clear(), c.nQuery[who] = c.nCap[who] = c.nClear[who] = c.nProbe[who] = 0;
    const bool re = o_grab(c.tm, flags, c.actorHandle);

    LedgeGrabInput in{};
    in.basis = get<Mat4>(tm0, 0x6e0);
    in.dir = get<Vec3>(tm0, 0x760);
    in.f7c0 = get<uint32_t>(tm0, 0x7c0), in.f7c4 = get<uint32_t>(tm0, 0x7c4), in.f7d0 = get<uint32_t>(tm0, 0x7d0);
    in.f7d4 = get<float>(tm0, 0x7d4);
    in.f7ff = tm0[0x7ff], in.f802 = tm0[0x802];
    in.g181c = g181c, in.g7a90 = g7a90;
    in.moverHeight = get<float>(c.mover, 0x70), in.moverRadius = get<float>(c.mover, 0x78);
    in.mover380 = get<float>(c.mover, 0x380), in.mover45f = c.mover[0x45f];
    LedgeGrabConfig cfg;
    std::memcpy(&cfg, c.cfg + 0x38, sizeof cfg);
    static uint8_t tmP[sizeof c.tm];
    std::memcpy(tmP, tm0, sizeof tmP);
    Port port;
    const bool rp = TransitionLedgeGrab(flags, in, tmP[0x7fe], cfg, port);

    k.eq_bytes({reinterpret_cast<const uint8_t*>(&rp), 1}, {reinterpret_cast<const uint8_t*>(&re), 1}, "result", i);
    k.eq_bytes({tmP, sizeof tmP}, {c.tm, sizeof c.tm}, "TM", i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);
    n_true += re;
    n_query2 += c.nQuery[1] == 2;
  }
  std::fprintf(stderr, "%d cases: %d true, %d second queries; original calls: wall-run ledge %d, mounts %d, "
               "requests %d, capsules %d, hit positions %d, consumes %d\n", n, n_true, n_query2,
               g_calls[kWallRunLedge], g_calls[kMount], g_calls[kRequest], g_calls[kCapsule], g_calls[kHitPos],
               g_calls[kConsume]);
  return k.report();
}

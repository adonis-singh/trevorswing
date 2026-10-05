// Oracle test of the wall run steering assistant (port/wallrun/assist.cpp) against the original in Spider-Man2.exe:
// the phase batches 0xf64e80 (collect 0xf65b80 with 0xf65b00) and 0xf64f10 (0xf66080, 0xf65150, 0xf65770), the
// reset vf0 0xf64d70 and the wake 0xf65ad0, with 0x35139b0 and the CRT memset running for real and the engine calls
// (component lookups, Driver_ActorPosition, the sphere database query 0x3159a10, 0x1138980, the collision request
// setup, Coll_IssueSweep, Coll_GetResult and its getters, the batch (un)scheduling) patched to logging stubs. The port
// runs on the same inputs with AssistCalls logging the same way. Compares the whole component (0x378 bytes) and the
// ordered call logs on random components and worlds.
// Needs the game files. Usage: wallrun_assist_oracle <recordings> <test set> [cases per entry]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "msm2/wallrun_assist.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wallrun;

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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN, 1e-40f};
  return k[r.next() % 12];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
Vec3 pick3(Rng& r, float lo, float hi) { return {pick(r, lo, hi), pick(r, lo, hi), pick(r, lo, hi)}; }

constexpr uint64_t kBase = 0x140000000ull;
constexpr uint64_t kMoveCls = 0xb25eed0, kTmCls = 0xb223ca0, kMoverCls = 0xc22b320, kHmmCls = 0xb221c40,
                   kMacroCls = 0xb1f1e20;

enum Call : uint32_t { kLookup, kPos, kQuery, kTmLock, kReqInit, kReqActor, kReqAdd, kReqSelf, kReqEnd, kSweep, kResult,
                       kHitPos, kHitNormal, kUnsched, kSched, kMacro };

struct Result {
  bool hit;
  Vec3 pos, normal;
};

// One random world, shared by both sides.
struct World {
  bool hasMove, hasTm, tmLocked, wallState, hasMatrix;
  Vec3 moveVel, moveNormal, actorPos, lift;
  float radius, height;
  alignas(16) Mat4 matrix;
  std::vector<AssistBox> boxes;
  std::map<uint32_t, Result> results;
  uint32_t nextHandle;
};

struct Ctx {
  World w;
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t actor[0x100] = {};
  alignas(16) uint8_t move[0x478] = {}, tm[0x800] = {}, mover[0x800] = {}, hmm[0xe00] = {}, macro[0x80] = {};
  const void* macroVt[0x20] = {};
  alignas(16) uint8_t world9f[0x10] = {}, reqActor[0x10] = {};
  // The sphere database payloads the original reads: entry +0x10 -> {shape, ..., index +8, serial +0xc}.
  struct Ref {
    const uint8_t* shape;
    uint16_t index;
    uint16_t pad;
    uint32_t serial;
  };
  struct Entry {
    uint8_t pad[0x10];
    const Ref* ref;
  };
  std::vector<std::array<uint8_t, 0x60>> shapes;
  std::vector<Ref> refs;
  std::vector<Entry> entries;
  alignas(16) uint8_t res[16][0x10] = {};
  Vec3 resPos[16], resNormal[16];
  int nres = 0;
  uint32_t handles[2] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
void need(bool ok) {
  if (!ok) std::abort();
}

uint32_t new_handle() { return c.w.nextHandle++; }

// ---- the original's side
MSABI void* s_find(uint8_t* actor80, uint64_t cls) {
  need(actor80 == c.actor + 0x80);
  call(1, kLookup), val(1, cls - kBase);
  switch (cls - kBase) {
    case kMoveCls: return c.w.hasMove ? c.move : nullptr;
    case kTmCls: return c.w.hasTm ? c.tm : nullptr;
    case kMoverCls: return c.mover;
    case kHmmCls: return c.hmm;
    case kMacroCls: return c.macro;
  }
  std::abort();
}
MSABI void* s_find2(uint8_t*, uint64_t) { std::abort(); }  // [actor+0x88] is set: Actor_FindComponent only
MSABI bool s_macro(void* self, uint32_t mask) {
  need(self == c.macro && mask == 4);
  call(1, kMacro);
  return c.w.wallState;
}
MSABI const Vec3* s_pos(void* comp) {
  (void)comp;
  call(1, kPos);
  return &c.w.actorPos;
}
MSABI int s_query(void* db, const float* sphere, const void** out, int max) {
  need(db == reinterpret_cast<void*>(kBase + 0x99e9e78) && max == 0x40);
  call(1, kQuery), put_bytes(1, sphere, 16);
  for (size_t i = 0; i < c.entries.size(); ++i) out[i] = &c.entries[i];
  return int(c.entries.size());
}
MSABI bool s_tmlock(void* tm) {
  need(tm == c.tm);
  call(1, kTmLock);
  return c.w.tmLocked;
}
MSABI void s_reqinit(void*, int type) { call(1, kReqInit), val(1, type); }
MSABI void* s_reqactor(void* actor) {
  need(actor == c.actor);
  call(1, kReqActor);
  return c.reqActor;
}
MSABI void s_reqadd(void*, void* p) {
  need(p == c.reqActor);
  call(1, kReqAdd);
}
MSABI void s_reqself(void*, void* actor) {
  need(actor == c.actor);
  call(1, kReqSelf);
}
MSABI void s_reqend(void*) { call(1, kReqEnd); }
MSABI uint32_t* s_sweep(void* world, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius,
                        uint64_t type, const char* name) {
  (void)world, (void)name;
  call(1, kSweep), val(1, *from), val(1, *to), val(1, radius), val(1, uint8_t(type));
  *out = new_handle();
  return out;
}
MSABI void* s_result(const uint32_t* h) {
  call(1, kResult), val(1, *h);
  auto it = c.w.results.find(*h);
  if (it == c.w.results.end() || !it->second.hit) return nullptr;
  need(c.nres < 16);
  c.resPos[c.nres] = it->second.pos;
  c.resNormal[c.nres] = it->second.normal;
  return c.res[c.nres++];
}
MSABI const Vec3* s_hitpos(uint8_t* res, int k) {
  need(k == 0);
  call(1, kHitPos);
  return &c.resPos[(res - c.res[0]) / 0x10];
}
MSABI const Vec3* s_hitnormal(uint8_t* res, int k) {
  need(k == 0);
  call(1, kHitNormal);
  return &c.resNormal[(res - c.res[0]) / 0x10];
}
MSABI void* s_memset(void* d, int v, size_t n) { return std::memset(d, v, n); }
MSABI void s_unsched(void*, uint16_t mask) { call(1, kUnsched), val(1, mask); }
MSABI void s_sched(void*, uint16_t mask) { call(1, kSched), val(1, mask); }

// ---- the port's side
struct Port final : AssistCalls {
  bool WallState() override {
    call(0, kLookup), val(0, kMacroCls);
    call(0, kMacro);
    return c.w.wallState;
  }
  void Unschedule(uint16_t mask) override { call(0, kUnsched), val(0, mask); }
  void Schedule(uint16_t mask) override { call(0, kSched), val(0, mask); }
  bool MoveState(Vec3* v, Vec3* n) override {
    call(0, kLookup), val(0, kMoveCls);
    if (!c.w.hasMove) return false;
    *v = c.w.moveVel;
    *n = c.w.moveNormal;
    return true;
  }
  const Mat4* ActorMatrix() override { return c.w.hasMatrix ? &c.w.matrix : nullptr; }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.w.actorPos;
  }
  int Boxes(const Vec3& centre, float radius, const AssistBox** out) override {
    const float s[4] = {centre.x, centre.y, centre.z, radius};
    call(0, kQuery), put_bytes(0, s, 16);
    *out = c.w.boxes.data();
    return int(c.w.boxes.size());
  }
  bool TmAssistLocked() override {
    call(0, kLookup), val(0, kTmCls);
    if (!c.w.hasTm) return false;
    call(0, kTmLock);
    return c.w.tmLocked;
  }
  float MoverHeight() override {
    call(0, kLookup), val(0, kMoverCls);
    float v;
    std::memcpy(&v, c.mover + 0x6e0, 4);
    return v;
  }
  float MoverHeightB() override {
    float v;
    std::memcpy(&v, c.mover[0x278] ? c.mover + 0x444 : reinterpret_cast<const uint8_t*>(&kHuge), 4);
    return v;
  }
  Vec3 ManagerCapsuleLift() override {
    call(0, kLookup), val(0, kHmmCls);
    return c.w.lift;
  }
  float ManagerRadius() override { return c.w.radius; }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    if (!sweeps++) {
      call(0, kReqInit), val(0, 3);
      call(0, kReqActor), call(0, kReqAdd), call(0, kReqSelf);
    }
    call(0, kSweep), val(0, from), val(0, to), val(0, radius), val(0, uint8_t(2));
    return new_handle();
  }
  bool SweepResult(uint32_t h, Vec3* pos, Vec3* normal) override {
    call(0, kResult), val(0, h);
    auto it = c.w.results.find(h);
    if (it == c.w.results.end() || !it->second.hit) return false;
    call(0, kHitPos), call(0, kHitNormal);
    *pos = it->second.pos;
    *normal = it->second.normal;
    return true;
  }
  void end() {
    if (sweeps) call(0, kReqEnd);
  }
  int sweeps = 0;
  static constexpr float kHuge = 1e30f;
};

template <class T>
void put(uint8_t* base, size_t off, T v) {
  std::memcpy(base + off, &v, sizeof v);
}

Vec3 unit(Rng& r) {
  const float a = r.uni(-3.2f, 3.2f), b = r.uni(-1.5f, 1.5f);
  return {std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)};
}

void random_world(Rng& r, WallRunSteeringAssistant& a) {
  World& w = c.w;
  w.hasMove = r.chance(80);
  w.hasTm = r.chance(90);
  w.tmLocked = r.chance(30);
  w.wallState = r.chance(80);
  w.hasMatrix = r.chance(95);
  w.moveVel = r.chance(90) ? unit(r) : pick3(r, -2, 2);
  w.moveNormal = r.chance(90) ? unit(r) : pick3(r, -2, 2);
  if (r.chance(3)) w.moveNormal = {0.0f, r.chance(50) ? 1.0f : -1.0f, 0.0f};
  // Exact cases: whole-metre positions and axis-aligned boxes at dyadic offsets, so the candidate tests meet their
  // bounds exactly.
  const bool exact = r.chance(25);
  const Vec3 hero = exact ? Vec3{float(int(r.next() % 1000) - 500), float(int(r.next() % 160) - 10),
                                 float(int(r.next() % 1000) - 500)}
                          : Vec3{r.uni(-500, 500), r.uni(-10, 150), r.uni(-500, 500)};
  w.actorPos = r.chance(95) ? hero : pick3(r, -500, 500);
  Vec3 X = unit(r), Z{-X.z, 0.0f, X.x};
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) reinterpret_cast<float*>(&w.matrix.r[i])[j] = 0.0f;
  w.matrix.r[0] = {X.x, X.y, X.z, 0.0f};
  w.matrix.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
  w.matrix.r[2] = {Z.x, Z.y, Z.z, 0.0f};
  w.matrix.r[3] = {hero.x, hero.y, hero.z, 1.0f};
  if (r.chance(3)) w.matrix.r[3] = {pick(r, -500, 500), pick(r, -10, 150), pick(r, -500, 500), 1.0f};
  w.lift = r.chance(50) ? Vec3{0.0f, 0.0f, 0.0f} : r.chance(80) ? Vec3{r.uni(-0.5f, 0.5f), r.uni(0, 0.5f), r.uni(-0.5f, 0.5f)}
                                                                : pick3(r, -1, 1);
  w.radius = r.chance(80) ? (r.chance(50) ? FloatFromBits(0x3ecccccb) : FloatFromBits(0x3ecccccc)) : pick(r, 0, 1);
  w.height = pick(r, 0, 60);
  put(c.mover, 0x6e0, w.height);
  c.mover[0x278] = uint8_t(r.chance(50));
  put(c.mover, 0x444, pick(r, -5, 60));
  put(c.move, 0x24c, w.moveVel);
  put(c.move, 0x35c, w.moveNormal);
  put(c.hmm, 0xd24, w.lift);
  put(c.hmm, 0xd98, w.radius);
  const void* m = w.hasMatrix ? (const void*)&w.matrix : nullptr;
  std::memcpy(c.actor, &m, 8);

  // Boxes around the hero: half of the cases none (Los Santos has none).
  w.boxes.clear();
  c.shapes.clear(), c.refs.clear(), c.entries.clear();
  const int nb = r.chance(50) ? 0 : int(r.next() % (r.chance(20) ? 40 : 6)) + 1;
  c.shapes.resize(nb), c.refs.resize(nb), c.entries.resize(nb);
  (void)a;
  const Vec4& hp = w.matrix.r[3];  // AssistCandidates reads the matrix 0xf66080 copied just before
  for (int i = 0; i < nb; ++i) {
    AssistBox b{};
    b.entityIndex = uint16_t(r.next());
    b.entitySerial = uint32_t(r.next());
    const Vec3 R0 = r.chance(90) ? unit(r) : pick3(r, -1, 1), R2 = r.chance(90) ? unit(r) : pick3(r, -1, 1);
    b.row0 = {R0.x, R0.y, R0.z, pick(r, -1, 1)};
    b.row2 = {R2.x, R2.y, R2.z, pick(r, -1, 1)};
    const float base = r.chance(80) ? hp.y : hero.y;
    b.centre = {(r.chance(80) ? hp.x : hero.x) + r.uni(-6, 6), base + r.uni(-3, 8), (r.chance(80) ? hp.z : hero.z) + r.uni(-6, 6),
                pick(r, -1, 1)};
    b.half[0] = pick(r, 0, 4), b.half[1] = pick(r, 0, 4), b.half[2] = pick(r, 0, 4);
    if (exact && r.chance(70)) {
      const float sg = r.chance(50) ? 1.0f : -1.0f;
      b.row0 = {sg, 0.0f, 0.0f, 0.0f};
      b.row2 = {0.0f, 0.0f, sg, 0.0f};
      b.half[0] = float(r.next() % 8) * 0.5f, b.half[1] = float(r.next() % 8) * 0.5f;
      b.half[2] = r.chance(50) ? 0.3f : float(r.next() % 8) * 0.5f;
      auto at = [&](float lim) { return r.chance(60) ? (r.chance(50) ? lim : -lim) : float(int(r.next() % 17) - 8) * 0.5f; };
      b.centre = {hero.x - sg * at(b.half[0] + 1.0f), 0.0f, hero.z - sg * at(b.half[2] == 0.3f ? 0.5f : b.half[2] + 0.2f), 0.0f};
      // over = hero y - (centre y + half y) = -0.5 or below = (centre y - half y) - hero y = 0 exactly.
      b.centre.y = r.chance(50) ? hero.y + 0.5f - b.half[1] : hero.y + b.half[1] + float(int(r.next() % 5) - 2) * 0.5f;
    }
    if (r.chance(10)) b.centre = {pick(r, -500, 500), pick(r, -10, 150), pick(r, -500, 500), 0.0f};
    w.boxes.push_back(b);
    auto& s = c.shapes[i];
    std::memset(s.data(), 0, s.size());
    std::memcpy(s.data() + 0x00, &b.row0, 16);
    std::memcpy(s.data() + 0x20, &b.row2, 16);
    std::memcpy(s.data() + 0x30, &b.centre, 16);
    std::memcpy(s.data() + 0x50, b.half, 12);
    for (int k = 0x10; k < 0x20; ++k) s[k] = uint8_t(r.next());
    for (int k = 0x40; k < 0x50; ++k) s[k] = uint8_t(r.next());
    s[0x5c] = uint8_t(r.next()), s[0x5d] = uint8_t(r.next()), s[0x5e] = uint8_t(r.next());
    s[0x5f] = 2;
    c.refs[i] = {s.data(), b.entityIndex, 0, b.entitySerial};
  }
  for (int i = 0; i < nb; ++i) c.entries[i].ref = &c.refs[i];
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_assist_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x29bd860, (const void*)&s_find},     {0x29bea20, (const void*)&s_find2},  {0x29ba760, (const void*)&s_pos},
      {0x3159a10, (const void*)&s_query},    {0x1138980, (const void*)&s_tmlock}, {0x2bcdee0, (const void*)&s_reqinit},
      {0x2be4170, (const void*)&s_reqactor}, {0x2bd6cd0, (const void*)&s_reqadd}, {0x2bd6bc0, (const void*)&s_reqself},
      {0x2bd6b90, (const void*)&s_reqend},   {0x2c00900, (const void*)&s_sweep},  {0x2beea10, (const void*)&s_result},
      {0x2bf1a40, (const void*)&s_hitpos},   {0x2bf1960, (const void*)&s_hitnormal},
      {0x29ba130, (const void*)&s_unsched},  {0x29ba9f0, (const void*)&s_sched},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  // The identity matrix a static initializer completes at startup (the file holds only its first 1.0).
  Mat4& identity = o.exe.ref<Mat4>(0xa019980);
  identity = {};
  identity.r[0].x = identity.r[1].y = identity.r[2].z = identity.r[3].w = 1.0f;
  c.macroVt[0x60 / 8] = (const void*)&s_macro;
  const void* p = c.macroVt;
  std::memcpy(c.macro, &p, 8);
  put(c.actor, 0x88, uint16_t(1));
  auto o_collect = o.fn<MSABI void (*)(void**, int)>(0xf64e80);
  auto o_issue = o.fn<MSABI void (*)(void**, int)>(0xf64f10);
  auto o_init = o.fn<MSABI void (*)(void*)>(0xf64d70);
  auto o_wake = o.fn<MSABI void (*)(void*)>(0xf65ad0);

  alignas(16) WallRunSteeringAssistant orig, port, start;
  const char* names[] = {"reset", "wake", "collect", "issue"};
  uint64_t hits = 0, pulls = 0, cands = 0;
  for (int op = 0; op < 4; ++op) {
    for (int i = 0; i < n; ++i) {
      // A random component: mostly the shape a running wall run leaves, sometimes any bytes.
      auto* b = reinterpret_cast<uint8_t*>(&start);
      for (size_t j = 0; j < sizeof start; ++j) b[j] = uint8_t(r.next());
      const void* actor = c.actor;
      std::memcpy(b + 0x10, &actor, 8);
      start.batch_flags = 1;
      start.issued = uint8_t(r.chance(75));
      start.active = uint8_t(r.chance(70));
      start.f36c = pick(r, -5, 30), start.f370 = pick(r, -5, 30);
      const bool whole = r.chance(30);
      const Vec4 hp{r.uni(-500, 500), whole ? float(int(r.next() % 160) - 10) : r.uni(-10, 150), r.uni(-500, 500), 1.0f};
      start.actor_xf.r[3] = r.chance(95) ? hp : Vec4{pick(r, -500, 500), pick(r, -10, 150), pick(r, -500, 500), 1.0f};
      c.w.results.clear();
      c.w.nextHandle = uint32_t(r.next() | 1);
      WallRunAssistSweep* recs[13] = {&start.up};
      for (int j = 0; j < 6; ++j) recs[1 + j] = &start.plus[j], recs[7 + j] = &start.minus[j];
      for (WallRunAssistSweep* s : recs) {
        s->handle = r.chance(97) ? uint32_t(r.next()) : recs[0]->handle;
        Result q{r.chance(55), {}, {}};
        const float y = start.actor_xf.r[3].y;
        q.pos = {pick(r, -500, 500), r.chance(90) ? y + r.uni(-1, 25) : pick(r, -20, 200), pick(r, -500, 500)};
        if (r.chance(15)) q.pos.y = y + 4.0f + float(r.next() % 10) * 0.5f;  // the weight's ramp ends exactly
        if (whole && r.chance(30)) q.pos.y = y + float(r.next() % 16);       // the gap test's bound exactly
        if (r.chance(2)) q.pos.y = r.chance(50) ? NAN : -NAN;
        q.normal = pick3(r, -1, 1);
        if (!c.w.results.count(s->handle)) c.w.results[s->handle] = q;
      }
      random_world(r, start);

      orig = start, port = start;
      for (auto& lg : c.log) lg.clear();
      c.nres = 0;
      void* arr[2] = {&orig, &orig};
      const uint32_t h0 = c.w.nextHandle;
      Port pc;
      switch (op) {
        case 0: o_init(&orig), AssistInit(port); break;
        case 1: o_wake(&orig), AssistWake(port, pc); break;
        case 2: o_collect(arr, 1), AssistCollect(port, pc); break;
        case 3:
          o_issue(arr, 1);
          c.w.nextHandle = h0;
          AssistIssue(port, pc);
          pc.end();
          break;
      }
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&port), sizeof port},
                 {reinterpret_cast<const uint8_t*>(&orig), sizeof orig}, names[op], i);
      k.eq_bytes(c.log[0], c.log[1], "calls", i);
      if (op == 2 && start.issued) {
        hits += orig.up.hit;
        pulls += !(orig.f364 == 0.0f);
      }
      if (op == 3) cands += orig.cand_count;
    }
  }
  std::fprintf(stderr, "%d cases per entry; collect: %llu up hits, %llu pulls; issue: %llu candidates\n", n,
               (unsigned long long)hits, (unsigned long long)pulls, (unsigned long long)cands);
  return k.report();
}

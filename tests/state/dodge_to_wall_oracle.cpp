// Oracle test of the dodge-to-wall probes and TransitionDodgeToWall (port/state/dodge_to_wall.cpp) on random
// targeting states, hits and answers. From Spider-Man2.exe as they are: the evaluation 0x114d8f0, the arming
// 0x1142eb0 (with State_Dt 0x29ba820 and EngineCos), the fan 0x114a9b0 (with 0x3129560), the candidates 0x114add0,
// the getter 0x1148660, TM +0xd0 0x11050c0 and TM +0xd8 0x1105280 (with the data constructor 0x12cfc60), the hit accessors real; as
// logging stubs Coll_GetResult 0x2beea10, Coll_IssueSweep 0x2c00900, Coll_IssueRay 0x2c006d0, the hit actor
// 0x2bf1720, Actor_FindComponent 0x29bd860 / 0x29bea20, 0xb0e430 / 0xb0e410, the tracker target 0xf310a0, the
// getter 0x1148660 (for 0x11050c0), 0xfb9650, 0x34d2ae0 and the state request. Compares the block / targeting bytes
// the originals write, results and the call logs. DUMP=1 prints the first differing pair of logs and stops.
// Needs the game files. Usage: state_dodge_to_wall_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/dodge_to_wall.h"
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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.05f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}
float comp(Rng& r, float lo, float hi) { return r.chance(2) ? ext(r) : r.uni(lo, hi); }

constexpr uint32_t kBlock2 = 0x14d10, kConfig = 0x14ec0, kArmed = 0x1503e;
constexpr uint32_t kC225640 = 0xc225640, kBe27550 = 0xbe27550, kAe918a0 = 0xae918a0;

enum Call : uint32_t { kResult = 1, kSweep, kRay, kActor, kComp, kB430, kB410, kTrk, kGet, kStance, kHandle, kReq, kGetButton };

// A handle names a slot of `hits`: 0 or a stale handle has no result.
struct ResultObj {
  const DodgeWallHit* hits;
};
struct ActorObj {
  uint8_t b[0x90];
  bool c225640, be27550, ae918a0, b430, b410;
  uint16_t type;
  uint8_t comp[0x3e0];  // the 0xbe27550 component (+0x3d6 type); also 0xae918a0's object
};

struct Ctx {
  std::vector<uint8_t> log[2];
  DodgeWallHit hits[64];
  bool present[64];
  ResultObj res[64];
  uint64_t actorOf[64];  // hit slot -> actor (0 none)
  ActorObj actors[4];
  uint32_t nextHandle;
  bool trk, hasTrk;
  uint32_t stance;
  uint64_t handleOut;
  bool reqAns;
  const DodgeWallBlock* got;  // the 0x1148660 stub's answer
  uint8_t gotBlock[0x1b0];
  alignas(16) uint8_t tm[0x800], cache[0x300], tmVt[0x60], tracker[0x10], cf0[0x10];
  const void* tm50Vt[0x10];
  uint8_t tm50[0x10];
} c;

alignas(16) uint8_t T[0x15100];

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T_>
void val(int who, T_ v) {
  put_bytes(who, &v, sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T_>
void put(uint8_t* at, const T_& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

// Results 1..63: hit slot = handle.
const DodgeWallHit* result(int who, uint32_t* h) {
  const uint32_t k = *h;
  val(who, kResult), val(who, k);
  *h = 0;
  if (k == 0 || k >= 64 || !c.present[k]) return nullptr;
  c.present[k] = false;  // a result is read once
  return &c.hits[k];
}
uint32_t issue(int who, Call kind, const Vec3& a, const Vec3& b, float radius, uint8_t type) {
  val(who, kind), val(who, a), val(who, b), val(who, radius), val(who, type);
  return c.nextHandle++;
}

// The request's bytes without the base's unwritten +0x1d..+0x20 and +0x23 (0x119e0f0).
void logReq(int who, const DodgeToWallData& d) {
  uint8_t b[0x51];
  std::memcpy(b, &d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0;
  put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI const ResultObj* s_result(uint32_t* h) {
  const uint32_t k = *h;
  const DodgeWallHit* hit = result(1, h);
  if (!hit) return nullptr;
  c.res[k].hits = hit;
  return &c.res[k];
}
MSABI uint32_t* s_sweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius, uint8_t type,
                        const void*) {
  *out = issue(1, kSweep, *from, *to, radius, type);
  return out;
}
MSABI uint32_t* s_ray(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, uint8_t f, uint8_t type,
                      const void*) {
  need(f == 0);
  *out = issue(1, kRay, *from, *to, 0.0f, type);
  return out;
}
MSABI const ActorObj* s_actor(const ResultObj* r, uint32_t i) {
  need(i == 0);
  const int k = int(r->hits - c.hits);
  val(1, kActor), val(1, k);
  return reinterpret_cast<const ActorObj*>(c.actorOf[k]);
}
const void* findComp(const ActorObj* a, uint64_t cls) {
  const uint64_t base = ts::Oracle::get().exe.base;
  val(1, kComp), val(1, uint32_t(cls - base));
  if (cls == base + kC225640) return a->c225640 ? a->comp : nullptr;
  if (cls == base + kBe27550) return a->be27550 ? a->comp : nullptr;
  if (cls == base + kAe918a0) return a->ae918a0 ? a->comp + 0x10 : nullptr;
  std::abort();
}
MSABI const void* s_find80(const uint8_t* p, uint64_t cls) {
  return findComp(reinterpret_cast<const ActorObj*>(p - 0x80), cls);
}
MSABI const void* s_find58(const uint8_t* p, uint64_t cls) {
  return findComp(reinterpret_cast<const ActorObj*>(p - 0x58), cls);
}
const ActorObj* ownerOf(const uint8_t* comp) {
  for (auto& a : c.actors)
    if (comp == a.comp + 0x10) return &a;
  std::abort();
}
MSABI bool s_b430(const uint8_t* comp) { return val(1, kB430), ownerOf(comp)->b430; }
MSABI bool s_b410(const uint8_t* comp) { return val(1, kB410), ownerOf(comp)->b410; }
MSABI bool s_trk(const uint8_t* t) { return need(t == c.tracker), val(1, kTrk), c.trk; }
MSABI const DodgeWallBlock* s_get(const uint8_t* t) { return need(t == T), val(1, kGet), c.got; }
MSABI const DodgeWallBlock* s_getButton(const uint8_t* t) { return need(t == T), val(1, kGetButton), c.got; }
MSABI uint32_t s_stance(const uint8_t* p) { return need(p == c.cf0), val(1, kStance), c.stance; }
MSABI uint64_t* s_handle(uint64_t* out, const uint32_t* id) {
  val(1, kHandle), val(1, *id);
  *out = c.handleOut;
  return out;
}
MSABI bool s_req(void* tm50, const void* cls, const DodgeToWallData* d) {
  need(tm50 == c.tm50 && cls == (const void*)(ts::Oracle::get().exe.base + 0xb244c70));
  val(1, kReq), logReq(1, *d);
  return c.reqAns;
}

// ---- the port's env ----
struct Port final : DodgeWallEnv, DodgeToWallEnv {
  const DodgeWallHit* Result(uint32_t* h) override { return result(0, h); }
  uint32_t Sweep(const Vec3& a, const Vec3& b, float radius, uint8_t type) override {
    return issue(0, kSweep, a, b, radius, type);
  }
  uint32_t Ray(const Vec3& a, const Vec3& b, uint8_t type) override { return issue(0, kRay, a, b, 0.0f, type); }
  uint64_t HitActor(const DodgeWallHit& h) override {
    const int k = int(&h - c.hits);
    val(0, kActor), val(0, k);
    return c.actorOf[k];
  }
  const ActorObj& A(uint64_t a) { return *reinterpret_cast<const ActorObj*>(a); }
  bool ActorHasC225640(uint64_t a) override { return val(0, kComp), val(0, kC225640), A(a).c225640; }
  int32_t ActorBe27550Type(uint64_t a) override {
    val(0, kComp), val(0, kBe27550);
    return A(a).be27550 ? int32_t(A(a).type) : -1;
  }
  bool ActorHasAe918a0(uint64_t a) override { return val(0, kComp), val(0, kAe918a0), A(a).ae918a0; }
  bool Ae918a0B0e430(uint64_t a) override { return val(0, kB430), A(a).b430; }
  bool Ae918a0B0e410(uint64_t a) override { return val(0, kB410), A(a).b410; }
  uint32_t ActorId(uint64_t a) override {
    uint16_t w;
    uint32_t d;
    std::memcpy(&w, A(a).b + 8, 2);
    std::memcpy(&d, A(a).b + 0xc, 4);
    return uint32_t(w & 0x7ff) << 20 | (d & 0xfffff);
  }

  bool TrackerTarget() override { return c.hasTrk && (val(0, kTrk), c.trk); }
  const DodgeWallBlock* Target() override { return val(0, kGet), c.got; }
  const DodgeWallBlock* ButtonTarget() override { return val(0, kGetButton), c.got; }
  uint32_t Stance() override { return val(0, kStance), c.stance; }
  uint64_t Handle(uint32_t id) override { return val(0, kHandle), val(0, id), c.handleOut; }
  bool Request(const DodgeToWallData& d) override { return val(0, kReq), logReq(0, d), c.reqAns; }
};

DodgeWallHero hero() {
  DodgeWallHero h;
  std::memcpy(&h.up, T + 0x64, 12);
  std::memcpy(&h.pos, T + 0x84, 12);
  std::memcpy(&h.vel, T + 0x148, 12);
  std::memcpy(&h.speed, T + 0x178, 4);
  return h;
}

Vec3 unit(Rng& r) {
  Vec3 v{r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  if (l > 1e-3f) v = {v.x / l, v.y / l, v.z / l};
  return v;
}

void randomHero(Rng& r) {
  const Vec3 up = r.chance(80) ? Vec3{0, 1, 0} : unit(r);
  const Vec3 pos{r.uni(-50, 50), r.uni(-5, 30), r.uni(-50, 50)};
  const Vec3 vel = r.chance(5) ? Vec3{0, 0, 0} : Vec3{comp(r, -15, 15), comp(r, -10, 10), comp(r, -15, 15)};
  put(T + 0x64, up);
  put(T + 0x84, pos);
  put(T + 0x148, vel);
  const float speed = r.chance(10) ? comp(r, 0, 5) : std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
  put(T + 0x178, speed);
}

// A hit near `at`: some on the thresholds' sides, some degenerate.
void randomHit(Rng& r, int k, const Vec3& at, float spread) {
  DodgeWallHit& h = c.hits[k];
  std::memset(&h, 0, sizeof h);
  h.fraction = r.chance(5) ? ext(r) : r.uni(0, 1);
  h.flags = r.chance(85) ? 0x43f : uint32_t(r.next() & 0x1fe);
  h.entity = uint32_t(r.next());
  h.normal = r.chance(70) ? Vec3{r.uni(-1, 1), r.uni(-0.7f, 0.7f), r.uni(-1, 1)} : unit(r);
  if (r.chance(2)) h.normal = {ext(r), ext(r), ext(r)};
  if (r.chance(5)) h.normal.y = r.chance(50) ? 0.6f : -0.6f;  // the wall test's |y| bound
  h.pos = {at.x + r.uni(-spread, spread), at.y + r.uni(-3.0f, 1.0f), at.z + r.uni(-spread, spread)};
  if (r.chance(2)) h.pos.x = ext(r);
  h.material = int16_t(r.next());
  c.present[k] = r.chance(75);
  c.actorOf[k] = r.chance(20) ? (uint64_t)&c.actors[r.next() % 4] : 0;
}

void randomActors(Rng& r) {
  for (auto& a : c.actors) {
    std::memset(a.b, 0, sizeof a.b);
    put<uint16_t>(a.b + 0x88, uint16_t(r.chance(50) ? 0 : 1 + r.next() % 3));
    put<uint16_t>(a.b + 8, uint16_t(r.next()));
    put<uint32_t>(a.b + 0xc, uint32_t(r.next()));
    a.c225640 = r.chance(20), a.be27550 = r.chance(40), a.ae918a0 = r.chance(40);
    a.b430 = r.chance(50), a.b410 = r.chance(50);
    a.type = uint16_t(r.next() % 9);
    put(a.comp + 0x3d6, a.type);
  }
}

void bytesEq(ts::Checker& k, const void* got, const void* want, size_t n, const char* what, int i) {
  k.eq_bytes({static_cast<const uint8_t*>(got), n}, {static_cast<const uint8_t*>(want), n}, what, i);
}

bool logs(ts::Checker& k, const char* what, int i) {
  if (k.eq_bytes(c.log[0], c.log[1], what, i) || !getenv("DUMP")) return true;
  for (int who = 0; who < 2; ++who) {
    std::fprintf(stderr, who ? "exe : " : "port: ");
    for (uint8_t b : c.log[who]) std::fprintf(stderr, "%02x", b);
    std::fprintf(stderr, "\n");
  }
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_dodge_to_wall_oracle"};
  Rng r(11);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x2beea10, (const void*)&s_result}, {0x2c00900, (const void*)&s_sweep}, {0x2c006d0, (const void*)&s_ray},
      {0x2bf1720, (const void*)&s_actor},  {0x29bd860, (const void*)&s_find80}, {0x29bea20, (const void*)&s_find58},
      {0xb0e430, (const void*)&s_b430},    {0xb0e410, (const void*)&s_b410},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  auto oEval = o.fn<MSABI void (*)(uint8_t*, uint8_t*)>(0x114d8f0);
  auto oArm = o.fn<MSABI void (*)(uint8_t*)>(0x1142eb0);
  auto oIssue = o.fn<MSABI void (*)(uint8_t*, void*, void*, uint8_t*)>(0x114a9b0);
  auto oCand = o.fn<MSABI void (*)(uint8_t*, void*, void*, uint8_t*)>(0x114add0);
  auto oGet = o.fn<MSABI const uint8_t* (*)(uint8_t*)>(0x1148660);
  Port port;
  int passed = 0, candidates = 0, armed = 0;

  for (int i = 0; i < n; ++i) {
    randomActors(r);
    randomHero(r);
    const DodgeWallHero h = hero();
    uint8_t* B = T + kBlock2;
    DodgeWallBlock blk;

    // evaluation (and the getter on the same state)
    {
      for (size_t j = 0; j < sizeof blk; ++j) B[j] = uint8_t(r.next());
      DodgeWallBlock& b = *reinterpret_cast<DodgeWallBlock*>(B);
      b.dir = unit(r);
      b.count = r.chance(10) ? 0 : uint32_t(1 + r.next() % 6);
      b.flags = uint8_t(r.next() | (r.chance(80) ? 8 : 0));
      const uint32_t stamp = uint32_t(r.next());
      b.stamp = r.chance(10) ? stamp : stamp ^ 1;
      o.exe.ref<uint32_t>(0xc10e708) = stamp;
      int slot = 1;
      for (uint32_t j = 0; j < 6; ++j) {
        b.pos[j] = {h.pos.x + r.uni(-3, 3), h.pos.y + r.uni(-3, 3), h.pos.z + r.uni(-3, 3)};
        for (int q = 0; q < 4; ++q) {
          b.verify[j * 4 + q] = r.chance(5) ? 0 : uint32_t(slot);
          const Vec3 at = q == 2 ? Vec3{b.pos[j].x, b.pos[j].y - 0.8f, b.pos[j].z}
                                 : q == 3 ? Vec3{b.pos[j].x, b.pos[j].y - 2.0f, b.pos[j].z} : b.pos[j];
          randomHit(r, slot, at, q < 2 ? 0.7f : 2.0f);
          ++slot;
        }
      }
      std::memcpy(&blk, B, sizeof blk);
      bool present[64];
      std::memcpy(present, c.present, sizeof present);
      for (auto& l : c.log) l.clear();
      const bool viaGet = r.chance(30);
      const uint8_t* want = nullptr;
      if (viaGet) want = oGet(T);
      else oEval(T, B);
      std::memcpy(c.present, present, sizeof present);
      const DodgeWallBlock* got = nullptr;
      if (viaGet) got = DodgeWallTarget(blk, h, stamp, port);
      else DodgeWallEvaluate(blk, h, stamp, port);
      bytesEq(k, &blk, B, sizeof blk, "0x114d8f0 block", i);
      if (viaGet) k.eq_u32(got != nullptr, want != nullptr, "0x1148660 result", i);
      logs(k, "0x114d8f0 calls", i);
      passed += (B[0x1ac] & 4) != 0;
    }

    // arming
    {
      for (size_t j = 0; j < sizeof blk; ++j) B[j] = uint8_t(r.next());
      DodgeWallConfig cfg;
      cfg.dir = r.chance(60) ? Vec3{0, 0, 0} : r.chance(10) ? Vec3{NAN, 0, 0} : unit(r);
      cfg.maxRange = r.chance(60) ? -1.0f : comp(r, -1, 4);
      cfg.baseRange = r.chance(60) ? -1.0f : comp(r, -1, 1);
      cfg.maxAngle = r.chance(60) ? -1.0f : comp(r, -10, 120);
      cfg.angle = r.chance(60) ? -1.0f : comp(r, -5, 30);
      cfg.minSpeed = r.chance(60) ? -1.0f : comp(r, -1, 8);
      cfg.lookAhead = r.chance(60) ? -1.0f : comp(r, -1, 1);
      cfg.flag0 = uint8_t(r.next());
      std::memset(cfg.pad, 0, sizeof cfg.pad);
      std::memcpy(T + kConfig, &cfg, sizeof cfg);
      const bool on = r.chance(85);
      T[kArmed] = on ? uint8_t(1 + r.next() % 255) : 0;
      const float scale = r.chance(90) ? 1.0f : r.uni(0, 2);
      put(T + 0x18, scale);
      const double dt = r.chance(80) ? 1.0 / 30 : double(r.uni(0, 0.1f));
      o.exe.ref<double>(0xc10e6e8) = dt;
      std::memcpy(&blk, B, sizeof blk);
      oArm(T);
      DodgeWallArm(blk, cfg, on, h, float(sf(float(dt)) * sf(scale)));
      bytesEq(k, &blk, B, sizeof blk, "0x1142eb0 block", i);
      armed += (B[0x1ac] & 8) != 0;
    }

    // fan
    {
      DodgeWallBlock& b = *reinterpret_cast<DodgeWallBlock*>(B);
      if (r.chance(50)) b.flags |= 8;
      if (r.chance(10)) b.range = comp(r, 0, 3);
      if (r.chance(10)) b.angle = comp(r, 0, 30);
      std::memcpy(&blk, B, sizeof blk);
      for (auto& l : c.log) l.clear();
      c.nextHandle = 1;
      oIssue(T, nullptr, nullptr, B);
      c.nextHandle = 1;
      DodgeWallIssue(blk, h, port);
      bytesEq(k, &blk, B, sizeof blk, "0x114a9b0 block", i);
      logs(k, "0x114a9b0 calls", i);
    }

    // candidates from the fan's hits
    {
      DodgeWallBlock& b = *reinterpret_cast<DodgeWallBlock*>(B);
      if (r.chance(30)) b.flags ^= 1;
      if (r.chance(30)) b.flags ^= 2;
      if (r.chance(10)) b.maxDot = comp(r, -1, 1);
      const float range = r.chance(80) ? b.range : comp(r, 0, 3);
      b.range = range;
      // A wall ahead: the fan's hits on a plane through hero + dir * (range * t).
      const Vec3 wallN = unit(r);
      for (int j = 0; j < 18; ++j) {
        const int slot = 1 + j;
        b.fan[j] = r.chance(5) ? 0 : uint32_t(slot);
        const float t = r.uni(0, 1);
        const Vec3 at{h.pos.x + b.dir.x * range * t, h.pos.y + 1.5f, h.pos.z + b.dir.z * range * t};
        randomHit(r, slot, at, 1.0f);
        c.hits[slot].fraction = r.chance(90) ? t + r.uni(-0.2f, 0.2f) : ext(r);
        if (r.chance(60)) c.hits[slot].normal = {-wallN.x, r.uni(-0.7f, 0.7f), -wallN.z};
      }
      std::memcpy(&blk, B, sizeof blk);
      bool present[64];
      std::memcpy(present, c.present, sizeof present);
      for (auto& l : c.log) l.clear();
      c.nextHandle = 100;
      oCand(T, nullptr, nullptr, B);
      std::memcpy(c.present, present, sizeof present);
      c.nextHandle = 100;
      DodgeWallCandidates(blk, port);
      bytesEq(k, &blk, B, sizeof blk, "0x114add0 block", i);
      logs(k, "0x114add0 calls", i);
      candidates += b.count;
    }
  }

  // TM +0xd0 0x11050c0 with the getter, tracker, stance, handle and request as stubs.
  const std::pair<uint32_t, const void*> tmPatches[] = {
      {0xf310a0, (const void*)&s_trk},     {0x1148660, (const void*)&s_get}, {0xfb9650, (const void*)&s_stance},
      {0x34d2ae0, (const void*)&s_handle},
  };
  for (auto [rva, fn] : tmPatches) o.exe.patch_jump(rva, fn);
  c.tm50Vt[0x50 / 8] = (const void*)&s_req;
  put64(c.tm50, c.tm50Vt);
  put64(c.tm + 0x50, c.tm50);
  put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0x258, T);
  put64(c.cache + 0x1f0, c.cf0);
  auto oTrans = o.fn<MSABI bool (*)(uint8_t*)>(0x11050c0);
  const uint32_t typeId = o.exe.ref<uint32_t>(0xb244cec);
  int requests = 0;
  for (int i = 0; i < n; ++i) {
    const uint32_t f7c0 = r.chance(60) ? 0u : uint32_t(r.next()) & 0x1400;
    put(c.tm + 0x7c0, f7c0);
    c.hasTrk = r.chance(50), c.trk = r.chance(30);
    put64(c.cache + 0x250, c.hasTrk ? c.tracker : nullptr);
    for (auto& b : c.gotBlock) b = uint8_t(r.next());
    DodgeWallBlock& g = *reinterpret_cast<DodgeWallBlock*>(c.gotBlock);
    g.selNormal = r.chance(5) ? Vec3{ext(r), ext(r), ext(r)} : unit(r);
    c.got = r.chance(70) ? &g : nullptr;
    c.stance = uint32_t(r.next()), c.handleOut = r.next(), c.reqAns = r.chance(70);
    for (auto& l : c.log) l.clear();
    const bool want = oTrans(c.tm);
    const bool got = TransitionDodgeToWall(f7c0, typeId, port);
    k.eq_u32(got, want, "0x11050c0 result", i);
    logs(k, "0x11050c0 calls", i);
    requests += want;
  }
  // TM +0xd8 0x1105280(tm, flags) with the button block's getter 0x1148620 as a stub.
  o.exe.patch_jump(0x1148620, (const void*)&s_getButton);
  auto oButton = o.fn<MSABI bool (*)(uint8_t*, uint64_t)>(0x1105280);
  int buttonRequests = 0;
  for (int i = 0; i < n; ++i) {
    const uint32_t f7c0 = r.chance(60) ? 0u : uint32_t(r.next()) & 0x1400;
    put(c.tm + 0x7c0, f7c0);
    const float stick = r.chance(70) ? r.uni(0.0f, 1.0f) : r.chance(50) ? 0.01f : ext(r);
    put(c.tm + 0x7d4, stick);
    const uint8_t flags = r.chance(80) ? uint8_t(r.next() & 0x7f) : uint8_t(r.next());
    c.hasTrk = r.chance(50), c.trk = r.chance(30);
    put64(c.cache + 0x250, c.hasTrk ? c.tracker : nullptr);
    for (auto& b : c.gotBlock) b = uint8_t(r.next());
    DodgeWallBlock& g = *reinterpret_cast<DodgeWallBlock*>(c.gotBlock);
    g.selNormal = r.chance(5) ? Vec3{ext(r), ext(r), ext(r)} : r.chance(5) ? Vec3{0, r.uni(-1, 1), 0} : unit(r);
    c.got = r.chance(70) ? &g : nullptr;
    c.stance = uint32_t(r.next()), c.handleOut = r.next(), c.reqAns = r.chance(70);
    for (auto& l : c.log) l.clear();
    const bool want = oButton(c.tm, uint64_t(r.next() & ~0xffull) | flags);
    const bool got = TransitionDodgeWallButton(f7c0, stick, flags, typeId, port);
    k.eq_u32(got, want, "0x1105280 result", i);
    logs(k, "0x1105280 calls", i);
    buttonRequests += want;
  }
  std::fprintf(stderr, "%d cases: %d passed evaluations, %d armed, %d candidates, %d requests, %d button requests\n", n,
               passed, armed, candidates, requests, buttonRequests);
  return k.report();
}

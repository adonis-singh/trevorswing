// Oracle test of the perch walk-off (port/state/beam.cpp): HeroBeamCollision's side sweeps 0xf11820, their results
// 0xf11e00 and the side input test 0xf116a0, and the walk-off 0x1204a40 (with the HeroStateRun data 0x1301d00 /
// 0x1302190 / 0x13020c0 native in the exe). The exe runs on a fake component, actor, config, Local, TM, cache, mover,
// platform, hunter and lock; its engine calls (config lookup, the collision request, Coll_IssueSweep / GetResult and
// the hit accessors, the platform, 0x36fd9c0, HeroState_RequestTransition, EntityHandle_Resolve, 0x114f520, the lock
// vf+0x50) go to stubs that answer and append to a call log, and the port's envs append the same records. Per case:
// random config, point, side, stick, angle, hits and answers; the component bytes, the run request and the logs must
// match. Needs the game files.
//
//   state_beam_walk_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      default: return uni(-range, range);
    }
  }
};

Vec3 unit(Rng& r) {
  const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{1, 0, 0};
}

enum Id { kSweep = 1, kResult, kPlatform, kPack, kRequest, kSkip, kLock };
struct Call {
  int id;
  uint32_t a, b;
  float f[7];
  bool operator==(const Call& o) const { return id == o.id && a == o.a && b == o.b && !std::memcmp(f, o.f, sizeof f); }
};
std::vector<Call> g_log;
void log(int id, uint32_t a = 0, uint32_t b = 0, std::initializer_list<float> f = {}) {
  Call c{id, a, b, {}};
  int i = 0;
  for (float x : f) c.f[i++] = x;
  g_log.push_back(c);
}

// The answers of one case.
struct Answers {
  bool hit[4];
  float hitY[4];
  uint32_t hitFlags[4];
  bool mover, platform, accept, hunter, resolves, lock;
  float m[16];
  uint16_t entHi;
  uint32_t entLo;
} g_a;

alignas(16) uint8_t g_comp[0x420], g_actor[0x100], g_owner[0x10], g_cfg[0x200];
alignas(16) uint8_t g_loc[0x200], g_tm[0x800], g_cache[0x300], g_mover[0x10], g_plat[0x10], g_hunter[0x10];
alignas(16) uint8_t g_lockObj[0x10], g_ent[0x20], g_ref[0x40], g_res[4][0x10];
alignas(16) uint8_t g_req[0x60];
alignas(16) float g_hitPos[4][3];
void* g_lockVt[0x20];
const void* g_runCls;
bool g_reqSeen;

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI const void* s_compList(const void*, const void*) { return g_owner; }
MSABI const void* s_config(const void* owner) {
  need(owner == g_owner);
  return g_cfg;
}
MSABI void* s_reqInit(void* req, uint32_t) { return req; }
MSABI uint64_t s_reqActorId(const void*) { return 0; }
MSABI void s_reqNop2(void*, uint64_t) {}
MSABI void s_reqNop1(void*) {}
uint32_t g_nextHandle;
MSABI uint32_t* s_sweep(const void*, uint32_t* out, const void*, const float* from, const float* to, float radius,
                        uint8_t mode, const void*) {
  need(mode == 2);
  const uint32_t slot = g_nextHandle++;
  log(kSweep, slot, 0, {from[0], from[1], from[2], to[0], to[1], to[2], radius});
  *out = 0x100 + slot;
  return out;
}
MSABI const void* s_result(const uint32_t* h) {
  const uint32_t slot = *h - 0x100;
  need(slot < 4);
  log(kResult, slot);
  return g_a.hit[slot] ? g_res[slot] : nullptr;
}
int slotOf(const void* res) {
  for (int i = 0; i < 4; i++)
    if (res == g_res[i]) return i;
  std::abort();
}
MSABI const float* s_hitPos(const void* res, uint32_t i) {
  need(i == 0);
  const int s = slotOf(res);
  g_hitPos[s][1] = g_a.hitY[s];
  return g_hitPos[s];
}
MSABI uint32_t s_hitFlags(const void* res, uint32_t i) {
  need(i == 0);
  return g_a.hitFlags[slotOf(res)];
}

MSABI const void* s_platform(const void* mover) {
  need(mover == g_mover);
  return g_a.platform ? g_plat : nullptr;
}
MSABI float* s_matrix(const void* plat, float* out) {
  need(plat == g_plat);
  log(kPlatform);
  std::memcpy(out, g_a.m, sizeof g_a.m);
  return out;
}
MSABI uint16_t s_pack(const float* d) {
  log(kPack, 0, 0, {d[0], d[1], d[2]});
  return 0x5a3c;
}
MSABI bool s_request(const void* loc, const void* cls, const uint8_t* data) {
  need(loc == g_loc && cls == g_runCls);
  std::memcpy(g_req, data, sizeof g_req);
  g_reqSeen = true;
  float speed, speed3f;
  uint32_t type;
  std::memcpy(&speed, data + 0x33, 4);
  std::memcpy(&type, data + 0x37, 4);
  std::memcpy(&speed3f, data + 0x3f, 4);
  uint16_t dir;
  std::memcpy(&dir, data + 0x43, 2);
  need(dir == 0x5a3c);
  log(kRequest, type, 0, {speed, speed3f});
  return g_a.accept;
}
MSABI const void* s_resolve(const uint64_t* h) {
  uint64_t want;
  std::memcpy(&want, g_ref + 0x34, 8);
  need(*h == want);
  return g_a.resolves ? g_ent : nullptr;
}
MSABI void s_skip(const void* hunter, uint32_t id, float time) {
  need(hunter == g_hunter);
  log(kSkip, id, 0, {time});
}
MSABI void s_lock(const void* obj, uint32_t index, uint32_t set, float time) {
  need(obj == g_lockObj);
  log(kLock, index, set, {time});
}

BeamWalkConfig& cfgOf() { return *reinterpret_cast<BeamWalkConfig*>(g_cfg + 0x158); }

BeamCollision readComp() {
  BeamCollision c{};
  std::memcpy(&c.point, g_comp + 0x3f8, 12);
  std::memcpy(&c.side, g_comp + 0x404, 12);
  c.clear[0] = g_comp[0x410];
  c.clear[1] = g_comp[0x411];
  c.pending = g_comp[0x412];
  c.valid = g_comp[0x413];
  c.charge = g_comp[0x414];
  return c;
}
bool sameComp(const BeamCollision& a, const BeamCollision& b) {
  return !std::memcmp(&a.point, &b.point, 12) && !std::memcmp(&a.side, &b.side, 12) && a.clear[0] == b.clear[0] &&
         a.clear[1] == b.clear[1] && a.pending == b.pending && a.valid == b.valid && a.charge == b.charge;
}

struct PortCollision final : BeamCollisionEnv {
  int next = 0;
  void Sweep(int slot, const Vec3& from, const Vec3& to, float radius) override {
    need(slot == next++);
    log(kSweep, uint32_t(slot), 0, {from.x, from.y, from.z, to.x, to.y, to.z, radius});
  }
  bool Result(int slot, BeamSideHit* hit) override {
    log(kResult, uint32_t(slot));
    if (!g_a.hit[slot]) return false;
    *hit = {g_a.hitY[slot], g_a.hitFlags[slot]};
    return true;
  }
};

struct PortWalkoff final : BeamWalkoffEnv {
  uint32_t TmF7c0() override {
    uint32_t v;
    std::memcpy(&v, g_tm + 0x7c0, 4);
    return v;
  }
  bool PlatformRotation(Mat3* m) override {
    if (!g_a.mover || !g_a.platform) return false;
    log(kPlatform);
    for (int i = 0; i < 3; i++) m->r[i] = {g_a.m[4 * i], g_a.m[4 * i + 1], g_a.m[4 * i + 2]};
    return true;
  }
  bool RequestRun(const BeamRunRequest& r) override {
    log(kPack, 0, 0, {r.dir.x, r.dir.y, r.dir.z});
    log(kRequest, r.type, 0, {r.speed, r.speed});
    return g_a.accept;
  }
  void SkipPerched(float time) override {
    if (!g_a.hunter || !g_a.resolves) return;
    log(kSkip, uint32_t(g_a.entHi & 0x7ff) << 20 | (g_a.entLo & 0xfffff), 0, {time});
  }
  void AddLock(uint32_t index, uint32_t set, float time) override {
    if (g_a.lock) log(kLock, index, set, {time});
  }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  o.exe.patch_jump(0x107e070, (const void*)&s_config);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_reqInit);
  o.exe.patch_jump(0x2be4170, (const void*)&s_reqActorId);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_reqNop2);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_reqNop2);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_reqNop1);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hitPos);
  o.exe.patch_jump(0x2bf1880, (const void*)&s_hitFlags);
  o.exe.ref<uint8_t>(0xb223da6) = 0;  // debug draw off
  o.exe.patch_jump(0x35135e0, (const void*)&s_platform);
  o.exe.patch_jump(0x3967b0, (const void*)&s_matrix);
  o.exe.patch_jump(0x36fd9c0, (const void*)&s_pack);
  o.exe.patch_jump(0x119fac0, (const void*)&s_request);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x114f520, (const void*)&s_skip);
  g_runCls = o.exe.at(0xb248790);
  g_lockVt[0x50 / 8] = (void*)&s_lock;
  put(g_lockObj, g_lockVt);
  const auto issue = o.fn<MSABI void (*)(void*)>(0xf11820);
  const auto results = o.fn<MSABI void (*)(void*, uint64_t)>(0xf11e00);
  const auto sideInput = o.fn<MSABI bool (*)(const void*, const float*, float)>(0xf116a0);
  const auto walkoff = o.fn<MSABI bool (*)(void*, const float*, uint32_t)>(0x1204a40);
  put(g_comp + 0x10, g_actor);
  put(g_loc + 0x110, g_tm);
  put(g_loc + 0x128, g_cache);
  put(g_loc + 0x140, g_ref);
  Rng r(1);
  long failed = 0, issued = 0, clearSides = 0, sideTrue = 0, walked = 0, platformed = 0, refused = 0;
  for (long n = 0; n < cases; n++) {
    const long before = failed;
    // ---- side sweeps and results
    BeamWalkConfig& cfg = cfgOf();
    cfg.sideWalkoffDropDistance = r.chance(5) ? r.any(3.0f) : r.uni(0.0f, 3.0f);
    cfg.sideWalkoffTestLeft = r.chance(5) ? r.any(2.0f) : r.uni(0.0f, 2.0f);
    cfg.sideWalkoffTestRadius = r.chance(5) ? r.any(0.5f) : r.uni(0.05f, 0.5f);
    cfg.sideWalkoffInputAngle = r.uni(0.0f, 90.0f);
    BeamCollision c{};
    c.point = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500)};
    const float yaw = r.uni(0.0f, 6.2831853f);
    c.side = r.chance(70) ? Vec3{std::cos(yaw), 0.0f, std::sin(yaw)} : unit(r);
    c.clear[0] = r.chance(50);
    c.clear[1] = r.chance(50);
    c.pending = r.chance(85);
    c.valid = r.chance(50);
    c.charge = r.chance(30);
    for (int i = 0; i < 4; i++) {
      g_a.hit[i] = r.chance(50);
      g_a.hitY[i] = r.chance(5) ? r.any(10.0f) : c.point.y - r.uni(-0.6f, 3.5f);
      g_a.hitFlags[i] = r.chance(70) ? (r.chance(50) ? 0x6bfu : 0x43fu) : uint32_t(r.next());
    }
    std::memset(g_comp + 0x3d0, 0x77, 0x48);
    std::memcpy(g_comp + 0x3f8, &c.point, 12);
    std::memcpy(g_comp + 0x404, &c.side, 12);
    g_comp[0x410] = c.clear[0];
    g_comp[0x411] = c.clear[1];
    g_comp[0x412] = c.pending;
    g_comp[0x413] = c.valid;
    g_comp[0x414] = c.charge;
    const bool doIssue = r.chance(50);
    for (uint32_t i = 0; i < 4; i++) {
      const uint32_t h = 0x100 + i;
      std::memcpy(g_comp + 0x3e6 + 4 * i, &h, 4);
    }
    g_log.clear();
    g_nextHandle = 0;
    if (doIssue) issue(g_comp);
    results(g_comp, 0);
    const std::vector<Call> exeLog = g_log;
    const BeamCollision exeC = readComp();
    g_log.clear();
    PortCollision pe;
    if (doIssue) BeamCollisionIssue(c, cfg, pe);
    BeamCollisionResults(c, cfg, pe);
    if (g_log != exeLog || !sameComp(c, exeC)) {
      if (failed++ < 5) std::fprintf(stderr, "case %ld: side sweeps/results differ (issue %d)\n", n, int(doIssue));
    }
    issued += doIssue;
    clearSides += c.clear[0] + c.clear[1];
    // ---- side input
    for (int k = 0; k < 4; k++) {
      // acosf's domain error handler needs an import the oracle does not resolve: |side . stick| stays below 1.
      const Vec3 u = unit(r);
      const Vec3 stick = r.chance(5) ? Vec3{std::nanf(""), 0.0f, 0.0f} : Vec3{u.x * 0.999f, u.y * 0.999f, u.z * 0.999f};
      const float angle = r.chance(5) ? r.any(90.0f) : r.uni(0.0f, 90.0f);
      const float s[3] = {stick.x, stick.y, stick.z};
      const bool e = sideInput(g_comp, s, angle);
      const bool p = BeamSideInput(c, stick, angle);
      if (e != p && failed++ < 5) std::fprintf(stderr, "case %ld: side input %d vs %d\n", n, int(e), int(p));
      sideTrue += p;
    }
    // ---- walk-off
    const uint32_t f7c0 = r.chance(20) ? 0x10u : uint32_t(r.next()) & ~0x10u;
    std::memcpy(g_tm + 0x7c0, &f7c0, 4);
    g_a.mover = r.chance(80);
    g_a.platform = r.chance(40);
    g_a.accept = r.chance(80);
    g_a.hunter = r.chance(80);
    g_a.resolves = r.chance(80);
    g_a.lock = r.chance(80);
    for (float& x : g_a.m) x = r.uni(-1, 1);
    g_a.entHi = uint16_t(r.next());
    g_a.entLo = uint32_t(r.next());
    std::memcpy(g_ent + 8, &g_a.entHi, 2);
    std::memcpy(g_ent + 0xc, &g_a.entLo, 4);
    const uint64_t refHandle = r.next();
    std::memcpy(g_ref + 0x34, &refHandle, 8);
    put(g_cache + 0xf8, g_a.mover ? g_mover : nullptr);
    put(g_cache + 0x258, g_a.hunter ? g_hunter : nullptr);
    put(g_cache + 0x60, g_a.lock ? g_lockObj : nullptr);
    const Vec3 stick = r.chance(10) ? Vec3{r.any(1), r.any(1), r.any(1)} : unit(r);
    const uint32_t type = r.chance(45) ? 0x17u : r.chance(80) ? 0x18u : uint32_t(r.next() % 64);
    const float s[3] = {stick.x, stick.y, stick.z};
    g_log.clear();
    g_reqSeen = false;
    const bool e = walkoff(g_loc, s, type);
    const std::vector<Call> exeWalk = g_log;
    g_log.clear();
    PortWalkoff pw;
    const bool p = BeamWalkoff(stick, type, pw);
    if (e != p || g_log != exeWalk) {
      if (failed++ < 5) std::fprintf(stderr, "case %ld: walk-off %d vs %d, %zu vs %zu calls\n", n, int(e), int(p),
                                     exeWalk.size(), g_log.size());
    }
    if (g_reqSeen) {
      // The rest of the request is the ctor 0x1301d00's: +0x23 / +0x27 0xccf0abb4, +0x2b 0x6c5e4010, +0x45 0xff.
      uint32_t h23, h27, h2b;
      std::memcpy(&h23, g_req + 0x23, 4);
      std::memcpy(&h27, g_req + 0x27, 4);
      std::memcpy(&h2b, g_req + 0x2b, 4);
      if ((h23 != 0xccf0abb4 || h27 != 0xccf0abb4 || h2b != 0x6c5e4010 || g_req[0x45] != 0xff || g_req[4] != 0x48) &&
          failed++ < 5)
        std::fprintf(stderr, "case %ld: run request defaults differ\n", n);
    }
    walked += p;
    platformed += g_a.mover && g_a.platform && !(f7c0 & 0x10);
    refused += (f7c0 >> 4) & 1;
    if (failed != before && failed > 50) break;
  }
  std::printf("state_beam_walk_oracle: %ld cases, %ld with side sweeps issued, %ld clear sides, %ld side inputs, %ld "
              "walk-offs (%ld rotated by a platform, %ld refused by TM +0x7c0 bit 4), %ld mismatches\n",
              cases, issued, clearSides, sideTrue, walked, platformed, refused, failed);
  return failed ? 1 : 0;
}

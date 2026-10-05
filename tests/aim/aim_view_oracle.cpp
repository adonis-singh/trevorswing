// Oracle test of HeroAimManagerLocal's camera view collision (port/aimmode/view.cpp, msm2/aim_view.h) on random
// cameras, bodies, pitches, weapons and query results: the ray ends 0x10487f0, the request 0x1049bd0 (0x10487f0 real
// inside), the result 0x104a090 and the record point 0x1048750 run from Spider-Man2.exe with QuatFromAxisAngle,
// RotateVector, 0x30d4560 and the weapon range 0x185a9a0 real; the camera's vf+0x80, ClassInfo_IsA 0x29ba530, the
// handle table 0x28a8970, the collision filter builders (0x2bcdee0, 0x2bce000, 0x2be4170, 0x2bd6cd0, 0x2bd6bc0,
// 0x2bd6b90), Coll_IssueRay 0x2c006d0 / Coll_IssueSweep 0x2c00900, the query state 0x2beead0, Coll_GetResult 0x2beea10
// and the CollResult_* readers (0x2bf1720, 0x2bf1a40, 0x2bf1960, 0x2bf1880, 0x2bf18c0) are stubs answering from the
// case. Compares the ray ends bit for bit, the issued queries and the whole record.
// Needs the game files. Usage: aim_view_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/aim_view.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::aim;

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-16f, 0.35f, 1e30f, -1e30f, INFINITY, NAN, 1e-41f, 256.0f};
  return k[r.next() % 12];
}
float coord(Rng& r) { return r.chance(3) ? ext(r) : r.chance(10) ? 0.0f : r.uni(-3000.0f, 3000.0f); }
float unit(Rng& r) { return r.chance(3) ? ext(r) : r.uni(-1.0f, 1.0f); }

Vec3 randUnit(Rng& r) {
  for (;;) {
    const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (l > 0.1f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
  }
}
Mat4 randMatrix(Rng& r) {
  Mat4 m{};
  if (r.chance(85)) {  // a rotation, as the camera and actor transforms are
    const Vec3 x = randUnit(r);
    Vec3 y = randUnit(r);
    const float d = x.x * y.x + x.y * y.y + x.z * y.z;
    y = {y.x - d * x.x, y.y - d * x.y, y.z - d * x.z};
    const float l = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
    y = l > 0 ? Vec3{y.x / l, y.y / l, y.z / l} : Vec3{0, 1, 0};
    const Vec3 z{x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x};
    m.r[0] = {x.x, x.y, x.z, 0}, m.r[1] = {y.x, y.y, y.z, 0}, m.r[2] = {z.x, z.y, z.z, 0};
  } else {
    for (int i = 0; i < 3; i++) m.r[i] = {unit(r), unit(r), unit(r), 0};
  }
  m.r[3] = {coord(r), coord(r), coord(r), 1};
  return m;
}

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
void same(ts::Checker& k, const void* port, const void* exe, size_t n, const char* what, int i) {
  k.eq_bytes({static_cast<const uint8_t*>(port), n}, {static_cast<const uint8_t*>(exe), n}, what, uint64_t(i));
}

struct Ctx {
  // answers
  Mat4 camera, actor, weaponXf, weaponActor, lockXf;
  bool gameMode, modeIsA, hasActorXf, lockOn, lockFound, muzzle, hasWeaponActorXf;
  float weaponRange;
  bool done, rayRes, sweepRes;
  ViewHit hits[2];
  uint32_t rayHandle, sweepHandle;
  // what the original issued
  int issued;
  Vec3 rayA, rayB, sweepA, sweepB;
  float radius;
  // objects
  alignas(16) uint8_t mgr[0xcab0] = {}, cache[0x200] = {}, cam[0x10] = {}, actorObj[0x10] = {},
                      weapon[0x6d0] = {}, weaponCfg[0x160] = {}, weaponActorObj[0x10] = {}, lockObj[0x10] = {};
  const Mat4* actorXfp = nullptr;
  const Mat4* weaponActorXfp = nullptr;
  const Mat4* lockXfp = nullptr;
  const void* camVt[0x20] = {};
  const void* weaponVt[0x60] = {};
  alignas(16) uint8_t gameModeObj[0x10] = {};
  alignas(16) uint8_t results[2][0x40] = {};
  alignas(16) uint8_t entities[2][0x10] = {};
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

// ---- the original's callees ----
MSABI Mat4* s_camera(const void* cm, Mat4* out) { return need(cm == c.cam), *out = c.camera, out; }
MSABI bool s_isA(const void* obj, const void* cls) {
  need(obj == c.gameModeObj && uint64_t(cls) == ts::Oracle::get().exe.base + 0xb235ee0);
  return c.modeIsA;
}
MSABI uint64_t s_resolve(const uint32_t* h) {
  need(reinterpret_cast<const uint8_t*>(h) == c.mgr + 0xca74);
  return c.lockFound ? uint64_t(c.lockObj) : 0;
}
MSABI Mat4* s_muzzle(const void* w, Mat4* out) { return need(w == c.weapon), *out = c.weaponXf, out; }
MSABI void* s_noop1(void* a) { return a; }
MSABI void* s_params(uint8_t* p, uint32_t) { return std::memset(p, 0, 0x40), p; }
MSABI void* s_params2(uint8_t* p, uint32_t, uint8_t) { return p; }
MSABI void* s_noop2(void* a, const void*) { return a; }
MSABI void* s_coll(const void*) { return nullptr; }
MSABI uint32_t* s_issueRay(const void* world, uint32_t* out, const void*, const Vec3* a, const Vec3* b, uint8_t,
                           uint8_t, const char*) {
  need(uint64_t(world) == *reinterpret_cast<const uint64_t*>(ts::Oracle::get().exe.base + 0x9f57530));
  c.rayA = *a, c.rayB = *b, ++c.issued;
  *out = c.rayHandle;
  return out;
}
MSABI uint32_t* s_issueSweep(const void* world, uint32_t* out, const void*, const Vec3* a, const Vec3* b, float r,
                             uint8_t, const char*) {
  need(uint64_t(world) == *reinterpret_cast<const uint64_t*>(ts::Oracle::get().exe.base + 0x9f57530));
  c.sweepA = *a, c.sweepB = *b, c.radius = r, ++c.issued;
  *out = c.sweepHandle;
  return out;
}
uint8_t* record() { return c.mgr + 0x90; }
MSABI bool s_done(const void* h) { return need(h == record()), c.done; }
MSABI void* s_result(const void* h) {
  need(h == record() || h == record() + 4);
  const int i = h == record() ? 0 : 1;
  return (i ? c.sweepRes : c.rayRes) ? c.results[i] : nullptr;
}
int which(const void* res) {
  need(res == c.results[0] || res == c.results[1]);
  return res == c.results[0] ? 0 : 1;
}
MSABI void* s_entity(const void* res, uint32_t i) {
  need(i == 0);
  const int k = which(res);
  return c.hits[k].entity ? c.entities[k] : nullptr;
}
MSABI const Vec3* s_pos(const void* res, uint32_t i) { return need(i == 0), &c.hits[which(res)].pos; }
MSABI const Vec3* s_normal(const void* res, uint32_t i) { return need(i == 0), &c.hits[which(res)].normal; }
MSABI uint16_t s_flags(const void* res, uint32_t i) { return need(i == 0), c.hits[which(res)].flags; }
MSABI int32_t s_material(const void* res, uint32_t i) { return need(i == 0), c.hits[which(res)].material; }

// The body 0x10487f0 reads: the weapon's muzzle (+0x6cc bit 5) or its actor's transform; without a weapon the lock-on
// target's (+0xca74) or the hero's; identity (.data 0xa019980) without a transform.
Mat4 body(bool weapon) {
  const Mat4& id = ts::Oracle::get().exe.ref<Mat4>(0xa019980);
  if (weapon) return c.muzzle ? c.weaponXf : c.hasWeaponActorXf ? c.weaponActor : id;
  if (c.lockOn) return c.lockXfp ? c.lockXf : id;
  return c.hasActorXf ? c.actor : id;
}

void randomHit(Rng& r, ViewHit& h) {
  h.pos = {coord(r), coord(r), coord(r)};
  h.normal = {unit(r), unit(r), unit(r)};
  h.flags = uint16_t(r.next());
  h.material = r.chance(30) ? -1 : int32_t(r.next());
  h.entity = r.chance(40);
  h.entity8 = uint16_t(r.next());
  h.entityC = uint32_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"aim_view_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba530, (const void*)&s_isA},       {0x28a8970, (const void*)&s_resolve},
      {0x2bcdee0, (const void*)&s_params},    {0x2bce000, (const void*)&s_params2},
      {0x2be4170, (const void*)&s_coll},      {0x2bd6cd0, (const void*)&s_noop2},
      {0x2bd6bc0, (const void*)&s_noop2},     {0x2bd6b90, (const void*)&s_noop1},
      {0x2c006d0, (const void*)&s_issueRay},  {0x2c00900, (const void*)&s_issueSweep},
      {0x2beead0, (const void*)&s_done},      {0x2beea10, (const void*)&s_result},
      {0x2bf1720, (const void*)&s_entity},    {0x2bf1a40, (const void*)&s_pos},
      {0x2bf1960, (const void*)&s_normal},    {0x2bf1880, (const void*)&s_flags},
      {0x2bf18c0, (const void*)&s_material},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.camVt[0x80 / 8] = (const void*)&s_camera;
  c.weaponVt[0x290 / 8] = (const void*)&s_muzzle;
  put64(c.cam, c.camVt);
  put64(c.weapon, c.weaponVt);
  put64(c.cache + 0x108, c.cam);
  put64(c.mgr + 0x48, c.cache);
  put64(c.mgr + 0x10, c.actorObj);
  put64(c.weapon + 0x10, c.weaponActorObj);
  put64(c.weapon + 0x48, c.weaponCfg);
  uint64_t& gameMode = o.exe.ref<uint64_t>(0xb223c48);
  auto o_ray = o.fn<MSABI void (*)(uint8_t*, uint8_t*, float, Vec3*, Vec3*)>(0x10487f0);
  auto o_request = o.fn<MSABI void (*)(uint8_t*, uint8_t*, uint8_t*, uint16_t)>(0x1049bd0);
  auto o_result = o.fn<MSABI void (*)(uint8_t*, uint8_t*, uint8_t*)>(0x104a090);
  auto o_point = o.fn<MSABI Vec3* (*)(uint8_t*, Vec3*, int32_t)>(0x1048750);
  struct Queries final : ViewQueries {
    int issued = 0;
    Vec3 rayA, rayB, sweepA, sweepB;
    float radius = 0;
    uint32_t Ray(const Vec3& a, const Vec3& b) override { return rayA = a, rayB = b, ++issued, c.rayHandle; }
    uint32_t Sweep(const Vec3& a, const Vec3& b, float rad) override {
      return sweepA = a, sweepB = b, radius = rad, ++issued, c.sweepHandle;
    }
  };
  int hits = 0, entities = 0, notDone = 0, weapons = 0;
  for (int i = 0; i < n; ++i) {
    c.camera = randMatrix(r), c.actor = randMatrix(r), c.weaponXf = randMatrix(r), c.weaponActor = randMatrix(r);
    c.lockXf = randMatrix(r);
    c.gameMode = r.chance(50), c.modeIsA = r.chance(50), c.hasActorXf = r.chance(90), c.lockOn = r.chance(20);
    // 0x10487f0 reads the lock-on target's transform without a null check: a set +0xca74 always resolves.
    c.lockFound = c.lockOn, c.muzzle = r.chance(50), c.hasWeaponActorXf = r.chance(90);
    c.weaponRange = r.chance(10) ? ext(r) : r.uni(-10.0f, 2000.0f);
    const bool weapon = r.chance(30);
    weapons += weapon;
    gameMode = c.gameMode ? uint64_t(c.gameModeObj) : 0;
    c.actorXfp = c.hasActorXf ? &c.actor : nullptr;
    put64(c.actorObj, c.actorXfp);
    c.weaponActorXfp = c.hasWeaponActorXf ? &c.weaponActor : nullptr;
    put64(c.weaponActorObj, c.weaponActorXfp);
    c.lockXfp = r.chance(85) ? &c.lockXf : nullptr;
    put64(c.lockObj, c.lockXfp);
    const uint32_t lock = c.lockOn ? uint32_t(r.next() | 1) : 0;
    std::memcpy(c.mgr + 0xca74, &lock, 4);
    c.weapon[0x6cc] = c.muzzle ? 0x20 : uint8_t(r.next() & ~0x20u);
    std::memcpy(c.weaponCfg + 0x158, &c.weaponRange, 4);
    const float pitch = r.chance(10) ? ext(r) : r.chance(30) ? 0.0f : r.uni(-1.6f, 1.6f);
    uint8_t* w = weapon ? c.weapon : nullptr;
    const float range = ViewRange(weapon, c.gameMode && c.modeIsA, c.weaponRange);
    const Mat4 b = body(weapon);

    // ---- 0x10487f0
    Vec3 os, oe, ps, pe;
    o_ray(c.mgr, w, pitch, &os, &oe);
    ViewRay(c.camera, b, pitch, range, &ps, &pe);
    same(k, &ps, &os, 12, "0x10487f0 start", i);
    same(k, &pe, &oe, 12, "0x10487f0 end", i);

    // ---- 0x1049bd0
    ViewColl rec[2];
    for (size_t j = 0; j < sizeof rec[1]; j++) reinterpret_cast<uint8_t*>(&rec[1])[j] = uint8_t(r.next());
    rec[0] = rec[1];
    rec[0].pitch = rec[1].pitch = pitch;
    std::memcpy(record(), &rec[1], sizeof rec[1]);
    c.rayHandle = uint32_t(r.next()), c.sweepHandle = uint32_t(r.next()), c.issued = 0;
    o_request(c.mgr, w, record(), uint16_t(r.next()));
    Queries q;
    ViewRay(c.camera, b, rec[0].pitch, range, &ps, &pe);
    ViewCollRequest(rec[0], c.camera, ps, pe, q);
    same(k, &rec[0], record(), sizeof rec[0], "0x1049bd0 record", i);
    k.eq_u32(uint32_t(q.issued), uint32_t(c.issued), "0x1049bd0 queries", i);
    same(k, &q.rayA, &c.rayA, 12, "0x1049bd0 ray start", i);
    same(k, &q.rayB, &c.rayB, 12, "0x1049bd0 ray end", i);
    same(k, &q.sweepA, &c.sweepA, 12, "0x1049bd0 sweep start", i);
    same(k, &q.sweepB, &c.sweepB, 12, "0x1049bd0 sweep end", i);
    k.eq_u32(bits(q.radius), bits(c.radius), "0x1049bd0 sweep radius", i);

    // ---- 0x104a090
    for (size_t j = 0; j < sizeof rec[1]; j++) reinterpret_cast<uint8_t*>(&rec[1])[j] = uint8_t(r.next());
    rec[0] = rec[1];
    rec[0].pitch = rec[1].pitch = r.chance(20) ? pitch : r.uni(-1.6f, 1.6f);
    rec[0].origin = rec[1].origin = r.chance(70) ? Vec3{c.camera.r[3].x, c.camera.r[3].y, c.camera.r[3].z}
                                                 : Vec3{coord(r), coord(r), coord(r)};
    std::memcpy(record(), &rec[1], sizeof rec[1]);
    c.done = r.chance(85), c.rayRes = r.chance(60), c.sweepRes = r.chance(60);
    randomHit(r, c.hits[0]), randomHit(r, c.hits[1]);
    if (r.chance(30)) c.hits[0].pos = {c.camera.r[3].x, c.camera.r[3].y, c.camera.r[3].z};
    for (int h = 0; h < 2; h++) {
      std::memcpy(c.entities[h] + 8, &c.hits[h].entity8, 2);
      std::memcpy(c.entities[h] + 0xc, &c.hits[h].entityC, 4);
    }
    notDone += !c.done;
    o_result(c.mgr, w, record());
    ViewCollResult(rec[0], c.camera, range, c.done, c.rayRes ? &c.hits[0] : nullptr,
                   c.sweepRes ? &c.hits[1] : nullptr);
    same(k, &rec[0], record(), sizeof rec[0], "0x104a090 record", i);
    hits += rec[0].hit;
    entities += rec[0].entity != 0;

    // ---- 0x1048750
    ViewColl records[5];
    for (size_t j = 0; j < sizeof records; j++) reinterpret_cast<uint8_t*>(records)[j] = uint8_t(r.next());
    std::memcpy(record(), records, sizeof records);
    const int32_t mode = r.chance(80) ? int32_t(r.next() % 5) : int32_t(r.next());
    Vec3 op;
    const Vec3* ret = o_point(c.mgr, &op, mode);
    need(ret == &op);
    const Vec3 pp = ViewPoint(records, mode);
    same(k, &pp, &op, 12, "0x1048750 point", i);
  }
  std::printf("cases %d: %d with a weapon, %d results not done, %d hits, %d with an entity\n", n, weapons, notDone,
              hits, entities);
  return k.report();
}

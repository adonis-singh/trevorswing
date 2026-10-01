// Oracle test of TransitionJumpOverLedge 0x1129910 (port/state/air_crest.cpp): the original from Spider-Man2.exe
// with the jump data constructors and setters running for real and the entity lookup, entity handle, ledge point and
// direction, hero +0x158 read, tracker setters and the state request patched to logging stubs, against the port with
// JumpOverLedgeCalls logging the same way, on random ledge objects, speeds and flags. Compares the result and the
// call logs, which hold the request's jump data (the bytes the original leaves unwritten masked). Needs the game
// files. Usage: state_air_crest_overledge_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_air_crest.h"
#include "oracle.h"
#include "recording.h"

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}

enum Call : uint32_t { kEntity, kHandle, kPoint, kDir, kF158, kRequest, kRelease, kF3d0, kF3d8, kJump };

struct Ctx {
  std::vector<uint8_t> log[2];
  uint8_t req[2][0xb0] = {};
  const void* ssmVtable[0x20] = {};
  alignas(16) uint8_t tm[0x800] = {}, cache[0x300] = {}, ssm[0x100] = {}, obj[0x100] = {};
  uint8_t trk[8] = {}, hero[8] = {};
  const void* ent = nullptr;  // the 0x28a8970 result: null, or a cell holding the object (or null)
  const void* cell = nullptr;
  uint8_t h8[2][8] = {};
  int hn[2] = {};
  Vec3 point{}, dir{};
  const void* cls = nullptr;
  bool ok = false;
  float f158 = 0.0f;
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

void log_request(int who, const void* p) {
  uint8_t d[0xb0];
  std::memcpy(d, p, sizeof d);
  for (size_t b : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b, 0xab}) d[b] = 0;
  d[0x9a] &= 3;
  std::memcpy(c.req[who], d, sizeof d);
  call(who, kRequest), put_bytes(who, d, sizeof d);
}
void log_handle(int who, const void* ent, uint8_t* out) {
  call(who, kHandle), val(who, uint8_t(ent != nullptr));
  std::memcpy(out, c.h8[c.hn[who]++ & 1], 8);
}

// The original's side.
MSABI const void* s_entity(const uint32_t* handle) {
  call(1, kEntity), val(1, *handle);
  return c.ent;
}
MSABI uint8_t* s_from_entity(uint8_t* out, const void* ent) {
  need(ent == c.ent);
  log_handle(1, ent, out);
  return out;
}
MSABI Vec3* s_point(const void* obj, Vec3* out, float t) {
  need(obj == c.obj);
  call(1, kPoint), val(1, t);
  *out = c.point;
  return out;
}
MSABI Vec3* s_dir(const void* p, Vec3* out, float t) {
  need(p == c.obj + 0x80);
  call(1, kDir), val(1, t);
  *out = c.dir;
  return out;
}
MSABI float s_f158(const void* hero) {
  need(hero == c.hero);
  call(1, kF158);
  return c.f158;
}
MSABI bool s_request(void* ssm, const void* cls, const void* data) {
  need(ssm == c.ssm && cls == c.cls);
  log_request(1, data);
  return c.ok;
}
MSABI void s_release(void* trk, float a, float b) {
  need(trk == c.trk);
  call(1, kRelease), val(1, a), val(1, b);
}
MSABI void s_f3d0(void* trk, float x) {
  need(trk == c.trk);
  call(1, kF3d0), val(1, x);
}
MSABI void s_f3d8(void* trk, float x) {
  need(trk == c.trk);
  call(1, kF3d8), val(1, x);
}
MSABI void s_jump(void* trk, float a, float b) {
  need(trk == c.trk);
  call(1, kJump), val(1, a), val(1, b);
}

struct Port final : JumpOverLedgeCalls {
  const OverLedgeObject* Ledge(uint32_t handle) override {
    call(0, kEntity), val(0, handle);
    if (!c.ent || !c.cell) return nullptr;
    return reinterpret_cast<const OverLedgeObject*>(c.cell);
  }
  Vec3 LedgePoint(float t) override {
    call(0, kPoint), val(0, t);
    return c.point;
  }
  Vec3 LedgeDir(float t) override {
    call(0, kDir), val(0, t);
    return c.dir;
  }
  float HeroF158() override {
    call(0, kF158);
    return c.f158;
  }
  std::array<uint8_t, 8> EntityHandle(uint32_t handle) override {
    call(0, kEntity), val(0, handle);
    std::array<uint8_t, 8> h;
    log_handle(0, c.ent, h.data());
    return h;
  }
  bool Request(const OverLedgeData& d) override {
    log_request(0, &d);
    return c.ok;
  }
  void ReleaseBlend(float a, float b) override { call(0, kRelease), val(0, a), val(0, b); }
  void SetF3d0(float x) override { call(0, kF3d0), val(0, x); }
  void SetF3d8(float x) override { call(0, kF3d8), val(0, x); }
  void JumpBlend(float a, float b) override { call(0, kJump), val(0, a), val(0, b); }
};

template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_air_crest_overledge_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x34d2ea0, (const void*)&s_from_entity);
  o.exe.patch_jump(0x394bc0, (const void*)&s_point);
  o.exe.patch_jump(0x310f410, (const void*)&s_dir);
  o.exe.patch_jump(0xf2fcf0, (const void*)&s_f158);
  o.exe.patch_jump(0xf33110, (const void*)&s_release);
  o.exe.patch_jump(0xf332d0, (const void*)&s_f3d0);
  o.exe.patch_jump(0xf32890, (const void*)&s_f3d8);
  o.exe.patch_jump(0xf33280, (const void*)&s_jump);
  c.cls = &o.exe.ref<uint8_t>(0xb2475b0);
  c.ssmVtable[0x50 / 8] = (const void*)&s_request;
  put<uint64_t>(c.ssm, uint64_t(c.ssmVtable));
  put<uint64_t>(c.tm + 0x10, uint64_t(c.hero));
  put<uint64_t>(c.tm + 0x50, uint64_t(c.ssm));
  put<uint64_t>(c.tm + 0x658, uint64_t(c.cache));
  put<uint64_t>(c.cache + 0x250, uint64_t(c.trk));
  uint32_t& typeId = o.exe.ref<uint32_t>(0xb24762c);
  auto o_fn = o.fn<MSABI bool (*)(void*, float, uint32_t, float, uint64_t, uint32_t)>(0x1129910);
  static const void* cellSlot;

  int n_none = 0, n_kind = 0, n_req = 0, n_ok = 0, n_ramp = 0;
  for (int i = 0; i < n; ++i) {
    c.ok = r.chance(80);
    typeId = uint32_t(r.next());
    for (int s = 0; s < 2; ++s)
      for (int b = 0; b < 8; ++b) c.h8[s][b] = uint8_t(r.next());
    for (size_t b = 0; b < sizeof c.obj; ++b) c.obj[b] = uint8_t(r.next());
    c.obj[0x5f] = r.chance(85) ? 4 : uint8_t(r.next());
    const int mode = int(r.next() % 20);
    c.cell = mode == 0 ? nullptr : c.obj;
    cellSlot = c.cell;
    c.ent = mode == 1 ? nullptr : &cellSlot;

    auto* rows = reinterpret_cast<Vec4*>(c.obj);
    const float yaw = r.uni(-3.2f, 3.2f);
    if (r.chance(90)) {
      rows[0] = {std::cos(yaw), 0, -std::sin(yaw), rows[0].w};
      rows[1] = {0, 1, 0, rows[1].w};
      rows[2] = {std::sin(yaw), 0, std::cos(yaw), rows[2].w};
      if (r.chance(10))
        for (int j = 0; j < 3; ++j) rows[j].x = pick(r, -1, 1), rows[j].z = pick(r, -1, 1);
    }
    const float heroY = pick(r, -20, 80);
    c.point = {r.uni(-100, 100), r.chance(10) ? heroY : heroY + pick(r, -3, 6), r.uni(-100, 100)};
    const float a = r.uni(-3.2f, 3.2f);
    c.dir = r.chance(3) ? Vec3{ext(r), ext(r), ext(r)} : Vec3{std::cos(a), pick(r, -0.2f, 0.2f), std::sin(a)};
    if (r.chance(5)) c.dir = {0.0f, r.uni(-1, 1), 0.0f};
    c.f158 = pick(r, 0, 40);
    const float speed = r.chance(30) ? near(r, r.chance(50) ? 15.0f : 33.0f, 0, 40) : pick(r, 0, 40);
    const float t = pick(r, 0, 1);
    const uint32_t handle = uint32_t(r.next());
    const uint8_t flag = r.chance(50) ? 0 : uint8_t(r.next());
    const uint32_t anim = r.chance(50) ? 0x7a76da3b : uint32_t(r.next());

    for (int who = 0; who < 2; ++who) c.log[who].clear(), c.hn[who] = 0, std::memset(c.req[who], 0, 0xb0);
    put<float>(c.tm + 0x714, heroY);
    const bool want = o_fn(c.tm, speed, handle, t, flag, anim);
    Port port;
    const bool got = TransitionJumpOverLedge(heroY, speed, handle, t, flag != 0, anim, typeId, port);
    k.eq_u32(got, want, "0x1129910 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1129910 calls", i);
    if (std::memcmp(c.req[0], c.req[1], 0xb0))
      for (int b = 0; b < 0xb0; ++b)
        if (c.req[0][b] != c.req[1][b]) {
          std::fprintf(stderr, "  case %d: jump data first differs at +%#x\n", i, b);
          break;
        }

    if (!c.ent || !c.cell) { n_none++; continue; }
    if (c.obj[0x5f] != 4) { n_kind++; continue; }
    n_req++;
    n_ok += c.ok;
    n_ramp += speed > 15.0f && speed < 33.0f;
  }
  std::fprintf(stderr, "0x1129910: %d without a ledge object, %d of another kind, %d requests (%d on the speed ramp), "
               "%d accepted\n", n_none, n_kind, n_req, n_ramp, n_ok);
  return k.report();
}

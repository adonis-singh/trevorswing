// Oracle test of HeroTransitionManager TransitionWallRunJump 0x1129240 (port/wallrun/wrjump.cpp): the original
// from Spider-Man2.exe with LinearStep and 0xf508b0 running for real and its engine calls patched to logging
// stubs, and the port with WallRunJumpCalls logging the same way, on random transition managers, wall run
// directions, speeds and ledge contours. Compares the results, the call logs and the +0xa44 stamp.
// Needs the game files. Usage: wallrun_wrjump_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wallrun_wrjump.h"
#include "oracle.h"
#include "recording.h"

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 ext3(Rng& r, Vec3 v) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(2)) (&v.x)[r.next() % 3] = NAN;
  return v;
}
float edge(Rng& r, float at, float lo, float hi) { return r.chance(15) ? at : r.uni(lo, hi); }

enum Call : uint32_t { kPressed, kCollect, kEntity, kFromEntity, kLedgeRef, kTopCrest, kCtor, kSetPN, kSetVel, kRequest };

constexpr uint64_t kCookie = 0x1122334455667788ull;

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  bool pressed = false, topcrest = false, request = false, entity = false;
  int n_crest = 0, n_request = 0;
  const void* tm_vtable[0xd0] = {};
  const void* ssm_vtable[0x20] = {};
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, cfg[0x200] = {}, buttons[0x10] = {}, comp[0x100] = {},
                      ssm[0x10] = {}, ent[0x20] = {}, ref[0x40] = {};
  alignas(16) wallprobe::WallContourProbe probe{};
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
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) { put(at, uint64_t(p)); }
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

uint32_t entity_key() {
  return c.entity ? uint32_t(get<uint16_t>(c.ent + 8) & 0x7ff) << 20 | (get<uint32_t>(c.ent + 0xc) & 0xfffff) : 0;
}

void log_request(int who, const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel, uint32_t anim,
                 float f58, float f5c) {
  call(who, kCtor);
  call(who, kSetPN), val(who, point), val(who, normal), val(who, handle);
  call(who, kSetVel), val(who, vel);
  call(who, kRequest), val(who, 0xb25e260u), val(who, anim), val(who, f58), val(who, f5c);
}

struct Port final : WallRunJumpCalls {
  bool stamped = false;
  float JumpWindow() override { return get<float>(c.cfg + 0x128); }
  bool Pressed(float window) override {
    call(0, kPressed), val(0, 0xd69724b0u), val(0, window), val(0, 0u), val(0, uint8_t(1));
    return c.pressed;
  }
  const wallprobe::ContourResult& LedgeContour() override {
    call(0, kCollect);
    return c.probe.contour[1].result;
  }
  void StampA44() override { stamped = true; }
  bool TopCrest(const wallprobe::ContourResult& r, float speed) override {
    call(0, kEntity), val(0, r.id);
    call(0, kFromEntity);
    float t;
    std::memcpy(&t, &r.x4, 4);
    call(0, kLedgeRef), val(0, kCookie), val(0, t), val(0, uint8_t(r.x8 != 0)), val(0, uint64_t(0));
    call(0, kTopCrest), val(0, speed), val(0, uint8_t(1));
    return c.topcrest;
  }
  uint32_t WallEntityKey() override {
    call(0, kEntity), val(0, get<uint32_t>(c.comp + 0x88));
    return entity_key();
  }
  bool RequestJump(const WallRunJumpRequest& q) override {
    log_request(0, q.point, q.normal, q.handle, q.vel, q.anim, q.f58, q.f58);
    return c.request;
  }
};

// The original's side.
MSABI bool s_pressed(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == c.buttons);
  call(1, kPressed), val(1, hash), val(1, t), val(1, a), val(1, b);
  return c.pressed;
}
MSABI void s_collect(void* w) {
  need(w == &c.probe);
  call(1, kCollect);
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return c.entity ? c.ent : nullptr;
}
// 0x34d2ae0(out, &id): 0x28a8970(&id), then EntityHandle_FromEntity(out, entity).
MSABI uint64_t* s_handle(uint64_t* out, const uint32_t* id) {
  call(1, kEntity), val(1, *id);
  call(1, kFromEntity);
  *out = kCookie;
  return out;
}
MSABI void* s_ledge_ref(void* out, uint64_t h, float t, uint8_t flag, uint64_t last) {
  need(out != nullptr);
  call(1, kLedgeRef), val(1, h), val(1, t), val(1, flag), val(1, last);
  std::memset(c.ref, 0x5a, sizeof c.ref);
  put64(c.ref, out);
  return out;
}
MSABI bool s_topcrest(void* tm, void* ref, float speed, uint8_t b) {
  need(tm == c.tm && get<uint64_t>(c.ref) == uint64_t(ref));
  call(1, kTopCrest), val(1, speed), val(1, b);
  c.n_crest++;
  return c.topcrest;
}
struct Pending {
  Vec3 point, normal, vel;
  uint32_t handle;
} pend;
MSABI void* s_ctor(void* q) { return q; }
MSABI void* s_set_pn(void* q, const Vec3* p, const Vec3* n, uint32_t h) {
  need(p == reinterpret_cast<const Vec3*>(c.tm + 0x710));
  pend.point = *p, pend.normal = *n, pend.handle = h;
  return q;
}
MSABI void s_set_vel(void*, const Vec3* v) { pend.vel = *v; }
MSABI bool s_request(void* ssm, const void* cls, const uint8_t* q) {
  need(ssm == c.ssm);
  need(uint32_t((const uint8_t*)cls - c.base) == 0xb25e260);
  log_request(1, pend.point, pend.normal, pend.handle, pend.vel, get<uint32_t>(q + 0x44), get<float>(q + 0x58),
              get<float>(q + 0x5c));
  c.n_request++;
  return c.request;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_wrjump_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x1056720, (const void*)&s_pressed}, {0xf4fd90, (const void*)&s_collect},
      {0x28a8970, (const void*)&s_entity},  {0x34d2ae0, (const void*)&s_handle},
      {0xfa5300, (const void*)&s_ledge_ref}, {0x141a320, (const void*)&s_ctor},
      {0x14140a0, (const void*)&s_set_pn},  {0x141a690, (const void*)&s_set_vel},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.tm_vtable[0x608 / 8] = (const void*)&s_topcrest;
  put64(c.tm, c.tm_vtable);
  put64(c.tm + 0x50, c.ssm);
  put64(c.tm + 0x60, c.buttons);
  put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0x100, c.comp);
  put64(c.cache + 0x250, c.cfg);
  put64(c.cache + 0x290, &c.probe);
  c.ssm_vtable[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssm_vtable);
  uint32_t& g708 = o.exe.ref<uint32_t>(0xc10e708);
  auto o_wrjump = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, float)>(0x1129240);

  int n_true = 0, n_stamp = 0;
  for (int i = 0; i < n; ++i) {
    WallRunJumpTm t{};
    t.f7c3 = uint8_t(r.chance(90) ? r.next() & ~1u : r.next());
    t.f7ff = uint8_t(r.chance(80) ? r.next() & ~4u : r.next());
    t.f76c = ext3(r, unit(r) * (r.chance(80) ? 1.0f : r.uni(0, 1)));
    t.f7d4 = r.chance(10) ? 0.05f : r.chance(5) ? ext(r) : r.uni(0, 0.2f);
    t.pos = {r.uni(-100, 100), r.uni(-10, 100), r.uni(-100, 100)};
    if (r.chance(2)) t.pos = ext3(r, t.pos);
    t.fb1e = uint8_t(r.chance(20) ? 1 + r.next() % 255 : 0);
    put(c.tm + 0x7c3, t.f7c3), put(c.tm + 0x7ff, t.f7ff), put(c.tm + 0x76c, t.f76c), put(c.tm + 0x7d4, t.f7d4);
    put(c.tm + 0x710, t.pos), put(c.tm + 0xb1e, t.fb1e);
    put<uint32_t>(c.tm + 0xa44, 0xdeadbeef);
    g708 = uint32_t(r.next());

    const Vec3 normal = ext3(r, Norm({r.uni(-1, 1), r.chance(70) ? 0.0f : r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
    // Near the stick dot gate: the stick against the wall.
    if (r.chance(40)) t.f76c = -normal * r.uni(0.3f, 1), put(c.tm + 0x76c, t.f76c);
    static const float kY[] = {0.4f, 0.75f, 0.0f, 1.0f, 0.39999998f, 0.74999994f};
    Vec3 vel_dir = unit(r);
    vel_dir.y = r.chance(20) ? kY[r.next() % 6] : r.uni(-1, 1);
    vel_dir = ext3(r, vel_dir);
    const float speed = r.chance(5) ? ext(r) : edge(r, 0, 0, 30);
    // The stick gate at its exact threshold: vel_dir.y 0.4 gives t = 0, so -dot is compared with 0.7.
    Vec3 nrm = normal;
    if (r.chance(5)) {
      static const uint32_t kD[] = {0x3f333332, 0x3f333333, 0x3f333334};
      nrm = {0, 0, 1}, vel_dir = {0, 0.4f, 0};
      t.f76c = {0, 0, -FloatFromBits(kD[r.next() % 3])}, put(c.tm + 0x76c, t.f76c);
    }

    float win = r.chance(5) ? ext(r) : r.uni(0, 1);
    put(c.cfg + 0x128, win);

    wallprobe::ContourResult& rec = c.probe.contour[1].result;
    std::memset(&rec, 0, sizeof rec);
    rec.ok = uint8_t(r.chance(85) ? 1 + r.next() % 255 : 0);
    rec.ok2 = uint8_t(r.chance(70) ? 1 + r.next() % 255 : 0);
    rec.id = uint32_t(r.next());
    const float tv = r.chance(5) ? ext(r) : r.uni(0, 1);
    std::memcpy(&rec.x4, &tv, 4);
    rec.x8 = uint8_t(r.chance(50) ? 0 : r.next());
    const float v = vel_dir.y * speed;
    const float lim = std::fmin(std::fmax(v * 1.5f, 8.0f), 20.0f);
    rec.pos = {r.uni(-100, 100), t.pos.y + (r.chance(15) ? lim : r.uni(-5, 40)), r.uni(-100, 100)};
    if (r.chance(3)) rec.pos.y = ext(r);
    rec.dir = unit(r);

    put<uint32_t>(c.comp + 0x88, uint32_t(r.next()));
    put<uint16_t>(c.ent + 8, uint16_t(r.next())), put<uint32_t>(c.ent + 0xc, uint32_t(r.next()));
    c.entity = r.chance(80);
    c.pressed = r.chance(60), c.topcrest = r.chance(70), c.request = r.chance(80);

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    static Port port;
    port.stamped = false;
    const bool a = o_wrjump(c.tm, &nrm, &vel_dir, speed);
    const bool b = TransitionWallRunJump(t, nrm, vel_dir, speed, port);
    k.eq_u32(b, a, "0x1129240 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1129240 calls", i);
    k.eq_u32(port.stamped ? g708 : 0xdeadbeef, get<uint32_t>(c.tm + 0xa44), "0x1129240 +0xa44", i);
    n_true += a;
    n_stamp += port.stamped;
  }
  std::fprintf(stderr, "0x1129240: %d taken, %d stamps, %d top crest calls, %d jump requests\n", n_true, n_stamp,
               c.n_crest, c.n_request);
  return k.report();
}

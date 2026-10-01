// Oracle test: web-zip functions that are pure math, run as original machine code (Spider-Man2.exe mapped by
// tests/math/pe.h) against the port on generated inputs, bit for bit. Needs the game files.
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../math/pe.h"
#include "msm2/zip.h"
#include "msm2/zip_ledge_crest.h"
#include "msm2/zip_target.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

// Mostly unit-range values, with zeros, exact axes, large, denormal and NaN inputs mixed in.
struct Gen {
  std::mt19937_64 r{0x7a1b};
  float f() {
    const uint32_t k = r() % 64;
    if (k == 0) return 0.0f;
    if (k == 1) return -0.0f;
    if (k == 2) return __builtin_bit_cast(float, 0x7fc00000u | (uint32_t)(r() & 0x803fffff));
    if (k == 3) return __builtin_bit_cast(float, (uint32_t)(r() & 0x807fffff));
    if (k == 4) return (r() & 1 ? 1.0f : -1.0f) * 1e30f;
    if (k == 5) return r() & 1 ? 1.0f : -1.0f;
    return std::uniform_real_distribution<float>(-1.0f, 1.0f)(r);
  }
  Vec3 v() { return {f(), f(), f()}; }
};

// The ledge reference for both sides: 0xfa5300(out, handle, t, flag, 0) fills point +4 and direction +0x10.
struct Ledges : zip::LedgeCrestWorld {
  static inline zip::LedgeRef ref;
  static MSABI uint8_t* Stub(uint8_t* out, uint64_t, float, bool, uint64_t) {
    std::memcpy(out + 4, &ref.point, 12);
    std::memcpy(out + 0x10, &ref.dir, 12);
    return out;
  }
  zip::LedgeRef Ledge(const uint32_t*, float, bool) override { return ref; }
  bool Clip(uint32_t) override { __builtin_trap(); }
  float ClipRange(uint32_t) override { __builtin_trap(); }
  float ClipDuration() override { __builtin_trap(); }
  void ClipRate(float) override { __builtin_trap(); }
};

// MoverStandard_Move 0x35145b0(mover, &disp, &facing, 0, 0) and the clip rate 0x28ce590(graph, rate, 0) as the
// original motion calls them, and the port's side of the clip rate.
struct Moves : Ledges {
  static inline Vec3 disp, face;
  static inline int moves, rates;
  static inline float rate;
  static MSABI void Move(void*, const Vec3* d, const Vec3* f, uint64_t, uint64_t) {
    disp = *d, face = *f;
    moves++;
  }
  static MSABI void Rate(void*, float r, uint64_t) {
    rate = r;
    rates++;
  }
  int port_rates = 0;
  float port_rate = 0.0f;
  void ClipRate(float r) override {
    port_rate = r;
    port_rates++;
  }
};

void redirect(pe::Image& exe, uint64_t rva, uint64_t to) {
  uint8_t* at = (uint8_t*)exe.va(rva);
  at[0] = 0x48, at[1] = 0xb8, at[10] = 0xff, at[11] = 0xe0;  // movabs rax, to; jmp rax
  std::memcpy(at + 2, &to, 8);
}

bool same(const Vec3& a, const Vec3& b) { return std::memcmp(&a, &b, sizeof a) == 0; }
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

}  // namespace

int main() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  pe::Image exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  pe::bind_imports(exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });

  using Cone = MSABI Vec3* (*)(Vec3*, const Vec3*, const Mat4*, float);
  const Cone cone = (Cone)exe.va(0x1457950);
  Gen g;
  const float lims[3] = {__builtin_bit_cast(float, 0x3e32b8c2u), __builtin_bit_cast(float, 0x3f490fdbu), 0.0f};
  const uint64_t N = 4000000;
  uint64_t bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    Mat4 cam{};
    const Vec3 fw = g.v();
    cam.r[2] = {fw.x, fw.y, fw.z, 0.0f};
    const Vec3 dir = g.v();
    const float lim = i % 4 == 3 ? g.f() : lims[i % 3];
    Vec3 want;
    cone(&want, &dir, &cam, lim);
    const Vec3 got = zip::StickCone(dir, cam, lim);
    if (!same(got, want) && bad++ < 10)
      std::printf("StickCone mismatch: dir %08x %08x %08x fwd %08x %08x lim %08x: got %08x %08x %08x want %08x %08x %08x\n",
                  __builtin_bit_cast(uint32_t, dir.x), __builtin_bit_cast(uint32_t, dir.y),
                  __builtin_bit_cast(uint32_t, dir.z), __builtin_bit_cast(uint32_t, fw.x),
                  __builtin_bit_cast(uint32_t, fw.z), __builtin_bit_cast(uint32_t, lim),
                  __builtin_bit_cast(uint32_t, got.x), __builtin_bit_cast(uint32_t, got.y),
                  __builtin_bit_cast(uint32_t, got.z), __builtin_bit_cast(uint32_t, want.x),
                  __builtin_bit_cast(uint32_t, want.y), __builtin_bit_cast(uint32_t, want.z));
  }
  std::printf("zip_oracle_cone: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  uint64_t fails = bad;

  // 0x1380750(driver, Vec3* vel, float* rise, float* fall, float* ttp): hero position [[driver+0x10]]+0x30.
  using Sling = MSABI void (*)(const zip::WebZipDrv*, Vec3*, float*, float*, float*);
  const Sling sling = (Sling)exe.va(0x1380750);
  const float scales[3] = {1.0f, 8.0f, 40.0f};
  bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float s = scales[i % 3];
    alignas(16) float hero[16] = {};
    const Vec3 pos = g.v();
    hero[12] = pos.x * s, hero[13] = pos.y * s, hero[14] = pos.z * s;
    const float* actor = hero;
    zip::WebZipDrv d{};
    const float** pa = &actor;
    std::memcpy((uint8_t*)&d + 0x10, &pa, 8);
    const Vec3 t = g.v(), vin = g.v();
    d.target = {t.x * s, t.y * s, t.z * s};
    d.dir = g.v();
    d.vin = {vin.x * 30.0f, vin.y * 30.0f, vin.z * 30.0f};
    Vec3 vel;
    float rise, fall, ttp;
    sling(&d, &vel, &rise, &fall, &ttp);
    const zip::ExitResult r = zip::SlingExitVelocity(d, {hero[12], hero[13], hero[14]});
    const bool ok = same(r.vel, vel) && bits(r.rise_gravity) == bits(rise) && bits(r.fall_gravity) == bits(fall) &&
                    bits(r.ttp) == bits(ttp);
    if (!ok && bad++ < 10)
      std::printf("SlingExitVelocity mismatch %llu: got %08x %08x %08x %08x %08x %08x want %08x %08x %08x %08x %08x %08x\n",
                  (unsigned long long)i, bits(r.vel.x), bits(r.vel.y), bits(r.vel.z), bits(r.rise_gravity),
                  bits(r.fall_gravity), bits(r.ttp), bits(vel.x), bits(vel.y), bits(vel.z), bits(rise), bits(fall),
                  bits(ttp));
  }
  std::printf("zip_oracle_sling: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x1392d20(zip type, tracker state, +0x315, +0x315 && +0x316), all small values and the wrap-around edges.
  using Anim = MSABI uint32_t (*)(uint32_t, uint32_t, bool, bool);
  const Anim anim = (Anim)exe.va(0x1392d20);
  const uint32_t vals[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff};
  uint64_t n = 0;
  bad = 0;
  for (uint32_t type : vals)
    for (uint32_t st : vals)
      for (int ab = 0; ab < 4; ab++) {
        const uint32_t want = anim(type, st, ab & 1, ab >> 1), got = zip::JumpAnimId(type, st, ab & 1, ab >> 1);
        n++;
        if (got != want && bad++ < 10)
          std::printf("JumpAnimId(%u, %u, %d, %d): got %08x want %08x\n", type, st, ab & 1, ab >> 1, got, want);
      }
  std::printf("zip_oracle_anim: %llu checks, %llu mismatches -> %s\n", (unsigned long long)n, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  // 0xf3ba10(T, H, dy, &g, &v).
  using Arc = MSABI void (*)(float, float, float, float*, float*);
  const Arc arc = (Arc)exe.va(0xf3ba10);
  bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float T = g.f() * 2.0f, H = g.f() * 10.0f, dy = g.f() * 10.0f;
    float wg, wv, pg, pv;
    arc(T, H, dy, &wg, &wv);
    zip::JumpArcSolve(T, H, dy, pg, pv);
    if ((bits(pg) != bits(wg) || bits(pv) != bits(wv)) && bad++ < 10)
      std::printf("JumpArcSolve(%08x, %08x, %08x): got %08x %08x want %08x %08x\n", bits(T), bits(H), bits(dy),
                  bits(pg), bits(pv), bits(wg), bits(wv));
  }
  std::printf("zip_oracle_arc: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x1216e50(proc): LedgeCrest time to the arc's end, through 0x1216d30 and BasisFromDirectionPos, with the
  // ledge reference 0xfa5300 sent to Ledges::Stub.
  redirect(exe, 0xfa5300, (uint64_t)&Ledges::Stub);
  using TimeToEnd = MSABI float (*)(const zip::LedgeCrestProc*);
  const TimeToEnd tte = (TimeToEnd)exe.va(0x1216e50);
  bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float s = scales[i % 3];
    alignas(16) float hero[16] = {};
    const Vec3 pos = g.v();
    hero[12] = pos.x * s, hero[13] = pos.y * s, hero[14] = pos.z * s;
    const float* actor = hero;
    const float** pa = &actor;
    zip::LedgeCrestProc p{};
    std::memcpy(p.base + 0x10, &pa, 8);
    p.ledge_h[0] = (uint32_t)g.r(), p.ledge_h[1] = (uint32_t)g.r();
    p.ledge_t = g.f();
    p.ledge_flag = g.r() & 1;
    p.dir = g.v();
    p.yoff = g.f();
    p.vy = g.f() * 20.0f;
    p.g = g.f() * 40.0f;
    const Vec3 lp = g.v();
    Ledges::ref = {{lp.x * s, lp.y * s, lp.z * s}, g.v()};
    const float want = tte(&p);
    Ledges w;
    const float got = zip::LedgeCrestTimeToEnd(p, zip::LedgeCrestEnd(p, w), {hero[12], hero[13], hero[14]});
    if (bits(got) != bits(want) && bad++ < 10)
      std::printf("LedgeCrestTimeToEnd %llu: vy %08x g %08x yoff %08x: got %08x want %08x\n", (unsigned long long)i,
                  bits(p.vy), bits(p.g), bits(p.yoff), bits(got), bits(want));
  }
  std::printf("zip_oracle_lcrest_time: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N,
              (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x12171e0(proc, dt): LedgeCrest batch motion; hero matrix [[proc+0x10]], mover [[proc+0xf0]+0xf8], graph
  // [[proc+0xf0]+0x50].
  redirect(exe, 0x35145b0, (uint64_t)&Moves::Move);
  redirect(exe, 0x28ce590, (uint64_t)&Moves::Rate);
  using Motion = MSABI void (*)(zip::LedgeCrestProc*, float);
  const Motion motion = (Motion)exe.va(0x12171e0);
  const float dts[3] = {1.0f / 30.0f, 1.0f / 60.0f, 0.0f};
  bad = 0;
  uint64_t nreset = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float s = scales[i % 3];
    alignas(16) Mat4 hero{};
    for (auto& r : hero.r) r = {g.f(), g.f(), g.f(), g.f()};
    const Vec3 pos = g.v();
    hero.r[3] = {pos.x * s, pos.y * s, pos.z * s, 1.0f};
    const Mat4* actor = &hero;
    const Mat4** pa = &actor;
    alignas(16) uint8_t mover[0x80] = {}, owner[0x100] = {};
    const float m74 = g.f(), m78 = g.f();
    std::memcpy(mover + 0x74, &m74, 4);
    std::memcpy(mover + 0x78, &m78, 4);
    const uint8_t* pm = mover;
    std::memcpy(owner + 0xf8, &pm, 8);
    const uint8_t* po = owner;
    zip::LedgeCrestProc p{};
    std::memcpy(p.base + 0x10, &pa, 8);
    std::memcpy(p.base + 0xf0, &po, 8);
    p.ledge_h[0] = (uint32_t)g.r(), p.ledge_h[1] = (uint32_t)g.r();
    p.ledge_t = g.f();
    p.ledge_flag = g.r() & 1;
    p.dir = g.v();
    p.yoff = g.f();
    p.vy = g.f() * 20.0f;
    p.g = g.f() * 40.0f;
    p.rate = i % 5 == 0 ? 1.0f : g.f() * 3.0f;
    const Vec3 lp = g.v();
    Ledges::ref = {{lp.x * s, lp.y * s, lp.z * s}, g.v()};
    const float dt = i % 4 == 3 ? g.f() : dts[i % 3];
    zip::LedgeCrestProc q = p;
    Moves::moves = Moves::rates = 0;
    motion(&p, dt);
    Moves w;
    const Vec3 disp = zip::LedgeCrestMotion(q, dt, hero, m74, m78, w);
    const bool ok = Moves::moves == 1 && same(disp, Moves::disp) && same(q.dir, Moves::face) &&
                    std::memcmp(&p, &q, sizeof p) == 0 && w.port_rates == Moves::rates &&
                    (!w.port_rates || bits(w.port_rate) == bits(Moves::rate));
    nreset += Moves::rates;
    if (!ok && bad++ < 10)
      std::printf("LedgeCrestMotion %llu: dt %08x vy %08x: got %08x %08x %08x vy %08x want %08x %08x %08x vy %08x\n",
                  (unsigned long long)i, bits(dt), bits(q.vy), bits(disp.x), bits(disp.y), bits(disp.z), bits(q.vy),
                  bits(Moves::disp.x), bits(Moves::disp.y), bits(Moves::disp.z), bits(p.vy));
  }
  std::printf("zip_oracle_lcrest_motion: %llu checks (%llu rate resets), %llu mismatches -> %s\n",
              (unsigned long long)N, (unsigned long long)nreset, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;
  return fails ? 1 : 0;
}

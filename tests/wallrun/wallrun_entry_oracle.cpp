// Oracle test of TransitionWallRun 0x1127070 (port/wallrun/entry.cpp): the original from Spider-Man2.exe with
// its engine callees patched to logging stubs, and the port with WallRunEntryCalls logging the same way, on
// random transition managers, walls and flags. Compares the result, the call logs (arguments and order) and
// the 0xa40 stamp. SlerpDir, AngleBetween, Atan2, RobustLength and the CRT run as they are.
// Needs the game files. Usage: wallrun_entry_oracle <recordings dir> <test set file> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wallrun_entry.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("0x123");
      case 4: return 1e30f;
      case 5: return 1e-41f;
      default: return uni(-range, range);
    }
  }
};

enum EnCall : uint32_t {
  kCfg, kF31010, kAttach, kMoverVel, kHunterVel, kHunterDir, kXf, kF6e0, kRecord, kMarkup, kLane, kValidate,
  kVol, kVolOk, kCtorCrawl, kCtorMove, kSetPN, kCrawlUp, kMoveUp, kRequest, kConsume, kEnCalls
};

struct EnCtx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  std::vector<uint32_t> ids[2];
  // Answers.
  bool f31010 = false, attach = false, validate = false, vol = false, vol_ok = false, markup = false;
  bool request = false;
  Vec3 P{}, N{}, v{}, lane{};
  bool use_dir = false;
  Vec3 dir_ovr{}, dir2{};
  uint32_t handle = 0;
  float f6e0 = 0;
  alignas(16) Mat4 xf{};
  alignas(16) uint8_t cfg[3][0x80] = {};
  alignas(16) uint8_t rec[8][0x228] = {};
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, actor[0x40] = {}, holder[0x10] = {}, mover[0x700] = {},
                      hunter[0x10] = {}, recmgr[0x10] = {}, markup_c[0x10] = {}, requester[0xe40] = {},
                      buttons[0x10] = {}, vol_obj[0x10] = {};
  const void* mover_vtable[0x20] = {};
  const void* req_vtable[0x20] = {};
} en;

void en_put(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  en.log[who].insert(en.log[who].end(), b, b + n);
}
template <class T>
void en_val(int who, T v) {
  en_put(who, &v, sizeof v);
}
void en_call(int who, EnCall c) {
  en.ids[who].push_back(c);
  en_val(who, uint32_t(c));
}
void en_vec(int who, const Vec3& v) { en_put(who, &v, 12); }
void need(bool ok) {
  if (!ok) std::abort();
}

// Shared loggers: the same bytes for the port's and the original's side.
bool log_attach(int who, const Vec3& dir, const Vec3& vel, float r, uint8_t b17, uint32_t h) {
  en_call(who, kAttach);
  en_vec(who, dir), en_vec(who, vel), en_val(who, r), en_val(who, b17), en_val(who, h);
  return en.attach;
}
void log_request_pn(int who, const Vec3& p, const Vec3& n, uint32_t h) {
  en_call(who, kSetPN);
  en_vec(who, p), en_vec(who, n), en_val(who, h);
}
void log_request(int who, uint32_t desc) {
  en_call(who, kRequest);
  en_val(who, desc);
}
void log_fields(int who, uint32_t anim, float t, const uint8_t (&b)[6]) {
  en_val(who, anim), en_val(who, t), en_put(who, b, 6);
}
void log_consume(int who, uint32_t hash, float t, uint32_t a, uint8_t b) {
  en_call(who, kConsume);
  en_val(who, hash), en_val(who, t), en_val(who, a), en_val(who, b);
}

// The port's side.
struct EnPort final : WallRunEntryCalls {
  const WallRunEngageConfig& Config(int which) override {
    en_call(0, kCfg), en_val(0, uint32_t(which));
    return *reinterpret_cast<const WallRunEngageConfig*>(en.cfg[which] + 0x30);
  }
  bool ActorF31010() override { return en_call(0, kF31010), en.f31010; }
  bool AttachTest(const Vec3& dir, const Vec3& vel, bool b17, Vec3* p, Vec3* n, uint32_t* h) override {
    if (!log_attach(0, dir, vel, 3.0f, b17, *h)) return false;
    *p = en.P, *n = en.N, *h = en.handle;
    return true;
  }
  Vec3 MoverVelocity() override {
    en_call(0, kMoverVel), en_val(0, uint8_t(1));
    return en.v;
  }
  void HunterDir2(Vec3* v) override {
    en_call(0, kHunterVel), en_vec(0, *v);
    if (en.use_dir) *v = en.dir2;
  }
  void HunterDir(Vec3* d) override {
    en_call(0, kHunterDir), en_vec(0, *d);
    if (en.use_dir) *d = en.dir_ovr;
  }
  const Mat4& ActorTransform() override { return en_call(0, kXf), en.xf; }
  float MoverF6e0() override { return en.f6e0; }
  bool Record(int i, Vec3* p) override {
    en_call(0, kRecord), en_val(0, uint32_t(i));
    std::memcpy(p, en.rec[i] + 0x194, 12);
    return en.rec[i][0x226] != 0;
  }
  bool LaneMarkup() override {
    if (!en.markup) return false;
    en_call(0, kMarkup), en_val(0, uint32_t(0xb262da0));
    return en.markup_c[0] != 0;
  }
  Vec3 Lane(const Vec3& n, float angle, uint8_t sel) override {
    en_call(0, kLane), en_vec(0, n), en_val(0, angle), en_val(0, sel), en_val(0, uint8_t(1));
    return en.lane;
  }
  bool ValidateForSwing(const Vec3& p, const Vec3& n, const Vec3& v) override {
    en_call(0, kValidate), en_vec(0, p), en_vec(0, n), en_vec(0, v);
    return en.validate;
  }
  void StampA40() override { stamped = true; }
  bool VolumeAllows() override {
    en_call(0, kVol);
    if (!en.vol) return false;
    en_call(0, kVolOk);
    return en.vol_ok;
  }
  bool RequestCrawlToWallRun(const Vec3& p, const Vec3& n, uint32_t h, const Vec3& up) override {
    en_call(0, kCtorCrawl);
    log_request_pn(0, p, n, h);
    en_call(0, kCrawlUp), en_vec(0, up);
    log_request(0, 0xb25cda0);
    return en.request;
  }
  bool RequestWallRun(const WallRunEntryRequest& q) override {
    en_call(0, kCtorMove);
    log_request_pn(0, q.point, q.normal, q.handle);
    en_call(0, kMoveUp), en_vec(0, q.up);
    log_request(0, 0xb25edc0);
    const uint8_t b[6] = {q.no_b4, q.b5, q.b11, q.crawl, q.swing, q.wingsuit};
    log_fields(0, q.anim, q.min_speed, b);
    return en.request;
  }
  uint8_t RequesterE38() override { return en.requester[0xe38]; }
  void ConsumeJump() override { log_consume(0, 0xd69724b0, 0.0f, 0, 0); }
  bool stamped = false;
};

// The original's side.
MSABI const void* s_cfg_(int which, void* holder) {
  need(holder == en.holder);
  en_call(1, kCfg), en_val(1, uint32_t(which));
  return en.cfg[which];
}
MSABI const void* s_cfg0(void* h) { return s_cfg_(0, h); }
MSABI const void* s_cfg1(void* h) { return s_cfg_(1, h); }
MSABI const void* s_cfg2(void* h) { return s_cfg_(2, h); }
MSABI bool s_f31010(void* a) { return need(a == en.actor), en_call(1, kF31010), en.f31010; }
MSABI bool s_attach(void* hunter, Vec3* p, Vec3* n, uint32_t* h, const Vec3* dir, const Vec3* vel, float r,
                    uint8_t b17) {
  need(hunter == en.hunter);
  if (!log_attach(1, *dir, *vel, r, b17, *h)) return false;
  *p = en.P, *n = en.N, *h = en.handle;
  return true;
}
MSABI Vec3* s_mover_vel(void* m, Vec3* out, uint8_t flag) {
  need(m == en.mover);
  en_call(1, kMoverVel), en_val(1, flag);
  *out = en.v;
  return out;
}
MSABI bool s_hvel(void* hunter, Vec3* v) {
  need(hunter == en.hunter), en_call(1, kHunterVel), en_vec(1, *v);
  if (en.use_dir) *v = en.dir2;
  return en.use_dir;
}
MSABI bool s_hdir(void* hunter, Vec3* d) {
  need(hunter == en.hunter), en_call(1, kHunterDir), en_vec(1, *d);
  if (en.use_dir) *d = en.dir_ovr;
  return en.use_dir;
}
MSABI const Mat4* s_xf(void* a, void*) { return need(a == en.actor), en_call(1, kXf), &en.xf; }
MSABI const void* s_rec(void* mgr, uint32_t i) {
  need(mgr == en.recmgr && i < 8);
  en_call(1, kRecord), en_val(1, i);
  return en.rec[i];
}
MSABI const void* s_markup(void* comp, const void* desc) {
  need(comp == en.markup_c);
  en_call(1, kMarkup), en_val(1, uint32_t((const uint8_t*)desc - en.base));
  return en.markup_c[0] ? en.markup_c : nullptr;
}
MSABI Vec3* s_lane(Vec3* out, void* a, const Vec3* n, float angle, uint8_t sel, uint8_t one) {
  need(a == en.actor);
  en_call(1, kLane), en_vec(1, *n), en_val(1, angle), en_val(1, sel), en_val(1, one);
  *out = en.lane;
  return out;
}
MSABI bool s_validate(void* tm, const Vec3* p, const Vec3* n, const Vec3* v) {
  need(tm == en.tm);
  en_call(1, kValidate), en_vec(1, *p), en_vec(1, *n), en_vec(1, *v);
  return en.validate;
}
MSABI void* s_vol(const void* p) {
  need(p == en.tm + 0x710);
  en_call(1, kVol);
  return en.vol ? en.vol_obj : nullptr;
}
MSABI bool s_vol_ok(void* vol) { return need(vol == en.vol_obj), en_call(1, kVolOk), en.vol_ok; }
MSABI void s_ctor_crawl(uint8_t* q) { std::memset(q, 0xcd, 0x78), en_call(1, kCtorCrawl); }
MSABI void s_ctor_move(uint8_t* q) { std::memset(q, 0xcd, 0x78), en_call(1, kCtorMove); }
MSABI void s_set_pn(void*, const Vec3* p, const Vec3* n, uint32_t h) { log_request_pn(1, *p, *n, h); }
MSABI void s_crawl_up(void*, const Vec3* u) { en_call(1, kCrawlUp), en_vec(1, *u); }
MSABI void s_move_up(void*, const Vec3* u) { en_call(1, kMoveUp), en_vec(1, *u); }
MSABI bool s_request(void* r, const void* desc, const uint8_t* q) {
  need(r == en.requester);
  const uint32_t d = uint32_t((const uint8_t*)desc - en.base);
  log_request(1, d);
  if (d == 0xb25edc0) {
    uint32_t anim;
    float t;
    std::memcpy(&anim, q + 0x5c, 4), std::memcpy(&t, q + 0x64, 4);
    const uint8_t b[6] = {q[0x68], q[0x69], q[0x6b], q[0x6c], q[0x6d], q[0x70]};
    log_fields(1, anim, t, b);
  }
  return en.request;
}
MSABI void s_consume(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == en.buttons);
  log_consume(1, hash, t, a, b);
}

void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_entry_oracle"};
  Rng r(1);
  en.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x107e1e0, (const void*)&s_cfg0},       {0x107e1f0, (const void*)&s_cfg1},
      {0x107e200, (const void*)&s_cfg2},       {0xf31010, (const void*)&s_f31010},
      {0xf60490, (const void*)&s_attach},      {0xf5f170, (const void*)&s_hvel},
      {0xf5f140, (const void*)&s_hdir},        {0x3967b0, (const void*)&s_xf},
      {0xf58b20, (const void*)&s_rec},         {0x33ddbe0, (const void*)&s_markup},
      {0x1423c00, (const void*)&s_lane},       {0x113e080, (const void*)&s_validate},
      {0x145e650, (const void*)&s_vol},        {0x145e600, (const void*)&s_vol_ok},
      {0x140bef0, (const void*)&s_ctor_crawl}, {0x14204d0, (const void*)&s_ctor_move},
      {0x14140a0, (const void*)&s_set_pn},     {0x140cf70, (const void*)&s_crawl_up},
      {0x14206e0, (const void*)&s_move_up},    {0x1056b90, (const void*)&s_consume},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  en.mover_vtable[0x80 / 8] = (const void*)&s_mover_vel;
  en.req_vtable[0x50 / 8] = (const void*)&s_request;
  put64(en.mover, en.mover_vtable);
  put64(en.requester, en.req_vtable);
  put64(en.tm + 0x10, en.actor);
  put64(en.tm + 0x50, en.requester);
  put64(en.tm + 0x60, en.buttons);
  put64(en.tm + 0x658, en.cache);
  put64(en.cache + 0x80, en.holder);
  put64(en.cache + 0xf8, en.mover);
  put64(en.cache + 0x288, en.hunter);
  put64(en.cache + 0x298, en.recmgr);
  auto o_tw = o.fn<MSABI bool (*)(void*, uint32_t, const Vec3*, uint32_t, float)>(0x1127070);

  auto near = [&](float t, float range) {
    switch (r.next() % 8) {
      case 0: return t;
      case 1: return std::nextafter(t, 1e30f);
      case 2: return std::nextafter(t, -1e30f);
      case 3: return r.any(range);
      default: return r.uni(-range * 0.1f, range);
    }
  };
  int n_attach = 0, n_req[2] = {}, n_true = 0, n_consume = 0, n_lane = 0, n_side = 0;
  for (int i = 0; i < n; ++i) {
    // Flags: a few bits at a time, the gates' bits more often.
    uint32_t flags = 0;
    for (int b = 0; b < 19; ++b) {
      static const int kPct[19] = {25, 15, 0, 10, 50, 50, 0, 8, 35, 25, 30, 50, 15, 3, 40, 25, 10, 50, 15};
      if (r.chance(kPct[b])) flags |= 1u << b;
    }
    if (r.chance(5)) flags = uint32_t(r.next());
    WallRunEntryInput in;
    in.f7c0 = r.chance(5) ? 1u << 22 : uint32_t(r.next()) & ~(1u << 22);
    in.f7d4 = r.chance(50) ? near(0.04f, 0.1f) : r.chance(50) ? near(0.02f, 0.1f) : near(0.05f, 0.1f);
    in.g181c = r.chance(80) ? 0.04f : r.uni(0, 0.1f);
    in.g1820 = r.chance(80) ? 0.02f : r.uni(0, 0.1f);
    in.pos = {r.uni(-1000, 1000), r.uni(-50, 300), r.uni(-1000, 1000)};
    const Vec3 nw = Norm({r.uni(-1, 1), r.chance(70) ? r.uni(-0.2f, 0.2f) : r.uni(-1, 1), r.uni(-1, 1)});
    en.N = r.chance(95) ? nw : Vec3{r.any(1), r.any(1), r.any(1)};
    en.P = in.pos - nw * near(0.6f, 3) + Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)} * r.uni(0, 1);
    if (r.chance(5)) en.P = in.pos + Vec3{r.uni(-1, 1), r.uni(-2, 2), r.uni(-1, 1)} * 0.0005f;
    if (r.chance(2)) en.P = in.pos;
    if (r.chance(2)) (&en.P.x)[r.next() % 3] = std::nanf("");
    auto into = [&] { return r.chance(70) ? Norm(-nw + unit(r) * r.uni(0, 1.2f)) : unit(r); };
    in.dir = r.chance(5) ? Vec3{0, 0, 0} : into();
    in.vel = into() * r.uni(0, 20);
    in.wall_dir = unit(r);
    en.use_dir = r.chance(25);
    en.dir_ovr = r.chance(90) ? into() : Vec3{r.any(1), r.any(1), r.any(1)};
    en.dir2 = into() * (r.chance(50) ? r.uni(0, 25) : near(6.0f, 12));
    switch (r.next() % 10) {
      case 0: en.v = {0, r.chance(50) ? 0.0f : r.uni(-10, 10), 0}; break;
      case 2: en.v = into() * r.uni(0, 25), (&en.v.x)[r.chance(50) ? 0 : 2] = std::nanf(""); break;
      case 1: en.v = {r.any(20), r.any(20), r.any(20)}; break;
      default: en.v = into() * (r.chance(50) ? r.uni(0, 25) : near(6.0f, 12));
    }
    Vec3 cam = r.chance(70) ? Norm(-nw + unit(r) * r.uni(0, 1.5f)) : unit(r);
    if (r.chance(5)) cam = {0, 1, 0};
    in.cam_x = cam.x, in.cam_z = cam.z;
    in.lane_angle = r.uni(-3.2f, 3.2f);
    in.f7ff = uint8_t(r.next()), in.f802 = uint8_t(r.next());
    in.up_override = unit(r);
    in.min_speed = r.chance(70) ? 0.0f : r.chance(50) ? -0.0f : r.chance(20) ? std::nanf("") : r.uni(-2, 8);
    const float min_arg = r.chance(50) ? 0.0f : r.chance(5) ? std::nanf("") : r.uni(-2, 8);
    const uint32_t anim = uint32_t(r.next());
    const bool use_ovr = r.chance(20);
    const Vec3 ovr = r.chance(80) ? into() : Vec3{r.any(1), r.any(1), r.any(1)};

    // Engage configs: angles and ranges around the gates.
    for (auto& block : en.cfg) {
      for (auto& b : block) b = uint8_t(r.next());
      float c[20];
      c[0] = r.chance(60) ? r.uni(60, 180) : r.uni(0, 90);
      c[1] = r.chance(60) ? r.uni(60, 180) : r.uni(0, 90);
      c[2] = r.uni(0, 60), c[3] = r.chance(15) ? c[2] + r.uni(-1e-4f, 1e-4f) : r.uni(0, 90);
      if (r.chance(5)) c[2] = 0, c[3] = FloatFromBits(0x38d1b717);
      c[4] = r.chance(20) ? 1.0f : r.uni(0.2f, 4);
      c[5] = r.chance(10) ? 0.0f : r.uni(-2, 10), c[6] = r.uni(0, 90), c[7] = r.uni(0, 3);
      c[8] = r.chance(10) ? 0.0f : r.uni(0, 10), c[9] = r.chance(15) ? c[8] : r.uni(0, 20);
      if (r.chance(5)) c[8] = 0, c[9] = FloatFromBits(0x38d1b717);
      c[10] = r.any(1), c[11] = r.any(1);
      for (int j = 12; j < 20; ++j) c[j] = r.chance(70) ? r.uni(0.5f, 4) : r.uni(0, 1);
      if (r.chance(5)) std::fill(c + 12, c + 20, 0.0f);
      std::memcpy(block + 0x30, c, sizeof c);
    }
    en.f31010 = r.chance(20);
    en.attach = r.chance(85);
    en.handle = uint32_t(r.next());
    for (int j = 0; j < 4; ++j) en.xf.r[j] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    if (r.chance(60)) {
      const Vec3 f = into(), s = Norm({f.z, 0, -f.x});
      en.xf.r[0] = {s.x, s.y, s.z, 0}, en.xf.r[2] = {f.x, f.y, f.z, 0};
      if (r.chance(40)) en.xf.r[0] = {nw.z, 0, -nw.x, 0};
    }
    if (r.chance(3)) en.xf.r[2] = {0, 0, 0, 0};
    en.f6e0 = near(0.35f, 1);
    for (auto& rec : en.rec) {
      for (int j = 0; j < 0x228; j += 8) put(rec + j, r.next());
      rec[0x226] = r.chance(30) ? uint8_t(r.next() | 1) : 0;
      const Vec3 p = in.pos + Vec3{r.uni(-0.7f, 0.7f), near(1.0f, 3), r.uni(-0.7f, 0.7f)};
      put(rec + 0x194, p);
      if (r.chance(3)) put(rec + 0x194 + 4 * (r.next() % 3), std::nanf(""));
    }
    en.markup = r.chance(60);
    en.markup_c[0] = uint8_t(r.chance(50));
    put64(en.cache + 0x2f8, en.markup ? en.markup_c : nullptr);
    en.lane = unit(r);
    en.validate = r.chance(70);
    en.vol = r.chance(50), en.vol_ok = r.chance(50);
    en.request = r.chance(80);
    en.requester[0xe38] = r.chance(70) ? 0 : uint8_t(r.next());
    o.exe.ref<uint32_t>(0xc10e708) = uint32_t(r.next());
    put<uint32_t>(en.tm + 0xa40, 0xdeadbeef);

    // The original reads the inputs from the transition manager.
    put(en.tm + 0x7c0, in.f7c0), put(en.tm + 0x7d4, in.f7d4), put(en.tm + 0x784, in.dir), put(en.tm + 0x7a8, in.vel);
    put(en.tm + 0x700, in.wall_dir), put(en.tm + 0x710, in.pos), put(en.tm + 0x740, in.cam_x);
    put(en.tm + 0x744, r.any(1)), put(en.tm + 0x748, in.cam_z), put(en.tm + 0x7e0, in.lane_angle);
    en.tm[0x7ff] = in.f7ff, en.tm[0x802] = in.f802;
    put(en.tm + 0xb04, in.up_override), put(en.tm + 0xb10, in.min_speed);
    o.exe.ref<float>(0x99c181c) = in.g181c;
    o.exe.ref<float>(0x99c1820) = in.g1820;
    put(en.mover + 0x6e0, en.f6e0);

    for (int who = 0; who < 2; ++who) en.log[who].clear(), en.ids[who].clear();
    const bool ra = o_tw(en.tm, flags, use_ovr ? &ovr : nullptr, anim, min_arg);
    const bool stamped_o = *reinterpret_cast<uint32_t*>(en.tm + 0xa40) == o.exe.ref<uint32_t>(0xc10e708);
    static EnPort port;
    port.stamped = false;
    const bool rb = TransitionWallRun(in, flags, use_ovr ? &ovr : nullptr, anim, min_arg, port);
    k.eq_u32(rb, ra, "0x1127070 result", i);
    k.eq_u32(port.stamped, stamped_o, "0x1127070 a40 stamp", i);
    if (en.log[0] != en.log[1] && std::getenv("EN_DUMP")) {
      for (int who = 0; who < 2; ++who) {
        std::fprintf(stderr, "%s:", who ? "orig" : "port");
        for (uint32_t c : en.ids[who]) std::fprintf(stderr, " %u", c);
        std::fprintf(stderr, "\n");
      }
    }
    k.eq_bytes(en.log[0], en.log[1], "0x1127070 calls", i);
    for (uint32_t c : en.ids[1]) {
      n_attach += c == kMoverVel, n_consume += c == kConsume, n_lane += c == kLane;
      n_req[0] += c == kCtorMove, n_req[1] += c == kCtorCrawl;
    }
    n_side += ra && (flags >> 16 & 1);
    n_true += ra;
  }
  std::fprintf(stderr,
               "0x1127070: %d of %d enter; %d attached, %d wall run / %d crawl requests, %d lane, %d side-on, "
               "%d consumes\n",
               n_true, n, n_attach, n_req[0], n_req[1], n_lane, n_side, n_consume);
  return k.report();
}

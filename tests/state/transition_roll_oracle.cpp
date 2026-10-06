// HeroTransitionManager vf25 0x11048d0 (TransitionRoll) from the exe against the port: random TM fields, flags, press,
// volume targets, dodge types, slot answers and the roll's tail (the roll type 0x10865b0, the HeroDodgeGround entry
// 0x1086f00 and the request constructors 0x12fb200 / 0x12fbb50 / 0x3505fa0 run real over a fake HeroDodgeConfig;
// the hero-mode component, the hint 0x1087220, 0x1085810, the platform 0x3535ac0 and the request are logging
// stubs). Compares the result, the ordered call log (with the request's written bytes) and TM +0xb64. A second loop
// runs HeroDodgeManager 0x10865b0 alone on random targets, sticks, hero modes and CounterDodgeAway values against
// RollType.
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "msm2/state_transition_jump.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {
uint64_t rng = 0x70110a7e5eedull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return chance(3) ? k[next() % 10] : uni(a, b);
}
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }

alignas(16) uint8_t tmb[0xc00];
void* tmvt[0x120];
alignas(16) uint8_t cache[0x300];
alignas(16) uint8_t mgr[0x60], cache48[0x230], heroMode[8], rage[0x98], buttons;
alignas(16) uint8_t config[0x600];
alignas(16) uint8_t targeting;
struct Sm { void** vt; uint8_t pad[0xe40]; } sm;
void* smvt[0x20];
alignas(16) uint8_t targetObj[0x40], platformObj[8];
const uint8_t* base;

struct Case {
  bool parry, pressed, queued, tm7a0, tm110, jumpOver[2], spline, jump, wall, request, platform;
  uint64_t handle[2];
  bool live[2];
  int32_t type;
  uint32_t modeId;
  int32_t modeKind;
  Vec3 hint, actorPos, targetPos;
} k;
std::vector<uint32_t> calls[2];
int side;
uint64_t jumps, walls, requests, consumed;
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
void addVec(const Vec3& v) { add({fb(v.x), fb(v.y), fb(v.z)}); }
const void* liveTarget(uint64_t h) {
  const bool live = h == k.handle[0] ? k.live[0] : h == k.handle[1] ? k.live[1] : false;
  return live && h ? targetObj : nullptr;
}
Vec3 platformDir(const Vec3& d) { return {float(sf(d.z) * 0.5f), d.y, float(-sf(d.x))}; }
Vec3 dodgeDir(const Vec3& d) { return {d.z, float(sf(d.x) + 1.0f), d.y}; }
// The request's written bytes: +0x00..+0x1c, +0x21, +0x22, +0x24..+0x2d.
void addRequest(const uint8_t* r) {
  add({16});
  for (int i = 0; i < 0x2e; ++i)
    if (!(i >= 0x1d && i <= 0x20) && i != 0x23) add({r[i]});
}

// ---- exe side
MSABI bool n_parry(void* t) { if (t != tmb) std::abort(); add({1}); return k.parry; }
MSABI bool n_pressed(void* b, uint32_t id, float w, uint64_t a, uint64_t c) {
  if (b != &buttons || id != 0x5f911068 || (a & 0xff) || (c & 0xff)) std::abort();
  add({2, fb(w)}); return k.pressed;
}
MSABI bool n_queued(void* t) { if (t != tmb) std::abort(); add({3}); return k.queued; }
MSABI bool n_7a0(void* t, uint64_t a, const float* z) { if (t != tmb || (a & 0xff) || z[0] || z[1] || z[2]) std::abort(); add({4}); return k.tm7a0; }
MSABI bool n_110(void* t) { if (t != tmb) std::abort(); add({5}); return k.tm110; }
MSABI void* n_volume(void* tg, uint64_t* h, const float* z, uint64_t stick) {
  if (tg != &targeting || z[0] || z[1] || z[2]) std::abort();
  add({6, uint32_t(stick & 0xff)}); *h = k.handle[0]; return h;
}
MSABI void* n_volume2(void* tg, uint64_t* h, const float* z, uint64_t stick) {
  if (tg != &targeting || z[0] || z[1] || z[2]) std::abort();
  add({7, uint32_t(stick & 0xff)}); *h = k.handle[1]; return h;
}
MSABI const void* n_resolve(const uint64_t* h) {
  if (reinterpret_cast<const uint8_t*>(h) == cache + 0x88) return k.platform ? platformObj : nullptr;
  add({8, uint32_t(*h), uint32_t(*h >> 32)});
  return liveTarget(*h);
}
MSABI int32_t n_type(void* m, uint64_t kind, const void* data, float stick, uint64_t bit10) {
  if (m != mgr || (kind & 0xff) || data || (bit10 & 0xff)) std::abort();
  add({9, fb(stick)}); return k.type;
}
MSABI bool n_over(void* t, const void* target, uint64_t over, uint32_t flags) {
  if (t != tmb || target != targetObj) std::abort(); add({10, uint32_t(over & 0xff), flags}); return k.jumpOver[over & 1];
}
MSABI bool n_spline(void* t, uint64_t a, uint64_t b, uint64_t c, uint64_t d, float m) {
  if (t != tmb || (a & 0xff) || b || (c & 0xffffffff) || d || m != -1.0f) std::abort(); add({11}); return k.spline;
}
MSABI bool n_jump(void* t, float w, const Vec3* dir, uint64_t kind, uint32_t flags, const void* data, const void* ent,
                  float minT, int32_t type) {
  if (t != tmb || (kind & 0xff) || data || ent || minT != -1.0f || type != -1) std::abort();
  ++jumps;
  add({12, fb(w), dir ? fb(dir->x) : 0xdead, flags}); return k.jump;
}
MSABI bool n_wall(void* t, uint32_t flags) { if (t != tmb) std::abort(); ++walls; add({13, flags}); return k.wall; }
MSABI void* n_config(void* settings) { if (settings != cache48 + 0x100) std::abort(); return config; }
MSABI uint32_t n_modeId(void* m) { if (m != heroMode) std::abort(); add({20}); return k.modeId; }
MSABI int32_t n_modeKind(void* m) { if (m != heroMode) std::abort(); add({21}); return k.modeKind; }
MSABI const Vec3* n_actorPos(void* m) { if (m != mgr) std::abort(); return &k.actorPos; }
MSABI const Vec3* n_entityPos(const void* e) { if (e != targetObj) std::abort(); return &k.targetPos; }
MSABI Vec3* n_hint(void* m, Vec3* out) { if (m != mgr) std::abort(); add({14}); *out = k.hint; return out; }
MSABI Vec3* n_dir(void* m, Vec3* out, const Vec3* d) {
  if (m != mgr) std::abort();
  add({15}); addVec(*d); *out = dodgeDir(*d); return out;
}
MSABI Vec3* n_platformDir(Vec3* out, const Vec3* d, const void* p) {
  if (p != platformObj) std::abort();
  add({17}); addVec(*d); *out = platformDir(*d); return out;
}
MSABI bool n_request(void* s, const void* cls, const uint8_t* r) {
  if (s != &sm || cls != base + 0xb248220) std::abort();
  ++requests;
  addRequest(r); return k.request;
}
MSABI void n_consume(void* b, uint32_t id, float w, uint64_t a, uint64_t c) {
  if (b != &buttons || id != 0x5f911068 || w != 0.0f || (a & 0xff) || (c & 0xff)) std::abort();
  ++consumed;
  add({18});
}

// ---- port side
struct Env final : TransitionRollEnv {
  bool Parry() override { add({1}); return k.parry; }
  bool Pressed(float w) override { add({2, fb(w)}); return k.pressed; }
  bool InputQueued() override { add({3}); return k.queued; }
  bool Tm7a0() override { add({4}); return k.tm7a0; }
  bool Tm110() override { add({5}); return k.tm110; }
  uint64_t VolumeTarget(bool stick) override { add({6, stick}); return k.handle[0]; }
  uint64_t VolumeTarget2(bool stick) override { add({7, stick}); return k.handle[1]; }
  const void* Resolve(uint64_t h) override { add({8, uint32_t(h), uint32_t(h >> 32)}); return liveTarget(h); }
  int32_t DodgeType(float stick) override { add({9, fb(stick)}); return k.type; }
  bool JumpOver(const void*, bool over, uint32_t flags) override { add({10, over, flags}); return k.jumpOver[over]; }
  bool SplineDodge() override { add({11}); return k.spline; }
  bool TransitionJump(float w, const Vec3* dir, uint32_t flags) override {
    add({12, fb(w), dir ? fb(dir->x) : 0xdead, flags}); return k.jump;
  }
  bool DodgeToWall(uint32_t flags) override { add({13, flags}); return k.wall; }
  bool HasHeroMode() override { return std::bit_cast<const void*>(*reinterpret_cast<const uint64_t*>(cache48 + 0x78)); }
  uint32_t HeroModeId() override { add({20}); return k.modeId; }
  int32_t HeroModeKind() override { add({21}); return k.modeKind; }
  bool RageMode() override {
    const uint8_t* r = std::bit_cast<const uint8_t*>(*reinterpret_cast<const uint64_t*>(cache48 + 0x220));
    return r && (r[0x90] & 1);
  }
  Vec3 ActorPosition() override { return k.actorPos; }
  Vec3 EntityPos(const void* e) override { if (e != targetObj) std::abort(); return k.targetPos; }
  const DodgeCounterAway& CounterAway() override { return *reinterpret_cast<const DodgeCounterAway*>(config + 0x58); }
  const DodgeGroundEntry& GroundEntry(int32_t type) override {
    return *reinterpret_cast<const DodgeGroundEntry*>(config + DodgeGroundOffset(type));
  }
  Vec3 DirectionHint() override { add({14}); return k.hint; }
  Vec3 DodgeDirection(const Vec3& d) override { add({15}); addVec(d); return dodgeDir(d); }
  Vec3 PlatformDir(const Vec3& d) override {
    if (!k.platform) return d;
    add({17}); addVec(d); return platformDir(d);
  }
  bool Request(const RollRequest& r) override { addRequest(reinterpret_cast<const uint8_t*>(&r)); return k.request; }
  bool InputHeld() override { return sm.pad[0xe38 - 8]; }
  void Consume() override { add({18}); }
} env;

void randomMode() {
  const void* hm = chance(50) ? heroMode : nullptr;
  std::memcpy(cache48 + 0x78, &hm, 8);
  const void* rg = chance(30) ? rage : nullptr;
  std::memcpy(cache48 + 0x220, &rg, 8);
  rage[0x90] = uint8_t(next());
  k.modeId = chance(35) ? 0x3634a525 : uint32_t(next());
  k.modeKind = chance(35) ? 4 : int32_t(next() % 6);
  const float away[3] = {chance(5) ? val(-1, 6) : uni(0, 6), chance(5) ? val(-1, 3) : uni(0, 2),
                         chance(5) ? val(-10, 200) : uni(0, 180)};
  std::memcpy(config + 0x58, away, 12);
  k.actorPos = vec(-50, 50);
  k.targetPos = chance(80) ? Vec3{float(sf(k.actorPos.x) + uni(-5, 5)), float(sf(k.actorPos.y) + uni(-2, 2)),
                                  float(sf(k.actorPos.z) + uni(-5, 5))}
                           : vec(-50, 50);
  if (chance(3)) k.targetPos.x = k.actorPos.x, k.targetPos.z = k.actorPos.z;
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  base = &o.exe.ref<uint8_t>(0);
  o.exe.patch_jump(0x1056720, reinterpret_cast<const void*>(n_pressed));
  o.exe.patch_jump(0x11382a0, reinterpret_cast<const void*>(n_queued));
  o.exe.patch_jump(0xfaede0, reinterpret_cast<const void*>(n_volume));
  o.exe.patch_jump(0xfaf1c0, reinterpret_cast<const void*>(n_volume2));
  o.exe.patch_jump(0x28a8970, reinterpret_cast<const void*>(n_resolve));
  o.exe.patch_jump(0x1087060, reinterpret_cast<const void*>(n_type));
  o.exe.patch_jump(0x107db10, reinterpret_cast<const void*>(n_config));
  o.exe.patch_jump(0x1069260, reinterpret_cast<const void*>(n_modeId));
  o.exe.patch_jump(0x1069280, reinterpret_cast<const void*>(n_modeKind));
  o.exe.patch_jump(0x29ba760, reinterpret_cast<const void*>(n_actorPos));
  o.exe.patch_jump(0x378800, reinterpret_cast<const void*>(n_entityPos));
  o.exe.patch_jump(0x1087220, reinterpret_cast<const void*>(n_hint));
  o.exe.patch_jump(0x1085810, reinterpret_cast<const void*>(n_dir));
  o.exe.patch_jump(0x3535ac0, reinterpret_cast<const void*>(n_platformDir));
  o.exe.patch_jump(0x1056b90, reinterpret_cast<const void*>(n_consume));
  tmvt[0xc0 / 8] = reinterpret_cast<void*>(n_parry);
  tmvt[0x7a0 / 8] = reinterpret_cast<void*>(n_7a0);
  tmvt[0x110 / 8] = reinterpret_cast<void*>(n_110);
  tmvt[0xf0 / 8] = reinterpret_cast<void*>(n_over);
  tmvt[0xe8 / 8] = reinterpret_cast<void*>(n_spline);
  tmvt[0xe0 / 8] = reinterpret_cast<void*>(n_jump);
  tmvt[0xd8 / 8] = reinterpret_cast<void*>(n_wall);
  smvt[0x50 / 8] = reinterpret_cast<void*>(n_request);
  sm.vt = smvt;
  void* p = cache48; std::memcpy(mgr + 0x48, &p, 8);
  p = cache48 + 0x100; std::memcpy(cache48 + 0x80, &p, 8);
  const TransitionRollWorld world{0, o.exe.ref<float>(0x99c181c), o.exe.ref<uint32_t>(0xb22e03c)};
  using Roll = bool (MSABI *)(void*, float, const Vec3*, uint32_t);
  uint64_t checks = 0, fails = 0, taken = 0;
  for (uint32_t test = 0; test < 500000; ++test) {
    for (size_t i = 0; i < sizeof tmb; i += 8) { const uint64_t v = next(); std::memcpy(tmb + i, &v, 8); }
    p = tmvt; std::memcpy(tmb, &p, 8);
    p = &sm; std::memcpy(tmb + 0x50, &p, 8);
    p = &buttons; std::memcpy(tmb + 0x60, &p, 8);
    p = cache; std::memcpy(tmb + 0x658, &p, 8);
    p = mgr; std::memcpy(cache + 0x168, &p, 8);
    p = &targeting; std::memcpy(cache + 0x1e8, &p, 8);
    p = cache; std::memcpy(cache + 0x100, &p, 8);
    tmb[0x85] = chance(20);
    tmb[0xb8c] = chance(10);
    const float stick = chance(30) ? 0.0f : chance(5) ? std::bit_cast<float>(0x7fc00000u)
                      : chance(10) ? world.stickMin : float(next() % 1000) / 1000.0f;
    std::memcpy(tmb + 0x7d4, &stick, 4);
    uint32_t f7c0 = chance(80) ? uint32_t(next()) & ~0xc00u : uint32_t(next());
    std::memcpy(tmb + 0x7c0, &f7c0, 4);
    for (uint32_t off : {0x700u, 0x710u, 0x760u}) {
      const Vec3 v = off == 0x710 ? k.actorPos : vec(-1, 1);
      std::memcpy(tmb + off, &v, 12);
    }
    const uint32_t flags = uint32_t(next()) & (chance(50) ? 0x3ffu : 0x3c3u);
    k.parry = chance(5); k.pressed = chance(60); k.queued = chance(20); k.tm7a0 = chance(5); k.tm110 = chance(5);
    k.jumpOver[0] = chance(30); k.jumpOver[1] = chance(30); k.spline = chance(30); k.jump = chance(50); k.wall = chance(20);
    k.request = chance(70); k.platform = chance(30);
    sm.pad[0xe38 - 8] = chance(30);
    for (int i = 0; i < 2; ++i) {
      k.handle[i] = chance(40) ? 0 : (next() & 0x3ffffffffull);
      k.live[i] = chance(60);
    }
    const int32_t dodgeTypes[] = {0x20, 0x24, 0x25, 0x26, 0x27, 0x2b, 0x22, 0x2d};
    k.type = dodgeTypes[next() % std::size(dodgeTypes)];
    randomMode();
    std::memcpy(tmb + 0x710, &k.actorPos, 12);
    k.hint = chance(50) ? Vec3{0, 0, 0} : chance(10) ? Vec3{0, NAN, 0} : vec(-1, 1);
    for (uint32_t off = 0x138; off <= 0x4f0; off += 0x88) config[off + 0x18] = uint8_t(chance(50) ? 0 : next());
    for (int i = 0; i < 4; ++i) targetObj[8 + i] = uint8_t(next()), targetObj[0xc + i] = uint8_t(next());
    const float window = chance(50) ? 0.2f : 0.0f;
    const Vec3 dirv = vec(-1, 1);
    const Vec3* dir = chance(30) ? &dirv : nullptr;
    const uint32_t frame = uint32_t(next());
    std::memcpy(o.exe.at(0xc10e708), &frame, 4);
    alignas(16) uint8_t start[sizeof tmb];
    std::memcpy(start, tmb, sizeof tmb);
    calls[0].clear(); calls[1].clear();
    side = 0;
    auto& ptm = *reinterpret_cast<TransitionManager*>(tmb);
    TransitionRollWorld w = world;
    w.frameTime = frame;
    const bool pr = TransitionRoll(ptm, window, dir, flags, w, env);
    uint32_t pb64; std::memcpy(&pb64, tmb + 0xb64, 4);
    std::memcpy(tmb, start, sizeof tmb);
    side = 1;
    const bool nr = o.fn<Roll>(0x11048d0)(tmb, window, dir, flags);
    uint32_t nb64; std::memcpy(&nb64, tmb + 0xb64, 4);
    checks += 3;
    if (pr != nr && fails++ < 8) std::printf("FAIL result case%u port %d exe %d\n", test, pr, nr);
    if (calls[0] != calls[1] && fails++ < 8) {
      std::printf("FAIL calls case%u type %x flags %x\n", test, k.type, flags);
      for (int s = 0; s < 2; ++s) { for (uint32_t x : calls[s]) std::printf(" %x", x); std::printf("\n"); }
    }
    if (pb64 != nb64 && fails++ < 8) std::printf("FAIL b64 case%u\n", test);
    taken += nr;
  }
  std::printf("transition_roll_oracle: %llu checks, %llu mismatches; %llu taken, %llu TransitionJump, %llu walls, "
              "%llu roll requests (%llu consumed)\n",
              (unsigned long long)checks, (unsigned long long)fails, (unsigned long long)taken,
              (unsigned long long)jumps, (unsigned long long)walls, (unsigned long long)requests,
              (unsigned long long)consumed);

  // HeroDodgeManager 0x10865b0 alone.
  using Type = int32_t (MSABI *)(void*, const void*, const Vec3*);
  uint64_t typeChecks = 0, typeFails = 0, byType[8] = {};
  for (uint32_t test = 0; test < 1000000; ++test) {
    randomMode();
    const Vec3 st = chance(20) ? Vec3{0, 0, 0} : chance(70) ? Vec3{uni(-1, 1), 0.0f, uni(-1, 1)} : vec(-1, 1);
    const void* target = chance(80) ? targetObj : nullptr;
    calls[0].clear(); calls[1].clear();
    side = 0;
    const int32_t pt = RollType(target, st, env);
    side = 1;
    const int32_t nt = o.fn<Type>(0x10865b0)(mgr, target, &st);
    typeChecks += 2;
    if (pt != nt && typeFails++ < 8) std::printf("FAIL roll type case%u port %x exe %x\n", test, pt, nt);
    if (calls[0] != calls[1] && typeFails++ < 8) std::printf("FAIL roll type calls case%u\n", test);
    byType[nt == 0x16 ? 0 : nt]++;
  }
  std::printf("roll_type: %llu checks, %llu mismatches; rage %llu, ground %llu, strafe %llu, away %llu, venom %llu/%llu/%llu, "
              "mj %llu\n", (unsigned long long)typeChecks, (unsigned long long)typeFails, (unsigned long long)byType[0],
              (unsigned long long)byType[1], (unsigned long long)byType[2], (unsigned long long)byType[3],
              (unsigned long long)byType[4], (unsigned long long)byType[5], (unsigned long long)byType[6],
              (unsigned long long)byType[7]);
  return fails || typeFails ? 1 : 0;
}

// Oracle test of the HeroStateJumpDodge processor overrides (port/state/jump_dodge.cpp: OnEnter, OnExit, vf15, vf28,
// vf30, vf38, vf39) on random processors, HeroDodgeJump entries, requests, transforms and callee answers. The
// originals run from Spider-Man2.exe with the direction tags 0x119ed90 / 0x119e950 / 0x119ef80, BasisFromDirection
// and HeroStateJump's vf28 0x12dce10 real; every other callee is a logging stub. Compares call logs, results, the
// processor bytes and the CVCMoveData flag after each call. Needs the game files.
// Usage: state_jump_dodge_proc_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_dodge.h"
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

// No denormals: the game runs with flush-to-zero, so the values it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(3) ? ext(r) : r.uni(a, b); }
Vec3 unit(Rng& r) {
  const float x = r.uni(-1, 1), y = r.uni(-1, 1), z = r.uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0.0f, 0.0f, 1.0f};
}

enum Call : uint32_t {
  kDataOf, kSetTag, kJumpOnEnter, kMacroSet, kActorValue, k35206b0, kInvuln, kAnimJump, kEntity, kCollision,
  kIgnore, kTracking, kC228, kJumpOnExit, k351fc80, kCollScale, kRelease, kReleaseComp, kMacroClear, kUnignore,
  kC228Exit, kJumpVf15, kJumpAction, kAnimTime, kJumpVf30, kAnimRate, kSpeed, kContinue, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  float ans[kCount][2] = {};
  int ix[kCount] = {};
  bool entityOk, collOk, moveOk, trackOk, releaseOk, jumpAction;
  uint32_t invHandle;
  float vyNew;
  const void* macroVt[0x10] = {};
  alignas(16) uint8_t cache[0x300] = {}, g[0x10] = {}, mgr[0x10] = {}, macro[8] = {}, c228[8] = {}, invRec[0x20] = {},
                      entObj[0x10] = {}, coll[8] = {}, moveComp[0xb0] = {}, trackComp[0x10] = {}, comp[8] = {},
                      mover[0x700] = {}, actorHolder[0x90] = {};
  alignas(16) Mat4 xf;
  alignas(16) DodgeJumpEntry entry;
  const void* jumpActionInfo = nullptr;
  const uint8_t* base = nullptr;
  uint8_t* procP = nullptr;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
float answer(Call k) { return c.ans[k][c.ix[k]++ & 1]; }
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

// ---- stubs (the original's callees) ----
MSABI void* s_dataOf(void*, uint32_t type) { return call(1, kDataOf), val(1, type), &c.entry; }
MSABI void s_setTag(void*, uint32_t var, uint32_t tag) { call(1, kSetTag), val(1, var), val(1, tag); }
MSABI void s_jumpOnEnter(uint8_t* proc, const void*) { call(1, kJumpOnEnter), put(proc + 0x3dc, c.vyNew); }
MSABI void s_macroSet(void*, uint32_t bits) { call(1, kMacroSet), val(1, bits); }
MSABI void s_macroClear(void*, uint32_t bits) { call(1, kMacroClear), val(1, bits); }
MSABI float s_actorValue(void*, uint32_t hash, int) { return call(1, kActorValue), val(1, hash), answer(kActorValue); }
MSABI void s_35206b0(void*, int one) { call(1, k35206b0), val(1, one); }
MSABI void* s_invuln(void*, float a, float b, float t) {
  call(1, kInvuln), val(1, a), val(1, b), val(1, t);
  return c.invRec;
}
MSABI void s_animJump(void*, float t, int z) { call(1, kAnimJump), val(1, t), val(1, z); }
MSABI void* s_entity(const uint32_t* h) { return call(1, kEntity), val(1, *h), c.entityOk ? c.entObj : nullptr; }
MSABI void* s_collision(void*) { return call(1, kCollision), c.collOk ? c.coll : nullptr; }
MSABI void s_ignore(void*, uint32_t h) { call(1, kIgnore), val(1, h); }
MSABI void s_unignore(void*, uint32_t h) { call(1, kUnignore), val(1, h); }
MSABI void* s_findComp(void*, const void* cls) {
  if (cls == c.base + 0xc22b770) return c.moveOk ? c.moveComp : nullptr;
  if (cls == c.base + 0xb21c650) return c.trackOk ? c.trackComp : nullptr;
  return nullptr;
}
MSABI void s_tracking(void* comp) { call(1, kTracking), val(1, uint8_t(comp == c.trackComp)); }
MSABI void s_c228(void*, uint32_t a, uint32_t b, uint32_t id, uint8_t z) {
  call(1, kC228), val(1, a), val(1, b), val(1, id), val(1, z);
}
MSABI void s_jumpOnExit(void*, void*) { call(1, kJumpOnExit); }
MSABI void s_351fc80(void*, int one) { call(1, k351fc80), val(1, one); }
MSABI void s_collScale(void*) { call(1, kCollScale); }
MSABI void* s_resolve(const uint32_t* h) {
  call(1, kRelease), val(1, *h);
  return c.releaseOk ? c.comp : nullptr;
}
MSABI void s_release(void*, uint32_t a) { call(1, kReleaseComp), val(1, a); }
MSABI void s_c228Exit(void*) { call(1, kC228Exit); }
MSABI void s_jumpVf15(void*, const void*) { call(1, kJumpVf15); }
MSABI const void* s_classByName(const char*) { return call(1, kJumpAction), c.jumpActionInfo; }
MSABI float s_animTime(void*, int) { return call(1, kAnimTime), answer(kAnimTime); }
MSABI void s_jumpVf30(void*, float dt) { call(1, kJumpVf30), val(1, dt); }
MSABI float s_animRate(void*, int) { return call(1, kAnimRate), answer(kAnimRate); }
MSABI void s_speed(void*, float s, uint32_t layer) { call(1, kSpeed), val(1, s), val(1, layer); }
MSABI void s_continue(void*) { call(1, kContinue); }

// ---- the port's side ----
struct Port final : JumpDodgeProcCalls {
  const DodgeJumpEntry* DataOf(uint32_t type) override { return call(0, kDataOf), val(0, type), &c.entry; }
  void SetTag(uint32_t var, uint32_t tag) override { call(0, kSetTag), val(0, var), val(0, tag); }
  Mat3 ActorRows() override {
    const Mat4* m = get<const Mat4*>(c.actorHolder);
    if (!m) m = reinterpret_cast<const Mat4*>(c.base + 0xa019980);
    return {{{m->r[0].x, m->r[0].y, m->r[0].z}, {m->r[1].x, m->r[1].y, m->r[1].z}, {m->r[2].x, m->r[2].y, m->r[2].z}}};
  }
  void JumpOnEnter() override { call(0, kJumpOnEnter), put(c.procP + 0x3dc, c.vyNew); }
  void MacroSet(uint32_t bits) override { call(0, kMacroSet), val(0, bits); }
  float ActorValue(uint32_t hash) override { return call(0, kActorValue), val(0, hash), answer(kActorValue); }
  void ActorF35206b0() override { call(0, k35206b0), val(0, 1); }
  bool MoveFlagOn() override { return c.base[0xb2465a1] != 0; }
  void MoveFlag(uint8_t v) override {
    if (c.moveOk) c.moveComp[0xa5] = v;
  }
  uint32_t Invulnerability(float a, float b, float t) override {
    call(0, kInvuln), val(0, a), val(0, b), val(0, t);
    return c.invHandle;
  }
  void AnimJump(float t) override { call(0, kAnimJump), val(0, t), val(0, 0); }
  uint64_t Entity(uint32_t h) override { return call(0, kEntity), val(0, h), c.entityOk ? (uint64_t)c.entObj : 0; }
  bool CollisionObject() override { return call(0, kCollision), c.collOk; }
  void Ignore(uint32_t h) override { call(0, kIgnore), val(0, h); }
  void TrackingSense() override {
    if (c.trackOk) call(0, kTracking), val(0, uint8_t(1));
  }
  void Cache228(uint32_t a, uint32_t b, uint32_t id) override {
    call(0, kC228), val(0, a), val(0, b), val(0, id), val(0, uint8_t(0));
  }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  void ActorF351fc80() override { call(0, k351fc80), val(0, 1); }
  void CollisionScaleReset() override { call(0, kCollScale); }
  void Release(uint32_t h) override {
    call(0, kRelease), val(0, h);
    if (c.releaseOk) call(0, kReleaseComp), val(0, 0u);
  }
  bool HasMacro() override { return get<void*>(c.cache + 0xa8) != nullptr; }
  void MacroClear(uint32_t bits) override { call(0, kMacroClear), val(0, bits); }
  void Unignore(uint32_t h) override { call(0, kUnignore), val(0, h); }
  bool HasCache228() override { return get<void*>(c.cache + 0x228) != nullptr; }
  void Cache228Exit() override { call(0, kC228Exit); }
  void JumpVf15() override { call(0, kJumpVf15); }
  bool JumpAction() override { return call(0, kJumpAction), c.jumpAction; }
  float AnimTime() override { return call(0, kAnimTime), answer(kAnimTime); }
  void JumpVf30(float dt) override { call(0, kJumpVf30), val(0, dt); }
  float AnimRate() override { return call(0, kAnimRate), answer(kAnimRate); }
  void SetGraphSpeed(float s) override { call(0, kSpeed), val(0, s), val(0, 0u); }
  bool HasDodgeManager() override { return get<void*>(c.cache + 0x168) != nullptr; }
  void DodgeContinue() override { call(0, kContinue); }
};

void randomXf(Rng& r) {
  const Vec3 z = unit(r);
  Vec3 x{z.z, 0.0f, -z.x};
  const float l = std::sqrt(x.x * x.x + x.z * x.z);
  x = l > 1e-3f ? Vec3{x.x / l, 0.0f, x.z / l} : Vec3{1.0f, 0.0f, 0.0f};
  const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
  c.xf.r[0] = {x.x, x.y, x.z, 0.0f};
  c.xf.r[1] = {y.x, y.y, y.z, 0.0f};
  c.xf.r[2] = {z.x, z.y, z.z, 0.0f};
  c.xf.r[3] = {r.uni(-100, 100), r.uni(-10, 100), r.uni(-100, 100), 1.0f};
}

void randomWorld(Rng& r, ts::Oracle& o) {
  c.entry = {};
  c.entry.invulnerableTime = val(r, 0, 1);
  c.entry.knockbackImmuneTime = val(r, 0, 1);
  c.entry.useNorthSouthAnimFilterOnly = uint8_t(r.chance(40) ? r.next() : 0);
  c.entry.minAnimRate = val(r, -0.5f, 2), c.entry.maxAnimRate = val(r, -0.5f, 2);
  for (auto& a : c.ans)
    for (float& v : a) v = val(r, -0.5f, 2);
  c.entityOk = r.chance(60), c.collOk = r.chance(70), c.moveOk = r.chance(70), c.trackOk = r.chance(70);
  c.releaseOk = r.chance(60), c.jumpAction = r.chance(50);
  c.invHandle = uint32_t(r.next());
  put(c.invRec + 0x1c, c.invHandle);
  c.vyNew = val(r, -10, 10);
  c.moveComp[0xa5] = uint8_t(r.next());
  o.exe.ref<uint8_t>(0xb2465a1) = uint8_t(r.chance(50) ? 0 : r.next() | 1);
  randomXf(r);
  put64(c.actorHolder, r.chance(10) ? nullptr : &c.xf);
  put(c.actorHolder + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  put64(c.cache + 0x50, c.g);
  put64(c.cache + 0xa8, r.chance(85) ? c.macro : nullptr);
  put64(c.cache + 0x228, r.chance(70) ? c.c228 : nullptr);
  put64(c.cache + 0x168, r.chance(85) ? c.mgr : nullptr);
  put64(c.cache + 0xf8, c.mover);
  put(c.mover + 0x6e0, r.chance(10) ? val(r, -2, 0) : val(r, 0, 30));
}

void randomProc(Rng& r, uint8_t* p) {
  for (uint32_t off = 0; off < sizeof(JumpDodgeProc); off += 4) put(p + off, val(r, -3, 3));
  put64(p + 0x10, c.actorHolder);
  put(p + 0x1c, uint32_t(r.next()));
  put64(p + 0xf0, c.cache);
  put(p + 0x370, r.chance(20) ? 0.707f : val(r, 0, 1));
  put(p + 0x3a4, val(r, -1, 5)), put(p + 0x3a8, val(r, -1, 5));
  put(p + 0x3b8, r.chance(10) ? 0.0f : val(r, -40, 40));
  put(p + 0x3dc, r.chance(10) ? 0.0f : val(r, -20, 5));
  put(p + 0x498, uint32_t(r.next()));
  put(p + 0x49c, uint32_t(r.next()));
  put64(p + 0x4a0, &c.entry);
  put(p + 0x4a8, val(r, -0.5f, 2));
  p[0x4b0] = uint8_t(r.chance(50));
  p[0x4b1] = uint8_t(r.chance(50));
  if (r.chance(10)) c.ans[kAnimTime][0] = get<float>(p + 0x4a8);
}

void reset() {
  for (auto& l : c.log) l.clear();
  for (int& i : c.ix) i = 0;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
  ts::Checker k{"state_jump_dodge_proc_oracle"};
  Rng r(1);
  c.base = &o.exe.ref<uint8_t>(0);
  c.jumpActionInfo = c.base + 0xb2464b0;

  const std::pair<uint32_t, const void*> patches[] = {
      {0x1086810, (const void*)&s_dataOf},      {0x28ce990, (const void*)&s_setTag},
      {0x12db620, (const void*)&s_jumpOnEnter}, {0x3256ed0, (const void*)&s_actorValue},
      {0x35206b0, (const void*)&s_35206b0},     {0xbdd8d0, (const void*)&s_invuln},
      {0x28ce660, (const void*)&s_animJump},    {0x28a8970, (const void*)&s_entity},
      {0x2be4170, (const void*)&s_collision},   {0x2bd6dd0, (const void*)&s_ignore},
      {0x2bd7490, (const void*)&s_unignore},    {0x29bd860, (const void*)&s_findComp},
      {0x29bea20, (const void*)&s_findComp},    {0x1013280, (const void*)&s_tracking},
      {0x1053810, (const void*)&s_c228},        {0x12dc930, (const void*)&s_jumpOnExit},
      {0x351fc80, (const void*)&s_351fc80},     {0x351fd90, (const void*)&s_collScale},
      {0x29bd7b0, (const void*)&s_resolve},     {0x29ba570, (const void*)&s_release},
      {0x10537b0, (const void*)&s_c228Exit},    {0x12dc5e0, (const void*)&s_jumpVf15},
      {0x3505f00, (const void*)&s_classByName}, {0x28cc750, (const void*)&s_animTime},
      {0x12dd030, (const void*)&s_jumpVf30},    {0x28cc700, (const void*)&s_animRate},
      {0x28ce590, (const void*)&s_speed},       {0x1089220, (const void*)&s_continue},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.macroVt[10] = (const void*)&s_macroSet;
  c.macroVt[11] = (const void*)&s_macroClear;
  put64(c.macro, c.macroVt);

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12e0820);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x12e0ac0);
  auto o_vf15 = o.fn<MSABI void (*)(void*, const void*)>(0x12e0bb0);
  auto o_vf28 = o.fn<MSABI float (*)(void*)>(0x12e0c50);
  auto o_vf30 = o.fn<MSABI void (*)(void*, float)>(0x12e0da0);
  auto o_vf38 = o.fn<MSABI void (*)(void*, const void*)>(0x12e0e70);
  auto o_vf39 = o.fn<MSABI uint32_t (*)(void*)>(0x12e0e50);
  const void* land = c.base + 0xb2465b0;
  const void* other = c.base + 0xb2429f0;

  enum Fn { kEnter, kExit, kVf15, kVf28, kVf30, kVf38, kVf39, kFns };
  static const char* names[kFns] = {"OnEnter 0x12e0820", "OnExit 0x12e0ac0", "vf15 0x12e0bb0", "vf28 0x12e0c50",
                                    "vf30 0x12e0da0",    "vf38 0x12e0e70",   "vf39 0x12e0e50"};
  alignas(16) static uint8_t pr[sizeof(JumpDodgeProc)], prP[sizeof(JumpDodgeProc)];
  static Port port;
  int ns = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r, o);
      randomProc(r, pr);
      std::memcpy(prP, pr, sizeof pr);
      c.procP = prP;
      JumpDodgeProc& p = *reinterpret_cast<JumpDodgeProc*>(prP);
      const uint8_t flag = c.moveComp[0xa5];
      uint8_t flagWant = 0;
      reset();
      auto rewind = [&] {
        flagWant = c.moveComp[0xa5], c.moveComp[0xa5] = flag;
        for (int& x : c.ix) x = 0;
      };
      switch (f) {
        case kEnter: {
          uint8_t req[0xa8];
          for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, val(r, -3, 3));
          put(req + 0x34, r.chance(90) ? unit(r) : Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)});
          if (r.chance(5)) {
            const Vec4 &up = c.xf.r[1], &fwd = c.xf.r[2];
            put(req + 0x34, Vec3{up.x - 1e-5f * fwd.x, up.y - 1e-5f * fwd.y, up.z - 1e-5f * fwd.z});
          }
          req[0x91] = uint8_t(r.next());
          put(req + 0x9c, r.chance(30) ? 0u : uint32_t(r.next()));
          put(req + 0xa0, uint32_t(r.next()));
          req[0xa4] = uint8_t(r.next());
          if (c.base[0xb2465a1]) c.moveOk = true;
          put64(c.cache + 0xa8, c.macro);
          ns += c.entry.useNorthSouthAnimFilterOnly && !(req[0xa4] & 0x20);
          o_enter(pr, req);
          rewind();
          JumpDodgeProcOnEnter(p, req, port);
          break;
        }
        case kExit:
          o_exit(pr, nullptr);
          rewind();
          JumpDodgeProcOnExit(p, port);
          break;
        case kVf15: {
          const void* info = c.jumpAction ? c.jumpActionInfo : other;
          o_vf15(pr, &info);
          rewind();
          JumpDodgeProcVf15(p, port);
          break;
        }
        case kVf28: {
          if (r.chance(5)) {
            const float k = float(1 + r.next() % 4);
            put(pr + 0x3dc, -2.0f * k), put(pr + 0x3b8, -2.0f * k), put(c.mover + 0x6e0, k);
            std::memcpy(prP, pr, sizeof pr);
          }
          val(1, o_vf28(pr));
          rewind();
          val(0, JumpDodgeProcVf28(p, get<float>(c.mover + 0x6e0)));
          break;
        }
        case kVf30: {
          const float dt = r.uni(0.005f, 0.05f);
          o_vf30(pr, dt);
          rewind();
          JumpDodgeProcVf30(p, dt, port);
          break;
        }
        case kVf38: {
          const int pick = int(r.next() % 3);
          const void* next = pick == 0 ? nullptr : pick == 1 ? land : other;
          o_vf38(pr, next);
          rewind();
          JumpDodgeProcVf38(next != nullptr, next == land, port);
          break;
        }
        case kVf39:
          val(1, o_vf39(pr));
          rewind();
          val(0, JumpDodgeProcVf39(p));
          break;
      }
      val(1, flagWant), val(0, c.moveComp[0xa5]);
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({prP, sizeof prP}, {pr, sizeof pr}, names[f], i);
    }
  }
  std::fprintf(stderr, "calls: %d north/south tags, %d tags, %d ignores, %d anim jumps, %d rate sets, %d continues\n",
               ns, c.cnt[kSetTag], c.cnt[kIgnore], c.cnt[kAnimJump], c.cnt[kSpeed], c.cnt[kContinue]);
  return k.report();
}

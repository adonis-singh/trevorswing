// Oracle test of the hero's anim transition window (port/state/transition_window.cpp) on random windows, times,
// requests and callee answers: 0x1456b20 (init), 0x1456a40 / 0x1456ab0 (the setters) and 0x14568e0 (flags) run from
// Spider-Man2.exe as they are, with [0xb220430] random; 0x1456490 (fill) on random clip configs with EntityConfig_Float and the event's reflection
// load as stubs; 0x11a0420 (AnimTransition) runs with 0x14568e0, 0x1138660 and 0x1134ec0 real and as logging
// stubs TimeInPhase 0x3673d20, the layer check 0x3673dc0, the melee class check 0x124bba0, the TM stamp 0x113df70,
// the input action lookup 0x29e1050 / 0x29de910, the combat query 0xfc9d20 / 0xfc5590 / 0xfc7740 / 0xfbe2c0, the
// mover velocity, the driver's vf+0x48 / +0x80 / +0x88 / +0x90 and every TM slot it calls. Compares results, the
// window bytes and the call logs.
// Needs the game files. Usage: state_transition_window_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/transition_window.h"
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

enum Call : uint32_t {
  kTip, kEnded, kMelee, kStamp, kAction, kCombat, kVel, kType, kFlags, kDeath, kSwim, kFall, kParry, k1c0, k688,
  kRoll, kMeleeTm, k1f8, k170, k260, k4b0, kIdle, kJump, kYank, kZip, kPreFire, kPerch, kAimIdle, kStrafe, kRun,
  kStrafeStand,
};
constexpr int kSlots = 0x720 / 8;

struct Ctx {
  std::vector<uint8_t> log[2];
  bool ans[kSlots];  // TM slot answers by vf offset / 8
  float tip;
  bool ended, melee, hasAction, held[2], hasCombat, combatOk, combatHit, alerted;
  float combatStart;
  int32_t combatKind;
  Vec3 vel;
  uint8_t type;
  uint32_t flags;
  const void* tmVt[kSlots] = {};
  const void* drvVt[0x20] = {};
  const void* moverVt[0x20] = {};
  alignas(16) uint8_t tm[0xc00] = {}, drv[0x200] = {}, cache[0x300] = {}, mover[0x10] = {}, lock128[0x70] = {},
                      tm48[0x60] = {}, action[0x10] = {}, combat[0x10] = {}, combatObj[0xb0] = {}, cls[0x10] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
bool slot(int who, uint32_t vf, Call id) { return val(who, id), c.ans[vf / 8]; }

// ---- the original's callees ----
MSABI float s_tip(void* d, uint32_t layer) { return need(d == c.drv && layer == 0), val(1, kTip), c.tip; }
MSABI bool s_ended(void* d, uint32_t layer) { return need(d == c.drv && layer == 0), val(1, kEnded), c.ended; }
MSABI bool s_melee(const void* cls) { return need(cls == c.cls), val(1, kMelee), c.melee; }
MSABI void s_stamp(void* tm) { need(tm == c.tm), val(1, kStamp); }
MSABI const void* s_lookup(void* comp, const uint8_t* h) {
  need(comp == c.action);
  uint32_t key;
  std::memcpy(&key, h + 0x14, 4);
  need(key == 0x83646ce7 || key == 0xd69724b0);
  return key == 0x83646ce7 ? &c.held[0] : &c.held[1];
}
MSABI bool s_query(void* comp, const bool* obj, uint64_t) {
  need(comp == c.action);
  return val(1, kAction), val(1, obj == &c.held[0] ? 0x83646ce7u : 0xd69724b0u), *obj;
}
MSABI bool s_combatOn(void* comp) { return need(comp == c.combat), c.combatOk; }
MSABI void s_combatInit(uint8_t*) {}
MSABI bool s_combatQuery(void* comp, uint8_t* buf, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {
  need(comp == c.combat);
  val(1, kCombat);
  put(buf + 4, c.combatStart);
  return c.combatHit;
}
MSABI const void* s_combatObj(uint8_t*) { return put(c.combatObj + 0xac, c.combatKind), c.combatObj; }
MSABI const Vec3* s_vel(void* m, Vec3* out, uint8_t ex) {
  need(m == c.mover && ex == 1);
  val(1, kVel);
  *out = c.vel;
  return out;
}
MSABI const void* s_cls(void* d) { return need(d == c.drv), c.cls; }
MSABI uint8_t s_type(void* d) { return need(d == c.drv), val(1, kType), c.type; }
MSABI uint32_t s_flags(void* d) { return need(d == c.drv), val(1, kFlags), c.flags; }
MSABI void s_vf90(void* d, void*) { need(d == c.drv); }

MSABI bool t_death(void* tm, uint32_t a, uint64_t b) {
  return need(tm == c.tm && a == 0x85a6f299 && b == 0), slot(1, 0x6f8, kDeath);
}
MSABI bool t_swim(void* tm, uint64_t a, uint64_t b, uint64_t d) {
  return need(tm == c.tm && !a && !b && !d), slot(1, 0x700, kSwim);
}
MSABI bool t_fall(void* tm, const Vec3* v, uint8_t force, uint64_t z) {
  need(tm == c.tm && z == 0);
  return val(1, kFall), val(1, *v), val(1, force), c.ans[0xb0 / 8];
}
MSABI bool t_parry(void* tm, uint8_t a) { return need(tm == c.tm), val(1, kParry), val(1, a), c.ans[0xf8 / 8]; }
MSABI bool t_1c0(void* tm) { return need(tm == c.tm), slot(1, 0x1c0, k1c0); }
MSABI bool t_688(void* tm, uint64_t a, uint64_t b, uint64_t d) {
  return need(tm == c.tm && !a && !b && !d), slot(1, 0x688, k688);
}
MSABI bool t_roll(void* tm, float w, uint64_t z, uint32_t flags) {
  need(tm == c.tm && z == 0);
  return val(1, kRoll), val(1, w), val(1, flags), c.ans[0xc8 / 8];
}
MSABI bool t_melee(void* tm, void*) { return need(tm == c.tm), slot(1, 0x168, kMeleeTm); }
MSABI bool t_1f8(void* tm) { return need(tm == c.tm), slot(1, 0x1f8, k1f8); }
MSABI bool t_170(void* tm, float t) { return need(tm == c.tm), val(1, k170), val(1, t), c.ans[0x170 / 8]; }
MSABI bool t_260(void* tm, uint64_t a, uint8_t b) { return need(tm == c.tm && !a && b == 1), slot(1, 0x260, k260); }
MSABI bool t_4b0(void* tm) { return need(tm == c.tm), slot(1, 0x4b0, k4b0); }
MSABI bool t_idle(void* tm, uint8_t force, uint8_t a3, uint8_t a4, uint8_t animFlag, uint32_t anim, const Vec3* dir,
                  float speed, uint8_t a9, uint8_t a10, uint8_t a11, uint8_t a12, float ease, uint8_t a14) {
  need(tm == c.tm && force == 1 && !a3 && !animFlag && anim == 0xffffffff && !dir && speed == 1.0f && !a9 && !a10 &&
       !a11 && !a12 && ease == 0.0f && !a14);
  return val(1, kIdle), val(1, a4), c.ans[0x68 / 8];
}
MSABI bool t_jump(void* tm, uint8_t type, uint32_t flags, uint64_t dir, uint64_t data, float w) {
  need(tm == c.tm && !dir && !data);
  return val(1, kJump), val(1, type), val(1, flags), val(1, w), c.ans[0x2a8 / 8];
}
MSABI bool t_yank(void* tm) { return need(tm == c.tm), slot(1, 0x270, kYank); }
MSABI bool t_zip(void* tm, uint32_t m, uint64_t a, uint64_t b) {
  return need(tm == c.tm && m == 0x22 && !a && !b), slot(1, 0x3e0, kZip);
}
MSABI bool t_prefire(void* tm, uint32_t anim) {
  return need(tm == c.tm), val(1, kPreFire), val(1, anim), c.ans[0x2a0 / 8];
}
MSABI bool t_perch(void* tm, uint8_t a) { return need(tm == c.tm && a == 0), slot(1, 0x6d0, kPerch); }
MSABI bool t_aimidle(void* tm, uint32_t anim, uint8_t b) {
  return need(tm == c.tm && b == 0), val(1, kAimIdle), val(1, anim), c.ans[0x298 / 8];
}
MSABI bool t_strafe(void* tm, uint32_t m, uint64_t a, uint8_t b, uint8_t d, uint8_t e) {
  return need(tm == c.tm && m == 2 && !a && !b && !d && !e), slot(1, 0x6e8, kStrafe);
}
MSABI bool t_run(void* tm, int32_t mode, uint8_t force, uint8_t a4, uint8_t a5, uint32_t start, uint32_t clip2a8,
                 uint32_t turn, float timer, uint8_t a10, int32_t gait, float sprint) {
  need(tm == c.tm && !force && !a5 && start == 0xccf0abb4 && clip2a8 == 0xbc424c14 && turn == 0x6c5e4010 &&
       timer == 0.0f && !a10 && gait == 0 && sprint == 0.0f);
  return val(1, kRun), val(1, mode), val(1, a4), c.ans[0x70 / 8];
}
MSABI bool t_strafestand(void* tm, const uint8_t* d) {
  need(tm == c.tm);
  for (const int at : {0, 1, 4, 5, 6, 7, 8, 9, 0xc, 0xd, 0xe, 0xf, 0x11, 0x12, 0x13, 0x14, 0x15}) need(d[at] == 0);
  return val(1, kStrafeStand), val(1, d[0x10]), c.ans[0x6f0 / 8];
}

// ---- the fill's callees: config entries of 0x20 bytes (+0 config pointer | 1, +8 time), the event object
// (0x20dd3b0) with AllowedTransitions at +0x138 ----
struct FillCfg {
  uint32_t pad = 0, type = 0;  // +4 the event type
  uint32_t mask = 0;           // +8: the pointer the load reads
};
struct FillIter {
  const uint8_t (*entries)[0x20];
  uint64_t count;
};
struct {
  float keyVal[4];
  uint32_t defaultMask;
  const void* eventVt[0x10] = {};
  alignas(16) uint8_t inst[0x410] = {}, alloc[0x100] = {}, entries[8][0x20] = {};
  FillCfg cfg[8];
} f;

MSABI float f_float(const FillIter*, uint32_t key) {
  switch (key) {
    case 0x3bff28c9: return f.keyVal[0];
    case 0x74afcc3f: return f.keyVal[1];
    case 0xcfa2c928: return f.keyVal[2];
    case 0x7eff416: return f.keyVal[3];
  }
  std::abort();
}
MSABI void f_nop(void*) {}
MSABI uint64_t f_vnop(void*) { return 0; }
MSABI void* f_alloc(uint64_t size, uint64_t, uint64_t) { return need(size <= sizeof f.alloc), f.alloc; }
MSABI void f_ctor(uint8_t* obj) {
  put64(obj, f.eventVt);
  put(obj + 0x138, f.defaultMask);
}
MSABI void f_src(uint8_t* buf, const void* cfg, uint64_t, uint64_t) { put64(buf, cfg); }
MSABI void f_load(uint8_t* obj, const uint8_t* buf, uint64_t, uint64_t) {
  const uint32_t* cfg;
  std::memcpy(&cfg, buf, 8);
  put(obj + 0x138, *cfg);
}

// ---- the port's env ----
struct Port final : AnimTransitionEnv {
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  bool LayerEnded() override { return val(0, kEnded), c.ended; }
  bool ModeB() override { return ts::Oracle::get().exe.ref<int32_t>(0xb220430) == 3; }
  Vec3 MoverVelocity() override { return val(0, kVel), c.vel; }
  bool Combat208(bool* hit, float* start, int32_t* kind) override {
    if (!c.hasCombat || !c.combatOk) return false;
    val(0, kCombat);
    *hit = c.combatHit, *start = c.combatStart, *kind = c.combatKind;
    return true;
  }
  bool IsMelee() override { return val(0, kMelee), c.melee; }
  uint8_t JumpType() override { return val(0, kType), c.type; }
  uint32_t JumpFlags() override { return val(0, kFlags), c.flags; }
  bool Alerted() override { return c.alerted; }
  bool ActionHeld(uint32_t a) override {
    if (!c.hasAction) return false;
    return val(0, kAction), val(0, a), c.held[a == 0x83646ce7 ? 0 : 1];
  }
  void TmStamp() override { val(0, kStamp); }

  bool Death() override { return slot(0, 0x6f8, kDeath); }
  bool Swim() override { return slot(0, 0x700, kSwim); }
  bool Fall(const Vec3& v, bool force) override { return val(0, kFall), val(0, v), val(0, uint8_t(force)), c.ans[0xb0 / 8]; }
  bool Parry(bool a) override { return val(0, kParry), val(0, uint8_t(a)), c.ans[0xf8 / 8]; }
  bool Tm1c0() override { return slot(0, 0x1c0, k1c0); }
  bool Tm688() override { return slot(0, 0x688, k688); }
  bool Roll(float w, uint32_t f) override { return val(0, kRoll), val(0, w), val(0, f), c.ans[0xc8 / 8]; }
  bool Melee() override { return slot(0, 0x168, kMeleeTm); }
  bool Tm1f8() override { return slot(0, 0x1f8, k1f8); }
  bool Tm170(float t) override { return val(0, k170), val(0, t), c.ans[0x170 / 8]; }
  bool Tm260() override { return slot(0, 0x260, k260); }
  bool Tm4b0() override { return slot(0, 0x4b0, k4b0); }
  bool Idle(bool a4) override { return val(0, kIdle), val(0, uint8_t(a4)), c.ans[0x68 / 8]; }
  bool GroundJump(uint8_t type, uint32_t flags, float w) override {
    return val(0, kJump), val(0, type), val(0, flags), val(0, w), c.ans[0x2a8 / 8];
  }
  bool WebYank() override { return slot(0, 0x270, kYank); }
  bool WebZip() override { return slot(0, 0x3e0, kZip); }
  bool AimPreFire(uint32_t anim) override { return val(0, kPreFire), val(0, anim), c.ans[0x2a0 / 8]; }
  bool Perch() override { return slot(0, 0x6d0, kPerch); }
  bool AimIdle(uint32_t anim) override { return val(0, kAimIdle), val(0, anim), c.ans[0x298 / 8]; }
  bool Strafe() override { return slot(0, 0x6e8, kStrafe); }
  bool Run(int32_t mode, bool a4) override { return val(0, kRun), val(0, mode), val(0, uint8_t(a4)), c.ans[0x70 / 8]; }
  bool StrafeStand(bool alerted) override { return val(0, kStrafeStand), val(0, uint8_t(alerted)), c.ans[0x6f0 / 8]; }
};

// Times near t so that the window's comparisons go both ways.
float near(Rng& r, float t) {
  if (r.chance(5)) return ext(r);
  if (r.chance(10)) return t;
  return t + r.uni(-0.5f, 0.5f);
}

void randomWindow(Rng& r, TransitionWindow& w, float t) {
  for (float& s : w.start) s = near(r, t);
  w.end = near(r, t);
  w.lockFrom = r.chance(60) ? 1e30f : near(r, t);
  w.lockTo = r.chance(60) ? 1e30f : near(r, t);
  w.combo = near(r, t);
  w.mask = uint32_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_transition_window_oracle"};
  Rng r(1);

  // init and flags
  auto oInit = o.fn<MSABI void (*)(TransitionWindow*, float)>(0x1456b20);
  auto oFlags = o.fn<MSABI uint32_t (*)(const TransitionWindow*, float, uint8_t)>(0x14568e0);
  auto oDefensive = o.fn<MSABI void (*)(TransitionWindow*, float, float)>(0x1456a40);
  auto oOffensive = o.fn<MSABI void (*)(TransitionWindow*, float, float)>(0x1456ab0);
  for (int i = 0; i < n; ++i) {
    TransitionWindow a, b;
    const float t = r.chance(5) ? ext(r) : r.uni(-0.5f, 2.0f);
    randomWindow(r, a, t);
    b = a;
    const float v = r.chance(20) ? ext(r) : r.uni(-1.0f, 1.0f);
    oInit(&a, v);
    TransitionWindowInit(b, v);
    k.eq_bytes({reinterpret_cast<uint8_t*>(&b), sizeof b}, {reinterpret_cast<uint8_t*>(&a), sizeof a},
               "0x1456b20 window", i);
    randomWindow(r, a, t);
    const bool all = r.chance(20);
    const int32_t mode = r.chance(50) ? 3 : int32_t(r.next() % 5);
    o.exe.ref<int32_t>(0xb220430) = mode;
    k.eq_u32(TransitionWindowFlags(a, t, all, mode == 3), oFlags(&a, t, all), "0x14568e0 flags", i);
    for (int setter = 0; setter < 2; ++setter) {
      randomWindow(r, a, t);
      b = a;
      const float gate = r.chance(30) ? -1.0f : r.chance(20) ? a.start[r.next() % 7] : near(r, t);
      if (setter) {
        oOffensive(&a, v, gate);
        TransitionWindowOffensive(b, v, gate, mode == 3);
      } else {
        oDefensive(&a, v, gate);
        TransitionWindowDefensive(b, v, gate, mode == 3);
      }
      k.eq_bytes({reinterpret_cast<uint8_t*>(&b), sizeof b}, {reinterpret_cast<uint8_t*>(&a), sizeof a},
                 setter ? "0x1456ab0 window" : "0x1456a40 window", i);
    }
  }

  // fill: the config reads and the event's reflection load are stubs, 0x108ac00 is real
  const std::pair<uint32_t, const void*> fillPatches[] = {
      {0x3256e90, (const void*)&f_float},   {0x2af35f0, (const void*)&f_nop},   {0x2af3660, (const void*)&f_nop},
      {0x2af4490, (const void*)&f_alloc},   {0x20dd3b0, (const void*)&f_ctor}, {0x309fe10, (const void*)&f_src},
      {0x30a38f0, (const void*)&f_load},    {0x20ecc60, (const void*)&f_nop},   {0x20df420, (const void*)&f_nop},
  };
  for (auto [rva, fn] : fillPatches) o.exe.patch_jump(rva, fn);
  f.eventVt[0x38 / 8] = f.eventVt[0x48 / 8] = f.eventVt[0x50 / 8] = (const void*)&f_vnop;
  auto oFill = o.fn<MSABI bool (*)(void*, TransitionWindow*, const void*, const FillIter*)>(0x1456490);
  for (int i = 0; i < n; ++i) {
    const float t = r.uni(-0.5f, 2.0f);
    TransitionWindow a, b;
    randomWindow(r, a, t);
    b = a;
    TransitionWindowClip clip;
    float* keys[] = {&clip.end, &clip.lock, &clip.unlock, &clip.combo};
    for (int j = 0; j < 4; ++j) {
      *keys[j] = r.chance(40) ? -1.0f : r.chance(10) ? ext(r) : near(r, t);
      f.keyVal[j] = *keys[j];
    }
    clip.length = r.chance(10) ? ext(r) : r.uni(0.0f, 3.0f);
    std::memcpy(f.inst + 0x400, &clip.length, 4);
    f.defaultMask = r.chance(80) ? 0u : uint32_t(r.next());
    const int count = r.chance(15) ? 0 : int(r.next() % 9);
    for (int j = 0; j < count; ++j) {
      FillCfg& cf = f.cfg[j];
      cf.type = r.chance(80) ? 0xad5d536au : uint32_t(r.next());
      cf.mask = r.chance(30) ? uint32_t(r.next()) : uint32_t(r.next() & 0x7f);
      const bool hasCfg = r.chance(90);
      const uint64_t p = (uint64_t)&cf | (hasCfg ? 1 : 0);
      std::memcpy(f.entries[j], &p, 8);
      const float time = r.chance(10) ? ext(r) : r.uni(-0.2f, 2.0f);
      std::memcpy(f.entries[j] + 8, &time, 4);
      if (cf.type == 0xad5d536a) clip.events.push_back({hasCfg ? cf.mask : f.defaultMask, time});
    }
    const FillIter it{f.entries, uint64_t(count)};
    const bool hasClip = r.chance(90);
    const int32_t mode = r.chance(50) ? 3 : int32_t(r.next() % 5);
    o.exe.ref<int32_t>(0xb220430) = mode;
    const bool want = oFill(nullptr, &a, hasClip ? f.inst : nullptr, &it);
    const bool got = TransitionWindowFill(b, hasClip ? &clip : nullptr, mode == 3);
    k.eq_u32(got, want, "0x1456490 result", i);
    k.eq_bytes({reinterpret_cast<uint8_t*>(&b), sizeof b}, {reinterpret_cast<uint8_t*>(&a), sizeof a},
               "0x1456490 window", i);
  }

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673d20, (const void*)&s_tip},         {0x3673dc0, (const void*)&s_ended},
      {0x124bba0, (const void*)&s_melee},       {0x113df70, (const void*)&s_stamp},
      {0x29e1050, (const void*)&s_lookup},      {0x29de910, (const void*)&s_query},
      {0xfc9d20, (const void*)&s_combatOn},     {0xfc5590, (const void*)&s_combatInit},
      {0xfc7740, (const void*)&s_combatQuery},  {0xfbe2c0, (const void*)&s_combatObj},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const std::pair<uint32_t, const void*> tmSlots[] = {
      {0x6f8, (const void*)&t_death},  {0x700, (const void*)&t_swim},     {0xb0, (const void*)&t_fall},
      {0xf8, (const void*)&t_parry},   {0x1c0, (const void*)&t_1c0},      {0x688, (const void*)&t_688},
      {0xc8, (const void*)&t_roll},    {0x168, (const void*)&t_melee},    {0x1f8, (const void*)&t_1f8},
      {0x170, (const void*)&t_170},    {0x260, (const void*)&t_260},      {0x4b0, (const void*)&t_4b0},
      {0x68, (const void*)&t_idle},    {0x2a8, (const void*)&t_jump},     {0x270, (const void*)&t_yank},
      {0x3e0, (const void*)&t_zip},    {0x2a0, (const void*)&t_prefire},  {0x6d0, (const void*)&t_perch},
      {0x298, (const void*)&t_aimidle}, {0x6e8, (const void*)&t_strafe},  {0x70, (const void*)&t_run},
      {0x6f0, (const void*)&t_strafestand},
  };
  for (auto [off, fn] : tmSlots) c.tmVt[off / 8] = fn;
  c.drvVt[0x48 / 8] = (const void*)&s_cls;
  c.drvVt[0x80 / 8] = (const void*)&s_type;
  c.drvVt[0x88 / 8] = (const void*)&s_flags;
  c.drvVt[0x90 / 8] = (const void*)&s_vf90;
  c.moverVt[0x80 / 8] = (const void*)&s_vel;
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  put64(c.mover, c.moverVt);
  put64(c.cache + 0xf8, c.mover);
  put64(c.tm48 + 0x50, c.action);

  using Fn = MSABI bool (*)(void*, const TransitionWindow*, uint32_t, const AnimTransitionRequest*);
  auto orig = o.fn<Fn>(0x11a0420);
  Port port;
  int results = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.tm) b = uint8_t(r.next());
    put64(c.tm, c.tmVt);
    c.hasAction = r.chance(70);
    put64(c.tm + 0x48, c.tm48);
    put64(c.tm48 + 0x50, c.hasAction ? c.action : nullptr);
    const uint32_t tm7c4 = uint32_t(r.next());
    put(c.tm + 0x7c4, tm7c4);
    for (bool& a : c.ans) a = r.chance(i % 2 ? 15 : 2);
    c.tip = r.chance(5) ? ext(r) : r.uni(-0.5f, 2.0f);
    c.ended = r.chance(30), c.melee = r.chance(20), c.held[0] = r.chance(50), c.held[1] = r.chance(50);
    c.hasCombat = r.chance(30), c.combatOk = r.chance(60), c.combatHit = r.chance(60);
    c.combatStart = r.chance(30) ? -1.0f : near(r, c.tip);
    c.combatKind = int32_t(r.next() % 7);
    put64(c.cache + 0x208, c.hasCombat ? c.combat : nullptr);
    c.alerted = r.chance(30);
    put64(c.cache + 0x128, r.chance(80) ? c.lock128 : nullptr);
    put<int32_t>(c.lock128 + 0x68, c.alerted ? int32_t(r.next() | 1) : 0);
    if (!*reinterpret_cast<uint64_t*>(c.cache + 0x128)) c.alerted = false;
    c.vel = {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)};
    c.type = uint8_t(r.next()), c.flags = uint32_t(r.next());
    const int32_t mode = r.chance(50) ? 3 : int32_t(r.next() % 5);
    o.exe.ref<int32_t>(0xb220430) = mode;
    const float defaultWindow = r.chance(80) ? 0.2f : r.uni(0.0f, 1.0f);
    o.exe.ref<float>(0x99e7aac) = defaultWindow;

    AnimTransitionRequest q;
    q.anim = uint32_t(r.next());
    q.window = r.chance(50) ? -1.0f : r.chance(10) ? ext(r) : r.uni(-0.5f, 1.0f);
    q.time = r.chance(50) ? -1.0f : r.chance(10) ? ext(r) : r.uni(-0.5f, 2.0f);
    q.jumpFlags = uint32_t(r.next());
    q.vel = {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)};
    q.flags = uint8_t(r.next());
    const AnimTransitionRequest* qp = r.chance(80) ? &q : nullptr;
    const float t = qp && q.time >= 0.0f ? q.time : c.tip;
    TransitionWindow w;
    randomWindow(r, w, t);
    const uint32_t allow = r.chance(40) ? 0xffffffffu : uint32_t(r.next());

    for (auto& l : c.log) l.clear();
    const bool want = orig(c.drv, &w, allow, qp);
    const bool got = AnimTransition(w, allow, qp, defaultWindow, tm7c4, port);
    k.eq_u32(got, want, "0x11a0420 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x11a0420 calls", i);
    results += want;
  }
  std::fprintf(stderr, "%d cases, %d true\n", n, results);
  return k.report();
}

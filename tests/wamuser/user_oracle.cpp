// Oracle test of port/wamuser/user.cpp: runs the originals from Spider-Man2.exe on random states and compares the
// whole HeroWAMUser (0x190), the WAMComboTagTracker, return values bit for bit. Originals: flag set/clear/test
// 0xfb8c80 / 0xfbb010 / 0xfb94e0, spider assault 0xfba2e0 / 0xfba300, parkour 0xfbadc0 / 0xfbad50, config 0xfbaf00
// (tags 0xfc2f60 / 0xfc36d0 real), HeroMacroState vf10 0xf1b350 / clear 0xf1b620 (the macro bit ops real), the update
// passes 0xfbc640 (0x3113950 and Normalize real) / 0xfbc870, combo count 0xfb9c00 / 0xfba480 / 0xfb9cf0 / 0xfb8c40,
// tags 0xfc2f60 / 0xfc36d0 / 0xfc33d0, focus 0x10f2b60, ParryPowerSetType 0x10872c0. Stubbed: the component lookups
// 0x29bea20 / 0x29bd860, Driver_ActorPosition 0x29ba760, the WAM volume lookup 0xfda370, mover GetVelocity (vtable),
// HeroHealth vf0 / 0xee6050, 0x106d3f0, 0x1069210, 0x1630de0, 0x14b4380, 0x10688b0 and the macro handlers' other calls
// (0x3520700, 0x351fcd0, 0x28ce990, 0x28d2480, 0x28b6720, 0x28db0d0, 0x28ceaf0).
// Usage: wamuser_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wam_user.h"
#include "oracle.h"
#include "trap_host.h"

using namespace msm2;
using namespace msm2::wamuser;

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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  // Floats around the thresholds the code compares with, plus specials.
  float f(float scale, std::initializer_list<float> edges = {}) {
    const uint64_t k = next() % 40;
    if (k < 2) return 0.0f;
    if (k == 2) return -0.0f;
    if (k == 3) return __builtin_bit_cast(float, 0x7fc00000u);
    if (k == 4) return __builtin_bit_cast(float, 0xffc00000u | uint32_t(next() & 0x3fffff));
    if (k == 5) return chance(50) ? INFINITY : -INFINITY;
    if (k == 6) return __builtin_bit_cast(float, uint32_t(next() & 0x807fffff));  // denormal
    if (k < 16 && edges.size()) {
      float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
  uint32_t flags() {
    uint32_t f = uint32_t(next()) & 0x3fffff;
    if (chance(30)) f &= 0x1e0f;
    if (chance(10)) f = 0;
    if (chance(10)) f = 1;
    return f;
  }
};

// ---- fake game objects ---------------------------------------------------------------------------------------
alignas(16) uint8_t g_user[0x190], g_userP[0x190];
alignas(16) uint8_t g_cache[0x300];
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_xf[0x80];
alignas(16) uint8_t g_mover[0x700];
alignas(16) uint8_t g_trk[0x780];
alignas(16) uint8_t g_hh[0x60];
alignas(16) uint8_t g_c148[0x50];
alignas(16) uint8_t g_assault[0x120];
alignas(16) uint8_t g_tags[0x460], g_tagsP[0x460];
alignas(16) uint8_t g_cm[0x60], g_cmObj[0x5a0], g_cfg[0x80];
alignas(16) uint8_t g_macro[0x80];
alignas(16) uint8_t g_c50[0x100];
alignas(16) uint8_t g_volEntry[0x20];
alignas(16) uint8_t g_storage[0x80];
alignas(16) uint8_t g_char[0x200];
alignas(16) uint8_t g_suit[0x2500];
alignas(16) uint8_t g_parryOwner[0x60];
uint8_t g_perk[0x10];
void* g_movervt[32];
void* g_hhvt[2];

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

Vec3 g_vel, g_pos;
bool g_hasHealth, g_vf0, g_hasVol, g_hasPerk, g_hasStorage, g_suitPresent, g_check88b0;
float g_health;
int g_charType, g_gameMode;
uint64_t g_hhClass, g_perkClass;

MSABI void* s_find(void*, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls);
  if (c == g_hhClass) return g_hasHealth ? g_hh : nullptr;
  if (c == g_perkClass) return g_hasPerk ? g_perk : nullptr;
  return nullptr;
}
MSABI float s_health(void*) { return g_health; }
MSABI uint8_t s_hhvf0(void*) { return g_vf0; }
MSABI Vec3* s_getVel(void*, Vec3* out, uint8_t) {
  *out = g_vel;
  return out;
}
MSABI const Vec3* s_actorPos(void*) { return &g_pos; }
MSABI void* s_volume(void*, const Vec3*) { return g_hasVol ? g_volEntry : nullptr; }
MSABI void* s_storage(void*) { return g_hasStorage ? g_storage : nullptr; }
MSABI int s_charType(void*) { return g_charType; }
MSABI int s_gameMode(void*) { return g_gameMode; }
MSABI void* s_suit(void*) { return g_suitPresent ? g_suit : nullptr; }
MSABI uint8_t s_check88b0(void*) { return g_check88b0; }
MSABI void s_ignore() {}
MSABI uint32_t* s_handleGet(void*, uint32_t* out, uint32_t) {
  *out = 0;
  return out;
}
MSABI void* s_null() { return nullptr; }

struct Host : wamtest::TrapHost {
  float MoverHeight() override { return get<float>(g_mover, 0x6e0); }
  float MoverContactTime() override { return get<float>(g_mover, 0x6dc); }
  Vec3 MoverVelocity() override { return g_vel; }
  float MoverDt() override { return get<float>(g_mover, 0x450); }
  Vec3 MoverMove() override { return get<Vec3>(g_mover, 0x2bc); }
  Vec3 MoverUp() override { return get<Vec3>(g_mover, 0x2ec); }
  bool TrackerSprint() override { return g_trk[0x770] & 2; }
  bool HasHealth() override { return g_hasHealth; }
  bool HealthVf0() override { return g_vf0; }
  float HealthEe6050() override { return g_health; }
  bool HasTransform() override { return get<void*>(g_actor, 0) != nullptr; }
  Vec3 TransformForward() override { return get<Vec3>(g_xf, 0x20); }
  float TransformScale() override { return get<float>(g_xf, 0x78); }
  uint32_t WamVolume() override { return g_hasVol ? get<uint32_t>(g_volEntry, 0x1c) : 0; }
  int CombatState() override { return get<void*>(g_cache, 0x148) ? g_c148[0x48] : -1; }
  uint32_t ComboMode() override { return ts::Oracle::get().exe.ref<uint32_t>(0x99c9b50); }
  int FinisherStorageBase() override { return g_hasStorage ? get<int>(g_storage, 0x3c) : 1; }
  bool HasExtraFinisherStoragePerk() override { return g_hasPerk; }
  SpiderAssault& Assault() override { return *reinterpret_cast<SpiderAssault*>(g_assault); }
  bool HasItem(uint64_t) override { return false; }
  int CharacterType() override { return g_charType; }
  uint8_t CharacterFlags15d() override { return g_char[0x15d]; }
  int GameMode() override { return g_gameMode; }
  bool SuitPowerBit() override { return get<void*>(g_cache, 0xc8) && g_suitPresent && (g_suit[0x24dd] & 8); }
  bool CharacterCheck10688b0() override { return g_check88b0; }
};

void RandomUser(Rng& r) {
  for (auto& b : g_user) b = uint8_t(r.next());
  put<void*>(g_user, 0x10, g_actor);
  put<void*>(g_user, 0x58, g_cache);
  put<uint32_t>(g_user, 0xec, r.flags());
  put<float>(g_user, 0x100, r.f(2.0f, {0.0f, 0.016f}));
  put<float>(g_user, 0x118, r.f(2.0f, {0.0f, 0.016f}));
  put<float>(g_user, 0x120, r.f(2.0f, {0.0f, 0.016f}));
  put<uint32_t>(g_user, 0x130, r.chance(50) ? 0 : uint32_t(r.next() % 4));
  put<uint32_t>(g_user, 0x138, r.chance(50) ? 0 : uint32_t(r.next() % 4));
  put<uint32_t>(g_user, 0x12c, r.chance(20) ? 0x15 : uint32_t(r.next() % 130) - 2);
  put<Vec3>(g_user, 0xe0, r.chance(80) ? Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}
                                       : Vec3{r.f(2), r.f(2), r.f(2)});
}

void RandomTracker(Rng& r, uint8_t* t) {
  for (size_t i = 0; i < 0x460; i++) t[i] = uint8_t(r.next());
  if (r.chance(50)) put<uint64_t>(t, 0x58, 0);
  if (r.chance(30)) put<uint64_t>(t, 0x58, r.next() & r.next() & r.next());
}

// The mover and the world the location pass reads.
void RandomMover(Rng& r) {
  put<float>(g_mover, 0x6e0, r.f(30.0f, {0.0f, 0.0001f, 0.5f, 1.5f}));
  put<float>(g_mover, 0x6dc, r.f(3.0f, {0.0f}));
  g_vel = {r.f(20), r.f(20.0f, {-0.0001f, 0.5f, 0.0f}), r.f(20)};
  put<float>(g_mover, 0x450, r.f(0.05f, {0.0f, 0.016f}));
  put<Vec3>(g_mover, 0x2bc, Vec3{r.f(1.0f), r.f(1.0f), r.f(1.0f)});
  put<Vec3>(g_mover, 0x2ec, r.chance(70) ? Vec3{0, 1, 0} : Vec3{r.f(1.0f), r.f(1.0f), r.f(1.0f)});
  if (r.chance(20)) {  // speeds around 8 m/s on the floor
    const float dt = 0.016f;
    put<float>(g_mover, 0x450, dt);
    const float s = r.uni(7.9f, 8.1f) * dt, a = r.uni(0, 6.28f);
    put<Vec3>(g_mover, 0x2bc, Vec3{s * std::cos(a), r.uni(-0.01f, 0.01f), s * std::sin(a)});
  }
  g_trk[0x770] = uint8_t(r.next());
  g_hasHealth = r.chance(70);
  g_vf0 = r.chance(20);
  g_health = r.f(5.0f, {0.0f});
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wamuser_oracle"};
  Rng r(1);
  const auto& e = o.exe;
  g_hhClass = reinterpret_cast<uint64_t>(e.at(0xb1e53f0));
  g_perkClass = reinterpret_cast<uint64_t>(e.at(0xb6b11e0));
  e.patch_jump(0x29bea20, (const void*)&s_find);
  e.patch_jump(0x29bd860, (const void*)&s_find);
  e.patch_jump(0xee6050, (const void*)&s_health);
  e.patch_jump(0x29ba760, (const void*)&s_actorPos);
  e.patch_jump(0xfda370, (const void*)&s_volume);
  e.patch_jump(0x106d3f0, (const void*)&s_storage);
  e.patch_jump(0x1069210, (const void*)&s_charType);
  e.patch_jump(0x1630de0, (const void*)&s_gameMode);
  e.patch_jump(0x14b4380, (const void*)&s_suit);
  e.patch_jump(0x10688b0, (const void*)&s_check88b0);
  for (uint64_t rva : {0x3520700ull, 0x351fcd0ull, 0x28ce990ull, 0x28db0d0ull, 0x28ceaf0ull})
    e.patch_jump(rva, (const void*)&s_ignore);
  e.patch_jump(0x28d2480, (const void*)&s_handleGet);
  e.patch_jump(0x28b6720, (const void*)&s_null);
  g_movervt[16] = (void*)&s_getVel;
  put<void*>(g_mover, 0, g_movervt);
  g_hhvt[0] = (void*)&s_hhvf0;
  put<void*>(g_hh, 0x48, g_hhvt);
  put<uint16_t>(g_actor, 0x88, 0);

  using U = MSABI void (*)(void*);
  using UB = MSABI void (*)(void*, uint32_t);
  using UF = MSABI void (*)(void*, float);
  const auto oSet = o.fn<UB>(0xfb8c80), oClr = o.fn<UB>(0xfbb010);
  const auto oHas = o.fn<MSABI uint8_t (*)(void*, uint32_t)>(0xfb94e0);
  const auto oSaOn = o.fn<U>(0xfba2e0), oSaOff = o.fn<U>(0xfba300), oPkOn = o.fn<U>(0xfbadc0);
  const auto oPkOff = o.fn<U>(0xfbad50), oCfg = o.fn<U>(0xfbaf00);
  const auto oMSet = o.fn<MSABI uint32_t (*)(void*, uint32_t)>(0xf1b350);
  const auto oMClr = o.fn<MSABI uint32_t (*)(void*, uint32_t)>(0xf1b620);
  const auto oPre = o.fn<UF>(0xfbc640), oLoc = o.fn<UF>(0xfbc870);
  const auto oCount = o.fn<MSABI uint32_t (*)(void*)>(0xfb9c00);
  const auto oInCombo = o.fn<MSABI uint8_t (*)(void*)>(0xfba480);
  const auto oCap = o.fn<MSABI int (*)(void*)>(0xfb9cf0);
  const auto oAdd = o.fn<U>(0xfb8c40);
  const auto oAddTag = o.fn<UB>(0xfc2f60), oRemTag = o.fn<UB>(0xfc36d0);
  const auto oTags = o.fn<MSABI void (*)(void*, uint64_t*)>(0xfc33d0);
  const auto oFocus = o.fn<MSABI float (*)(void*)>(0x10f2b60);
  const auto oParry = o.fn<MSABI uint32_t (*)(void*)>(0x10872c0);
  uint32_t& mode = e.ref<uint32_t>(0x99c9b50);
  Host host;
  HeroWAMUser& pu = *reinterpret_cast<HeroWAMUser*>(g_userP);
  ComboTagTracker& pt = *reinterpret_cast<ComboTagTracker*>(g_tagsP);
  auto sync = [] { std::memcpy(g_userP, g_user, sizeof g_user); };
  auto cmpUser = [&](const char* what, int i) { k.eq_bytes(g_userP, g_user, what, uint64_t(i)); };
  int air = 0, ground = 0, near = 0, sprint = 0;

  for (int i = 0; i < n; ++i) {
    RandomUser(r);
    std::memset(g_cache, 0, sizeof g_cache);
    put<void*>(g_actor, 0, r.chance(90) ? (void*)g_xf : nullptr);

    // Flag set / clear / test and the message handlers.
    {
      const uint32_t bits = r.flags();
      sync();
      oSet(g_user, bits);
      SetFlags(pu, bits);
      cmpUser("0xfb8c80", i);
      sync();
      oClr(g_user, bits);
      ClearFlags(pu, bits);
      cmpUser("0xfbb010", i);
      k.eq_u32(HasFlags(pu, bits), oHas(g_user, bits), "0xfb94e0", i);
      oSaOn(g_user);
      SpiderAssaultOn(pu);
      cmpUser("0xfba2e0", i);
      if (r.chance(50)) {
        oSaOff(g_user);
        SpiderAssaultOff(pu);
        cmpUser("0xfba300", i);
      }
      if (r.chance(30)) {
        oPkOn(g_user);
        ParkourOn(pu);
        cmpUser("0xfbadc0", i);
      }
    }
    // Parkour off with the config through [cache+0x80] (0x107e1c0: [[cm+0x48]+0x598]).
    {
      put<void*>(g_cache, 0x80, g_cm);
      put<void*>(g_cm, 0x48, g_cmObj);
      put<void*>(g_cmObj, 0x598, g_cfg);
      put<float>(g_cfg, 0x68, r.f(3.0f, {0.0f}));
      sync();
      oPkOff(g_user);
      ParkourOff(pu, *reinterpret_cast<WAMUserConfig*>(g_cfg));
      cmpUser("0xfbad50", i);
    }
    // Config apply: tracker [cache+0x200], config through [cache+0x80] (either may be missing).
    {
      RandomTracker(r, g_tags);
      std::memcpy(g_tagsP, g_tags, sizeof g_tags);
      const bool hasTags = r.chance(80), hasCfg = r.chance(80);
      put<void*>(g_cache, 0x200, hasTags ? (void*)g_tags : nullptr);
      put<void*>(g_cache, 0x80, hasCfg ? (void*)g_cm : nullptr);
      put<uint32_t>(g_cfg, 0x74, r.chance(20) ? 0x15 : uint32_t(r.next() % 130) - 2);
      put<uint64_t>(g_cfg, 0x3c, r.next());
      sync();
      oCfg(g_user);
      ApplyConfig(pu, hasTags ? &pt : nullptr, hasCfg ? reinterpret_cast<WAMUserConfig*>(g_cfg) : nullptr);
      cmpUser("0xfbaf00", i);
      k.eq_bytes(g_tagsP, g_tags, "0xfbaf00 tags", uint64_t(i));
      std::memset(g_cache, 0, sizeof g_cache);
    }
    // HeroMacroState set / clear: the macro bits are the original's (0x347fff0 / 0x3480010), the user part ported.
    {
      put<void*>(g_cache, 0x1f0, g_user);
      put<void*>(g_cache, 0x50, g_c50);
      put<void*>(g_macro, 0x10, g_actor);
      put<void*>(g_macro, 0x58, g_cache);
      const uint32_t prior = uint32_t(r.next()) & uint32_t(r.next()), bits = uint32_t(r.next()) & 0x1b0000u;
      put<uint32_t>(g_macro, 0x4c, prior);
      sync();
      const uint32_t setBits = oMSet(g_macro, bits);
      k.eq_u32(MacroNewBits(prior, bits), setBits, "0x347fff0", i);
      MacroSet(pu, setBits);
      cmpUser("0xf1b350", i);
      const uint32_t prior2 = get<uint32_t>(g_macro, 0x4c), bits2 = uint32_t(r.next()) & 0x1b0000u;
      const uint32_t cleared = oMClr(g_macro, bits2);
      k.eq_u32(MacroClearedBits(prior2, bits2), cleared, "0x3480010", i);
      MacroCleared(pu, cleared);
      cmpUser("0xf1b620", i);
      std::memset(g_cache, 0, sizeof g_cache);
    }
    // Pre pass.
    {
      for (auto& b : g_xf) b = uint8_t(r.next());
      put<Vec3>(g_xf, 0x20, r.chance(85) ? Vec3{r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}
                                         : Vec3{r.f(3), r.f(3), r.f(3)});
      put<float>(g_xf, 0x78, r.chance(85) ? 1.0f : r.f(2.0f, {0.0f}));
      g_hasVol = r.chance(30);
      put<uint32_t>(g_volEntry, 0x1c, uint32_t(r.next()));
      const bool c148 = r.chance(80);
      put<void*>(g_cache, 0x148, c148 ? (void*)g_c148 : nullptr);
      g_c148[0x48] = uint8_t(r.next() % 4);
      g_user[0x16c] = uint8_t(r.next());
      const float dt = r.chance(80) ? r.uni(0.0f, 0.05f) : r.f(1.0f, {0.0f, 0.016f});
      sync();
      oPre(g_user, dt);
      PreUpdate(pu, host, dt);
      cmpUser("0xfbc640", i);
      std::memset(g_cache, 0, sizeof g_cache);
    }
    // Location pass.
    {
      RandomMover(r);
      put<void*>(g_cache, 0xf8, g_mover);
      put<void*>(g_cache, 0x250, g_trk);
      const float dt = r.chance(80) ? r.uni(0.0f, 0.05f) : r.f(1.0f, {0.0f, 0.016f});
      sync();
      oLoc(g_user, dt);
      LocationUpdate(pu, host, dt);
      cmpUser("0xfbc870", i);
      const uint32_t f = get<uint32_t>(g_user, 0xec);
      air += (f & kInAir) != 0, ground += (f & kOnGround) != 0, near += (f & kNearGround) != 0;
      sprint += (f & kSprinting) != 0;
      std::memset(g_cache, 0, sizeof g_cache);
    }
    // Combo count / cap / add over the modes.
    {
      mode = uint32_t(r.next() % 4);
      for (auto& b : g_assault) b = uint8_t(r.next());
      put<uint32_t>(g_assault, 0x108, uint32_t(r.next() % 5));
      put<uint32_t>(g_assault, 0x10c, uint32_t(r.next() % 5));
      put<uint32_t>(g_assault, 0x114, uint32_t(r.next() % 6));
      put<uint32_t>(g_assault, 0x118, r.chance(50) ? 0 : uint32_t(r.next() % 4));
      put<void*>(g_cache, 0x188, g_assault);
      put<void*>(g_cache, 0x160, g_cm);
      g_hasStorage = r.chance(70);
      put<int>(g_storage, 0x3c, r.chance(80) ? int(r.next() % 4) : int(uint32_t(r.next())));
      g_hasPerk = r.chance(50);
      if (r.chance(30)) put<uint32_t>(g_user, 0x130, uint32_t(r.next()));
      sync();
      k.eq_u32(ComboCount(pu, host), oCount(g_user), "0xfb9c00", i);
      k.eq_u32(InCombo(pu, host), oInCombo(g_user), "0xfba480", i);
      k.eq_u32(uint32_t(ComboCap(host)), uint32_t(oCap(g_user)), "0xfb9cf0", i);
      oAdd(g_user);
      AddCombo(pu, host);
      cmpUser("0xfb8c40", i);
      k.eq_f32(FocusAvailable(host.Assault()), oFocus(g_assault), "0x10f2b60", i);
      mode = 1;
      std::memset(g_cache, 0, sizeof g_cache);
    }
    // Combo tags.
    {
      RandomTracker(r, g_tags);
      std::memcpy(g_tagsP, g_tags, sizeof g_tags);
      for (int j = 0; j < 4; j++) {
        const uint32_t tag = r.chance(10) ? uint32_t(int32_t(r.next() % 13) - 12) : uint32_t(r.next() % 128);
        if (r.chance(60)) {
          oAddTag(g_tags, tag);
          AddTag(pt, tag);
        } else {
          oRemTag(g_tags, tag);
          RemoveTag(pt, tag);
        }
        k.eq_bytes(g_tagsP, g_tags, "0xfc2f60/0xfc36d0", uint64_t(i));
      }
      uint64_t want = 0;
      oTags(g_tags, &want);
      const uint64_t got = Tags(pt);
      k.eq_u32(uint32_t(got), uint32_t(want), "0xfc33d0 lo", i);
      k.eq_u32(uint32_t(got >> 32), uint32_t(want >> 32), "0xfc33d0 hi", i);
    }
    // ParryPowerSetType: [owner+0x48] = cache, [cache+0x78] character manager, [cache+0xc8].
    {
      put<void*>(g_parryOwner, 0x48, g_cache);
      put<void*>(g_cache, 0x78, g_char);
      put<void*>(g_cache, 0xc8, r.chance(80) ? (void*)g_cm : nullptr);
      g_charType = int(r.next() % 5);
      g_gameMode = int(r.next() % 5);
      g_char[0x15d] = uint8_t(r.next());
      g_suitPresent = r.chance(70);
      g_suit[0x24dd] = uint8_t(r.next());
      g_check88b0 = r.chance(50);
      k.eq_u32(uint32_t(ParryPowerSetType(host)), oParry(g_parryOwner), "0x10872c0", i);
      std::memset(g_cache, 0, sizeof g_cache);
    }
  }
  std::fprintf(stderr, "%d cases: location pass air %d ground %d near %d sprint %d\n", n, air, ground, near, sprint);
  return k.report();
}

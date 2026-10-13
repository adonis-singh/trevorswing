// Oracle test of the hero's weapon poll (port/state/weapon_poll.cpp, msm2/weapon_poll.h) against Spider-Man2.exe, four parts on random objects:
//   slot     0x3738420(w, index, state) with the timed state 0x3676910 (the clocks 0x34588b0 / 0x28a8970 + 0x28a5340 are stubs, the globals are the case's)
//   fire all WeaponGame vf21 0x1858060 (the weapon's virtuals, the user and manager lookups, the hand pick 0x115bae0, the mode lookups and the event are logging stubs)
//   poll     0x146dd50 with 0x146daf0, 0x115dd90, 0x115dc50, 0x115d990, 0x115bac0, 0x115d980, 0x115dfb0, 0x115dd50 and 0x115db00 real (the slot weapons 0x3746d10, the
//            hero's two tests, 0x115e0a0, the mover's actor, the weapons' vf21 / vf130, the manager's vf33, 0x3747290 and 0x3737c80 are logging stubs)
//   request  0x146e350 with 0x115df30, 0x115dfb0 and 0x115e100 real (the weapon's virtuals, the shot lookup, 0x113a320, the request's base 0x146f0a0 and the
//            manager's vf33 / vf58 are logging stubs)
// Compared: results, every object's bytes and the call logs with every argument.
// Usage: state_weapon_poll_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/weapon_poll.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::weapon;

namespace {

struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
};
enum Call : uint32_t {
  kClock2 = 1, kHandle, kObjTime, kUser, kFind, kPos, kVf131, kHand, kKind, kEntry, kTry, kTotal, kMode, kCharged, kEvent, kSlotWeapon, kGadgetsBlocked, kSlot0Blocked,
  kGadgetTaken, kMoverActor, kTryAll, kAim, kCanFire, kWeaponOf, kModeOf, kVf24, kCancel, kVf78, kShot, kAnnounce, kInit, kRequest,
};
constexpr size_t kWeapon = 0x700;
constexpr int kTriggers = 6, kSlots = 10;

std::vector<uint32_t> g_log[2];
uint8_t* g_base = nullptr;
int g_part = 0;
void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
void Fill(Rng& r, uint8_t* b, size_t n) {
  for (size_t k = 0; k + 8 <= n; k += 8) Set<uint64_t>(b, k, r.next());
}
uint32_t Rva(const void* p) { return uint32_t(uint64_t(p) - uint64_t(g_base)); }

// ---- the objects
alignas(16) uint8_t g_w[2][kSlots][kWeapon];  // the weapons of each side (fire all / slot: [side][0])
alignas(16) uint8_t g_user[0x100], g_userMgr[0x40], g_pos[0x10], g_cfg[0x200], g_entry[kTriggers][0x30], g_def[kTriggers][0x100], g_class[2][0x10], g_modeObj[0x100], g_event[0x200],
    g_obj[0x100], g_drv[0x140], g_cache[0x100], g_c70[0x80], g_mover[0x460], g_moverActor[0x10], g_mgr[2][0x940], g_actor[0x100], g_firing[0x200], g_d8[0x100], g_hero[0xb80],
    g_shotEntry[0x10], g_shotObj[0x10];
uint64_t g_wvt[0x90], g_mvt[0x40], g_modeVt[4], g_shotVt[4];

struct World {
  // slot
  float clock2;
  bool obj;
  double objTime;
  // fire all
  bool user, userMgr, cfg, tryOk[kTriggers], classOk[kTriggers];
  uint32_t hand, kind[kTriggers], answer[kTriggers][2], total, modeClass;
  int32_t charged;
  // poll / request
  bool slotHas[kSlots], gadgetsBlocked, slot0Blocked, moverActor, canFire, weaponOk, modeOk, firing, requestOk;
  uint32_t pollAnswer[kSlots][2], shotClass;
} g;

int WeaponIndex(int side, const uint8_t* w) {
  for (int i = 0; i < kSlots; ++i)
    if (w == g_w[side][i]) return i;
  std::abort();
}

// ---- slot
MSABI float s_clock2() { return Put(0, {kClock2}), g.clock2; }
MSABI const uint8_t* s_handle(const uint32_t* h) { return Put(0, {kHandle, *h}), g.obj ? g_obj : nullptr; }
MSABI double s_objTime(const uint8_t* o) { return o == g_obj ? (Put(0, {kObjTime}), g.objTime) : (std::abort(), 0.0); }
struct SlotEnv final : TimedStateEnv {
  float Clock2() override { return Put(1, {kClock2}), g.clock2; }
  double InputTime() override { return *reinterpret_cast<double*>(g_base + 0xc10e6f8); }
  bool ObjectTime(uint32_t handle, double* t) override {
    Put(1, {kHandle, handle});
    if (!g.obj) return false;
    Put(1, {kObjTime});
    *t = g.objTime;
    return true;
  }
  double GameTime() override { return *reinterpret_cast<double*>(g_base + 0xc10e6e0); }
};

// ---- shared lookups
MSABI const uint8_t* s_user(const uint8_t* w) { return w == g_w[0][0] ? (Put(0, {kUser}), g.user ? g_user : nullptr) : (std::abort(), nullptr); }
const uint8_t* Find(const uint8_t* owner, const void* cls) {
  const uint32_t rva = Rva(cls);
  if (owner == g_user && rva == 0xb2240a0) return Put(0, {kFind, rva}), g.userMgr ? g_userMgr : nullptr;
  if (owner == g_actor && rva == 0xb2639b0) return Put(0, {kFind, rva}), g.firing ? g_firing : nullptr;
  std::abort();
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Get<uint16_t>(p - 0x80, 0x88) ? Find(p - 0x80, cls) : (std::abort(), nullptr); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return !Get<uint16_t>(p - 0x58, 0x88) ? Find(p - 0x58, cls) : (std::abort(), nullptr); }
MSABI uint32_t s_total(const uint8_t* w) { return w == g_w[0][0] ? (Put(0, {kTotal}), g.total) : (std::abort(), 0u); }
MSABI const uint8_t* s_mode(const uint8_t* w, uint32_t index) {
  if (g_part == 1) return w == g_w[0][0] ? (Put(0, {kMode, index}), g_modeObj) : (std::abort(), nullptr);
  return Put(0, {kModeOf, uint32_t(WeaponIndex(0, w)), index}), g.modeOk ? g_modeObj : nullptr;
}
MSABI uint32_t s_modeClass(const uint8_t*) { return g.modeClass; }

// ---- fire all
MSABI const uint8_t* s_pos(const uint8_t* user) { return user == g_user ? (Put(0, {kPos}), g_pos) : (std::abort(), nullptr); }
MSABI const uint8_t* s_vf131(const uint8_t* w, uint8_t* buffer, uint64_t zero, const uint8_t* pos) {
  if (w != g_w[0][0] || zero != 0 || std::memcmp(pos, g_pos, 12)) std::abort();
  return Put(0, {kVf131}), buffer;
}
MSABI uint32_t s_hand(const uint8_t* mgr, const uint8_t*) { return mgr == g_userMgr ? (Put(0, {kHand}), g.hand) : (std::abort(), 0u); }
MSABI uint32_t s_kind(const uint8_t* w, uint32_t index) { return w == g_w[0][0] ? (Put(0, {kKind, index}), g.kind[index]) : (std::abort(), 0u); }
MSABI const uint8_t* s_entry(const uint8_t* cfg, uint32_t index) { return cfg == g_cfg ? (Put(0, {kEntry, index}), g_entry[index]) : (std::abort(), nullptr); }
MSABI uint8_t s_try(const uint8_t* w, uint64_t input, float f, uint32_t index, uint32_t* out) {
  if (w != g_w[0][0] || out[0] != 0 || out[1] != 0) std::abort();
  Put(0, {kTry, uint32_t(input), uint32_t(input >> 32), Bits(f), index});
  if (!g.tryOk[index]) return out[0] = index, 0;
  out[0] = g.answer[index][0], out[1] = g.answer[index][1];
  return 1;
}
MSABI int32_t s_charged(const uint8_t* w, uint8_t two, uint32_t index, uint64_t zero) {
  if (w != g_w[0][0] || uint32_t(zero) != 0) std::abort();
  return Put(0, {kCharged, two, index}), g.charged;
}
MSABI const uint32_t* s_ownHandle(const uint8_t* w, uint32_t* out) { return w == g_w[0][0] ? (*out = 0x1234567, out) : (std::abort(), nullptr); }
MSABI uint8_t* s_message(const void* type, uint32_t id, uint32_t handle, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9) {
  if (Rva(type) != 0xbb51c20 || id != 0xbfa51f62 || handle != 0x1234567 || uint32_t(a4) != 0 || uint32_t(a5) != 0 || uint8_t(a6) != 0 || a7 != 0 || uint32_t(a8) != 0 || uint8_t(a9) != 1)
    std::abort();
  std::memset(g_event, 0, sizeof g_event);
  return g_event;
}
MSABI const uint8_t* s_modeAt(const uint8_t* w, uint32_t index) { return w == g_w[0][0] ? g_def[index % kTriggers] : (std::abort(), nullptr); }
MSABI void s_post(const uint8_t* ev, const uint8_t* mode) {
  if (ev != g_event || Get<uint64_t>(ev, 8) != 0x200 || Get<uint64_t>(ev, 0x18) != 0x200) std::abort();
  const int32_t index = Get<int32_t>(ev, 0x138);
  if (mode != g_def[uint32_t(index) % kTriggers]) std::abort();
  Put(0, {kEvent, uint32_t(index)});
}
struct AllEnv final : FireAllEnv {
  bool HasManager() override {
    Put(1, {kUser});
    if (!g.user) return false;
    Put(1, {kFind, 0xb2240a0});
    return g.userMgr;
  }
  uint32_t Hand() override { return Put(1, {kPos, kVf131, kHand}), g.hand; }
  bool HasConfig() override { return g.cfg; }
  uint32_t ModeCount() override { return Get<uint32_t>(g_cfg, 0xd8); }
  uint8_t ConfigF140() override { return g_cfg[0x140]; }
  uint32_t TriggerKind(uint32_t index) override { return Put(1, {kKind, index}), g.kind[index]; }
  const uint8_t* ModeDef(uint32_t index) override { return Put(1, {kEntry, index}), g.classOk[index] ? g_def[index] : nullptr; }
  bool TryFire(uint64_t input, float f, uint32_t index, uint32_t out[2]) override {
    Put(1, {kTry, uint32_t(input), uint32_t(input >> 32), Bits(f), index});
    if (!g.tryOk[index]) return out[0] = index, false;
    out[0] = g.answer[index][0], out[1] = g.answer[index][1];
    return true;
  }
  uint32_t ModeTotal() override { return Put(1, {kTotal}), g.total; }
  const uint8_t* Mode(uint32_t index) override { return Put(1, {kMode, index}), g_modeObj; }
  int32_t ChargedIndex(bool two, uint32_t index) override { return Put(1, {kCharged, two, index}), g.charged; }
  void ChargedEvent(int32_t index) override { Put(1, {kEvent, uint32_t(index)}); }
};

// ---- poll
uint32_t TableSum(const PollButton* t) {
  uint32_t h = 0;
  for (int i = 0; i < 11; ++i) h = h * 31 + t[i].action + uint32_t(t[i].device) * 7 + uint32_t(t[i].zero8) + t[i].zero10;
  return h + Get<uint16_t>(reinterpret_cast<const uint8_t*>(t), 11 * 0x18 + 0x14);
}
void TryAll(int side, const uint8_t* w, const PollButton* input, float f, uint32_t* out) {
  const int i = WeaponIndex(side, w);
  Put(side, {kTryAll, uint32_t(i), TableSum(input), Bits(f), out[0], out[1]});
  if (g.pollAnswer[i][1] != 0) out[0] = g.pollAnswer[i][0], out[1] = g.pollAnswer[i][1];
}
MSABI uint8_t* s_slotWeapon(const uint8_t* m, uint32_t slot) { return m == g_mgr[0] ? (Put(0, {kSlotWeapon, slot}), g.slotHas[slot] ? g_w[0][slot] : nullptr) : (std::abort(), nullptr); }
MSABI uint8_t s_gadgetsBlocked(const uint8_t* a) { return a == g_actor ? (Put(0, {kGadgetsBlocked}), g.gadgetsBlocked) : (std::abort(), 0); }
MSABI uint8_t s_slot0Blocked(const uint8_t* a) { return a == g_actor ? (Put(0, {kSlot0Blocked}), g.slot0Blocked) : (std::abort(), 0); }
MSABI void s_gadgetTaken(const uint8_t* m) { m == g_mgr[0] ? Put(0, {kGadgetTaken}) : std::abort(); }
MSABI const uint8_t* s_moverActor(const uint8_t* mv) { return mv == g_mover ? (Put(0, {kMoverActor}), g.moverActor ? g_moverActor : nullptr) : (std::abort(), nullptr); }
MSABI void s_tryAll(const uint8_t* w, const PollButton* input, float f, uint32_t* out) {
  if (out != reinterpret_cast<uint32_t*>(g_drv + 0x130)) std::abort();
  TryAll(0, w, input, f, out);
}
MSABI void s_aim(const uint8_t* w, uint64_t a, uint64_t b, uint64_t c, uint32_t d) {
  if (uint32_t(a) | uint32_t(b) | uint32_t(c) | d) std::abort();
  Put(0, {kAim, uint32_t(WeaponIndex(0, w))});
}
MSABI uint8_t s_canFire(const uint8_t* m) { return m == g_mgr[0] ? (Put(0, {kCanFire}), g.canFire) : (std::abort(), 0); }
MSABI const uint8_t* s_weaponOf(const uint8_t* m, uint32_t handle) { return m == g_mgr[0] ? (Put(0, {kWeaponOf, handle}), g.weaponOk ? g_w[0][0] : nullptr) : (std::abort(), nullptr); }
struct ManagerSide final : WeaponManagerEnv {
  uint64_t WeaponOf(uint32_t handle) override { return Put(1, {kWeaponOf, handle}), g.weaponOk ? uint64_t(g_w[1][0]) : 0; }
  bool SlotKind(uint64_t, uint32_t, uint32_t*) override { std::abort(); }
  uint32_t SlotCount(uint64_t) override { std::abort(); }
  bool SlotsCompatible(uint64_t, uint32_t, uint32_t) override { std::abort(); }
  uint32_t Frame() override { return *reinterpret_cast<uint32_t*>(g_base + 0xc10e708); }
  uint64_t TimeBits() override { return *reinterpret_cast<uint64_t*>(g_base + 0xc10e6e0); }
  bool HasObj60() override { std::abort(); }
  bool Obj60Vf70(uint32_t) override { std::abort(); }
  bool HasObj120() override { std::abort(); }
  uint32_t Obj120F68() override { std::abort(); }
  uint64_t FiringComp() override { return Put(1, {kFind, 0xb2639b0}), g.firing ? uint64_t(g_firing) : 0; }
  uint8_t FiringF194(uint64_t) override { return g_firing[0x194]; }
  float FiringF17c(uint64_t) override { std::abort(); }
  float FiringTime(uint64_t) override { std::abort(); }
};
struct PollSide final : WeaponPollEnv {
  uint8_t* SlotWeapon(uint32_t slot) override { return Put(1, {kSlotWeapon, slot}), g.slotHas[slot] ? g_w[1][slot] : nullptr; }
  uint64_t Device() override { return Get<uint64_t>(g_c70, 0x48) + 8; }
  const uint8_t* Mover() override { return g_mover; }
  bool MoverActor(uint32_t* handle) override {
    Put(1, {kMoverActor});
    if (!g.moverActor) return false;
    *handle = (Get<uint16_t>(g_moverActor, 8) & 0x7ffu) << 20 | (Get<uint32_t>(g_moverActor, 0xc) & 0xfffffu);
    return true;
  }
  void TryFireAll(uint8_t* w, PollButton* input, float f, uint32_t out[2]) override { TryAll(1, w, input, f, out); }
  void Aim(uint8_t* w) override { Put(1, {kAim, uint32_t(WeaponIndex(1, w))}); }
  bool GadgetsBlocked() override { return Put(1, {kGadgetsBlocked}), g.gadgetsBlocked; }
  bool Slot0Blocked() override { return Put(1, {kSlot0Blocked}), g.slot0Blocked; }
  void GadgetTaken() override { Put(1, {kGadgetTaken}); }
  bool ManagerCanFire() override { return Put(1, {kCanFire}), g.canFire; }
  const uint8_t* ModeOf(uint64_t weapon, uint32_t index) override {
    return Put(1, {kModeOf, uint32_t(WeaponIndex(1, reinterpret_cast<const uint8_t*>(weapon))), index}), g.modeOk ? g_modeObj : nullptr;
  }
};

// ---- request
MSABI void s_vf24(const uint8_t* w, uint32_t index) { Put(0, {kVf24, uint32_t(WeaponIndex(0, w)), index}); }
MSABI void s_cancel(const uint8_t* w, uint32_t index) { Put(0, {kCancel, uint32_t(WeaponIndex(0, w)), index}); }
MSABI void s_vf78(const uint8_t* w) { Put(0, {kVf78, uint32_t(WeaponIndex(0, w))}); }
MSABI const uint8_t* s_shot(const uint8_t* cfg, uint32_t shot) { return cfg == g_cfg ? (Put(0, {kShot, shot}), g_shotEntry) : (std::abort(), nullptr); }
MSABI uint32_t s_shotClass(const uint8_t*) { return g.shotClass; }
MSABI void s_announce(const uint8_t* hero, const uint8_t* shot) { hero == g_hero && shot == g_shotObj ? Put(0, {kAnnounce}) : std::abort(); }
MSABI uint8_t* s_init(uint8_t* request) {
  std::memset(request, 0xa5, 0x2b);
  Put(0, {kInit});
  return request;
}
void Request(int side, const uint8_t* q) {
  Put(side, {kRequest, uint32_t(q[0x25]), uint32_t(Get<uint16_t>(q, 0x23)), Get<uint32_t>(q, 0x26), uint32_t(q[0x2a]), Get<uint32_t>(q, 0), uint32_t(q[0x22])});
}
MSABI uint8_t s_request(const uint8_t* m, const void* cls, const uint8_t* q) {
  if (m != g_mgr[0] || Rva(cls) != 0xb2639b0) std::abort();
  return Request(0, q), g.requestOk;
}
struct RequestSide final : FiringRequestEnv {
  bool ManagerCanFire() override { return Put(1, {kCanFire}), g.canFire; }
  const uint8_t* ModeOf(uint64_t weapon, uint32_t index) override {
    return Put(1, {kModeOf, uint32_t(WeaponIndex(1, reinterpret_cast<const uint8_t*>(weapon))), index}), g.modeOk ? g_modeObj : nullptr;
  }
  void WeaponVf24(uint64_t w, uint32_t index) override { Put(1, {kVf24, uint32_t(WeaponIndex(1, reinterpret_cast<const uint8_t*>(w))), index}); }
  void WeaponCancel(uint64_t w, uint32_t index) override { Put(1, {kCancel, uint32_t(WeaponIndex(1, reinterpret_cast<const uint8_t*>(w))), index}); }
  void WeaponVf78(uint64_t w) override { Put(1, {kVf78, uint32_t(WeaponIndex(1, reinterpret_cast<const uint8_t*>(w)))}); }
  uint32_t HeroF_b70() override { return Get<uint32_t>(g_hero, 0xb70); }
  uint32_t ShotCount(uint64_t) override { return Get<uint32_t>(g_cfg, 0xc8); }
  uint32_t ShotClass(uint64_t, uint32_t shot) override { return Put(1, {kShot, shot}), g.shotClass; }
  void ShotAnnounce(uint64_t, uint32_t) override { Put(1, {kAnnounce}); }
  void RequestInit(uint8_t* request) override {
    std::memset(request, 0xa5, 0x2b);
    Put(1, {kInit});
  }
  bool RequestFiring(const uint8_t* request) override { return Request(1, request), g.requestOk; }
};

struct Tally {
  long bad = 0, shown = 0;
  void Show(const char* what, long i) {
    ++bad;
    if (shown++ >= 4) return;
    std::fprintf(stderr, "%s case %ld differs\n", what, i);
    for (int side = 0; side < 2; ++side) {
      std::fprintf(stderr, "  %s:", side ? "port" : "orig");
      for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
      std::fprintf(stderr, "\n");
    }
  }
};

// The manager of a poll / request case, the same on both sides but for its weapon pointer.
void MakeManager(Rng& r) {
  Fill(r, g_mgr[0], sizeof g_mgr[0]);
  WeaponManager& m = *reinterpret_cast<WeaponManager*>(g_mgr[0]);
  Set<uint64_t>(g_mgr[0], 0, uint64_t(g_mvt));
  Set<uint64_t>(g_mgr[0], 0x10, uint64_t(g_actor));
  Set<uint64_t>(g_mgr[0], 0x8d8, uint64_t(g_d8));
  m.f858 = r.uni(0.1f, 2.0f), m.f85c = r.uni(0.1f, 2.0f);  // both cooldowns run: 0x115db00 hands the stored slot out as it is (its switch has its own oracle)
  m.kind = r.chance(40) ? 0 : r.chance(70) ? (r.chance(50) ? 1 : 9) : r.u(12);
  m.slot = r.u(kTriggers);
  m.handle = uint32_t(r.next());
  m.f928 = uint64_t(r.u(kTriggers)) | uint64_t(r.chance(20) ? 1 : r.u(3)) << 32;
  m.mode = int32_t(r.u(5)), m.override_ = r.chance(60) ? 0 : int32_t(r.u(5));
  if (r.chance(65)) g_mgr[0][0x745] &= uint8_t(~3);
  if (r.chance(50)) m.f934 &= uint8_t(~0x10);
  if (r.chance(75)) m.f8f1 &= uint8_t(~0x10);
  m.slot0Weapon = r.chance(80) ? uint64_t(g_w[0][0]) : 0;
  std::memcpy(g_mgr[1], g_mgr[0], sizeof g_mgr[0]);
  reinterpret_cast<WeaponManager*>(g_mgr[1])->slot0Weapon = m.slot0Weapon ? uint64_t(g_w[1][0]) : 0;
  *reinterpret_cast<uint32_t*>(g_base + 0xc10e708) = r.u(8);
  *reinterpret_cast<double*>(g_base + 0xc10e6e0) = double(r.uni(0.0f, 5000.0f));
  Set<uint32_t>(g_hero, 0xb70, r.u(8));
  m.modeFrame = r.u(8);
  reinterpret_cast<WeaponManager*>(g_mgr[1])->modeFrame = m.modeFrame;
  Set<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);
  g.firing = r.chance(50);
  g_firing[0x194] = r.chance(50);
  g.canFire = r.chance(60), g.weaponOk = r.chance(85), g.modeOk = r.chance(85);
  Fill(r, g_modeObj, sizeof g_modeObj);
  Set<uint64_t>(g_modeObj, 0, uint64_t(g_modeVt));
  if (r.chance(60)) Set<uint32_t>(g_modeObj, 0x14, Get<uint32_t>(g_modeObj, 0x14) & ~2u);
}
bool SameManagers() {
  WeaponManager a = *reinterpret_cast<WeaponManager*>(g_mgr[0]), b = *reinterpret_cast<WeaponManager*>(g_mgr[1]);
  a.slot0Weapon = b.slot0Weapon = 0;
  return std::memcmp(&a, &b, sizeof a) == 0;
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_base = reinterpret_cast<uint8_t*>(o.exe.base);
  o.exe.patch_jump(0x34588b0, (const void*)&s_clock2);
  o.exe.patch_jump(0x28a8970, (const void*)&s_handle);
  o.exe.patch_jump(0x28a5340, (const void*)&s_objTime);
  o.exe.patch_jump(0x3737cb0, (const void*)&s_user);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x115bae0, (const void*)&s_hand);
  o.exe.patch_jump(0x3984880, (const void*)&s_entry);
  o.exe.patch_jump(0x3737980, (const void*)&s_total);
  o.exe.patch_jump(0x3737c80, (const void*)&s_mode);
  o.exe.patch_jump(0x29ba730, (const void*)&s_ownHandle);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_message);
  o.exe.patch_jump(0x3737900, (const void*)&s_modeAt);
  o.exe.patch_jump(0x24f9c60, (const void*)&s_post);
  o.exe.patch_jump(0x3746d10, (const void*)&s_slotWeapon);
  o.exe.patch_jump(0x1451dc0, (const void*)&s_gadgetsBlocked);
  o.exe.patch_jump(0x1451e00, (const void*)&s_slot0Blocked);
  o.exe.patch_jump(0x115e0a0, (const void*)&s_gadgetTaken);
  o.exe.patch_jump(0x35135e0, (const void*)&s_moverActor);
  o.exe.patch_jump(0x3747290, (const void*)&s_weaponOf);
  o.exe.patch_jump(0x39848e0, (const void*)&s_shot);
  o.exe.patch_jump(0x113a320, (const void*)&s_announce);
  o.exe.patch_jump(0x146f0a0, (const void*)&s_init);
  const auto wslot = [](size_t off, auto fn) { g_wvt[off / 8] = uint64_t(fn); };
  wslot(0x418, &s_vf131), wslot(0x1f0, &s_kind), wslot(0xb0, &s_try), wslot(0x350, &s_charged), wslot(0xa8, &s_tryAll), wslot(0x410, &s_aim), wslot(0xc0, &s_vf24),
      wslot(0xd0, &s_cancel), wslot(0x270, &s_vf78);
  g_mvt[0x108 / 8] = uint64_t(&s_canFire), g_mvt[0x1d0 / 8] = uint64_t(&s_request);
  g_modeVt[1] = uint64_t(&s_modeClass), g_shotVt[1] = uint64_t(&s_shotClass);
  Set<uint64_t>(g_shotObj, 0, uint64_t(g_shotVt));
  Set<uint64_t>(g_shotEntry, 8, uint64_t(g_shotObj));
  for (auto& c : g_class) Set<uint32_t>(c, 8, &c == &g_class[0] ? 0x18b5f6c5u : 0x31cfefebu);

  // ---- slot
  {
    const auto set = o.fn<MSABI void (*)(uint8_t*, uint32_t, uint8_t)>(0x3738420);
    SlotEnv env;
    Tally t;
    long clock[4] = {}, changed = 0;
    for (long i = 0; i < n; ++i) {
      Fill(r, g_w[0][0], kWeapon);
      const uint32_t index = r.u(kTriggers);
      uint8_t* slot = g_w[0][0] + 0x188 + index * 0x38;
      slot[0] = uint8_t(r.u(5));
      slot[2] = r.chance(40) ? uint8_t(r.u(2)) : uint8_t(r.u(16));
      std::memcpy(g_w[1][0], g_w[0][0], kWeapon);
      g.clock2 = r.uni(0.0f, 5000.0f), g.obj = r.chance(60), g.objTime = double(r.uni(0.0f, 5000.0f)) * 1.0000001;
      *reinterpret_cast<double*>(g_base + 0xc10e6f8) = double(r.uni(0.0f, 5000.0f)) * 1.0000001;
      *reinterpret_cast<double*>(g_base + 0xc10e6e0) = double(r.uni(0.0f, 5000.0f)) * 1.0000001;
      const uint32_t stamp = uint32_t(r.next());
      *reinterpret_cast<uint32_t*>(g_base + 0xc10e6f4) = stamp;
      const uint8_t state = uint8_t(r.u(5));
      changed += slot[0] != state;
      clock[slot[2] & 2 ? 0 : slot[2] & 4 ? 1 : (slot[2] & 8) && g.obj ? 2 : 3]++;
      g_log[0].clear(), g_log[1].clear();
      set(g_w[0][0], index, state);
      WeaponSetSlotState(g_w[1][0], index, state, stamp, env);
      if (std::memcmp(g_w[0][0], g_w[1][0], kWeapon) || g_log[0] != g_log[1]) t.Show("slot", i);
    }
    std::printf("slot state 0x3738420 / 0x3676910: %ld cases, %ld mismatches (clock 0x34588b0 %ld, the input time %ld, the object's %ld, the game time %ld; the state changed %ld)\n", n, t.bad,
                clock[0], clock[1], clock[2], clock[3], changed);
    if (t.bad) return 1;
  }

  // ---- fire all
  {
    g_part = 1;
    const auto all = o.fn<MSABI void (*)(uint8_t*, uint64_t, float, uint32_t*)>(0x1858060);
    AllEnv env;
    Tally t;
    long busy = 0, matched = 0, kept = 0, none = 0, tail = 0, events = 0;
    for (long i = 0; i < n; ++i) {
      Fill(r, g_w[0][0], kWeapon);
      Fill(r, g_cfg, sizeof g_cfg);
      Fill(r, g_pos, sizeof g_pos);
      g = {};
      g.user = r.chance(90), g.userMgr = r.chance(90), g.cfg = r.chance(95), g.hand = r.u(3);
      Set<uint16_t>(g_user, 0x88, r.chance(50) ? 0 : 1);
      Set<uint64_t>(g_w[0][0], 0, uint64_t(g_wvt));
      Set<uint64_t>(g_w[0][0], 0x48, g.cfg ? uint64_t(g_cfg) : 0);
      const uint32_t count = r.chance(8) ? 0 : 1 + r.u(kTriggers);
      Set<uint32_t>(g_cfg, 0xd8, count);
      g_cfg[0x140] = r.chance(50);
      const bool quiet = r.chance(80);  // most cases: every slot idle, so the triggers are asked
      for (int k = 0; k < kTriggers; ++k) {
        static const uint32_t kinds[] = {0, 1, 2, 3, 4, 8, 8, 8, 10, 11, 12, 13};
        g.kind[k] = kinds[r.u(12)];
        g_w[0][0][0x188 + k * 0x38] = quiet ? uint8_t(1 + r.u(2)) : uint8_t(r.u(5));
        g.tryOk[k] = r.chance(35), g.classOk[k] = r.chance(88);
        g.answer[k][0] = r.chance(85) ? uint32_t(k) : r.u(8), g.answer[k][1] = r.chance(80) ? 1 : r.u(11);
        Fill(r, g_def[k], sizeof g_def[k]);
        Set<uint32_t>(g_def[k], 0x60, r.u(3));
        Set<uint64_t>(g_entry[k], 0x18, uint64_t(g_def[k]));
        Set<uint64_t>(g_entry[k], 0x20, r.chance(4) ? 0 : uint64_t(g_class[g.classOk[k] ? 0 : 1]));
        if (!Get<uint64_t>(g_entry[k], 0x20)) g.classOk[k] = false;
      }
      g.total = r.chance(85) ? 8 : r.u(8);
      g.modeClass = 0x18b5f6c5;
      Fill(r, g_modeObj, sizeof g_modeObj);
      Set<uint64_t>(g_modeObj, 0, uint64_t(g_modeVt));
      Set<uint32_t>(g_modeObj, 0xc, r.chance(50) ? 0xc : r.u(14));
      g_w[0][0][0x624] = r.chance(50) ? 2 : uint8_t(r.u(4));
      g.charged = r.chance(25) ? -1 - int32_t(r.u(3)) : int32_t(r.u(kTriggers));
      std::memcpy(g_w[1][0], g_w[0][0], kWeapon);
      uint32_t out[2][2];
      out[0][0] = r.chance(70) ? 0 : r.u(8), out[0][1] = r.chance(70) ? 0 : r.chance(60) ? 1 : r.u(11);
      out[1][0] = out[0][0], out[1][1] = out[0][1];
      const uint32_t before[2] = {out[0][0], out[0][1]};
      const uint64_t input = r.next();
      const float f = r.chance(70) ? 0.2f : r.uni(0.0f, 1.0f);
      g_log[0].clear(), g_log[1].clear();
      all(g_w[0][0], input, f, out[0]);
      WeaponGameTryFireAll(g_w[1][0], input, f, out[1], env);
      bool asked = false, sawTail = false, sawEvent = false;
      for (size_t k = 0; k < g_log[0].size(); ++k) asked |= g_log[0][k] == kTry, sawTail |= g_log[0][k] == kCharged, sawEvent |= g_log[0][k] == kEvent;
      const bool changedOut = out[0][0] != before[0] || out[0][1] != before[1];
      const bool endsWithTry = g_log[0].size() >= 5 && g_log[0][g_log[0].size() - 5] == kTry;
      if (g.cfg && count && !asked) ++busy;
      else if (changedOut && endsWithTry) ++matched;
      else if (changedOut) ++kept;
      else ++none;
      tail += sawTail, events += sawEvent;
      if (std::memcmp(out[0], out[1], 8) || std::memcmp(g_w[0][0], g_w[1][0], kWeapon) || g_log[0] != g_log[1]) t.Show("fire all", i);
    }
    std::printf("fire all 0x1858060: %ld cases, %ld mismatches (a slot firing or busy %ld, the hand's trigger answered %ld, another answer kept or the tail's %ld, no change %ld; the charged index asked "
                "%ld, its event %ld)\n", n, t.bad, busy, matched, kept, none, tail, events);
    if (t.bad) return 1;
  }

  // ---- poll and request
  Set<uint64_t>(g_drv, 0x10, uint64_t(g_actor));
  Set<uint64_t>(g_drv, 0x110, uint64_t(g_cache));
  Set<uint64_t>(g_drv, 0x120, uint64_t(g_mgr[0]));
  Set<uint64_t>(g_cache, 0x70, uint64_t(g_c70));
  Set<uint64_t>(g_cache, 0xf8, uint64_t(g_mover));
  Set<uint64_t>(g_cache, 0xb8, uint64_t(g_hero));
  Set<uint64_t>(g_d8, 0xb8, uint64_t(g_hero));
  {
    g_part = 2;
    const auto poll = o.fn<MSABI void (*)(uint8_t*)>(0x146dd50);
    PollSide env;
    ManagerSide me;
    Tally t;
    long handed = 0, gadgets = 0, answered = 0, stored = 0, dropped = 0, refused = 0, empty = 0;
    for (long i = 0; i < n; ++i) {
      g = {};
      MakeManager(r);
      Set<uint64_t>(g_c70, 0x48, r.next());
      for (size_t k = 0; k < sizeof g_mover; k += 4) Set<float>(g_mover, k, r.uni(-50.0f, 50.0f));
      Set<float>(g_mover, 0x44c, r.chance(15) ? 0.0f : r.chance(10) ? -0.01f : r.uni(0.004f, 0.05f));
      Fill(r, g_moverActor, sizeof g_moverActor);
      g.moverActor = r.chance(60), g.gadgetsBlocked = r.chance(30), g.slot0Blocked = r.chance(30);
      for (int k = 0; k < kSlots; ++k) {
        Fill(r, g_w[0][k], kWeapon);
        Set<uint64_t>(g_w[0][k], 0, uint64_t(g_wvt));
        std::memcpy(g_w[1][k], g_w[0][k], kWeapon);
        g.slotHas[k] = r.chance(85);
        g.pollAnswer[k][0] = r.u(kTriggers), g.pollAnswer[k][1] = r.chance(80) ? 0 : r.chance(55) ? 1 : r.chance(50) ? 9 : r.u(11);
      }
      Fill(r, g_drv + 0x130, 0x10);
      PollWords d;
      std::memcpy(&d, g_drv + 0x130, sizeof d);
      const WeaponManager before = *reinterpret_cast<WeaponManager*>(g_mgr[0]);
      g_log[0].clear(), g_log[1].clear();
      poll(g_drv);
      WeaponPoll(d, *reinterpret_cast<WeaponManager*>(g_mgr[1]), env, me);
      bool tookAnswer = false, wasGadget = false, wasRefused = false;
      for (size_t k = 0; k < g_log[0].size(); ++k)
        tookAnswer |= g_log[0][k] == kTryAll, wasGadget |= g_log[0][k] == kGadgetTaken, wasRefused |= g_log[0][k] == kCanFire && !g.canFire;
      const uint32_t result = Get<uint32_t>(g_drv, 0x134);
      const bool wasHanded = uint32_t(before.f928 >> 32) == 1 && g.weaponOk;
      handed += wasHanded, gadgets += wasGadget;
      if (result == 0 && wasRefused) ++refused;
      else if (result == 0 && tookAnswer && g.firing && g_firing[0x194]) ++dropped;
      else if (result == 0) ++empty;
      else if (!wasHanded && !tookAnswer) ++stored;
      else ++answered;
      bool same = std::memcmp(g_drv + 0x130, &d, sizeof d) == 0 && SameManagers() && g_log[0] == g_log[1];
      for (int k = 0; k < kSlots && same; ++k) same = std::memcmp(g_w[0][k], g_w[1][k], kWeapon) == 0;
      if (!same) t.Show("poll", i);
    }
    std::printf("poll 0x146dd50 / 0x146daf0: %ld cases, %ld mismatches (a handed-in request %ld, a gadget's answer %ld; left with an answer %ld, with the manager's stored request %ld, dropped for a "
                "pending shot %ld, refused by the manager %ld, nothing %ld)\n", n, t.bad, handed, gadgets, answered, stored, dropped, refused, empty);
    if (t.bad) return 1;
  }
  {
    g_part = 3;
    const auto request = o.fn<MSABI uint8_t (*)(uint8_t*)>(0x146e350);
    RequestSide env;
    ManagerSide me;
    Tally t;
    long asked = 0, taken = 0, stored = 0, direct = 0, cancelled = 0, announced = 0, idle = 0;
    for (long i = 0; i < n; ++i) {
      g = {};
      MakeManager(r);
      Fill(r, g_cfg, sizeof g_cfg);
      Fill(r, g_w[0][0], kWeapon);
      Set<uint64_t>(g_w[0][0], 0, uint64_t(g_wvt));
      Set<uint64_t>(g_w[0][0], 0x48, uint64_t(g_cfg));
      std::memcpy(g_w[1][0], g_w[0][0], kWeapon);
      Set<uint32_t>(g_cfg, 0xc8, r.u(6));
      Set<uint32_t>(g_modeObj, 0x28, r.u(6));
      g.shotClass = r.chance(50) ? 0x31cfefeb : 0x31cfefea;
      g.requestOk = r.chance(70);
      PollWords d{r.u(kTriggers) | (r.chance(20) ? 0x100u : 0u), r.chance(60) ? 1 : r.chance(40) ? 9 : r.u(11), uint32_t(r.next())};
      std::memcpy(g_drv + 0x130, &d, sizeof d);
      g_log[0].clear(), g_log[1].clear();
      const bool a = request(g_drv) != 0;
      const bool b = WeaponFiringRequest(d, *reinterpret_cast<WeaponManager*>(g_mgr[1]), env, me);
      bool sawRequest = false, sawDirect = false, sawCancel = false, sawAnnounce = false;
      for (size_t k = 0; k < g_log[0].size(); ++k)
        sawRequest |= g_log[0][k] == kRequest, sawDirect |= g_log[0][k] == kVf24, sawCancel |= g_log[0][k] == kCancel || g_log[0][k] == kVf78, sawAnnounce |= g_log[0][k] == kAnnounce;
      const WeaponManager& m0 = *reinterpret_cast<WeaponManager*>(g_mgr[0]);
      const bool wasStored = !sawRequest && !sawDirect && !sawCancel && m0.slot == d.index && m0.kind == d.result && m0.handle == d.handle && d.result != 0 && g.weaponOk && g.canFire;
      asked += sawRequest, taken += a, stored += wasStored, direct += sawDirect, cancelled += sawCancel, announced += sawAnnounce;
      idle += !sawRequest && !wasStored && !sawDirect && !sawCancel;
      if (a != b || std::memcmp(g_drv + 0x130, &d, sizeof d) || !SameManagers() || g_log[0] != g_log[1]) t.Show("request", i);
    }
    std::printf("firing request 0x146e350: %ld cases, %ld mismatches (HeroWeaponStateFiring asked %ld, taken %ld; handed to the manager for the hero's transition %ld; fired without the state %ld; "
                "cancelled or vf78 %ld; the shot announced %ld; nothing %ld)\n", n, t.bad, asked, taken, stored, direct, cancelled, announced, idle);
    if (t.bad) return 1;
  }
  return 0;
}

// Oracle test of HeroStateSyncedThrowLocal's OnEnter 0x12776b0 and its four message handlers 0x1277c80, 0x1277c60, 0x1277cc0 and
// 0x1277d00 (port/state/synced_throw_move.cpp, msm2/state_synced_throw_move.h): the originals from Spider-Man2.exe next to the port on
// random instance bytes, transition data (throw targets, NaN / zero / huge directions), actor positions and cache objects. Every
// engine call is a logging stub (StateDriverBase::vf11 0x3678b70, 0x34d2e50, 0x28a8970, Driver_ActorPosition 0x29ba760, 0x378800,
// 0x10dacc0, 0x104a980, 0xf272a0, 0x29b9ef0, HeroDodgeManager_Start / Continue, the cache object's vf +0x50 / +0x58). Compares the
// instance bytes after each function and the call logs (the registered handlers' function addresses and keys included).
// Usage: state_synced_throw_move_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_synced_throw_move.h"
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
  bool chance(int pct) { return int(next() % 100) < pct; }
};

enum Call : uint32_t {
  kBase = 1, kHandleId, kEntity, kPos, kEntityPos, kCamThrow, kCall104, kLock, kRegister, kDodgeStart, kDodgeContinue, kVf50, kVf58, kFacing,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t self[0x188] = {}, cache[0x300] = {}, actor[0x100] = {}, object[0x40] = {}, camera[0x10000] = {}, c128[0x20] = {},
                      c1a8[0x20] = {}, c168[0x20] = {}, c60[0x20] = {}, data[0x50] = {}, c188[0x100] = {}, c160[0x100] = {};
  const void* c60Vt[0x20] = {};
  uint64_t entityAnswer;
  float pos[3], epos[3];
} c;
int who = 0;

void put_bytes(const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(T v) { put_bytes(&v, sizeof v); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }

MSABI void s_base(void* s, const uint8_t* d) { need(s == c.self && d == c.data), val(kBase); }
MSABI uint32_t* s_handleId(const uint8_t* h, uint32_t* out) {
  val(kHandleId), put_bytes(h, 8);
  *out = ld<uint32_t>(h) * 3 + 1;
  return out;
}
MSABI void* s_entity(const uint32_t* id) {
  val(kEntity), val(*id);
  return reinterpret_cast<void*>(*id & 1 ? c.entityAnswer : 0);
}
MSABI float* s_pos(void* s) { return need(s == c.self), val(kPos), c.pos; }
MSABI float* s_epos(void* e) { return val(kEntityPos), val(uint64_t(e)), c.epos; }
MSABI void s_camThrow(void* cam, const float* dir, uint32_t id, uint32_t mode) {
  need(cam == c.camera);
  val(kCamThrow), put_bytes(dir, 12), val(id), val(mode);
}
MSABI void s_104(void* o, uint32_t four) { need(o == c.c128), val(kCall104), val(four); }
MSABI void s_lock(void* o, void* e, uint32_t r8, float x3, float st20, uint32_t st28) {
  need(o == c.c1a8);
  val(kLock), val(uint64_t(e)), val(r8), val(x3), val(st20), val(st28);
}
MSABI void s_register(void* s, const uint8_t* desc) {
  need(s == c.self);
  val(kRegister), val(uint32_t(ld<uint64_t>(desc) - img())), val(ld<uint64_t>(desc + 8)), val(ld<uint64_t>(desc + 0x18)),
      val(ld<uint64_t>(desc + 0x20)), val(ld<uint32_t>(desc + 0x28));
}
MSABI void s_dodgeStart(void* m, uint32_t a, uint32_t b, uint32_t d, uint8_t e) {
  need(m == c.c168);
  val(kDodgeStart), val(a), val(b), val(d), val(e);
}
MSABI void s_dodgeContinue(void* m) { need(m == c.c168), val(kDodgeContinue); }
MSABI void s_vf50(void* o, uint32_t a, uint32_t b, float x3) {
  need(o == c.c60);
  val(kVf50), val(a), val(b), val(x3);
}
MSABI void s_vf58(void* o, uint32_t a, uint32_t b) { need(o == c.c60), val(kVf58), val(a), val(b); }

struct Port final : SyncedThrowMoveEnv {
  void EnterDriverBase(const uint8_t*) override { val(kBase); }
  uint32_t HandleId(const uint8_t* h) override {
    val(kHandleId), put_bytes(h, 8);
    return ld<uint32_t>(h) * 3 + 1;
  }
  Vec3 ActorFacing() override {
    const uint8_t* o = ld<uint64_t>(c.actor) ? c.object : reinterpret_cast<const uint8_t*>(img() + 0xa019980);
    return ld<Vec3>(o + 0x20);
  }
  uint64_t Entity(uint32_t id) override { return val(kEntity), val(id), id & 1 ? c.entityAnswer : 0; }
  Vec3 ActorPosition() override { return val(kPos), ld<Vec3>(reinterpret_cast<uint8_t*>(c.pos)); }
  Vec3 EntityPosition(uint64_t e) override { return val(kEntityPos), val(e), ld<Vec3>(reinterpret_cast<uint8_t*>(c.epos)); }
  bool CameraBusy() override { return (ld<uint8_t>(c.camera + 0xa194) >> 4) & 1; }
  void CameraThrow(const Vec3& dir, uint32_t id, uint32_t mode) override { val(kCamThrow), put_bytes(&dir, 12), val(id), val(mode); }
  void Call104a980() override { val(kCall104), val(uint32_t(4)); }
  void LockEntity(uint64_t e) override { val(kLock), val(e), val(uint32_t(0x200000)), val(-1.0f), val(-1.0f), val(uint32_t(4)); }
  void CacheSetBit() override { c.c188[0xd8] |= 1; }
  void CacheSetByte() override { c.c160[0x94] = 1; }
  void RegisterHandler(uint32_t fn, uint64_t key) override {
    val(kRegister), val(fn), val(uint64_t(0)), val(key), val(uint64_t(0)), val(uint32_t(0x10101));
  }
  void DodgeStart() override { val(kDodgeStart), val(uint32_t(0x12)), val(uint32_t(0)), val(uint32_t(0)), val(uint8_t(1)); }
  void DodgeContinue() override { val(kDodgeContinue); }
  void CacheVf50() override { val(kVf50), val(uint32_t(1)), val(uint32_t(3)), val(0.0f); }
  void CacheVf58() override { val(kVf58), val(uint32_t(1)), val(uint32_t(3)); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_synced_throw_move_oracle"};
  Rng r(55);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3678b70, (const void*)&s_base},      {0x34d2e50, (const void*)&s_handleId}, {0x28a8970, (const void*)&s_entity},
      {0x29ba760, (const void*)&s_pos},       {0x378800, (const void*)&s_epos},      {0x10dacc0, (const void*)&s_camThrow},
      {0x104a980, (const void*)&s_104},       {0xf272a0, (const void*)&s_lock},      {0x29b9ef0, (const void*)&s_register},
      {0x1088d40, (const void*)&s_dodgeStart}, {0x1089220, (const void*)&s_dodgeContinue},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.c60Vt[0x50 / 8] = (const void*)&s_vf50;
  c.c60Vt[0x58 / 8] = (const void*)&s_vf58;
  put64(c.c60, c.c60Vt);
  put64(c.self + 0x10, c.actor);
  put64(c.self + 0x128, c.cache);
  put64(c.cache + 0x138, c.camera);
  put64(c.cache + 0x128, c.c128);
  put64(c.cache + 0x1a8, c.c1a8);
  put64(c.cache + 0x168, c.c168);
  put64(c.cache + 0x60, c.c60);
  put64(c.cache + 0x188, c.c188);
  put64(c.cache + 0x160, c.c160);
  StlHandlerKeys keys{};
  const uint32_t keyRva[4] = {0xba46220, 0xba46230, 0xba46240, 0xba45db8};
  for (int i = 0; i < 4; i++) keys.key[i] = o.exe.ref<uint64_t>(keyRva[i]) = r.next();
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12776b0);
  const uint32_t hRva[4] = {0x1277c80, 0x1277c60, 0x1277cc0, 0x1277d00};
  uint8_t* fallback = &o.exe.ref<uint8_t>(0xa019980);
  Port port;
  SyncedThrowLocal l;
  static const uint32_t specials[] = {0, 0x80000000, 0x7fc00000, 0x7f800000, 0x3f800000, 0xbf800000, 0x00000001, 0x7f7fffff};
  for (int i = 0; i < n; ++i) {
    for (int w = 0; w < 0x188; w += 8) put<uint64_t>(c.self + w, r.next());
    put64(c.self + 0x10, c.actor), put64(c.self + 0x128, c.cache);
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.actor + w, r.next());
    put64(c.actor, r.chance(70) ? c.object : nullptr);
    for (int w = 0; w < 0x40; w += 8) put<uint64_t>(c.object + w, r.next()), put<uint64_t>(fallback + w, r.next());
    for (int w = 0; w < 0x50; w += 8) put<uint64_t>(c.data + w, r.next());
    static const uint32_t kinds[] = {0x26, 0x37, 0x5b, 0x1, 0x26};
    if (r.chance(60)) put<uint32_t>(c.data + 0x3c, kinds[r.next() % 5]);
    if (r.chance(50)) put<uint32_t>(c.self + 0x144, kinds[r.next() % 5]);  // the handlers read the kind OnEnter stored
    for (int w = 0; w < 3; w++) {
      const bool sp = r.chance(30);
      const uint32_t a = sp ? specials[r.next() % 8] : uint32_t(r.next()), b = sp ? specials[r.next() % 8] : uint32_t(r.next());
      std::memcpy(&c.pos[w], &a, 4), std::memcpy(&c.epos[w], &b, 4);
      if (!sp && r.chance(60)) c.pos[w] = float(int(r.next() % 200) - 100) * 0.25f, c.epos[w] = float(int(r.next() % 200) - 100) * 0.25f;
      if (r.chance(5)) put<uint32_t>(c.object + 0x20 + 4 * w, specials[r.next() % 8]), put<uint32_t>(fallback + 0x20 + 4 * w, specials[r.next() % 8]);
    }
    if (r.chance(15)) std::memcpy(c.epos, c.pos, 12);  // the target on the actor: a zero direction
    put<uint8_t>(c.camera + 0xa194, uint8_t(r.next()));
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.c188 + w, r.next()), put<uint64_t>(c.c160 + w, r.next());
    c.entityAnswer = r.next() | 1;
    for (auto& l2 : c.log) l2.clear();
    const int fn = i % 5;
    uint8_t start[0x188], want[0x188], c188[0x100], c160[0x100], want188[0x100], want160[0x100];
    std::memcpy(start, c.self, sizeof start), std::memcpy(c188, c.c188, 0x100), std::memcpy(c160, c.c160, 0x100);
    who = 0;
    if (fn == 0) o_enter(c.self, c.data);
    else o.fn<MSABI void (*)(void*)>(hRva[fn - 1])(c.self);
    std::memcpy(want, c.self, sizeof want), std::memcpy(want188, c.c188, 0x100), std::memcpy(want160, c.c160, 0x100);
    std::memcpy(c.self, start, sizeof start), std::memcpy(c.c188, c188, 0x100), std::memcpy(c.c160, c160, 0x100);
    who = 1;
    std::memcpy(l.b, c.self, 0x188);
    if (fn == 0) StlOnEnter(l, c.data, keys, port);
    if (fn == 1) StlHandlerDodgeStart(l, port);
    if (fn == 2) StlHandlerDodgeContinue(l, port);
    if (fn == 3) StlHandlerCameraOn(l, port);
    if (fn == 4) StlHandlerCameraOff(l, port);
    std::memcpy(c.self, l.b, 0x188);
    static const char* names[] = {"Local OnEnter 0x12776b0", "handler 0x1277c80", "handler 0x1277c60", "handler 0x1277cc0", "handler 0x1277d00"};
    k.eq_bytes({c.self, sizeof want}, want, names[fn], i);
    k.eq_bytes({c.c188, 0x100}, want188, "cache +0x188 object", i);
    k.eq_bytes({c.c160, 0x100}, want160, "cache +0x160 object", i);
    k.eq_bytes(c.log[1], c.log[0], "engine calls", i);
  }
  return k.report();
}

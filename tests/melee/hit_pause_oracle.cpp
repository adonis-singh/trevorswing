// Oracle test of port/melee/hit_pause.cpp against Spider-Man2.exe: the HitPause component's Apply 0x342a450, Reapply 0x342a3a0, Tick 0x342a220 and End 0x342a070
// (with the event post 0x342a000 real), and the AnimImpactEventManager's pause words 0xaf64e0 (the hero's pause, the gates, the pending list) and 0xaf6010 (a target's
// share). The originals run on random component, actor and manager images (NaN, infinities, signed zeros, equal values included); the engine callees are stubs that log
// their arguments (the actor activate / deactivate 0x28a4e20 / 0x28a4d40, the component lookups 0x28a42c0 / 0x29bd7b0 / 0x29bd860 / 0x29bea20, the PostOffsets reset
// 0x33b27c0, the destroy 0x29ba570, the handle 0x29ba730, the message send 0x2a3eea0, the impact record 0x16eded0, the move 0xfbe2c0, the handle to actor 0x28a8970,
// the target modifier 0xf29fe0); the port's Env logs the same events. Compared: the component images, the anim controller's and PostOffsets' bytes, the manager image
// (the pending list), and the logs.
// Usage: hit_pause_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "common.h"
#include "msm2/hit_pause.h"
#include "oracle.h"

using namespace msm2::hitpause;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr int kRuns = 2;  // 0: the exe, 1: the port
alignas(16) uint8_t g_comp[kRuns][2][0x70];
alignas(16) uint8_t g_actor[2][0x100];  // 0 the hero, 1 the target (the same objects for both runs: no byte of them changes)
alignas(16) uint8_t g_anim[kRuns][2][0x80], g_po[kRuns][2][0x100];
alignas(16) uint8_t g_mgr[kRuns][0x1730];
alignas(16) uint8_t g_move[0x200], g_def[0x400], g_payload[0x100], g_modComp[0x20], g_botComp[0x20], g_brkComp[0x20], g_dstComp[0x20];
int g_run;

struct World {
  bool disabled, applyNow, hasAnim[2], hasPo[2];
  bool hasPayload, hasMove, hasTarget, modPresent, modMatch, targetResolves, heroCompPresent, mgrPresent;
  bool bot, breakable, destructible;
  uint32_t targetHandle, argHandle;
  float modValue;
} W;

int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct Log {
  uint32_t id;
  uint64_t a, b, c;
};
std::vector<Log> g_log[kRuns];
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) { g_log[g_run].push_back({id, a, b, c}); }
uint64_t g_base;

enum : uint32_t { kLActivate = 1, kLDeactivate, kLResetShake, kLDestroy, kLPost, kLRecord, kLMove };

int CompIndex(const void* p, int* kind) {  // which component a pointer into it belongs to: the pointer is comp + 0 / 0x58 / 0x5c
  for (int k = 0; k < 2; k++) {
    const uint8_t* c = g_comp[g_run][k];
    if (p == c) return *kind = 0, k;
    if (p == c + 0x58) return *kind = 1, k;
    if (p == c + 0x5c) return *kind = 2, k;
  }
  return -1;
}
int ActorIndex(const void* a) { return a == g_actor[0] ? 0 : a == g_actor[1] ? 1 : -1; }

// ---- stubs
MSABI void* s_find(uint8_t* actor, const void* cls, uint64_t z) {  // 0x28a42c0
  const int k = ActorIndex(actor);
  if (k < 0 || cls != ts::Oracle::get().exe.at(0xc219b00) || z) ERR;
  return g_comp[g_run][k < 0 ? 0 : k];
}
MSABI void s_activate(uint8_t* a) {
  const int k = ActorIndex(a);
  if (k < 0) ERR;
  L(kLActivate, k);
}
MSABI void s_deactivate(uint8_t* a) {
  const int k = ActorIndex(a);
  if (k < 0) ERR;
  L(kLDeactivate, k);
}
MSABI uint8_t* s_ctrl(void* h) {  // 0x29bd7b0 on comp + 0x58 (the anim controller) or + 0x5c (PostOffsets)
  int kind = 0;
  const int k = CompIndex(h, &kind);
  if (k < 0 || kind == 0) {
    ERR;
    return nullptr;
  }
  if (kind == 1) return W.hasAnim[k] ? g_anim[g_run][k] : nullptr;
  return W.hasPo[k] ? g_po[g_run][k] : nullptr;
}
MSABI void s_reset(uint8_t* po, uint8_t one) {  // 0x33b27c0
  int k = -1;
  for (int i = 0; i < 2; i++)
    if (po == g_po[g_run][i]) k = i;
  if (k < 0 || one != 1) ERR;
  L(kLResetShake, k);
}
MSABI void s_destroy(uint8_t* comp, uint64_t z) {  // 0x29ba570
  int kind = 0;
  const int k = CompIndex(comp, &kind);
  if (k < 0 || kind || z) ERR;
  L(kLDestroy, k);
}
MSABI uint32_t* s_handle(uint8_t* comp, uint32_t* out) {  // 0x29ba730
  int kind = 0;
  const int k = CompIndex(comp, &kind);
  if (k < 0 || kind) ERR;
  *out = 0x1000u + uint32_t(k < 0 ? 0 : k);
  return out;
}
MSABI void* s_send(void* rcx, uint64_t rdx, uint64_t r8, uint32_t* r9, uint64_t a5, uint64_t a6, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {  // 0x2a3eea0
  if (*r9 != r8) ERR;
  L(kLPost, r8, reinterpret_cast<uint64_t>(rcx) - g_base, rdx | (a5 & 0xffffffff) << 40 | (a6 & 0xff) << 32);
  return nullptr;
}

// the lookups of a class on an actor: the table pointer is actor + 0x58 (0x29bea20) or actor + 0x80 (0x29bd860)
MSABI uint8_t* LookupOf(uint8_t* table, const void* cls, int delta) {
  uint8_t* actor = table - delta;
  const int k = ActorIndex(actor);
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  if (k < 0) {
    ERR;
    return nullptr;
  }
  const bool word = *reinterpret_cast<uint16_t*>(actor + 0x88) != 0;
  if (word != (delta == 0x80)) ERR;  // the exe takes 0x29bd860 exactly when the word at +0x88 is not 0
  switch (c) {
    case 0xad6ec60: return k == 1 && W.bot ? g_botComp : nullptr;
    case 0xc1fdb30: return k == 1 && W.breakable ? g_brkComp : nullptr;
    case 0xbae9a10: return k == 1 && W.destructible ? g_dstComp : nullptr;
    case 0xb1f32e0: return k == 1 && W.modPresent ? g_modComp : nullptr;
    case 0xc219b00: return k == 0 && W.heroCompPresent ? g_comp[g_run][0] : nullptr;
    case 0xae905c0: return k == 0 && W.mgrPresent ? g_mgr[g_run] : nullptr;
  }
  ERR;
  return nullptr;
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x80); }
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x58); }
MSABI uint8_t* s_record(uint8_t* rec) {  // 0x16eded0: the impact record's payload
  L(kLRecord, uint64_t(rec - g_mgr[g_run]));
  return W.hasPayload ? g_payload : nullptr;
}
MSABI uint8_t* s_move(uint8_t* handlePtr) {  // 0xfbe2c0(mgr + 0x1160)
  if (handlePtr != g_mgr[g_run] + 0x1160) ERR;
  L(kLMove);
  return W.hasMove ? g_move : nullptr;
}
MSABI uint8_t* s_actorOf(const uint32_t* h) {  // 0x28a8970
  if (!W.targetResolves) return nullptr;
  return *h == W.targetHandle ? g_actor[1] : nullptr;
}
MSABI uint8_t s_modifier(uint8_t* comp, uint32_t move, float* out) {  // 0xf29fe0
  if (comp != g_modComp || move != get<uint32_t>(g_mgr[g_run], 0x1160)) ERR;
  if (W.modMatch) *out = W.modValue;
  return W.modMatch;
}

// ---- the port's Env
struct PortEnv final : Env {
  int k;
  explicit PortEnv(int k) : k(k) {}
  bool Disabled() override { return W.disabled; }
  bool ApplyNow() override { return W.applyNow; }
  void ActorActivate() override { L(kLActivate, k); }
  void ActorDeactivate() override { L(kLDeactivate, k); }
  bool ActorActive() override { return (get<uint32_t>(g_actor[k], 0x10) >> 13) & 1; }
  void FlagAnimController() override {
    if (W.hasAnim[k]) put<uint32_t>(g_anim[1][k], 0x48, get<uint32_t>(g_anim[1][k], 0x48) | 4);
  }
  bool Shake(const float off[3]) override {
    if (!W.hasPo[k]) return false;
    std::memcpy(g_po[1][k] + 0xb8, off, 12);
    return true;
  }
  void ResetShake() override {
    if (W.hasPo[k]) L(kLResetShake, k);
  }
  void Destroy() override { L(kLDestroy, k); }
  void PostUpdate() override { L(kLPost, 0x1000u + uint32_t(k), 0xbb51c20, 0x538e3489u | uint64_t(1) << 40); }
};

// A component image as the port's Component and back.
Component Load(const uint8_t* img) {
  Component c;
  c.vec[0] = get<float>(img, 0x4c), c.vec[1] = get<float>(img, 0x50), c.vec[2] = get<float>(img, 0x54);
  c.remaining = get<float>(img, 0x60);
  c.total = get<float>(img, 0x64);
  c.state = img[0x68];
  c.freeze = img[0x69] != 0;
  c.alive = true;
  return c;
}
void Store(uint8_t* img, const Component& c, bool freezeSet = false) {
  put<float>(img, 0x4c, c.vec[0]), put<float>(img, 0x50, c.vec[1]), put<float>(img, 0x54, c.vec[2]);
  put<float>(img, 0x60, c.remaining);
  put<float>(img, 0x64, c.total);
  img[0x68] = c.state;
  if (freezeSet) img[0x69] = c.freeze;  // Set stores the byte; the other words only read it
}

Rng* g_rng;
float F(float scale) { return g_rng->f(scale); }
uint32_t U() { return uint32_t(g_rng->next()); }

void RandomBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) p[i] = uint8_t(g_rng->next());
}

void RandomWorld() {
  Rng& r = *g_rng;
  W = {};
  W.disabled = r.chance(10);
  W.applyNow = r.chance(70);
  for (int k = 0; k < 2; k++) {
    W.hasAnim[k] = r.chance(80);
    W.hasPo[k] = r.chance(60);
    RandomBytes(g_actor[k], sizeof g_actor[k]);
    put<uint32_t>(g_actor[k], 0x10, (r.chance(50) ? 0x2000u : 0u) | (U() & ~0x2000u));
    put<uint16_t>(g_actor[k], 0x88, r.chance(50) ? uint16_t(1 + U() % 5) : uint16_t(0));
    RandomBytes(g_anim[0][k], sizeof g_anim[0][k]);
    RandomBytes(g_po[0][k], sizeof g_po[0][k]);
    std::memcpy(g_anim[1][k], g_anim[0][k], sizeof g_anim[0][k]);
    std::memcpy(g_po[1][k], g_po[0][k], sizeof g_po[0][k]);
    uint8_t* c = g_comp[0][k];
    RandomBytes(c, 0x70);
    put<uint64_t>(c, 0x10, reinterpret_cast<uint64_t>(g_actor[k]));
    for (int o : {0x4c, 0x50, 0x54}) put<float>(c, o, F(1.0f));
    put<float>(c, 0x60, F(0.2f));
    put<float>(c, 0x64, r.chance(30) ? kIdleTotal : F(0.2f));
    c[0x68] = uint8_t(r.chance(70) ? r.next() % 3 : r.next());
    c[0x69] = uint8_t(r.chance(50) ? r.next() % 2 : r.next());
    std::memcpy(g_comp[1][k], c, 0x70);
  }
  W.hasPayload = r.chance(70);
  W.hasMove = r.chance(85);
  W.hasTarget = r.chance(85);
  W.modPresent = r.chance(50);
  W.modMatch = r.chance(50);
  W.targetResolves = r.chance(90);
  W.heroCompPresent = r.chance(90);
  W.mgrPresent = r.chance(90);
  W.bot = r.chance(50);
  W.breakable = r.chance(15);
  W.destructible = r.chance(15);
  W.targetHandle = (U() % 0x7ff) << 20 | (U() & 0xfffff);
  W.modValue = F(0.2f);
  // the target actor's handle halves (id word +8, index dword +0xc) are what 0xaf64e0 reads
  put<uint16_t>(g_actor[1], 8, uint16_t(W.targetHandle >> 20));
  put<uint32_t>(g_actor[1], 0xc, (U() & 0xfff00000u) | (W.targetHandle & 0xfffff));
  // the impact payload and the damage properties
  RandomBytes(g_payload, sizeof g_payload);
  const float pay[] = {0.0f, -1.0f, 0.068f, 0.0334f, -0.0f, 1e-30f, 0.1f};
  put<float>(g_payload, 0x38, r.chance(50) ? pay[r.next() % 7] : F(0.2f));
  RandomBytes(g_move, sizeof g_move);
  RandomBytes(g_def, sizeof g_def);
  g_move[0x1b8] = uint8_t(r.chance(50) ? g_move[0x1b8] | 4 : g_move[0x1b8] & ~4);
  put<uint64_t>(g_move, 0x90, reinterpret_cast<uint64_t>(g_def));
  uint8_t* props = (g_move[0x1b8] & 4) ? g_move + 0x138 : g_def + 0x268;
  props[0x58] = r.chance(40);
  props[0x59] = r.chance(40);
  // the manager
  uint8_t* m = g_mgr[0];
  RandomBytes(m, sizeof g_mgr[0]);
  put<uint64_t>(m, 0x10, reinterpret_cast<uint64_t>(g_actor[0]));
  const int32_t listCount = r.chance(10) ? int32_t(r.next() % 5) - 2 : int32_t(r.next() % 3);  // the loop reads count entries: more than 2 would read the count itself
  put<int32_t>(m, 0x115c, listCount);
  const uint32_t tHandle = (get<uint16_t>(g_actor[1], 8) & 0x7ffu) << 20 | (get<uint32_t>(g_actor[1], 0xc) & 0xfffffu);
  for (int i = 0; i < 2; i++) put<uint32_t>(m, 0x1154 + 4 * i, r.chance(35) ? tHandle : U());  // the move's targets, at most 2
  put<float>(m, 0x1174, r.chance(50) ? pay[r.next() % 7] : F(0.2f));
  const uint32_t n = uint32_t(r.next() % 9);  // the list holds at most 8
  put<uint32_t>(m, 0x118c, n);
  W.argHandle = r.chance(60) ? W.targetHandle : U();
  for (uint32_t i = 0; i < 8; i++)
    if (r.chance(35)) put<uint32_t>(m, 0x1190 + 4 * i, W.argHandle);
  std::memcpy(g_mgr[1], m, sizeof g_mgr[0]);
}

// ---- the port side of 0xaf64e0 / 0xaf6010 over a manager image
Pending PendingOf(const uint8_t* m) {
  Pending p;
  p.count = get<uint32_t>(m, 0x118c);
  for (int i = 0; i < 8; i++) p.handle[i] = get<uint32_t>(m, 0x1190 + 4 * i), p.stamp[i] = get<uint32_t>(m, 0x11b0 + 4 * i);
  return p;
}
void PendingTo(uint8_t* m, const Pending& p) {
  put<uint32_t>(m, 0x118c, p.count);
  for (int i = 0; i < 8; i++) put<uint32_t>(m, 0x1190 + 4 * i, p.handle[i]), put<uint32_t>(m, 0x11b0 + 4 * i, p.stamp[i]);
}

int g_postedLast, g_endedLast;
bool Compare(ts::Checker& k, const char* what, uint64_t i, bool comps, bool mgr, int nComps = 2) {
  if (comps)
    for (int c = 0; c < nComps; c++) {
      k.eq_bytes({g_comp[1][c], 0x70}, {g_comp[0][c], 0x70}, what, i);
      k.eq_bytes({g_anim[1][c], 0x80}, {g_anim[0][c], 0x80}, what, i);
      k.eq_bytes({g_po[1][c], 0x100}, {g_po[0][c], 0x100}, what, i);
    }
  if (mgr) k.eq_bytes({g_mgr[1], sizeof g_mgr[1]}, {g_mgr[0], sizeof g_mgr[0]}, what, i);
  g_postedLast = g_endedLast = 0;
  for (const Log& l : g_log[0]) g_postedLast += l.id == kLPost, g_endedLast += l.id == kLResetShake || l.id == kLDestroy || l.id == kLActivate;
  bool same = g_log[0].size() == g_log[1].size();
  for (size_t q = 0; same && q < g_log[0].size(); q++) {
    const Log &x = g_log[0][q], &y = g_log[1][q];
    same = x.id == y.id && x.a == y.a && x.b == y.b && x.c == y.c;
  }
  k.eq_u32(same, 1, what, i);
  if (!same && k.failed < 4) {
    for (const Log& l : g_log[0]) std::fprintf(stderr, "  exe  %u %lx %lx %lx\n", l.id, l.a, l.b, l.c);
    for (const Log& l : g_log[1]) std::fprintf(stderr, "  port %u %lx %lx %lx\n", l.id, l.a, l.b, l.c);
  }
  if (g_err) std::fprintf(stderr, "case %lu: stub check at line %d\n", i, g_errLine);
  k.eq_u32(uint32_t(g_err), 0, "stub argument checks", i);
  g_err = 0;
  return same;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"hit_pause_oracle"};
  Rng r(31);
  g_rng = &r;
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x28a42c0, (const void*)&s_find);
  e.patch_jump(0x28a4e20, (const void*)&s_activate);
  e.patch_jump(0x28a4d40, (const void*)&s_deactivate);
  e.patch_jump(0x29bd7b0, (const void*)&s_ctrl);
  e.patch_jump(0x33b27c0, (const void*)&s_reset);
  e.patch_jump(0x29ba570, (const void*)&s_destroy);
  e.patch_jump(0x29ba730, (const void*)&s_handle);
  e.patch_jump(0x2a3eea0, (const void*)&s_send);
  e.patch_jump(0x29bd860, (const void*)&s_look80);
  e.patch_jump(0x29bea20, (const void*)&s_look58);
  e.patch_jump(0x16eded0, (const void*)&s_record);
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x28a8970, (const void*)&s_actorOf);
  e.patch_jump(0xf29fe0, (const void*)&s_modifier);
  const auto oApply = o.fn<MSABI uint32_t* (*)(uint32_t*, void*, float, const float*, uint8_t)>(0x342a450);
  const auto oReapply = o.fn<MSABI void (*)(void*, float, const float*, uint8_t)>(0x342a3a0);
  const auto oTick = o.fn<MSABI void (*)(void*, float)>(0x342a220);
  const auto oEnd = o.fn<MSABI void (*)(void*)>(0x342a070);
  const auto oImpact = o.fn<MSABI void (*)(void*, uint32_t, void*)>(0xaf64e0);
  const auto oShare = o.fn<MSABI void (*)(void*, uint32_t)>(0xaf6010);
  uint8_t& disabledByte = e.ref<uint8_t>(0xc279cf1);
  uint8_t& nowByte = e.ref<uint8_t>(0xa17e880);
  uint32_t& frameCounter = e.ref<uint32_t>(0xc10e6f4);
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f};
  int counts[6] = {}, posted[6] = {}, ended[6] = {};
  int lastKind = -1;
  for (int i = 0; i < n; ++i) {
    if (lastKind >= 0) posted[lastKind] += g_postedLast > 0, ended[lastKind] += g_endedLast > 0 && g_postedLast == 0;
    RandomWorld();
    disabledByte = W.disabled;
    nowByte = W.applyNow;
    frameCounter = U();
    for (auto& l : g_log) l.clear();
    const int kind = int(r.next() % 100);
    const int c = int(r.next() % 2);
    lastKind = kind < 20 ? 0 : kind < 30 ? 1 : kind < 60 ? 2 : kind < 70 ? 3 : kind < 85 ? 4 : 5;
    if (kind < 20) {  // Apply
      counts[0]++;
      const float dur = r.chance(60) ? std::fabs(F(0.2f)) : F(0.2f);
      float vec[3] = {F(1.0f), F(1.0f), F(1.0f)};
      const uint8_t freeze = uint8_t(r.next() % 2);
      const bool actor = r.chance(90);
      uint32_t out = 0xdeadbeef;
      g_run = 0;
      oApply(&out, actor ? g_actor[c] : nullptr, dur, vec, freeze);
      g_run = 1;
      Component comp = Load(g_comp[1][c]);
      PortEnv env(c);
      if (actor) {
        Apply(comp, dur, vec, freeze != 0, env);
        Store(g_comp[1][c], comp, dur > 0.0f && !W.disabled);
      }
      const bool applied = actor && dur > 0.0f;
      k.eq_u32(out, applied ? get<uint32_t>(g_comp[0][c], 0x1c) : 0u, "0x342a450 id", uint64_t(i));
      Compare(k, "0x342a450", uint64_t(i), true, false);
    } else if (kind < 30) {  // Reapply
      counts[1]++;
      const float dur = F(0.2f);
      float vec[3] = {F(1.0f), F(1.0f), F(1.0f)};
      const uint8_t freeze = uint8_t(r.next() % 2);
      g_run = 0;
      oReapply(g_comp[0][c], dur, vec, freeze);
      g_run = 1;
      Component comp = Load(g_comp[1][c]);
      PortEnv env(c);
      Set(comp, dur, vec, freeze != 0, env);
      Store(g_comp[1][c], comp, !W.disabled);
      Compare(k, "0x342a3a0", uint64_t(i), true, false);
    } else if (kind < 60) {  // Tick
      counts[2]++;
      float dt = r.chance(40) ? dts[r.next() % 8] : F(0.05f);
      if (r.chance(25)) put<float>(g_comp[0][c], 0x60, dt), put<float>(g_comp[1][c], 0x60, dt);  // the pause ends on exactly this tick
      if (r.chance(10)) put<float>(g_comp[0][c], 0x60, std::nextafter(dt, 1.0f)), put<float>(g_comp[1][c], 0x60, std::nextafter(dt, 1.0f));
      g_run = 0;
      oTick(g_comp[0][c], dt);
      g_run = 1;
      Component comp = Load(g_comp[1][c]);
      PortEnv env(c);
      Tick(comp, dt, env);
      Store(g_comp[1][c], comp);
      Compare(k, "0x342a220", uint64_t(i), true, false);
    } else if (kind < 70) {  // End
      counts[3]++;
      g_run = 0;
      oEnd(g_comp[0][c]);
      g_run = 1;
      Component comp = Load(g_comp[1][c]);
      PortEnv env(c);
      End(comp, env);
      Store(g_comp[1][c], comp);
      Compare(k, "0x342a070", uint64_t(i), true, false);
    } else if (kind < 85) {  // 0xaf64e0
      counts[4]++;
      const uint32_t rec = uint32_t(r.next() % 12);
      void* target = W.hasTarget ? g_actor[1] : nullptr;
      g_run = 0;
      oImpact(g_mgr[0], rec, target);
      g_run = 1;
      uint8_t* m = g_mgr[1];
      ImpactInput in;
      L(kLRecord, uint64_t(0x58 + 0x158 * uint64_t(rec)));
      in.payload = W.hasPayload ? reinterpret_cast<const float*>(g_payload + 0x38) : nullptr;
      in.managerDuration = get<float>(m, 0x1174);
      in.hasTarget = target != nullptr;
      const float dur = ImpactDuration(in.payload, in.managerDuration);
      if (dur > 0.0f && in.hasTarget) {  // the move lookup 0xfbe2c0
        L(kLMove);
        in.hasDamageProps = W.hasMove;
        if (W.hasMove) {
          const uint8_t* props = (g_move[0x1b8] & 4) ? g_move + 0x138 : g_def + 0x268;
          in.skipNonBots = props[0x58] != 0, in.skipNonTargets = props[0x59] != 0;
        }
      }
      in.targetIsBot = W.bot;
      const uint32_t th = in.hasTarget ? (get<uint16_t>(g_actor[1], 8) & 0x7ffu) << 20 | (get<uint32_t>(g_actor[1], 0xc) & 0xfffffu) : 0;
      in.targetHandle = th;
      const int32_t cnt = get<int32_t>(m, 0x115c);
      for (int32_t q = 0; q < cnt; q++)
        if (get<uint32_t>(m, 0x1154 + 4 * q) == th) in.targetInTargets = true;
      in.targetNoPending = W.breakable || W.destructible;
      in.stamp = frameCounter;
      Pending pend = PendingOf(m);
      Component comp = Load(g_comp[1][0]);
      PortEnv env(0);
      const bool applied = ImpactPause(in, pend, comp, env);
      Store(g_comp[1][0], comp, applied && !W.disabled);
      PendingTo(m, pend);
      Compare(k, "0xaf64e0", uint64_t(i), true, true, 1);
    } else {  // 0xaf6010
      counts[5]++;
      g_run = 0;
      oShare(g_actor[0], W.argHandle);
      g_run = 1;
      uint8_t* m = g_mgr[1];
      if (W.mgrPresent) {
        Pending pend = PendingOf(m);
        if (pend.count != 0) {
          Component* tcomp = nullptr;
          Component tc = Load(g_comp[1][1]);
          if (W.targetResolves && W.targetHandle == W.argHandle) tcomp = &tc;
          const float heroRemaining = W.heroCompPresent ? get<float>(g_comp[1][0], 0x60) : 0.0f;
          const float mod = W.modValue;
          const float* modifier = tcomp && W.modPresent && W.modMatch ? &mod : nullptr;
          PortEnv env(1);
          const bool taken = TargetShare(pend, W.argHandle, heroRemaining, modifier, tcomp, env);
          if (tcomp) Store(g_comp[1][1], tc, taken && !W.disabled);
          PendingTo(m, pend);
        }
      }
      Compare(k, "0xaf6010", uint64_t(i), true, true, 2);
    }
  }
  std::fprintf(stderr, "cases that posted the event (a pause applied or still running): Apply %d, Reapply %d, Tick %d, 0xaf64e0 %d, 0xaf6010 %d; Ticks that ended the pause %d\n", posted[0], posted[1], posted[2], posted[4], posted[5], ended[2]);
  std::fprintf(stderr, "%d cases: %d Apply, %d Reapply, %d Tick, %d End, %d 0xaf64e0, %d 0xaf6010\n", n, counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]);
  return k.report();
}

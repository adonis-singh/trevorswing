// Oracle test of port/wamtarget (msm2/wam_target.h): runs the original HeroWAMTargetPicker functions from
// Spider-Man2.exe on random states next to the port: the fill 0xfad550, the selections 0xfaf920 (air), 0xfb1a70
// (swing kick), 0xfb12f0 (perch), 0xfb0580 (ground-to-air with 0xfb7de0), 0xfb0020 (ground), 0xfb0f90 (ground hold),
// 0xfaded0 (finisher) with the pick 0xfb44e0 and everything below it (the finisher and knock-up filter flags, the
// bias blocks, the ground reach test 0xfb7f70 over a stubbed HeroNavPositionTracker), the lock list refresh 0xfb56d0, the target pick 0xfc8320, the
// context target 0xfc97e0 and the stick update 0xfb7c80. Fake actors with the components MSM2 reads; patched to
// stubs: the handle lookups 0x28a8970 / 0x29bd7b0, the component lookups 0x29bd860 / 0x29bea20, the halo query
// 0x347f8b0, the awareness test 0xa3a0c0, Entity_WorldBounds 0x39c130, the suggested target 0xf271a0 / 0xf27050,
// HeroMeleeConfig 0x10b7370, the ranged value 0x10ddb10, the sub-location point 0xfdd950, the traversal adjustment
// 0xf31670, the finder record 0xfbe970, 0x29ba730, 0x69a2d0, 0xfc9d90, 0xfbe2c0, 0x10d2f20, 0x33ddbe0, the stick
// 0x1136cb0 / 0x1136c70, and the component vfuncs (Health, WAMTargetOnGround 0x50, the ground provider 0x58,
// MoverManager 0xc8, HeroMoverManager 0xb8). The port's World answers from the same fake objects.
// Compared bit for bit: the whole picker (0x31a8), the filter candidates and count, the returned slot, 0xfc8320's
// outputs, 0xfc97e0's context (0x54 bytes), and the logs of the argument-carrying queries.
// Usage: wamtarget_oracle [cases] [seed]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/wam_target.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wamtarget;

#define MSABI __attribute__((ms_abi))

namespace {

uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  // Mostly uniform in [a, b], sometimes a special value.
  float f(float a, float b, int specialPct = 3) {
    if (!chance(specialPct)) return uni(a, b);
    switch (next() % 7) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return chance(50) ? INFINITY : -INFINITY;
      case 4: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 5: return a;
      default: return b;
    }
  }
};

// ---- fake game objects ---------------------------------------------------------------------------------------
constexpr int kMax = 8;
constexpr uint32_t kHaloA = 0x901, kHaloB = 0x902, kOwnAware = 0x903, kFinder = 0x904;

struct Fake {
  alignas(16) uint8_t obj[0xc0];
  alignas(16) Transform xf;
  alignas(16) uint8_t wt[0x150];
  alignas(16) uint8_t holder[0x20];
  alignas(16) uint8_t prius[0xe8];
  alignas(16) uint8_t td[0x1c0];
  alignas(16) uint8_t health[0x110];
  alignas(16) uint8_t excl[0x50];
  alignas(16) uint8_t aware[0x20];
  alignas(16) uint8_t ground[0x20];
  alignas(16) uint8_t mover[0x700];
  alignas(16) uint8_t mmgr[0x20];
  alignas(16) uint8_t gprov[0x20];
  alignas(16) uint8_t wtMover[0x700];
  alignas(16) uint8_t hitReact[0x20];
  alignas(16) uint8_t combo[0x60];
  alignas(16) uint8_t volume[0x20];
  alignas(16) uint8_t knock[0x80];   // BotStateKnockUpCommunicator (+0x5c, +0x6c)
  alignas(16) uint8_t fst[0x80];     // WAMFinisherStateTracker
  bool hasKnock, hasFst, fstOk;
  float hover;                       // 0xfddd30
  bool hasXf, hasWt, hasTd, hasHealth, dead, hasExcl, hasAware, visible, hasGround, ground_, hasMover, hasMmgr,
      hasGprov, hasWtMover, hasHitReact, hitReactVal, hasCombo, hasVolume, stairsVal;
  float gprovMin;  // the ground provider answers x >= gprovMin
  float speed;
  Vec3 vdir;
  float boundsY;
  Vec3 sub[3];
  bool active;
};
Fake g_a[kMax + 1];  // [kMax] is the hero
Fake& Hero() { return g_a[kMax]; }

alignas(16) uint8_t g_tp[0x31a8];   // the original's picker
alignas(16) uint8_t g_amp[0x800];   // WAMGraphAttackPicker
alignas(16) uint8_t g_cache[0x300];
alignas(16) uint8_t g_mm[0x200];    // HeroMeleeManager (+0x138 melee target)
alignas(16) uint8_t g_sct[0x100];
alignas(16) uint8_t g_rtp[0x40];
alignas(16) uint8_t g_hmm[0x40];    // HeroMoverManager
alignas(16) uint8_t g_user[0x200];
alignas(16) uint8_t g_coll[0x40];
alignas(16) uint8_t g_input[0x40];
alignas(16) uint8_t g_ft[0x6300];    // HeroFreeRunTargeting (cache +0x240): its target handle +0x62f8 (0xfb0020)
bool g_ftHas = false;                // 0x10a1170
uint32_t g_ranged_n;
uint32_t g_ranged_h[0x80];
alignas(16) uint8_t g_cfg[0x740];
alignas(16) uint8_t g_haloA[0x60], g_haloB[0x60], g_ownAware[0x20], g_finder[0x60];
alignas(16) uint8_t g_move[0x100];
alignas(16) uint8_t g_rangedRec[0x100];
alignas(16) uint8_t g_stairs[0x10];
void* g_vtHealth[16];
void* g_vtGround[16];
void* g_vtGprov[16];
void* g_vtMmgr[32];
void* g_vtHmm[32];

// Case answers.
struct HaloList {
  int n;
  int who[0x20];
  float dist[0x20];
  uint8_t c[0x20], d[0x20];
};
HaloList g_halo[2];
bool g_hasOwnAware, g_sctHas;
uint32_t g_sctHandle;
float g_ranged;
Vec3 g_moveDir;
bool g_travChange;
Vec3 g_travDir;
bool g_finderHas[kMax + 1];
int32_t g_finderType[kMax + 1];
bool g_ownLoc;
int32_t g_ownLocType;
uint32_t g_ownHandle;
bool g_fc9d90, g_moveHas;
bool g_rangedHas;
uint32_t g_level;
// HeroNavPositionTracker (cache +0x2f0): per point i a record, its validity, a position, and the ray's answer.
alignas(16) uint8_t g_nav[0x40];
bool g_navValid[5], g_navHasPos[5], g_navHit[5], g_navNear[5];
Vec3 g_navPos[5], g_navHitPos[5];
float g_stickMag;
Vec3 g_stickDir;

// Query logs (orig, port).
struct Log {
  std::vector<uint32_t> v;
  void add(uint32_t tag, std::initializer_list<uint32_t> xs) {
    v.push_back(tag);
    for (uint32_t x : xs) v.push_back(x);
  }
};
Log g_olog, g_plog;
int g_errors;
const char* g_errWhere;

Fake* ByObj(const void* p) {
  for (auto& f : g_a)
    if ((const void*)f.obj == p) return &f;
  return nullptr;
}
template <size_t N>
Fake* ByMember(const void* p, uint8_t (Fake::*m)[N]) {
  for (auto& f : g_a)
    if ((const void*)(f.*m) == p) return &f;
  return nullptr;
}
uint32_t HandleOfFake(const Fake& f) {
  uint16_t g;
  uint32_t id;
  std::memcpy(&g, f.obj + 8, 2);
  std::memcpy(&id, f.obj + 0xc, 4);
  return uint32_t(g & 0x7ff) << 20 | (id & 0xfffff);
}
Fake* ByHandle(uint32_t h) {
  if (((h >> 20) & 0x7ff) == 0) return nullptr;
  for (auto& f : g_a)
    if (f.active && HandleOfFake(f) == h) return &f;
  return nullptr;
}
const void* Cls(uint64_t rva) { return ts::Oracle::get().exe.at(rva); }

void* CompOf(Fake& f, const void* cls) {
  if (cls == Cls(0xb2173d0)) return f.hasWt ? f.wt : nullptr;
  if (cls == Cls(0xc24ffc0)) return f.hasTd ? f.td : nullptr;
  if (cls == Cls(0xc21e6b0)) return f.hasHealth ? f.health : nullptr;
  if (cls == Cls(0xb2174c0)) return f.hasExcl ? f.excl : nullptr;
  if (cls == Cls(0xae7e600)) return f.hasAware ? f.aware : nullptr;
  if (cls == Cls(0xb2175c0)) return f.hasGround ? f.ground : nullptr;
  if (cls == Cls(0xc22b320)) return f.hasMover ? f.mover : nullptr;
  if (cls == Cls(0xc22b210)) return f.hasMmgr ? f.mmgr : nullptr;
  if (cls == Cls(0xadf08f0)) return f.hasHitReact ? f.hitReact : nullptr;
  if (cls == Cls(0xb216920)) return f.hasCombo ? f.combo : nullptr;
  if (cls == Cls(0xc20f1e0)) return f.hasVolume ? f.volume : nullptr;
  if (cls == Cls(0xae3caf0)) return f.hasKnock ? f.knock : nullptr;
  if (cls == Cls(0xb216a40)) return f.hasFst ? f.fst : nullptr;
  std::fprintf(stderr, "component lookup of ClassInfo %#lx\n", (unsigned long)((uint64_t)cls - 0x140000000ull));
  std::abort();
}

// ---- stubs -----------------------------------------------------------------------------------------------------
int g_lookups[2];
MSABI void* s_actorOf(const uint32_t* h) {
  Fake* f = ByHandle(*h);
  return f ? f->obj : nullptr;
}
MSABI void* s_findComp(uint8_t* table, const void* cls) {
  Fake* f = ByObj(table - 0x80);
  if (!f) std::abort();
  g_lookups[0]++;
  return CompOf(*f, cls);
}
MSABI void* s_findCompSlow(uint8_t* table, const void* cls) {
  Fake* f = ByObj(table - 0x58);
  if (!f) std::abort();
  g_lookups[1]++;
  return CompOf(*f, cls);
}
MSABI void* s_compOf(const uint32_t* h) {
  if (*h == kHaloA) return g_haloA;
  if (*h == kHaloB) return g_haloB;
  if (*h == kOwnAware) return g_hasOwnAware ? g_ownAware : nullptr;
  if (*h == kFinder) return g_finder;
  for (auto& f : g_a) {
    for (int k = 0; k < 2; ++k) {
      const uint32_t want = 0x500 + uint32_t(&f - g_a) * 4 + k;
      if (*h == want) return k == 0 ? (f.hasGprov ? (void*)f.gprov : nullptr) : (f.hasWtMover ? (void*)f.wtMover : nullptr);
    }
  }
  return nullptr;
}
struct HaloOut {
  void* actor;
  float dist;
  uint8_t c, d, pad[2];
};
MSABI void s_halo(uint8_t* halo, uint32_t* n, float radius, uint8_t needC, uint8_t needD, HaloOut* out, int max) {
  const int k = halo == g_haloA ? 0 : halo == g_haloB ? 1 : -1;
  if (k < 0) std::abort();
  g_olog.add(0x4a10, {uint32_t(k), fb(radius), needC, needD, uint32_t(max)});
  const HaloList& l = g_halo[k];
  *n = 0;
  std::memset(out, 0, size_t(max) * 16);
  for (int i = 0; i < l.n && i < max; ++i) {
    out[i] = {g_a[l.who[i]].obj, l.dist[i], l.c[i], l.d[i], {0, 0}};
    ++*n;
  }
}
MSABI uint8_t s_visible(void* own, void* ta, int z) {
  Fake* f = ByMember(ta, &Fake::aware);
  if (own != g_ownAware || !f || z) { g_errors++; g_errWhere = "s_visible"; }
  g_olog.add(0x5151, {uint32_t(f - g_a)});
  return f && f->visible;
}
MSABI uint8_t s_dead(void* h) { return ByMember(h, &Fake::health)->dead; }
MSABI uint8_t s_onGround(void* g) { return ByMember(g, &Fake::ground)->ground_; }
MSABI uint8_t s_gprov(void* g, float x) {
  Fake* f = ByMember(g, &Fake::gprov);
  g_olog.add(0x6909, {uint32_t(f - g_a), fb(x)});
  return x >= f->gprovMin;
}
MSABI float s_velocity(void* m, Vec3* dir) {
  Fake* f = ByMember(m, &Fake::mmgr);
  *dir = f->vdir;
  return f->speed;
}
MSABI void s_moveDir(void* m, Vec3* raw, Vec3* out, float k, uint8_t one) {
  if (m != g_hmm || k != 0.1f || one != 1) { g_errors++; g_errWhere = "s_moveDir"; }
  *raw = g_moveDir;
  *out = g_moveDir;
}
MSABI float* s_bounds(void* actor, float* out) {
  Fake* f = ByObj(actor);
  out[0] = 0.0f;
  out[1] = f->boundsY;
  out[2] = 0.0f;
  out[3] = 1.0f;
  return out;
}
MSABI uint8_t s_sctHas(void* s) {
  if (s != g_sct) { g_errors++; g_errWhere = "s_sctHas"; }
  return g_sctHas;
}
MSABI uint32_t* s_sctGet(void* s, uint32_t* tmp, uint8_t one) {
  if (s != g_sct || one != 1 || !g_sctHas) { g_errors++; g_errWhere = "s_sctGet"; }
  *tmp = g_sctHandle;
  return tmp;
}
MSABI void* s_config(void* mm) {
  if (mm != g_mm) { g_errors++; g_errWhere = "s_config"; }
  return g_cfg;
}
MSABI float s_ranged(void* p, uint32_t) {
  if (p != g_rtp) { g_errors++; g_errWhere = "s_ranged"; }
  return g_ranged;
}
MSABI Vec3* s_sub(uint8_t* wt, Vec3* out, uint32_t j) {
  Fake* f = ByMember(wt, &Fake::wt);
  g_olog.add(0x5b5b, {uint32_t(f - g_a), j});
  *out = f->sub[j];
  return out;
}
MSABI uint8_t s_traversal(void* actor, Vec3* dir, float* one, uint8_t b, float k, void* p6, void* p7) {
  if (actor != Hero().obj || *one != 1.0f || b != 1 || k != 0.7f || p6 || p7) { g_errors++; g_errWhere = "s_traversal"; }
  g_olog.add(0x7a7a, {fb(dir->x), fb(dir->y), fb(dir->z)});
  if (g_travChange) *dir = g_travDir;
  return g_travChange;
}
MSABI uint32_t* s_ownHandle(void* amp, uint32_t* out) {
  if (amp != g_amp) { g_errors++; g_errWhere = "s_ownHandle"; }
  *out = g_ownHandle;
  return out;
}
MSABI int32_t* s_finderRec(void* finder, uint32_t h) {
  if (finder != g_finder) { g_errors++; g_errWhere = "s_finderRec"; }
  if (h == g_ownHandle) return g_ownLoc ? &g_ownLocType : nullptr;
  Fake* f = ByHandle(h);
  if (!f) return nullptr;
  const int i = int(f - g_a);
  return g_finderHas[i] ? &g_finderType[i] : nullptr;
}
MSABI uint8_t s_hitReact(void* hr) { return ByMember(hr, &Fake::hitReact)->hitReactVal; }
MSABI uint8_t s_fc9d90(void* amp) {
  if (amp != g_amp) { g_errors++; g_errWhere = "s_fc9d90"; }
  return g_fc9d90;
}
MSABI void* s_move(uint32_t* h) {
  if ((uint8_t*)h != g_amp + 0x6c) { g_errors++; g_errWhere = "s_move"; }
  return g_moveHas ? g_move : nullptr;
}
MSABI void* s_rangedRec(void* c, uint32_t, int m1) {
  if (c != g_coll || m1 != -1) { g_errors++; g_errWhere = "s_rangedRec"; }
  return g_rangedHas ? g_rangedRec : nullptr;
}
MSABI void* s_stairs(void* vh, const void* cls) {
  Fake* f = ByMember(vh, &Fake::volume);
  if (cls != Cls(0xb2610c0)) { g_errors++; g_errWhere = "s_stairs"; }
  return f->stairsVal ? g_stairs : nullptr;
}
alignas(16) uint8_t g_rcoll[0x10];  // the HeroRangedTargetCollider [cache +0x128]
void* g_collActor = nullptr;       // its target this case (0x10481a0)
MSABI void* s_collTarget(void* coll, uint32_t type, uint8_t one) {
  if (coll != g_rcoll || one != 1) { g_errors++; g_errWhere = "s_collTarget"; }
  g_olog.add(0x1048, {type});
  return g_collActor;
}
MSABI uint32_t s_rangedList(void* p, uint32_t* out, uint32_t max) {
  if (p != g_rtp || max != 0x80) { g_errors++; g_errWhere = "s_rangedList"; }
  for (uint32_t i = 0; i < g_ranged_n; ++i) out[i] = g_ranged_h[i];
  return g_ranged_n;
}
MSABI void s_vaultDir(void* ft, const Vec3* d) {
  if (ft != g_ft) { g_errors++; g_errWhere = "s_vaultDir"; }
  g_olog.add(0x7d17, {fb(d->x), fb(d->y), fb(d->z)});
}
MSABI uint8_t s_fstOk(void* fst, uint32_t lvl) {
  Fake* f = ByMember(fst, &Fake::fst);
  g_olog.add(0x4580, {uint32_t(f - g_a), lvl});
  return f->fstOk;
}
MSABI uint32_t s_level(void* u) {
  if (u != g_user) { g_errors++; g_errWhere = "s_level"; }
  g_olog.add(0xfb9c, {});
  return g_level;
}
MSABI float s_hover(void* wt) { return ByMember(wt, &Fake::wt)->hover; }
MSABI void* s_navRec(void* t, uint8_t* rec, uint32_t z, uint32_t i) {
  if (t != g_nav || z || i >= 5) { g_errors++; g_errWhere = "s_navRec"; }
  std::memset(rec, 0, 0x14);
  rec[0] = uint8_t(i);
  rec[1] = g_navValid[i];
  rec[0x10] = uint8_t(0x40 + i);
  return rec;
}
MSABI uint8_t s_navValid(const uint8_t* rec) { return rec[1]; }
MSABI uint8_t s_navPos(void* t, Vec3* p, uint32_t z, uint32_t i, float k) {
  if (t != g_nav || z || i >= 5 || k != 0.25f) { g_errors++; g_errWhere = "s_navPos"; }
  g_olog.add(0x3540, {i});
  if (!g_navHasPos[i]) return 0;
  *p = g_navPos[i];
  return 1;
}
MSABI uint8_t* s_navRay(uint8_t* out, const uint8_t* ray) {
  const uint32_t i = ray[0];
  Vec3 from, to;
  std::memcpy(&from, ray + 0x14, 12);
  std::memcpy(&to, ray + 0x20, 12);
  uint32_t tail;
  std::memcpy(&tail, ray + 0x2c, 4);
  g_olog.add(0x2b7c, {i, ray[0x10], fb(from.x), fb(from.y), fb(from.z), fb(to.x), fb(to.y), fb(to.z), tail & 0xffffff});
  std::memset(out, 0, 0x34);
  out[0] = g_navHit[i];
  const Vec3 hp = g_navNear[i] ? Vec3{to.x + g_navHitPos[i].x * 0.1f, to.y + g_navHitPos[i].y * 0.1f, to.z + g_navHitPos[i].z * 0.1f}
                               : g_navHitPos[i];
  std::memcpy(out + 0x28, &hp, 12);
  return out;
}
MSABI uint8_t s_navHit(const uint8_t* res) { return res[0]; }
MSABI void* s_ftTarget(void* ft) {
  if (ft != g_ft) { g_errors++; g_errWhere = "s_ftTarget"; }
  return g_ftHas ? ft : nullptr;
}
MSABI void s_vaultTarget(void* ft, uint32_t h) {
  if (ft != g_ft) { g_errors++; g_errWhere = "s_vaultTarget"; }
  g_olog.add(0x7d18, {h});
}
MSABI float s_stickMag(void* in) {
  if (in != g_input) { g_errors++; g_errWhere = "s_stickMag"; }
  return g_stickMag;
}
MSABI Vec3* s_stickDir(void* in, Vec3* out) {
  if (in != g_input) { g_errors++; g_errWhere = "s_stickDir"; }
  *out = g_stickDir;
  return out;
}

// ---- the port's world over the same objects --------------------------------------------------------------------
struct PortWorld : World {
  Actor Hero() override { return (Actor)::Hero().obj; }
  const Transform* TransformOf(Actor a) override {
    Transform* t;
    std::memcpy(&t, (void*)a, 8);
    return t;
  }
  uint32_t HandleOf(Actor a) override { return HandleOfFake(*ByObj((void*)a)); }
  Actor ActorOf(uint32_t h) override {
    Fake* f = ByHandle(h);
    return f ? (Actor)f->obj : 0;
  }
  uint32_t Halo(int halo, float radius, bool needC, bool needD, HaloHit* out, uint32_t max) override {
    g_plog.add(0x4a10, {uint32_t(halo), fb(radius), needC, needD, max});
    const HaloList& l = g_halo[halo];
    uint32_t n = 0;
    for (int i = 0; i < l.n && i < int(max); ++i) out[n++] = {(Actor)g_a[l.who[i]].obj, l.dist[i], l.c[i], l.d[i]};
    return n;
  }
  void Info(Actor a, TargetInfo* o) override {
    Fake& f = *ByObj((void*)a);
    *o = TargetInfo{};
    o->hasWamTarget = f.hasWt;
    if (f.hasWt) {
      o->wamTarget = (uint64_t)f.wt;
      uint32_t x, y;
      std::memcpy(&x, f.wt + 0x108, 4);
      std::memcpy(&y, f.wt + 0x10c, 4);
      o->wamFlags = x | y;
      std::memcpy(&o->nearGroundHeight, f.prius + 0xb8, 4);
      std::memcpy(&o->graph, f.prius + 0x14, 8);
      if (f.wt[0x11e]) std::memcpy(&o->subLocations, f.prius + 0x70, 4);
      o->hasGroundProvider = f.hasGprov;
      o->hasWtMover = f.hasWtMover;
      std::memcpy(&o->wtMoverHeight, f.wtMover + 0x6e0, 4);
    }
    o->hasTargetData = f.hasTd;
    std::memcpy(&o->targetTypes, f.td + 0x4c, 4);
    o->targetable = f.td[0x1b6];
    o->hasHealth = f.hasHealth;
    o->dead = f.dead;
    o->healthFlags = f.health[0x100];
    o->hasExclude = f.hasExcl;
    o->excludeFinishers = f.excl[0x48];
    o->excludeCounters = f.excl[0x49];
    o->hasAwareness = f.hasAware;
    o->hasOnGround = f.hasGround;
    o->onGround = f.ground_;
    o->hasMover = f.hasMover;
    std::memcpy(&o->moverGround, f.mover + 0x6dc, 4);
    std::memcpy(&o->moverHeight, f.mover + 0x6e0, 4);
    o->hasMoverManager = f.hasMmgr;
    o->hasKnockUp = f.hasKnock;
    o->knockUpActive = f.knock[0x5c];
    std::memcpy(&o->knockUpPoint, f.knock + 0x6c, 12);
    o->hasFinisherTracker = f.hasFst;
    if (f.hasWt)
      for (int k = 0; k < 3; ++k) std::memcpy(o->bias[k], f.wt + 0x78 + 0x18 * k + 8, 16);
    o->hoverTime = f.hover;
  }
  bool Visible(Actor a) override {
    Fake* f = ByObj((void*)a);
    g_plog.add(0x5151, {uint32_t(f - g_a)});
    return f->visible;
  }
  bool HeroAwareness() override { return g_hasOwnAware; }
  bool GroundProvider(Actor a, float x) override {
    Fake* f = ByObj((void*)a);
    g_plog.add(0x6909, {uint32_t(f - g_a), fb(x)});
    return x >= f->gprovMin;
  }
  Vec3 SubLocation(Actor a, uint32_t j) override {
    Fake* f = ByObj((void*)a);
    g_plog.add(0x5b5b, {uint32_t(f - g_a), j});
    return f->sub[j];
  }
  float Velocity(Actor a, Vec3* dir) override {
    Fake* f = ByObj((void*)a);
    *dir = f->vdir;
    return f->speed;
  }
  float BoundsCenterY(Actor a) override { return ByObj((void*)a)->boundsY; }
  bool SuggestedTarget(uint32_t* h) override {
    if (g_sctHas) *h = g_sctHandle;
    return g_sctHas;
  }
  uint32_t MeleeTarget() override {
    uint32_t h;
    std::memcpy(&h, g_mm + 0x138, 4);
    return h;
  }
  Vec3 MoveDirection() override { return g_moveDir; }
  void TraversalAdjust(Vec3* dir) override {
    g_plog.add(0x7a7a, {fb(dir->x), fb(dir->y), fb(dir->z)});
    if (g_travChange) *dir = g_travDir;
  }
  uint32_t RangedTargets(uint32_t* out, uint32_t max) override {
    for (uint32_t i = 0; i < g_ranged_n && i < max; ++i) out[i] = g_ranged_h[i];
    return g_ranged_n;
  }
  Actor CollTarget(uint32_t type) override {
    g_plog.add(0x1048, {type});
    return (Actor)g_collActor;
  }
  bool FreeRunTarget(uint32_t* h) override {
    if (g_ftHas) std::memcpy(h, g_ft + 0x62f8, 4);
    return g_ftHas;
  }
  bool HasUser() override { return true; }
  uint32_t FinisherLevel() override {
    g_plog.add(0xfb9c, {});
    return g_level;
  }
  bool UserFba4d0() override { return (g_user[0x16d] & 1) && g_user[0xb8]; }
  bool FinisherAllowed(Actor a, uint32_t lvl) override {
    Fake* f = ByObj((void*)a);
    g_plog.add(0x4580, {uint32_t(f - g_a), lvl});
    return f->fstOk;
  }
  float RangedValue(uint32_t) override { return g_ranged; }
  uint32_t AttackPickerTarget() override {
    uint32_t h;
    std::memcpy(&h, g_amp + 0x64, 4);
    return h;
  }
  bool MeleeManagerHas(uint32_t h) override {
    int32_t n;
    std::memcpy(&n, g_mm + 0xfc, 4);
    for (int32_t k = 0; k < n; ++k) {
      uint32_t x;
      std::memcpy(&x, g_mm + 0x7c + 4 * k, 4);
      if (x == h) return true;
    }
    return false;
  }
  bool NavPointAt(uint32_t i, NavPoint* rec) override {
    std::memset(rec, 0, sizeof *rec);
    rec->rec[0] = uint8_t(i);
    rec->rec[1] = g_navValid[i];
    rec->rec[0x10] = uint8_t(0x40 + i);
    return g_navValid[i];
  }
  bool NavPosition(uint32_t i, Vec3* p) override {
    g_plog.add(0x3540, {i});
    if (!g_navHasPos[i]) return false;
    *p = g_navPos[i];
    return true;
  }
  bool NavRay(const NavPoint& rec, const Vec3& from, const Vec3& to, Vec3* hit) override {
    const uint32_t i = rec.rec[0];
    g_plog.add(0x2b7c, {i, rec.rec[0x10], fb(from.x), fb(from.y), fb(from.z), fb(to.x), fb(to.y), fb(to.z), 1u});
    *hit = g_navNear[i] ? Vec3{to.x + g_navHitPos[i].x * 0.1f, to.y + g_navHitPos[i].y * 0.1f, to.z + g_navHitPos[i].z * 0.1f}
                        : g_navHitPos[i];
    return g_navHit[i];
  }
};

struct PortContextWorld : ContextWorld {
  PortWorld& w;
  explicit PortContextWorld(PortWorld& pw) : w(pw) {}
  Vec3 HeroPosition() override {
    const Transform* t = w.TransformOf(w.Hero());
    if (!t) return {-1048576.0f, -1048576.0f, -1048576.0f};
    return {t->m.r[3].x, t->m.r[3].y, t->m.r[3].z};
  }
  Actor ActorOf(uint32_t h) override { return w.ActorOf(h); }
  const Transform* TransformOf(Actor a) override { return w.TransformOf(a); }
  bool Location(uint32_t h, int32_t* type) override {
    const int32_t* r = s_finderRec(g_finder, h);
    if (r) *type = *r;
    return r != nullptr;
  }
  uint32_t OwnHandle() override { return g_ownHandle; }
  bool UseOwnLocation() override { return g_amp[0xf0] & 0x20; }
  void Info(Actor a, TargetInfo* o) override { w.Info(a, o); }
  bool HitReact(Actor a) override {
    Fake* f = ByObj((void*)a);
    return f->hasHitReact && f->hitReactVal;
  }
  bool ComboTags(Actor a, uint64_t* tags) override {
    Fake* f = ByObj((void*)a);
    if (!f->hasCombo) return false;
    uint64_t x, y;
    std::memcpy(&x, f->combo + 0x48, 8);
    std::memcpy(&y, f->combo + 0x50, 8);
    *tags = x | y;
    return true;
  }
  bool MoveTags(uint32_t h, uint64_t* tags) override {
    if (!g_fc9d90 || !g_moveHas) return false;
    int32_t n;
    std::memcpy(&n, g_move + 0x68, 4);
    for (int i = 0; i < n; ++i) {
      uint32_t x;
      std::memcpy(&x, g_move + 0x60 + 4 * i, 4);
      if (x == h) {
        std::memcpy(tags, g_move + 0xc0, 8);
        return true;
      }
    }
    return false;
  }
  bool Ranged(uint32_t, uint8_t b[4]) override {
    if (!g_rangedHas) return false;
    b[0] = g_rangedRec[0x95];
    b[1] = g_rangedRec[0xb5];
    b[2] = g_rangedRec[0xd5];
    b[3] = g_rangedRec[0xf5];
    return true;
  }
  int Stairs(Actor a) override {
    Fake* f = ByObj((void*)a);
    return f->hasVolume ? f->stairsVal : -1;
  }
};

// ---- random states -----------------------------------------------------------------------------------------------
Range RandomRange(Rng& r) {
  Range g;
  g.maxXZ = r.f(2.0f, 15.0f);
  g.maxTop = r.f(0.5f, 10.0f);
  g.maxBottom = r.f(-12.0f, 0.5f);
  g.snapMin = r.f(5.0f, 180.0f);
  g.snapMax = r.f(5.0f, 180.0f);
  g.ignoreAngle = r.f(0.0f, 4.0f);
  g.ignoreSnapNoInput = r.chance(40);
  return g;
}
void PutRange(uint8_t* at, const Range& g) {  // +8..+0x20 of a HeroMeleeRangeData
  std::memcpy(at + 8, &g, 0x18);
  at[0x20] = g.ignoreSnapNoInput;
}
MeleeConfig g_c;
void RandomConfig(Rng& r) {
  std::memset(g_cfg, 0, sizeof g_cfg);
  g_c.defaultMelee = RandomRange(r);
  g_c.groundToAir = RandomRange(r);
  g_c.rageBonus = {r.f(0.0f, 3.0f), r.f(-1.0f, 1.0f), r.f(-2.0f, 0.0f)};
  g_c.venomBonus = {r.f(0.0f, 3.0f), r.f(-1.0f, 1.0f), r.f(-2.0f, 0.0f)};
  g_c.airMelee = RandomRange(r);
  g_c.airToGround = RandomRange(r);
  g_c.swingKick = RandomRange(r);
  g_c.perch = RandomRange(r);
  g_c.vault = RandomRange(r);
  g_c.distNear = r.f(0.0f, 6.0f);
  g_c.distFar = r.chance(10) ? g_c.distNear : r.f(2.0f, 15.0f);
  g_c.innerNear = r.f(0.0f, 30.0f);
  g_c.outerNear = r.f(10.0f, 90.0f);
  g_c.innerFar = r.f(0.0f, 30.0f);
  g_c.outerFar = r.f(10.0f, 90.0f);
  PutRange(g_cfg + 0x30, g_c.defaultMelee);
  PutRange(g_cfg + 0xa8, g_c.groundToAir);
  std::memcpy(g_cfg + 0x6a8, &g_c.rageBonus, 12);
  std::memcpy(g_cfg + 0x6c0, &g_c.venomBonus, 12);
  PutRange(g_cfg + 0x58, g_c.airMelee);
  PutRange(g_cfg + 0x80, g_c.airToGround);
  PutRange(g_cfg + 0xf8, g_c.swingKick);
  PutRange(g_cfg + 0x1c0, g_c.perch);
  PutRange(g_cfg + 0x120, g_c.vault);
  g_c.finisher = RandomRange(r);
  g_c.finisherAir = RandomRange(r);
  g_c.finisherAirToGround = RandomRange(r);
  g_c.finisherVenom = RandomRange(r);
  g_c.jumpToAir = RandomRange(r);
  PutRange(g_cfg + 0x1e8, g_c.finisher);
  PutRange(g_cfg + 0x210, g_c.finisherAir);
  PutRange(g_cfg + 0x238, g_c.finisherAirToGround);
  PutRange(g_cfg + 0x260, g_c.finisherVenom);
  PutRange(g_cfg + 0x288, g_c.jumpToAir);
  std::memcpy(g_cfg + 0x720, &g_c.distNear, 24);
}

Vec3 RandomDir(Rng& r) {
  if (r.chance(10)) return {0.0f, 0.0f, 0.0f};
  if (r.chance(4)) return {r.f(-1, 1, 50), r.f(-1, 1, 50), r.f(-1, 1, 50)};
  const float a = r.uni(-3.14159f, 3.14159f);
  return {std::sin(a), r.chance(80) ? 0.0f : r.f(-0.5f, 0.5f), std::cos(a)};
}

void RandomTransform(Rng& r, Transform& t, const Vec3& pos) {
  std::memset(&t, 0, sizeof t);
  const float a = r.uni(-3.14159f, 3.14159f);
  const float s = r.chance(85) ? 1.0f : r.f(-1.0f, 3.0f, 30);
  t.m.r[0] = {std::cos(a) * s, 0.0f, -std::sin(a) * s, 0.0f};
  t.m.r[1] = {r.chance(80) ? 0.0f : r.f(-0.3f, 0.3f), s, r.chance(80) ? 0.0f : r.f(-0.3f, 0.3f), 0.0f};
  t.m.r[2] = {std::sin(a) * s, 0.0f, std::cos(a) * s, 0.0f};
  t.m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  t.scale = {s, r.chance(90) ? s : r.f(-1.0f, 2.0f, 30), r.chance(90) ? s : r.f(-1.0f, 2.0f, 30)};
}

void RandomFake(Rng& r, Fake& f, int i, const Vec3& hero) {
  std::memset(f.obj, 0, sizeof f.obj);
  uint16_t gen = uint16_t(r.chance(3) ? 0 : 1 + r.u(0x7fe));
  const uint32_t id = 0x100 + uint32_t(i);
  std::memcpy(f.obj + 8, &gen, 2);
  std::memcpy(f.obj + 0xc, &id, 4);
  const int16_t hashed = r.chance(70) ? 1 : 0;
  std::memcpy(f.obj + 0x88, &hashed, 2);
  f.hasXf = r.chance(93);
  const Vec3 pos{hero.x + r.f(-14.0f, 14.0f), hero.y + r.f(-8.0f, 8.0f), hero.z + r.f(-14.0f, 14.0f)};
  RandomTransform(r, f.xf, pos);
  Transform* tp = f.hasXf ? &f.xf : nullptr;
  std::memcpy(f.obj, &tp, 8);
  f.hasWt = r.chance(80);
  std::memset(f.wt, 0, sizeof f.wt);
  void* hp = f.holder;
  const uint64_t hv = (uint64_t)hp | (r.chance(50) ? 1 : 0);
  std::memcpy(f.wt + 8, &hv, 8);
  void* pp = f.prius;
  std::memcpy(f.holder + 0x10, &pp, 8);
  const uint32_t bits[] = {0x800, 0x1000, 0x2000, 1u << 26, 8, 1u << 29, 0x40000, 0x200000};
  uint32_t fl0 = 0, fl1 = 0;
  for (uint32_t b : bits) {
    if (r.chance(25)) fl0 |= b;
    if (r.chance(10)) fl1 |= b;
  }
  if (r.chance(5)) fl0 = uint32_t(r.next());
  std::memcpy(f.wt + 0x108, &fl0, 4);
  std::memcpy(f.wt + 0x10c, &fl1, 4);
  f.wt[0x11e] = r.chance(15);
  const uint32_t nsub = r.chance(70) ? 0 : 1 + r.u(3);
  std::memcpy(f.prius + 0x70, &nsub, 4);
  const uint64_t graph = r.chance(50) ? 0 : r.next();
  std::memcpy(f.prius + 0x14, &graph, 8);
  const float ng = r.chance(30) ? r.f(-2.0f, -0.1f) : r.f(0.0f, 3.0f);
  std::memcpy(f.prius + 0xb8, &ng, 4);
  const uint32_t h70 = 0x500 + uint32_t(i) * 4, h5c = h70 + 1;
  std::memcpy(f.wt + 0x70, &h70, 4);
  std::memcpy(f.wt + 0x5c, &h5c, 4);
  f.hasGprov = r.chance(40);
  f.gprovMin = r.f(0.0f, 2.0f);
  f.hasWtMover = r.chance(50);
  const float wmh = r.f(0.0f, 3.0f);
  std::memcpy(f.wtMover + 0x6e0, &wmh, 4);
  f.hasTd = r.chance(80);
  std::memset(f.td, 0, sizeof f.td);
  const uint32_t types = r.chance(70) ? (r.chance(80) ? 2u : 1u) | (r.chance(30) ? 0x4000u : 0u) : uint32_t(r.next() & 0x24007);
  std::memcpy(f.td + 0x4c, &types, 4);
  f.td[0x1b6] = r.chance(92);
  f.hasHealth = r.chance(70);
  f.dead = r.chance(8);
  std::memset(f.health, 0, sizeof f.health);
  f.health[0x100] = r.chance(8) ? 2 : uint8_t(r.u(2) & 1);
  void* vt = g_vtHealth;
  std::memcpy(f.health, &vt, 8);
  f.hasExcl = r.chance(10);
  f.excl[0x48] = r.chance(50);
  f.excl[0x49] = r.chance(50);
  f.hasAware = r.chance(60);
  f.visible = r.chance(85);
  f.hasGround = r.chance(30);
  f.ground_ = r.chance(50);
  vt = g_vtGround;
  std::memcpy(f.ground, &vt, 8);
  f.hasMover = r.chance(60);
  const float g6dc = r.f(-1.0f, 2.0f), g6e0 = r.f(0.0f, 3.0f);
  std::memcpy(f.mover + 0x6dc, &g6dc, 4);
  std::memcpy(f.mover + 0x6e0, &g6e0, 4);
  f.hasMmgr = r.chance(60);
  vt = g_vtMmgr;
  std::memcpy(f.mmgr, &vt, 8);
  f.speed = r.f(0.0f, 12.0f);
  const float va = r.uni(-3.14159f, 3.14159f);
  f.vdir = {std::sin(va), r.f(-0.5f, 0.5f), std::cos(va)};
  vt = g_vtGprov;
  std::memcpy(f.gprov, &vt, 8);
  f.boundsY = pos.y + r.f(-1.0f, 2.0f);
  for (auto& s : f.sub) s = {pos.x + r.f(-1, 1), pos.y + r.f(0, 2), pos.z + r.f(-1, 1)};
  f.hasHitReact = r.chance(40);
  f.hitReactVal = r.chance(50);
  f.hasCombo = r.chance(40);
  for (int k = 0; k < 0x60; ++k) f.combo[k] = uint8_t(r.next());
  f.hasVolume = r.chance(40);
  f.stairsVal = r.chance(50);
  f.hasKnock = r.chance(25);
  std::memset(f.knock, 0, sizeof f.knock);
  f.knock[0x5c] = r.chance(50);
  const Vec3 kp{pos.x + r.f(-2, 2), pos.y + r.f(0, 4), pos.z + r.f(-2, 2)};
  std::memcpy(f.knock + 0x6c, &kp, 12);
  f.hasFst = r.chance(40);
  f.fstOk = r.chance(60);
  f.hover = r.f(0.0f, 6.0f);
  for (int k = 0; k < 3; ++k) {
    const float b[4] = {r.f(-2, 2), r.f(-20, 20), r.f(0, 2), r.f(0, 2)};
    std::memcpy(f.wt + 0x78 + 0x18 * k + 8, b, 16);
  }
  f.active = true;
}

int g_n;  // actors this case
void RandomWorld(Rng& r) {
  Fake& h = Hero();
  RandomFake(r, h, kMax, {0, 0, 0});
  const Vec3 hp{r.uni(-500, 500), r.uni(0, 60), r.uni(-500, 500)};
  RandomTransform(r, h.xf, hp);
  h.hasXf = r.chance(97);
  Transform* tp = h.hasXf ? &h.xf : nullptr;
  std::memcpy(h.obj, &tp, 8);
  g_n = int(r.u(kMax + 1));
  for (int i = 0; i < kMax; ++i) {
    g_a[i].active = false;
    if (i < g_n) RandomFake(r, g_a[i], i, hp);
  }
  // Sub-location candidates are added past the filter's 32 without a check (MSM2 then writes over the stack);
  // with any, at most 4 hits per halo keep both fills of the perch selection inside the filter.
  bool subs = false;
  for (int i = 0; i < g_n; ++i) {
    uint32_t ns;
    std::memcpy(&ns, g_a[i].prius + 0x70, 4);
    subs |= g_a[i].hasWt && g_a[i].wt[0x11e] && ns;
  }
  for (auto& l : g_halo) {
    l.n = g_n ? int(r.u(uint32_t(std::min(subs ? 5 : 0x22, g_n * 3)))) : 0;
    for (int k = 0; k < l.n; ++k) {
      l.who[k] = int(r.u(uint32_t(g_n)));
      l.dist[k] = r.uni(0, 20);
      l.c[k] = 1;
      l.d[k] = uint8_t(r.u(2));
    }
    if (r.chance(20) && g_n) {  // usually distinct
      for (int k = 0; k < l.n && k < g_n; ++k) l.who[k] = k;
      l.n = std::min(l.n, g_n);
    }
  }
  g_hasOwnAware = r.chance(70);
  g_sctHas = r.chance(30);
  g_sctHandle = g_n && r.chance(80) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
  g_ranged = r.f(0.0f, 1.5f);
  g_moveDir = {r.f(-3, 3), r.f(-1, 1), r.f(-3, 3)};
  g_travChange = r.chance(15);
  g_travDir = RandomDir(r);
  const uint32_t mt = g_n && r.chance(40) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
  std::memcpy(g_mm + 0x138, &mt, 4);
  g_level = r.u(4);
  g_user[0x16d] = uint8_t(r.next());
  g_user[0xb8] = r.chance(30);
  const int32_t mn = r.chance(60) ? 0 : int32_t(r.u(4));
  std::memcpy(g_mm + 0xfc, &mn, 4);
  for (int k = 0; k < 4; ++k) {
    const uint32_t h = g_n && r.chance(70) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
    std::memcpy(g_mm + 0x7c + 4 * k, &h, 4);
  }
  const uint32_t ah = g_n && r.chance(40) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : (r.chance(50) ? 0 : uint32_t(r.next()));
  std::memcpy(g_amp + 0x64, &ah, 4);
  const Vec3 hp3{h.xf.m.r[3].x, h.xf.m.r[3].y, h.xf.m.r[3].z};
  for (int k = 0; k < 5; ++k) {
    g_navValid[k] = r.chance(60);
    g_navHasPos[k] = r.chance(80);
    g_navPos[k] = {hp3.x + r.f(-1.2f, 1.2f), hp3.y + r.f(-0.5f, 0.5f), hp3.z + r.f(-1.2f, 1.2f)};
    g_navHit[k] = r.chance(50);
    g_navNear[k] = r.chance(50);
    g_navHitPos[k] = g_navNear[k] ? Vec3{r.f(-6, 6), r.f(-6, 6), r.f(-6, 6)}
                                  : Vec3{hp3.x + r.f(-8, 8), hp3.y + r.f(-2, 2), hp3.z + r.f(-8, 8)};
  }
}

// The picker (identical bytes for both sides; the port's Picker is the same layout).
void RandomPicker(Rng& r, uint8_t* tp) {
  for (size_t k = 0; k < 0x31a8; k += 8) {
    const uint64_t v = r.next();
    std::memcpy(tp + k, &v, 8);
  }
  Picker& p = *reinterpret_cast<Picker*>(tp);
  void* hero = Hero().obj;
  std::memcpy(tp + 0x10, &hero, 8);
  void* cache = g_cache;
  std::memcpy(tp + 0x48, &cache, 8);
  const uint32_t ha = kHaloA, hb = kHaloB, ow = kOwnAware;
  std::memcpy(tp + 0x50, &ha, 4);
  std::memcpy(tp + 0x54, &hb, 4);
  std::memcpy(tp + 0x58, &ow, 4);
  p.stickDir = RandomDir(r);
  p.flags = uint8_t(r.next());
  p.excluded = g_n && r.chance(20) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
  p.ring = r.u(16);
  for (auto& s : p.slots) {
    s.gen = r.chance(5) ? 0x0fffffffu : r.u(0x10000);
    s.best = r.u(0x40);
    s.bestScore = r.f(-2, 4);
    s.count = r.u(33);
  }
  p.fallback = r.u(4);
  p.fallbackActor = g_n && r.chance(70) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
  p.fallbackPoint = r.chance(20) ? Vec3{0, 0, 0}
                                 : Vec3{Hero().xf.m.r[3].x + r.f(-6, 6), Hero().xf.m.r[3].y + r.f(-3, 3),
                                        Hero().xf.m.r[3].z + r.f(-6, 6)};
  p.aimMode = r.u(7);
  p.aimActor = g_n && r.chance(70) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
  p.aimDir = RandomDir(r);
}

// gs: the TEB whose TLS slot +0x160 (thread epoch of the static guards) is past every guard.
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  const uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

void install(ts::Oracle& o) {
  auto& e = o.exe;
  e.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  e.patch_jump(0x28a8970, (const void*)&s_actorOf);
  e.patch_jump(0x29bd860, (const void*)&s_findComp);
  e.patch_jump(0x29bea20, (const void*)&s_findCompSlow);
  e.patch_jump(0x29bd7b0, (const void*)&s_compOf);
  e.patch_jump(0x347f8b0, (const void*)&s_halo);
  e.patch_jump(0xa3a0c0, (const void*)&s_visible);
  e.patch_jump(0x39c130, (const void*)&s_bounds);
  e.patch_jump(0xf271a0, (const void*)&s_sctHas);
  e.patch_jump(0xf27050, (const void*)&s_sctGet);
  e.patch_jump(0x10b7370, (const void*)&s_config);
  e.patch_jump(0x10ddb10, (const void*)&s_ranged);
  e.patch_jump(0xfdd950, (const void*)&s_sub);
  e.patch_jump(0xf31670, (const void*)&s_traversal);
  e.patch_jump(0x29ba730, (const void*)&s_ownHandle);
  e.patch_jump(0xfbe970, (const void*)&s_finderRec);
  e.patch_jump(0x69a2d0, (const void*)&s_hitReact);
  e.patch_jump(0xfc9d90, (const void*)&s_fc9d90);
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x10d2f20, (const void*)&s_rangedRec);
  e.patch_jump(0x33ddbe0, (const void*)&s_stairs);
  e.patch_jump(0x1136cb0, (const void*)&s_stickMag);
  e.patch_jump(0x1136c70, (const void*)&s_stickDir);
  e.patch_jump(0x10dd760, (const void*)&s_rangedList);
  e.patch_jump(0x10481a0, (const void*)&s_collTarget);
  e.patch_jump(0x10a42a0, (const void*)&s_vaultDir);
  e.patch_jump(0x10a42c0, (const void*)&s_vaultTarget);
  e.patch_jump(0x10a1170, (const void*)&s_ftTarget);
  e.patch_jump(0xfc4580, (const void*)&s_fstOk);
  e.patch_jump(0xfb9c00, (const void*)&s_level);
  e.patch_jump(0xfddd30, (const void*)&s_hover);
  e.patch_jump(0x3549420, (const void*)&s_navRec);
  e.patch_jump(0x2b7afe0, (const void*)&s_navValid);
  e.patch_jump(0x3549040, (const void*)&s_navPos);
  e.patch_jump(0x2b7c970, (const void*)&s_navRay);
  e.patch_jump(0x2b7aeb0, (const void*)&s_navHit);
  g_vtHealth[0x50 / 8] = (void*)&s_dead;
  g_vtGround[0x50 / 8] = (void*)&s_onGround;
  g_vtGprov[0x58 / 8] = (void*)&s_gprov;
  g_vtMmgr[0xc8 / 8] = (void*)&s_velocity;
  g_vtHmm[0xb8 / 8] = (void*)&s_moveDir;
  void* vt = g_vtHmm;
  std::memcpy(g_hmm, &vt, 8);
  // The object-less position (0xac3cc60), set by a dynamic initializer the image does not run.
  e.ref<Vec3>(0xac3cc60) = Vec3{-1048576.0f, -1048576.0f, -1048576.0f};
  auto put = [](size_t off, void* p) { std::memcpy(g_cache + off, &p, 8); };
  put(0x178, g_mm);
  put(0x1a8, g_sct);
  put(0x138, g_rtp);
  put(0x128, g_rcoll);
  put(0xf0, g_hmm);
  put(0x1e8, g_tp);
  put(0x1f0, g_user);
  put(0x130, g_coll);
  put(0xb8, g_input);
  put(0x240, g_ft);
  put(0x208, g_amp);
  put(0x2f0, g_nav);
}

// The selection functions build their filter on the stack and never initialize its +0xc4 (the ground reach test
// switch the ground selections set to 1); MSM2 reads whatever was there. The originals run on a zeroed stack, as the
// port takes it (0: no reach test).
__attribute__((noinline)) void ScrubStack() {
  volatile uint8_t buf[0x10000];
  for (size_t k = 0; k < sizeof buf; ++k) buf[k] = 0;
}

void dump(const char* what, const uint8_t* a, const uint8_t* b, size_t n) {
  int shown = 0;
  for (size_t k = 0; k < n; k += 4)
    if (std::memcmp(a + k, b + k, 4) && shown++ < 12)
      std::fprintf(stderr, "  %s +0x%04zx orig %08x port %08x\n", what, k, *(const uint32_t*)(a + k),
                   *(const uint32_t*)(b + k));
}

enum Fn { kFill, kAir, kKick, kPerch, kPick, kContext, kStick, kScore, kList1, kList2, kList3, kVault, kGraph, kGroundAir,
          kGround, kHold, kFinisher, kRefresh, kReach, kFns };
const char* kFnNames[] = {"fill 0xfad550", "air 0xfaf920", "swing kick 0xfb1a70", "perch 0xfb12f0",
                          "target pick 0xfc8320", "context 0xfc97e0", "stick 0xfb7c80", "pick 0xfb44e0",
                          "list 0xfb2930", "list 0xfb3600", "list 0xfb31c0", "vault 0xfada70", "graph 0xfddd50",
                          "ground-to-air 0xfb0580", "ground 0xfb0020", "ground hold 0xfb0f90", "finisher 0xfaded0",
                          "refresh 0xfb56d0", "reach 0xfb7f70"};

// A result slot for the lists: entries of the case's actors (some repeated) near the hero, some scores negative.
uint32_t ListSlot(Rng& r, Picker& p) {
  const uint32_t si = r.u(16);
  Slot& s = p.slots[si];
  s.count = r.chance(10) ? r.u(2) : 2 + r.u(31);
  s.best = r.chance(8) ? 0x20 + r.u(4) : (s.count ? r.u(s.count) : 0);
  const Vec3 h{Hero().xf.m.r[3].x, Hero().xf.m.r[3].y, Hero().xf.m.r[3].z};
  for (uint32_t k = 0; k < s.count; ++k) {
    Entry& e = s.entries[k];
    e.handle = g_n && r.chance(85) ? HandleOfFake(g_a[r.u(uint32_t(g_n))])
                                   : (r.chance(50) ? uint32_t(r.u(8)) << 20 | r.u(0x100) : uint32_t(r.next()));
    e.score = r.chance(15) ? r.f(-2.0f, -0.01f) : r.f(0.0f, 4.0f);
    const float spread = r.chance(50) ? 3.0f : 12.0f;
    e.point = {h.x + r.f(-spread, spread), h.y + r.f(-spread / 2, spread / 2), h.z + r.f(-spread, spread)};
  }
  const uint32_t gen = s.gen;
  return r.chance(8) ? ((gen + 1) << 4 | si) : (gen << 4 | si);
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  thread_setup();
  install(o);
  using FilterCtor = MSABI void* (*)(void*);
  using FillFn = MSABI void (*)(void*, uint32_t, void*, uint32_t, uint8_t);
  using SelFn = MSABI void* (*)(void*, const Vec3*, void*, uint8_t);
  using PickFn = MSABI void* (*)(void*, uint32_t*, Vec3*, uint32_t*, uint8_t*, void*, Vec3*, void*);
  using CtxFn = MSABI void (*)(void*, void*, void*);
  using StickFn = MSABI void (*)(void*);
  using CorePickFn = MSABI void* (*)(void*, void*, const Vec3*);
  const auto oCorePick = o.fn<CorePickFn>(0xfb44e0);
  const auto oCtor = o.fn<FilterCtor>(0xfacd70);
  const auto oFill = o.fn<FillFn>(0xfad550);
  const SelFn oSel[3] = {o.fn<SelFn>(0xfaf920), o.fn<SelFn>(0xfb1a70), o.fn<SelFn>(0xfb12f0)};
  const auto oPick = o.fn<PickFn>(0xfc8320);
  const auto oCtx = o.fn<CtxFn>(0xfc97e0);
  const auto oStick = o.fn<StickFn>(0xfb7c80);
  PortWorld pw;
  PortContextWorld pcw(pw);
  long cases[kFns] = {}, bad[kFns] = {}, totalBad = 0, picked = 0, slots = 0, cands = 0, thrown = 0;
  alignas(16) static uint8_t ptp[0x31a8];
  alignas(16) static uint8_t ofilter[0x3d0];
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    RandomConfig(r);
    RandomPicker(r, g_tp);
    std::memcpy(ptp, g_tp, sizeof ptp);
    Picker& pp = *reinterpret_cast<Picker*>(ptp);
    g_olog.v.clear();
    g_plog.v.clear();
    g_errors = 0;
    const Fn fn = Fn(r.u(kFns));
    std::string why;
    try {
      switch (fn) {
        case kFill: {
          oCtor(ofilter);
          Filter pf{};
          pf.leadTime = 0.4f;
          const int nr = 1 + int(r.u(3));
          std::memcpy(ofilter + 0x98, &nr, 4);
          uint64_t vt0;
          std::memcpy(&vt0, ofilter + 0x20, 8);
          for (int k = 0; k < nr; ++k) {
            const Range g = RandomRange(r);
            std::memcpy(ofilter + 0x20 + 0x28 * k, &vt0, 8);
            PutRange(ofilter + 0x20 + 0x28 * k, g);
            pf.ranges[k] = g;
          }
          pf.rangeCount = nr;
          bool subs = false;
          for (int k = 0; k < g_n; ++k) {
            uint32_t ns;
            std::memcpy(&ns, g_a[k].prius + 0x70, 4);
            subs |= g_a[k].hasWt && g_a[k].wt[0x11e] && ns;
          }
          const uint32_t prior = r.chance(70) || subs ? 0 : r.u(32);
          std::memcpy(ofilter + 0x3c8, &prior, 4);
          for (uint32_t k = 0; k < 32; ++k) ofilter[0xc8 + 0x18 * k + 8] = uint8_t(r.next() & 0x0e);
          pf.count = prior;
          for (uint32_t k = 0; k < 32; ++k) pf.cands[k].flags = ofilter[0xc8 + 0x18 * k + 8];
          const int halo = int(r.u(2));
          const uint32_t mask = r.chance(50) ? 0 : (r.chance(70) ? 0x4000u : uint32_t(r.next() & 0x4007));
          const uint8_t idx = uint8_t(r.u(3));
          ScrubStack();
          oFill(g_tp, halo ? kHaloB : kHaloA, ofilter, mask, idx);
          Fill(pf, halo, mask, idx, pw);
          uint32_t ocount;
          std::memcpy(&ocount, ofilter + 0x3c8, 4);
          if (ocount != pf.count) why += " count";
          for (uint32_t k = 0; k < std::min(ocount, 32u); ++k) {
            const uint8_t* c = ofilter + 0xc8 + 0x18 * k;
            uint64_t a;
            std::memcpy(&a, c, 8);
            if (a != pf.cands[k].actor || c[8] != pf.cands[k].flags || c[9] != pf.cands[k].rangeIndex ||
                std::memcmp(c + 0xc, &pf.cands[k].point, 12))
              why += " cand";
          }
          cands += pf.count;
          break;
        }
        case kAir:
        case kKick:
        case kPerch: {
          const Vec3 dir = RandomDir(r);
          void* lock = g_n && r.chance(10) ? g_a[r.u(uint32_t(g_n))].obj : nullptr;
          const uint8_t bypass = r.chance(50);
          ScrubStack();
          void* os = oSel[fn - kAir](g_tp, &dir, lock, bypass);
          Slot* ps = fn == kAir    ? SelectAir(pp, dir, (Actor)lock, bypass, g_c, pw)
                     : fn == kKick ? SelectSwingKick(pp, dir, (Actor)lock, bypass, g_c, pw)
                                   : SelectPerch(pp, dir, (Actor)lock, bypass, g_c, pw);
          const long oi = os ? ((uint8_t*)os - g_tp) : -1, pi = ps ? ((uint8_t*)ps - ptp) : -1;
          if (oi != pi) why += " slot";
          picked += os != nullptr;
          break;
        }
        case kGroundAir:
        case kHold:
        case kFinisher: {
          const Vec3 dir = RandomDir(r);
          void* lock = g_n && r.chance(10) ? g_a[r.u(uint32_t(g_n))].obj : nullptr;
          const uint8_t bypass = r.chance(50);
          const uint32_t uflags = uint32_t(r.next()) & 0x20004;
          std::memcpy(g_user + 0xec, &uflags, 4);
          const uint64_t rva = fn == kGroundAir ? 0xfb0580 : fn == kHold ? 0xfb0f90 : 0xfaded0;
          ScrubStack();
          void* os = o.fn<SelFn>(rva)(g_tp, &dir, lock, bypass);
          Slot* ps = fn == kGroundAir ? SelectGroundToAir(pp, dir, (Actor)lock, bypass, g_c, pw)
                     : fn == kHold    ? SelectGroundHold(pp, dir, (Actor)lock, bypass, g_c, pw)
                                      : SelectFinisher(pp, dir, (Actor)lock, bypass, uflags & 4, uflags & 0x20000, g_c, pw);
          const long oi = os ? ((uint8_t*)os - g_tp) : -1, pi = ps ? ((uint8_t*)ps - ptp) : -1;
          if (oi != pi) why += " slot";
          picked += os != nullptr;
          break;
        }
        case kRefresh: {
          const uint32_t id = ListSlot(r, pp);
          std::memcpy(g_tp, ptp, sizeof ptp);
          uint8_t list[12];
          const int32_t ln = int32_t(r.u(3));
          for (int k = 0; k < 2; ++k) {
            const Slot& sl = pp.slots[id & 0xf];
            const uint32_t h = sl.count && r.chance(70) ? sl.entries[r.u(sl.count)].handle : uint32_t(r.next());
            std::memcpy(list + 4 * k, &h, 4);
          }
          std::memcpy(list + 8, &ln, 4);
          using RefFn = MSABI void* (*)(void*, void*, uint32_t);
          void* os = o.fn<RefFn>(0xfb56d0)(g_tp, list, id);
          Slot* ps = RefreshSlot(pp, reinterpret_cast<const uint32_t*>(list), ln, id);
          const long oi = os ? ((uint8_t*)os - g_tp) : -1, pi = ps ? ((uint8_t*)ps - ptp) : -1;
          if (oi != pi) why += " slot";
          break;
        }
        case kReach: {
          if (!g_n) break;
          Fake& f = g_a[r.u(uint32_t(g_n))];
          oCtor(ofilter);
          Filter pf{};
          const Vec3 org{Hero().xf.m.r[3].x + r.f(-0.5f, 0.5f), Hero().xf.m.r[3].y, Hero().xf.m.r[3].z + r.f(-0.5f, 0.5f)};
          std::memcpy(ofilter, &org, 12);
          pf.origin = org;
          using ReachFn = MSABI uint8_t (*)(void*, void*, void*, void*);
          Vec3 P{};
          const bool oret = o.fn<ReachFn>(0xfb7f70)(g_tp, ofilter, f.obj, &P) & 1;
          const bool pret = ReachTest(pf, (Actor)f.obj, pw);
          if (oret != pret) why += " return";
          picked += oret;
          break;
        }
        case kGround: {
          const Vec3 dir = RandomDir(r);
          void* lock = g_n && r.chance(10) ? g_a[r.u(uint32_t(g_n))].obj : nullptr;
          const uint8_t bypass = r.chance(50);
          g_ftHas = r.chance(40);
          const uint32_t fth = g_n && r.chance(80) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
          std::memcpy(g_ft + 0x62f8, &fth, 4);
          ScrubStack();
          void* os = o.fn<SelFn>(0xfb0020)(g_tp, &dir, lock, bypass);
          Slot* ps = SelectGround(pp, dir, (Actor)lock, bypass, g_c, pw);
          const long oi = os ? ((uint8_t*)os - g_tp) : -1, pi = ps ? ((uint8_t*)ps - ptp) : -1;
          if (oi != pi) why += " slot";
          picked += os != nullptr;
          break;
        }
        case kPick: {
          alignas(16) uint8_t q[0x40];
          for (auto& b : q) b = uint8_t(r.next());
          const Vec3 qd = RandomDir(r);
          int32_t kind = r.chance(40) ? 1 : r.chance(40) ? 3 : r.chance(40) ? 6 : int32_t(r.u(7));
          int32_t type = r.chance(45) ? 1 : r.chance(30) ? 5 : r.chance(30) ? 8 : r.chance(40) ? (r.chance(34) ? 2 : r.chance(50) ? 3 : 9) : 0;
          g_collActor = g_n && r.chance(70) ? g_a[r.u(uint32_t(g_n))].obj : nullptr;
          uint32_t uflags = uint32_t(r.next());
          // The WAMUser's lock list (+0x140, count +0x148) and its result id (+0x164).
          const uint32_t uid = ListSlot(r, pp);
          std::memcpy(g_tp, ptp, sizeof ptp);
          const int32_t uln = r.chance(50) ? 0 : int32_t(1 + r.u(2));
          uint32_t ul[2];
          for (auto& h : ul) h = g_n && r.chance(70) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
          std::memcpy(g_user + 0x140, ul, 8);
          std::memcpy(g_user + 0x148, &uln, 4);
          std::memcpy(g_user + 0x164, &uid, 4);
          const uint32_t qf = r.chance(30) ? 0x1000u : uint32_t(r.next() & ~0x1000u & 0xffff);
          std::memcpy(q + 4, &qd, 12);
          std::memcpy(q + 0x14, &kind, 4);
          std::memcpy(q + 0x20, &type, 4);
          std::memcpy(q + 0x2c, &qf, 4);
          std::memcpy(g_user + 0xec, &uflags, 4);
          // The attack picker: lock list and lock handle.
          std::memset(g_amp, 0, sizeof g_amp);
          void* hero = Hero().obj;
          std::memcpy(g_amp + 0x10, &hero, 8);
          void* cache = g_cache;
          std::memcpy(g_amp + 0x48, &cache, 8);
          LockEntry locks[1];
          const int nl = int(r.u(2));  // amp +0x78c holds one entry, its count is +0x798
          for (int k = 0; k < nl; ++k) {
            locks[k] = {g_n && r.chance(70) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next()),
                        r.chance(50) ? type : int32_t(r.u(9)), r.chance(50) ? kind : int32_t(r.u(5))};
            std::memcpy(g_amp + 0x78c + 12 * k, &locks[k], 12);
          }
          std::memcpy(g_amp + 0x798, &nl, 4);
          const uint32_t lh = g_n && r.chance(60) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
          std::memcpy(g_amp + 0x64, &lh, 4);
          void* ov = g_n && r.chance(10) ? g_a[r.u(uint32_t(g_n))].obj : nullptr;
          uint32_t oh = 0xdeadbeef, oid = 0xdeadbeef;
          uint8_t ofl = 0xee;
          Vec3 od{1e9f, 1e9f, 1e9f}, opt{7e9f, 7e9f, 7e9f};
          ScrubStack();
          oPick(g_amp, &oh, &od, &oid, &ofl, q, &opt, ov);
          AttackPickerView av{lh, locks, nl, uflags, ul, uln, uid};
          Query pq{qd, kind, type, qf};
          const PickResult pr = TargetPick(av, pp, pq, (Actor)ov, g_c, pw);
          if (oh != pr.handle) why += " handle";
          char dbg[256];
          std::snprintf(dbg, sizeof dbg, " [type %d kind %d qf %x locks %d lh %x ov %d qd %08x %08x %08x]", type, kind,
                        qf, nl, lh, ov != nullptr, fb(qd.x), fb(qd.y), fb(qd.z));
          if (oh != pr.handle || std::memcmp(&od, &pr.dir, 12)) why += dbg;
          if (std::memcmp(&od, &pr.dir, 12)) why += " dir";
          if (oid != pr.resultId) why += " id";
          if (ofl != pr.flags) why += " flags";
          const Vec3 unset{7e9f, 7e9f, 7e9f};
          const bool owrote = std::memcmp(&opt, &unset, 12) != 0;
          if (owrote != pr.hasPoint || (owrote && std::memcmp(&opt, &pr.point, 12))) why += " point";
          picked += oh != 0;
          break;
        }
        case kContext: {
          alignas(16) uint8_t ot[0x60], q[0x40];
          for (auto& b : ot) b = uint8_t(r.next());
          for (auto& b : q) b = uint8_t(r.next());
          TargetContext pt;
          std::memcpy(&pt, ot, sizeof pt);
          uint32_t h = g_n && r.chance(85) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
          std::memcpy(q, &h, 4);
          const Vec3 pt3{Hero().xf.m.r[3].x + r.f(-10, 10), Hero().xf.m.r[3].y + r.f(-5, 5),
                         Hero().xf.m.r[3].z + r.f(-10, 10)};
          std::memcpy(q + 0x30, &pt3, 12);
          std::memset(g_amp, 0, sizeof g_amp);
          void* hero = Hero().obj;
          std::memcpy(g_amp + 0x10, &hero, 8);
          void* cache = g_cache;
          std::memcpy(g_amp + 0x48, &cache, 8);
          const uint32_t fh = kFinder;
          std::memcpy(g_amp + 0x50, &fh, 4);
          g_amp[0xf0] = uint8_t(r.next());
          for (int k = 0; k <= kMax; ++k) {
            g_finderHas[k] = r.chance(60);
            g_finderType[k] = int32_t(r.u(6));
          }
          g_ownLoc = r.chance(50);
          g_ownLocType = int32_t(r.u(6));
          g_ownHandle = uint32_t(r.next());
          g_fc9d90 = r.chance(50);
          g_moveHas = r.chance(70);
          for (auto& b : g_move) b = uint8_t(r.next());
          const int32_t mn = int32_t(r.u(3));
          std::memcpy(g_move + 0x68, &mn, 4);
          if (r.chance(50)) std::memcpy(g_move + 0x60 + 4 * r.u(2), &h, 4);
          g_rangedHas = r.chance(50);
          for (auto& b : g_rangedRec) b = uint8_t(r.chance(50) ? 0 : r.next());
          ScrubStack();
          oCtx(g_amp, ot, q);
          ContextQuery cq;
          std::memcpy(&cq.handle, q, 4);
          std::memcpy(&cq.resultId, q + 0x24, 4);
          cq.entryFlags = q[0x28];
          std::memcpy(&cq.point, q + 0x30, 12);
          FillContext(pt, cq, pcw);
          if (std::memcmp(ot, &pt, 0x54)) {
            why += " context";
            if (totalBad < 10) dump("context", ot, (const uint8_t*)&pt, 0x54);
          }
          break;
        }
        case kStick: {
          g_stickMag = r.f(-1.0f, 1.0f, 10);
          g_stickDir = RandomDir(r);
          ScrubStack();
          oStick(g_tp);
          UpdateStick(pp, g_stickMag, g_stickDir);
          break;
        }
        case kScore: {
          // The pick on a filter with any flags but 0x40 / 0x80 (finisher, knock-up: not ported) and every range:
          // the flag combinations the ported selections never build (0x8 / 0x10 / 0x20 leads, 0x4000, ...).
          oCtor(ofilter);
          Filter pf{};
          pf.leadTime = r.f(0.0f, 0.6f);
          std::memcpy(ofilter + 0x18, &pf.leadTime, 4);
          const int nr = 1 + int(r.u(3));
          std::memcpy(ofilter + 0x98, &nr, 4);
          uint64_t vt0;
          std::memcpy(&vt0, ofilter + 0x20, 8);
          for (int k = 0; k < nr; ++k) {
            const Range g = RandomRange(r);
            std::memcpy(ofilter + 0x20 + 0x28 * k, &vt0, 8);
            PutRange(ofilter + 0x20 + 0x28 * k, g);
            pf.ranges[k] = g;
          }
          pf.rangeCount = nr;
          pf.flags = uint32_t(r.next()) & 0x7fff;
          std::memcpy(ofilter + 0xa0, &pf.flags, 4);
          pf.reachTest = r.chance(40);
          ofilter[0xc4] = pf.reachTest;
          pf.key = r.chance(40) ? -1 : int32_t(r.u(5)) - 1;
          std::memcpy(ofilter + 0xc0, &pf.key, 4);
          const uint8_t idx = uint8_t(r.u(uint32_t(nr)));
          oFill(g_tp, kHaloA, ofilter, 0, idx);
          if (r.chance(30)) oFill(g_tp, kHaloB, ofilter, 0x4000, uint8_t(r.u(uint32_t(nr))));
          std::memcpy(&pf.count, ofilter + 0x3c8, 4);
          for (uint32_t k = 0; k < pf.count; ++k) std::memcpy(&pf.cands[k], ofilter + 0xc8 + 0x18 * k, 0x18);
          g_olog.v.clear();
          const Vec3 dir = RandomDir(r);
          ScrubStack();
          void* os = oCorePick(g_tp, ofilter, &dir);
          Slot* ps = Pick(pp, pf, dir, g_c, pw);
          const long oi = os ? ((uint8_t*)os - g_tp) : -1, pi = ps ? ((uint8_t*)ps - ptp) : -1;
          if (oi != pi) why += " slot";
          picked += os != nullptr;
          break;
        }
        case kList1:
        case kList2:
        case kList3: {
          const uint32_t id = ListSlot(r, pp);
          std::memcpy(g_tp, ptp, sizeof ptp);
          TargetList ol{}, pl{};
          ol.count = int32_t(r.u(3));
          for (auto& x : ol.handles) x = uint32_t(r.next());
          pl = ol;
          using ListFn = MSABI uint8_t (*)(void*, TargetList*, uint32_t);
          const uint64_t rva = fn == kList1 ? 0xfb2930 : fn == kList2 ? 0xfb3600 : 0xfb31c0;
          ScrubStack();
          const bool oret = o.fn<ListFn>(rva)(g_tp, &ol, id) & 1;
          const bool pret = fn == kList1 ? TargetList1(pp, id, pl, pw) : fn == kList2 ? TargetList2(pp, id, pl, pw)
                                                                                     : TargetList3(pp, id, pl, pw);
          if (oret != pret) why += " return";
          if (std::memcmp(&ol, &pl, sizeof ol)) why += " list";
          picked += oret;
          break;
        }
        case kVault: {
          g_ranged_n = r.chance(15) ? 0 : r.u(40);
          for (uint32_t k = 0; k < g_ranged_n; ++k)
            g_ranged_h[k] = g_n && r.chance(85) ? HandleOfFake(g_a[r.u(uint32_t(g_n))]) : uint32_t(r.next());
          ScrubStack();
          o.fn<StickFn>(0xfada70)(g_tp);
          const VaultResult vr = VaultPick(pp, g_c, pw);
          if (vr.hasTarget) g_plog.add(0x7d18, {vr.handle});
          else g_plog.add(0x7d17, {fb(vr.dir.x), fb(vr.dir.y), fb(vr.dir.z)});
          picked += vr.hasTarget;
          break;
        }
        case kGraph: {
          if (!g_n) break;
          Fake& f = g_a[r.u(uint32_t(g_n))];
          if (!f.hasWt) break;
          uint64_t og = 0;
          using GraphFn = MSABI uint64_t* (*)(void*, uint64_t*);
          o.fn<GraphFn>(0xfddd50)(f.wt, &og);
          TargetInfo ti;
          pw.Info((Actor)f.obj, &ti);
          if (og != TargetGraph(ti)) why += " graph";
          break;
        }
        default: std::abort();
      }
    } catch (const std::exception& ex) {
      why += std::string(" threw: ") + ex.what();
      thrown++;
    }
    cases[fn]++;
    if (std::memcmp(g_tp, ptp, sizeof ptp)) why += " picker";
    if (g_olog.v != g_plog.v) why += " log";
    if (g_errors) why += std::string(" calls:") + g_errWhere;
    if (!why.empty()) {
      bad[fn]++;
      if (++totalBad <= 10) {
        std::fprintf(stderr, "case %ld %s:%s\n", i, kFnNames[fn], why.c_str());
        dump("picker", g_tp, ptp, sizeof ptp);
        for (size_t k = 0; k < std::max(g_olog.v.size(), g_plog.v.size()); ++k) {
          const uint32_t a = k < g_olog.v.size() ? g_olog.v[k] : 0, b = k < g_plog.v.size() ? g_plog.v[k] : 0;
          if (a != b) std::fprintf(stderr, "  log[%zu] orig %08x port %08x\n", k, a, b);
        }
      }
    }
  }
  for (int f = 0; f < kFns; ++f) std::printf("  %-24s %9ld cases %ld mismatches\n", kFnNames[f], cases[f], bad[f]);
  std::printf("wamtarget_oracle: %ld cases, %ld mismatches; %ld picks with a target, %ld candidates filled, %ld "
              "threw; component lookups %d hashed %d listed\n",
              n, totalBad, picked, cands, thrown, g_lookups[0], g_lookups[1]);
  (void)slots;
  return totalBad ? 1 : 0;
}

// Oracle test of the web-line rope update 0xaafef0 (port/webline): the exe runs on a fake HeroRopeManager whose
// vtable is a copy of the Hero one (0x5395950, so the hand curve vf+0x88 0x10e9af0 and the strands vf+0x90
// 0x10ea3f0 are the original's) with the engine slots (+0x58 strand width, +0x98 render, +0xa8 release, +0xb0 slot
// refresh) stubbed; then the inputs are restored and the port runs on the same memory. Per case: random rope, config,
// manager, hero records, entities, sway blocks and dt (with NaNs); the rope (but +0xa14, stack garbage after a kill),
// the records, the manager and the call counts must match. Needs the game files.
//
//   webline_oracle [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "msm2/abilities_slingshot.h"
#include "msm2/state_air_crest.h"
#include "msm2/state_fall_proc.h"
#include "msm2/webline.h"
#include "msm2/zip.h"
#include "msm2/zip_ledge_crest.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::webline;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next() ^ 0x632be59bd9b4e019ull; }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
  Vec3 dir() {
    for (;;) {
      Vec3 v = vec(1);
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
  }
};

struct Counts {
  int refresh, splat, arrived, effects, release, velocity, inst, fade, dissolve, callback, submit;
  uint32_t fadeT;  // hash of the fade times in call order
  bool operator==(const Counts&) const = default;
};
Counts g_n;

// The single-rope checks use the first kUnitRecords records; the manager checks the pool and all records.
constexpr int kRecords = 16, kUnitRecords = 4, kPool = 16;
constexpr uint64_t kDissolve = 0x5155d155;
alignas(16) RopeManager g_m;
alignas(16) Rope g_r;
alignas(16) Rope g_pool[kPool];
alignas(16) RopeConfig g_cfg;
alignas(16) HeroRope g_rec[kRecords];
alignas(16) SwayBlock g_swayCfg, g_swayGlobal;
alignas(16) uint8_t g_swayAsset[0x10];
alignas(16) uint8_t g_owner[0x140];
uint8_t* g_ownerPtr = g_owner;
void* g_vt[64];
// Entities: handle 0x101 a kind-1 entity, 0x102 a slot without an entity, 0x103 a kind-0 entity; others resolve to
// nothing. The world matrix 0x60df50 returns is at +0x100.
alignas(16) uint8_t g_ent[2][0x140];
void* g_slot[3] = {g_ent[0], nullptr, g_ent[1]};
const Vec3 kNoEntity{-1048576.0f, -1048576.0f, -1048576.0f};
alignas(16) uint8_t g_msg[0x200];
alignas(16) uint8_t g_velObj[0x10];
Vec3 g_vel, g_actorPos, g_splatEnd;
bool g_velOn, g_strandWidth, g_splatMoves;
uint8_t g_splatState;
// Manager checks: the splat model object (create), the effect objects of handles 0xfxxxxxxx (release), the up
// source object (up at +0x2ec), the callback object.
alignas(16) uint8_t g_splatObj[0x40], g_fadeObj[0x40], g_upObj[0x300], g_cbObj[0x40];
bool g_splatObjOn, g_fadeOn, g_upOn;
Vec3 g_splatJoint;
uint64_t g_kindCfg;

uint8_t* entity_of(uint32_t h) { return h - 0x101 < 3 ? static_cast<uint8_t*>(g_slot[h - 0x101]) : nullptr; }
bool ours(const Rope* r) { return r == &g_r || (r >= g_pool && r < g_pool + kPool); }
// The rope whose field at `off` h points to, or null.
const Rope* rope_of(const void* h, size_t off) {
  const uint8_t* p = static_cast<const uint8_t*>(h);
  const uint8_t* base = reinterpret_cast<const uint8_t*>(g_pool);
  if (p == reinterpret_cast<const uint8_t*>(&g_r) + off) return &g_r;
  if (p < base || p >= base + sizeof g_pool || size_t(p - base) % sizeof(Rope) != off) return nullptr;
  return reinterpret_cast<const Rope*>(p - off);
}
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// ---- exe stubs
MSABI void s_refresh(RopeManager* m) {
  if (m != &g_m) std::abort();
  g_n.refresh++;
  m->stamp = ts::Oracle::get().exe.ref<uint32_t>(0xc10e6f4);
}
MSABI void s_splat(RopeManager* m, Rope* r, float) {
  if (m != &g_m || !ours(r)) std::abort();
  g_n.splat++;
  if (g_splatMoves) {
    r->far_end = g_splatEnd;
    r->splat_state = g_splatState;
  }
}
MSABI bool s_strandWidth(RopeManager* m) {
  if (m != &g_m) std::abort();
  return g_strandWidth;
}
MSABI void s_render(RopeManager* m, Rope* r) {
  if (m != &g_m || !ours(r)) std::abort();
  g_n.effects++;
}
MSABI void s_release(RopeManager* m, Rope* r) {
  if (m != &g_m || !ours(r)) std::abort();
  g_n.release++;
}
MSABI uint64_t s_kindConfig(RopeManager* m, int32_t) {
  if (m != &g_m) std::abort();
  return g_kindCfg;
}
MSABI uint32_t* s_newInst(void*, uint32_t* out) {
  *out = 0x7000 + uint32_t(++g_n.inst);
  return out;
}
MSABI Mat4* s_joint(void* obj, Mat4* out, uint32_t hash) {
  if (obj != g_splatObj || hash != 0x5a9bd765) std::abort();
  *out = {};
  out->r[3] = {g_splatJoint.x, g_splatJoint.y, g_splatJoint.z, 1.0f};
  return out;
}
MSABI void s_fade(void* obj, float t) {
  if (obj != g_fadeObj) std::abort();
  g_n.fade++;
  g_n.fadeT = g_n.fadeT * 31 + bits(t);
}
MSABI uint64_t s_dissolve() {
  g_n.dissolve++;
  return kDissolve;
}
MSABI void s_callback(uint8_t* obj, Rope* r, RopeManager* m) {
  if (m != &g_m || !ours(r) || obj != g_cbObj + int32_t(uint32_t(r->cb_a08))) std::abort();
  g_n.callback++;
  r->f834 ^= 0x5a;
}
MSABI void s_audio(RopeManager* m, uint32_t* best, uint32_t*) {
  if (m != &g_m) std::abort();
  *best = 0;
}
MSABI void s_submit(RopeManager* m) {
  if (m != &g_m) std::abort();
  g_n.submit++;
}
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
MSABI void* s_memset(void* p, int v, size_t n) { return std::memset(p, v, n); }
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_threadData[0x1000];
MSABI void* s_tlsGet(uint32_t) { return g_threadData; }
MSABI void s_handleFree(uint32_t* h) { *h = 0; }
MSABI void s_soundFree(void*, void*) {}
MSABI void** s_slotOf(const uint32_t* h) { return *h - 0x101 < 3 ? &g_slot[*h - 0x101] : nullptr; }
MSABI void s_world(const uint8_t* ent, Mat4* out) { std::memcpy(out, ent + 0x100, sizeof *out); }
MSABI const Vec3* s_pos(void** slot) { return *slot ? reinterpret_cast<const Vec3*>(static_cast<uint8_t*>(*slot) + 0x30) : &kNoEntity; }
MSABI void* s_instance(const uint32_t* h) {
  if (g_splatObjOn && rope_of(h, offsetof(Rope, splat))) return g_splatObj;
  if (g_fadeOn && *h >> 28 == 0xf) return g_fadeObj;
  return nullptr;
}
MSABI void* s_velResolve(const uint32_t* h) {
  if (h == &g_m.vel_source) return g_velOn ? g_velObj : nullptr;
  if (h == &g_m.up_source) return g_upOn ? g_upObj : nullptr;
  if (rope_of(h, offsetof(Rope, cb))) return *h & 1 ? g_cbObj : nullptr;
  std::abort();
}
MSABI Vec3* s_velGet(void* obj, Vec3* out) {
  if (obj != g_velObj) std::abort();
  g_n.velocity++;
  *out = g_vel;
  return out;
}
const void* g_actorPosProc;
MSABI const Vec3* s_actorPos(const void* m) {
  if (m != &g_m && m != g_actorPosProc) std::abort();
  return &g_actorPos;
}
MSABI uint32_t* s_actorId(const void*, uint32_t* out) {
  *out = 0x1234;
  return out;
}
MSABI void* s_sound(void*, uint32_t hash) {
  if (hash == 0xc4be68aa) g_n.arrived++;
  std::memset(g_msg, 0, sizeof g_msg);
  return g_msg;
}
MSABI void s_noop() {}
MSABI void* s_camera(void*, void* out) {
  std::memset(out, 0, 0x40);
  return out;
}
[[noreturn]] MSABI void s_unexpected() {
  std::fprintf(stderr, "unexpected engine call\n");
  std::abort();
}

// ---- port side
struct Calls final : RopeCalls {
  const RopeConfig& Config(uint64_t cfg) override { return *reinterpret_cast<const RopeConfig*>(cfg); }
  HeroRope& Record(const RopeManager& m, uint16_t index) override {
    return reinterpret_cast<HeroRope*>(m.records)[index];
  }
  uint32_t FrameClock() override { return ts::Oracle::get().exe.ref<uint32_t>(0xc10e6f4); }
  void RefreshSlots(RopeManager& m) override { s_refresh(&m); }
  uint8_t OwnerKind() override {
    const uint8_t* o = *reinterpret_cast<uint8_t**>(g_m.owner);
    return o ? o[0x5f] : 0;
  }
  bool Entity(uint32_t handle, EntityRef* e) override {
    if (handle - 0x101 >= 3) return false;
    const uint8_t* ent = entity_of(handle);
    e->present = ent != nullptr;
    e->kind = ent ? ent[0x5f] : 0;
    if (ent) {
      std::memcpy(&e->world, ent + 0x100, sizeof e->world);
      std::memcpy(&e->pos, ent + 0x30, sizeof e->pos);
    } else {
      e->world = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      e->pos = kNoEntity;
    }
    return true;
  }
  bool EntityJoint(uint32_t, uint32_t, Mat4*, Mat4*) override { std::abort(); }  // far_joint is 0 here
  void EventRope(RopeManager&, Rope&) override { std::abort(); }  // the pool has no kind-7 rope there
  void Splat(RopeManager& m, Rope& r, float dt) override { s_splat(&m, &r, dt); }
  bool Instance(uint32_t) override { return false; }
  void PlaceEffect(Rope&) override { std::abort(); }
  bool Velocity(Vec3* v) override {
    if (!g_velOn) return false;
    s_velGet(g_velObj, v);
    return true;
  }
  Vec3 ActorPosition() override { return g_actorPos; }
  bool SwayOn() override { return ts::Oracle::get().exe.ref<uint8_t>(0x9939db0) != 0; }
  const SwayBlock* SwayGlobal() override { return ts::Oracle::get().exe.ref<const SwayBlock*>(0xae8ae28); }
  const SwayBlock& SwayDefault() override { return ts::Oracle::get().exe.ref<const SwayBlock>(0xae8ae40); }
  bool SwayAssetType(const RopeConfig& c, uint32_t* type) override {
    if (c.sway_asset == 0) return false;
    std::memcpy(type, reinterpret_cast<const uint8_t*>(c.sway_asset) + 8, 4);
    return true;
  }
  const SwayBlock& SwayAsset(const RopeConfig& c) override { return *reinterpret_cast<const SwayBlock*>(c.sway); }
  bool SuitFlag() override { return g_strandWidth; }
  bool ForceStrands() override { return ts::Oracle::get().exe.ref<uint8_t>(0xb223090) != 0; }
  uint64_t KindConfig(int32_t kind) override { return s_kindConfig(&g_m, kind); }
  uint32_t TubeInstance(const RopeManager&) override { return 0x7000 + uint32_t(++g_n.inst); }
  uint32_t CapInstance(const RopeManager&) override { return 0x7000 + uint32_t(++g_n.inst); }
  uint32_t SplatInstance(const RopeManager&, int64_t) override { return 0x7000 + uint32_t(++g_n.inst); }
  uint32_t SoundEntity(const RopeManager&) override { return 0; }  // 0x28a7760 resolves no asset here
  uint32_t StrandInstance(const RopeManager&) override { return 0x7000 + uint32_t(++g_n.inst); }
  bool SplatJoint(uint32_t, Vec3* t) override {
    if (!g_splatObjOn) return false;
    *t = g_splatJoint;
    return true;
  }
  void Fade(uint32_t inst, float t) override {
    if (g_fadeOn && inst >> 28 == 0xf) s_fade(g_fadeObj, t);
  }
  uint64_t DissolveSound(const RopeConfig&) override { return s_dissolve(); }
  bool UpSource(Vec3* up) override {
    if (!g_upOn) return false;
    std::memcpy(up, g_upObj + 0x2ec, sizeof *up);
    return true;
  }
  void Callback(RopeManager& m, Rope& r) override {
    if (r.cb & 1) s_callback(g_cbObj + int32_t(uint32_t(r.cb_a08)), &r, &m);
  }
  void Submit(RopeManager& m) override { s_submit(&m); }
  void FreeInstances(Rope& r, HeroRope&) override {
    for (uint32_t& h : r.inst) h = 0;
    r.splat = 0;
    r.f8e0 = 0;
    g_n.release++;
  }
  void Arrived(const Rope&) override { g_n.arrived++; }
  void Effects(Rope&) override { g_n.effects++; }
} g_calls;

// The zip's lines (vf27 0x1392010) and the slingshot's (0x1310fa0): the state's cache +0x2e8 is the manager. The asset table 0x9f0c528 resolves
// g_assetRef to index g_assetIndex, whose entry (g_assetEntry) has its kind byte at +0 and at +0x30 the asset config
// g_assetCfg (vtable g_assetVt: +8 its type id, +0x40 IsA); [0x9c3fef8] is g_ropeType (its id at +8).
constexpr uint32_t kRopeTypeId = 0x0de76c9f;
alignas(16) zip::WebZipProc g_zip;
alignas(16) abilities::SlingshotProc g_sling;
alignas(16) uint8_t g_zipCache[0x300];
alignas(16) RopeConfig g_assetCfg;
alignas(16) uint8_t g_assetEntry[0x40];
alignas(16) uint8_t g_ropeType[0x10];
void* g_assetVt[16];
uint64_t g_assetRef;
uint32_t g_assetIndex, g_assetTypeId;
bool g_assetIsA;
float g_phaseTime;
const void* g_phaseOwner;

MSABI float s_timeInPhase(const void* p, uint32_t phase) {
  if (p != g_phaseOwner || phase != 0) std::abort();
  return g_phaseTime;
}
MSABI const uint32_t* s_assetLookup(const void* table, uint64_t ref) {
  if (table != ts::Oracle::get().exe.at(0x9f0c528)) std::abort();
  return ref == g_assetRef ? &g_assetIndex : nullptr;
}
MSABI uint32_t s_assetTypeId(const void* self) {
  if (self != &g_assetCfg) std::abort();
  return g_assetTypeId;
}
MSABI bool s_assetIsA(const void* self, uint32_t type) {
  if (self != &g_assetCfg || type != kRopeTypeId) std::abort();
  return g_assetIsA;
}

// The ledge crest's lines (batch 0x1216670 with its motion 0x12171e0 stubbed): LedgeRef_Build 0xfa5300 answers
// g_ledge for the processor's ledge; the unused joint matrices (Anim_JointMatrix 0x2b15fe0) read g_jointMat on the
// actor entity g_crestActor (its +0x5f 0, so the batch keeps it).
alignas(16) zip::LedgeCrestProc g_crest;
alignas(16) uint8_t g_crestActor[0x80];
alignas(16) Mat4 g_jointMat;
void* g_crestActorSlot = g_crestActor;
zip::LedgeRef g_ledge;
bool g_crestJoints;

uint64_t g_ledgeH;
float g_ledgeT;
bool g_ledgeFlag;

MSABI void* s_ledgeRef(uint8_t* out, uint64_t handle, float t, bool flag, uint64_t z) {
  if (handle != g_ledgeH || __builtin_bit_cast(uint32_t, t) != __builtin_bit_cast(uint32_t, g_ledgeT) ||
      flag != g_ledgeFlag || z != 0)
    std::abort();
  std::memcpy(out + 4, &g_ledge.point, 12);
  std::memcpy(out + 0x10, &g_ledge.dir, 12);
  return out;
}
MSABI const Mat4* s_jointMatrix(const void* ent, Mat4*, uint32_t joint) {
  if (!g_crestJoints || ent != g_crestActor || (joint != 0xa8a6e397 && joint != 0xbb15a07f)) std::abort();
  return &g_jointMat;
}
uint8_t g_nextClass[0x40];
bool g_nextIsJump;
const void* g_jumpClass;
MSABI bool s_isA(const void* c, const void* base) {
  if (c != g_nextClass || base != g_jumpClass) std::abort();
  return g_nextIsJump;
}

state::FallProc g_jump;
void* g_jumpVt[0x30];
Vec3 g_far;
uint32_t g_farEntity;
long g_farCalls;
MSABI void s_farEnd(const void* p, Vec3* at, uint32_t* entity) {
  if (p != &g_jump || *entity != 0) std::abort();
  g_farCalls++;
  *at = g_far;
  *entity = g_farEntity;
}
struct Far final : state::JumpFarEnd {
  void FarEnd(Vec3* at, uint32_t* entity) override {
    if (*entity != 0) std::abort();
    g_farCalls++;
    *at = g_far;
    *entity = g_farEntity;
  }
} g_farEnd;

alignas(16) uint8_t g_overLedge[0x4e8];
Mat4 g_jumpActor;
const Mat4* g_jumpActorSlot;
uint32_t g_ledgeEntity;
MSABI uint32_t* s_ledgeEntity(const uint64_t* h, uint32_t* out) {
  if (*h != g_ledgeH) std::abort();
  *out = g_ledgeEntity;
  return out;
}
// The entity transform 0x3967b0 reads through 0x28a8970's slot (s_slotOf).
const state::EntityTransform* platformOf(uint32_t h) {
  return h - 0x101 < 3 ? static_cast<const state::EntityTransform*>(g_slot[h - 0x101]) : nullptr;
}

struct CrestWorld final : zip::LedgeCrestWorld {
  zip::LedgeRef Ledge(const uint32_t handle[2], float t, bool flag) override {
    if (handle != g_crest.ledge_h || __builtin_bit_cast(uint32_t, t) != __builtin_bit_cast(uint32_t, g_crest.ledge_t) ||
        flag != (g_crest.ledge_flag != 0))
      std::abort();
    return g_ledge;
  }
  bool Clip(uint32_t) override { std::abort(); }
  float ClipRange(uint32_t) override { std::abort(); }
  float ClipDuration() override { std::abort(); }
  void Request(uint32_t) override { std::abort(); }
  void ClipRate(float) override { std::abort(); }
} g_crestWorld;

struct StateCalls final : StateLineCalls {
  bool Entity(uint32_t handle) override { return handle - 0x101 < 3; }
  uint64_t RopeAsset(uint64_t ref) override {
    if (ref != g_assetRef || g_assetEntry[0] != 4) return 0;
    return g_assetTypeId == kRopeTypeId || g_assetIsA ? reinterpret_cast<uint64_t>(&g_assetCfg) : 0;
  }
  bool Acquire(uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
    return webline::Acquire(g_m, h, kind, slot, cfg, user, f984, g_calls);
  }
  void FarJoint(uint32_t h, uint32_t entity, uint32_t joint) override { SetFarJoint(g_m, h, entity, joint); }
  void FarEntity(uint32_t h, uint32_t entity, const Vec3& p, bool local) override {
    SetFarEntity(g_m, h, entity, p, local, g_calls);
  }
  void FarPoint(uint32_t h, const Vec3& p) override { SetFarPoint(g_m, h, p); }
  void Release(uint32_t* h) override { ReleaseHandle(g_m, h, false, false, g_calls); }
  void DropTogether(uint32_t h0, uint32_t h1, float t) override { DelayRelease(g_m, h0, h1, t, g_calls); }
  void TakeDelayed(uint32_t* h0, uint32_t* h1) override { webline::TakeDelayed(g_m, h0, h1); }
  void ReleaseDelayed() override { webline::ReleaseDelayed(g_m, g_calls); }
} g_stateCalls;

float wild(Rng& r, float a, float b) {
  if (r.chance(1)) return r.chance(50) ? NAN : (r.chance(50) ? INFINITY : -INFINITY);
  if (r.chance(3)) return 0.0f;
  return r.uni(a, b);
}

void fill_floats(Rng& r, void* p, size_t n, float a) {
  for (size_t i = 0; i + 4 <= n; i += 4) {
    const float v = r.uni(-a, a);
    std::memcpy(static_cast<uint8_t*>(p) + i, &v, 4);
  }
}

void fill_block(Rng& r, SwayBlock& b) {
  fill_floats(r, &b, sizeof b, 1);
  for (float& f : b.f) f = wild(r, -2, 3);
}

const uint32_t kHandles[5] = {0, 0x101, 0x102, 0x103, 0x104};

void make_rope(Rng& r, Rope& R, uint16_t index) {
  fill_floats(r, &R, sizeof R, 10);
  RopeConfig& c = g_cfg;
  for (uint32_t& h : R.inst) h = r.chance(60) ? 0 : uint32_t(r.next() | 1);
  R.cfg = reinterpret_cast<uint64_t>(&g_cfg);
  R.sound = r.chance(50) ? 0 : r.next() | 1;
  R.frame_dir = r.chance(10) ? Vec3{0, 0, 0} : r.dir();
  R.far_entity = kHandles[r.next() % 5];
  R.far_joint = 0;
  R.count = int32_t(r.next() % 129);
  R.fixed_count = r.chance(85) ? 0 : uint32_t(1 + r.next() % 20);
  R.age = r.chance(3) ? -r.uni(0, 1) : wild(r, 0, 3);
  R.released = r.uni(0, 2);
  R.travel = wild(r, 0, 1.2f);
  R.amp = r.uni(0, 1);
  R.wave_scale = r.uni(0, 2);
  R.amp_hold = r.chance(50) ? 0.0f : r.uni(0, 1);
  R.kind = r.chance(50) ? 2 : int32_t(3 + r.next() % 5);
  // The hand points push first up to 12; the exe writes strand[k][count - first] without a check.
  if (R.kind == 2 && c.points < 13) c.points = int16_t(13 + r.next() % 116);
  R.slot = r.chance(90) ? int32_t(r.next() % 11) : (r.chance(50) ? 11 : -1);
  R.index = index;
  uint8_t fl = r.chance(90) ? 1 : 0;
  if (r.chance(20)) fl |= 2;
  if (r.chance(20)) fl |= 4;
  if (r.chance(50)) fl |= 8;
  if (r.chance(10)) fl |= 0x10;
  if (r.chance(15)) fl |= 0x20;
  if (r.chance(30)) fl |= 0x40;
  if (r.chance(10) && !(g_ownerPtr && g_owner[0x5f] == 4)) fl |= 0x80;
  R.flags = fl;
  R.flags2 = uint8_t(r.next());
  R.user = uint32_t(r.next()) & ~0x10u;
  R.entity = kHandles[r.next() % 5];
  R.splat = 0;
  R.f8e0 = uint32_t(r.next());
  R.cap_joint = -1;
  R.captured = uint8_t(r.chance(50));
  R.splat_state = uint8_t(r.next() % 7);
  for (uint32_t& ray : R.rays) ray = uint32_t(r.next());
  R.timer_c = r.uni(-0.5f, 2), R.dur8 = r.uni(-0.5f, 2), R.timer8 = r.uni(-0.5f, 2);
  R.dur10 = r.uni(-0.5f, 2), R.timer10 = r.chance(10) ? 0.0f : r.uni(-0.5f, 2);
  R.effect_pin = uint8_t(r.chance(50));
  R.sway = r.vec(1), R.sway_vel = r.vec(3);
  R.prev_near = r.chance(10) ? Vec3{0, 0, 0} : r.vec(10);
  R.prev_far = r.chance(10) ? Vec3{0, 0, 0} : r.vec(10);
  R.sway_k = r.uni(-1, 2), R.sway_damp = r.uni(-1, 2);
  R.sway_far = uint8_t(r.chance(50));
  R.cb = uint32_t(r.next());
  R.fa10 = int32_t(r.next());
  if (r.chance(2)) R.pts[0].x = NAN;
  if (r.chance(2)) R.far_local.y = INFINITY;
}

void make_case(Rng& r, float* dt) {
  const ts::Oracle& o = ts::Oracle::get();
  // config
  fill_floats(r, &g_cfg, sizeof g_cfg, 2);
  RopeConfig& c = g_cfg;
  c.points = int16_t(r.chance(10) ? 129 + r.next() % 12 : 3 + r.next() % 126);
  c.shape = wild(r, -0.5f, 1.5f);
  c.width = r.uni(0.005f, 0.1f);
  c.wave1_amp = wild(r, 0, 1), c.wave1_len = wild(r, 0.5f, 5), c.wave1_phase = r.uni(-1, 1);
  c.age_wave1 = r.uni(0, 1), c.wave1_speed_early = r.uni(-5, 5), c.wave1_speed = r.uni(-5, 5);
  c.wave2_amp = wild(r, 0, 1), c.wave2_len = wild(r, 0.5f, 5), c.wave2_phase = r.uni(-1, 1);
  c.age_wave2 = r.uni(0, 1), c.wave2_speed_early = r.uni(-5, 5), c.wave2_speed = r.uni(-5, 5);
  c.stretch = r.uni(0.5f, 3), c.stretch_from = r.uni(0, 20);
  c.stretch_to = r.chance(5) ? c.stretch_from : c.stretch_from + r.uni(-1, 20);
  c.amp_len = r.chance(20) ? 0.0f : r.uni(0, 30);
  for (float& w : c.window) w = r.uni(-1.5f, 1.5f);
  c.travel_slow = r.uni(10, 100), c.travel_fast = r.uni(50, 300), c.travel_from = r.uni(0, 0.5f);
  c.travel_to = r.chance(5) ? c.travel_from : c.travel_from + r.uni(-0.1f, 0.5f);
  c.travel_exp = r.uni(-0.5f, 3);
  c.amp_start = r.uni(0, 1), c.amp_rise = r.chance(5) ? 0.0f : r.uni(0, 0.5f), c.amp_rise2 = r.uni(0, 1);
  c.amp_end = r.uni(0, 2), c.amp_decay = r.uni(0, 3);
  c.ripple_from = r.uni(0, 1), c.ripple_len = r.chance(20) ? 0.0f : r.uni(0, 1), c.ripple_freq = r.uni(0, 10);
  c.ripple_amp = r.uni(0, 1), c.ripple_k = r.uni(0, 5);
  c.release_time = r.uni(0, 2), c.gravity = r.uni(-20, 20), c.sag = r.uni(0, 2);
  c.release_amp_from = r.uni(0, 1), c.release_amp_to = r.uni(0, 1.5f);
  c.release_blend = r.chance(20) ? 0.0f : r.uni(0, 0.5f);
  c.release_wave_len = r.uni(0.5f, 5), c.release_wave_amp = r.uni(0, 1), c.release_wave_freq = r.uni(0, 10);
  fill_block(r, g_swayCfg);
  c.sway = reinterpret_cast<uint64_t>(&g_swayCfg);
  const uint32_t types[3] = {0xc5c00b23, 0xbe72fe4f, 0x12345678};
  const uint32_t type = types[r.chance(45) ? 0 : r.chance(80) ? 1 : 2];
  std::memcpy(g_swayAsset + 8, &type, 4);
  c.sway_asset = r.chance(10) ? 0 : reinterpret_cast<uint64_t>(g_swayAsset);
  c.f180 = uint8_t(r.chance(60));
  c.strand_width = r.uni(0, 2), c.strand_amp = r.uni(0, 2), c.strand_from = r.uni(0, 1), c.strand_to = r.uni(0, 1);
  c.strand_c0 = r.uni(0, 2), c.strand_c4 = r.uni(0, 2);

  // exe globals: the sway switch and blocks, the frame clock
  o.exe.ref<uint8_t>(0x9939db0) = uint8_t(r.chance(85));
  fill_block(r, g_swayGlobal);
  o.exe.ref<const SwayBlock*>(0xae8ae28) = r.chance(30) ? &g_swayGlobal : nullptr;
  fill_block(r, o.exe.ref<SwayBlock>(0xae8ae40));
  const uint32_t clock = uint32_t(r.next());
  o.exe.ref<uint32_t>(0xc10e6f4) = clock;

  // manager
  fill_floats(r, &g_m, sizeof g_m, 10);
  RopeManager& m = g_m;
  *reinterpret_cast<void**>(&m) = g_vt;
  std::memset(g_owner, 0, sizeof g_owner);
  g_owner[0x5f] = uint8_t(r.next() % 6);
  g_ownerPtr = r.chance(10) ? nullptr : g_owner;
  m.owner = reinterpret_cast<uint64_t>(&g_ownerPtr);
  m.ropes = 0;
  m.rope_count = 16;
  m.live = int32_t(r.next() % 16);
  for (int i = 0; i < 11; i++) {
    m.web_start[i] = r.vec(10);
    m.gun_attach[i] = r.chance(5) ? Vec3{0, 0, 0} : r.vec(10);
    m.web_attach[i] = r.vec(10);
    m.slot_vel[i] = r.chance(10) ? Vec3{0, 0, 0} : r.vec(30);
  }
  m.up = r.chance(70) ? Vec3{0, 1, 0} : r.dir();
  {
    const Vec3 a = r.dir();
    const float h = r.chance(50) ? 0.0f : r.uni(-0.2f, 0.2f);
    m.up_turn = {a.x * std::sin(h), a.y * std::sin(h), a.z * std::sin(h), std::cos(h)};
  }
  m.vel_source = uint32_t(r.next());
  m.stamp = clock - uint32_t(r.next() % 4);
  m.records = reinterpret_cast<uint64_t>(g_rec);

  // records
  for (int i = 0; i < kRecords; i++) {
    HeroRope& h = g_rec[i];
    if (i < kUnitRecords) fill_floats(r, &h, sizeof h, 10);
    else std::memset(&h, 0, sizeof h);
    h.slot2 = r.chance(50) ? -1 : int32_t(r.next() % 11);
    h.grab = r.uni(0, 1.2f);
    h.grab_rate = wild(r, 0, 10);
    h.strands_on = uint8_t(r.chance(70));
  }

  // entities
  for (int k = 0; k < 2; k++) {
    fill_floats(r, g_ent[k], sizeof g_ent[k], 5);
    g_ent[k][0x5f] = uint8_t(k == 0 ? 1 + r.next() % 3 : 0);
    const Vec3 f = r.dir();
    const Mat3 b = BasisFromDir(f, {0, 1, 0});
    Mat4 w;
    for (int i = 0; i < 3; i++) w.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
    const Vec3 t = r.vec(20);
    w.r[3] = {t.x, t.y, t.z, 1.0f};
    std::memcpy(g_ent[k] + 0x100, &w, sizeof w);
  }

  make_rope(r, g_r, uint16_t(r.next() % kUnitRecords));
  if (r.chance(2)) m.web_start[g_r.slot & 7].z = NAN;

  g_vel = r.chance(3) ? Vec3{NAN, 0, 0} : r.vec(20);
  g_velOn = r.chance(70);
  g_actorPos = r.vec(10);
  g_strandWidth = r.chance(50);
  g_splatMoves = r.chance(30);
  g_splatEnd = r.vec(20);
  g_splatState = uint8_t(r.next() % 7);
  *dt = r.chance(5) ? 0.0f : r.chance(2) ? -r.uni(0, 0.02f) : r.chance(1) ? NAN : r.uni(0, 0.05f);
}

// A handle to a pool rope: mostly its current generation, else a stale one or an index past the pool.
uint32_t pool_handle(Rng& r) {
  const uint32_t i = uint32_t(r.next() % (kPool + 2));
  if (i >= kPool) return i | 0x10000;
  const uint16_t gen = g_pool[i].gen;
  return i | uint32_t(r.chance(85) ? gen : uint16_t(gen + 1)) << 16;
}

// After make_case: the pool of free and live ropes, the config's create/release fields, the manager's assets,
// timers and up source.
void make_pool(Rng& r) {
  RopeManager& m = g_m;
  RopeConfig& c = g_cfg;
  c.release_kills = uint8_t(r.chance(20));
  c.splat_on = uint8_t(r.chance(50));
  c.f175 = uint8_t(r.next());
  c.dissolve = r.chance(50) ? -1 - int32_t(r.next() % 100) : int32_t(r.next() % 100);
  c.strands = uint8_t(r.chance(60));
  if (c.points < 13) c.points = int16_t(13 + r.next() % 116);
  const bool full = r.chance(30);
  int live = 0;
  for (int i = 0; i < kPool; i++) {
    Rope& P = g_pool[i];
    if (!full && r.chance(30)) {
      std::memset(&P, 0, sizeof P);
      P.index = uint16_t(i);
      P.gen = uint16_t(r.next());
      continue;
    }
    make_rope(r, P, uint16_t(i));
    if (P.kind == 7) P.kind = 3;
    P.gen = uint16_t(r.chance(3) ? 0 : 1 + r.next() % 0xffff);
    if (r.chance(30)) P.inst[2] = 0xf0000000u | uint32_t(r.next() & 0xfffffff);
    if (r.chance(30)) P.inst[4] = 0xf0000000u | uint32_t(r.next() & 0xfffffff);
    P.released = r.chance(10) ? -r.uni(0, 1) : r.uni(0, 3);
    P.delay = r.chance(25) ? r.uni(0, 0.05f) : (r.chance(50) ? -1.0f : 0.0f);
    P.cb_a00 = r.chance(30) ? reinterpret_cast<uint64_t>(&s_callback) : 0;
    P.cb_a08 = r.next() % 0x20;
    live++;
  }
  m.ropes = reinterpret_cast<uint64_t>(g_pool);
  m.rope_count = r.chance(90) ? kPool : uint32_t(1 + r.next() % kPool);
  m.live = r.chance(90) ? live : int32_t(r.next() % (kPool + 1));
  m.release_handle = r.chance(50) ? pool_handle(r) : 0;
  m.release_timer = r.uni(-0.02f, 0.06f);
  m.flags = uint8_t(r.next());
  for (int64_t* a : {&m.splat_asset[0], &m.splat_asset[1], &m.splat_material, &m.material[0], &m.material[1],
                     &m.cap_asset, &m.sound_asset})
    *a = int64_t(r.chance(50) ? r.next() | 1ull << 63 : r.next() >> 1);
  for (uint32_t& h : m.delayed) h = r.chance(60) ? pool_handle(r) : 0;
  m.delay_timer = r.chance(30) ? -1.0f : r.uni(-0.01f, 0.06f);
  g_upOn = r.chance(70);
  Vec3 up = r.chance(20) ? m.up : r.dir();
  if (r.chance(3)) up.y = NAN;
  std::memcpy(g_upObj + 0x2ec, &up, sizeof up);
  g_kindCfg = r.chance(85) ? reinterpret_cast<uint64_t>(&g_cfg) : 0;
  ts::Oracle::get().exe.ref<uint8_t>(0xb223090) = uint8_t(r.chance(30));
  g_splatJoint = r.chance(5) ? Vec3{0, 0, 0} : r.vec(3);
}

void diff(const char* what, const void* a, const void* b, size_t n, int limit) {
  const uint8_t *x = static_cast<const uint8_t*>(a), *y = static_cast<const uint8_t*>(b);
  int shown = 0;
  for (size_t i = 0; i + 4 <= n && shown < limit; i += 4) {
    uint32_t u, v;
    std::memcpy(&u, x + i, 4);
    std::memcpy(&v, y + i, 4);
    if (u == v) continue;
    float fu, fv;
    std::memcpy(&fu, &u, 4);
    std::memcpy(&fv, &v, 4);
    std::printf("  %s +%zx exe %08x (%g) port %08x (%g)\n", what, i, u, fu, v, fv);
    shown++;
  }
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 && argv[1][0] != '/' ? std::atol(argv[1]) : 200000;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  // ucrtbase's powf error path (negative base, special values) traces on its msvcrt debug channel: channel off
  // (flags 0xff -> 0), and the imports it still reaches stubbed.
  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags")
      *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
    if (name == "TlsGetValue") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_tlsGet);
  }
  // errno lives in the per-thread data reached through the TEB (gs:0x30 is its own address).
  const uint64_t teb = uint64_t(g_teb);
  std::memcpy(g_teb + 0x30, &teb, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, teb) != 0) std::abort();
  const uint64_t* hero_vt = reinterpret_cast<const uint64_t*>(o.exe.at(0x5395950));
  if (hero_vt[0x88 / 8] != o.exe.base + 0x10e9af0 || hero_vt[0x90 / 8] != o.exe.base + 0x10ea3f0) std::abort();
  std::memcpy(g_vt, hero_vt, sizeof g_vt);
  g_vt[0x58 / 8] = (void*)&s_strandWidth;
  g_vt[0x80 / 8] = (void*)&s_kindConfig;
  g_vt[0x98 / 8] = (void*)&s_render;
  g_vt[0xa8 / 8] = (void*)&s_release;
  g_vt[0xb0 / 8] = (void*)&s_refresh;
  g_vt[0xc0 / 8] = (void*)&s_audio;
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  o.exe.patch_jump(0xab39a0, (const void*)&s_splat);
  o.exe.patch_jump(0x2cf4620, (const void*)&s_handleFree);
  o.exe.patch_jump(0x28a8820, (const void*)&s_handleFree);
  o.exe.patch_jump(0x29618e0, (const void*)&s_soundFree);
  o.exe.patch_jump(0x28a8970, (const void*)&s_slotOf);
  o.exe.patch_jump(0x60df50, (const void*)&s_world);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x2cf61a0, (const void*)&s_instance);
  o.exe.patch_jump(0x2cf6280, (const void*)&s_instance);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_velResolve);
  o.exe.patch_jump(0x3534250, (const void*)&s_velGet);
  o.exe.patch_jump(0x29ba760, (const void*)&s_actorPos);
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorId);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  o.exe.patch_jump(0x2a3f080, (const void*)&s_sound);
  o.exe.patch_jump(0x2ffd8d0, (const void*)&s_noop);
  o.exe.patch_jump(0x2985240, (const void*)&s_camera);
  // The create's render, asset and sound engine calls.
  for (uint64_t rva : {0x2ce63b0ull, 0x2ce7ab0ull, 0x2ce6290ull}) o.exe.patch_jump(rva, (const void*)&s_newInst);
  for (uint64_t rva : {0x2b122f0ull, 0xaabaf0ull, 0xa980d0ull, 0x2cf47d0ull, 0x28a6300ull})
    o.exe.patch_jump(rva, (const void*)&s_void);
  for (uint64_t rva : {0x3116f10ull, 0x2aed300ull, 0x28a7760ull, 0x3098730ull}) o.exe.patch_jump(rva, (const void*)&s_zero);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_joint);
  o.exe.patch_jump(0x2ddaad0, (const void*)&s_fade);
  o.exe.patch_jump(0x2aec170, (const void*)&s_dissolve);
  o.exe.patch_jump(0xaaca50, (const void*)&s_submit);
  o.exe.patch_jump(0x3673d20, (const void*)&s_timeInPhase);
  o.exe.patch_jump(0x3093c20, (const void*)&s_assetLookup);
  std::memcpy(g_ropeType + 8, &kRopeTypeId, 4);
  o.exe.ref<uint64_t>(0x9c3fef8) = reinterpret_cast<uint64_t>(g_ropeType);
  o.exe.ref<uint64_t>(0x9f0c568) = sizeof g_assetEntry;
  g_assetVt[0x8 / 8] = (void*)&s_assetTypeId;
  g_assetVt[0x40 / 8] = (void*)&s_assetIsA;
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_jointMatrix);
  o.exe.patch_jump(0xfa5300, (const void*)&s_ledgeRef);
  o.exe.patch_jump(0x12171e0, (const void*)&s_void);
  o.exe.patch_jump(0x12dfb20, (const void*)&s_void);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x12db620, (const void*)&s_void);
  o.exe.patch_jump(0x34d2e50, (const void*)&s_ledgeEntity);
  o.exe.patch_jump(0x119f190, (const void*)&s_void);
  g_jumpVt[0x120 / 8] = (void*)&s_farEnd;
  g_jumpClass = &o.exe.ref<uint8_t>(0xb245e90);
  for (uint64_t rva : {0x394bc0ull, 0x3108c00ull, 0x2b16f60ull, 0x2b16f20ull, 0x2cf5b80ull, 0x2cf66b0ull,
                       0x2cf6a30ull, 0x2b1aaa0ull, 0x2afb180ull, 0x2af35f0ull, 0x2af3660ull, 0x2af4490ull, 0x310b7f0ull,
                       0x310bcf0ull, 0x310c8d0ull, 0x310f440ull, 0xaaea70ull})
    o.exe.patch_jump(rva, (const void*)&s_unexpected);
  // The startup initialiser completing the 4x4 identity at 0xa019980 (the far end of a slot without an entity).
  o.fn<MSABI void (*)()>(0x294fa0)();
  const auto update = o.fn<void(MSABI*)(RopeManager*, Rope*, float)>(0xaafef0);
  const auto strands = o.fn<void(MSABI*)(RopeManager*, Rope*, int, const Vec3*, const Vec3*)>(0x10ea3f0);
  const auto handCurve = o.fn<void(MSABI*)(RopeManager*, Rope*, float, int*)>(0x10e9af0);
  const auto sway = o.fn<void(MSABI*)(RopeManager*, Rope*, float, const Vec3*, int, float)>(0xaaf1f0);
  const auto create = o.fn<uint32_t(MSABI*)(RopeManager*, int32_t, int32_t, uint64_t)>(0xaabd20);
  const auto acquire =
      o.fn<bool(MSABI*)(RopeManager*, uint32_t*, int32_t, int32_t, uint64_t, uint32_t, uint32_t)>(0xaac7a0);
  const auto farEntity = o.fn<void(MSABI*)(RopeManager*, uint32_t, uint32_t, const Vec3*, bool)>(0xab5290);
  const auto farPoint = o.fn<void(MSABI*)(RopeManager*, uint32_t, const Vec3*)>(0xab51d0);
  const auto farJoint = o.fn<void(MSABI*)(RopeManager*, uint32_t, uint32_t, uint32_t)>(0xab5230);
  const auto setSlot = o.fn<void(MSABI*)(RopeManager*, uint32_t, int32_t)>(0xab5170);
  const auto releaseHandle = o.fn<void(MSABI*)(RopeManager*, uint32_t*, bool, bool)>(0xab25e0);
  const auto updateManager = o.fn<void(MSABI*)(RopeManager*, float)>(0x10e9550);
  const auto releaseDelayed = o.fn<void(MSABI*)(RopeManager*)>(0x10ebec0);
  const auto singleHand = o.fn<void(MSABI*)(RopeManager*, uint32_t)>(0x10ebd00);
  const auto twoHands = o.fn<void(MSABI*)(RopeManager*, uint32_t)>(0x10ebae0);
  const auto setGrabTime = o.fn<void(MSABI*)(RopeManager*, uint32_t, float)>(0x10ebb40);
  const auto delayRelease = o.fn<void(MSABI*)(RopeManager*, uint32_t, uint32_t, float)>(0x10ebbc0);
  const auto releaseAfter = o.fn<void(MSABI*)(RopeManager*, const uint32_t*, float)>(0xab2710);
  const auto ropeAttach = o.fn<void(MSABI*)(RopeManager*, const uint8_t*)>(0xaae010);
  const auto ropeRelease = o.fn<void(MSABI*)(RopeManager*, const uint8_t*)>(0xaae380);
  const auto zipLines = o.fn<void(MSABI*)(zip::WebZipProc*)>(0x1392010);
  const auto slingLines = o.fn<void(MSABI*)(abilities::SlingshotProc*)>(0x1310fa0);
  const auto crestBatch = o.fn<void(MSABI*)(zip::LedgeCrestProc* const*, int32_t, float)>(0x1216670);
  const auto crestExit = o.fn<void(MSABI*)(zip::LedgeCrestProc*, const void*)>(0x1216580);
  const auto jumpLines = o.fn<void(MSABI*)(state::FallProc*)>(0x12dddb0);
  const auto jumpFarEnd = o.fn<void(MSABI*)(const void*, Vec3*, uint32_t*)>(0x12ddf90);
  const auto overLedgeFarEnd = o.fn<void(MSABI*)(const void*, Vec3*, uint32_t*)>(0x12f3170);
  const auto overLedgeEnter = o.fn<void(MSABI*)(void*, const state::OverLedgeData*)>(0x12f2f90);

  long failed = 0, killed = 0, hand = 0, strandUpd = 0, swayed = 0, arrived = 0, fixed = 0, released = 0;
  long created = 0, reused = 0, acquiredNew = 0, fades = 0, dissolves = 0, callbacks = 0, delayed = 0;
  long zipShots = 0, zipLinesShot = 0, zipAsset = 0, slingShots = 0, slingJoints = 0;
  long crestShots = 0, crestTaken = 0, crestStops = 0, crestDrops = 0;
  long jumpShots = 0, jumpReleases = 0, overLedgeEnters = 0, attachEvents = 0, attachAssets = 0;
  long unitFailed[16] = {};
  static Rope r0, rExe, pool0[kPool], poolExe[kPool];
  static RopeManager m0, mExe;
  static HeroRope rec0[kRecords], recExe[kRecords];
  // Runs exe() and port() from the same inputs; true when the rope, manager, records (and with full the pool and all
  // records) and counts match.
  const auto check = [&](const char* what, long n, bool full, auto&& exe, auto&& port) {
    const size_t nrec = (full ? kRecords : kUnitRecords) * sizeof(HeroRope), npool = full ? sizeof g_pool : 0;
    r0 = g_r, m0 = g_m;
    std::memcpy(rec0, g_rec, nrec);
    std::memcpy(pool0, g_pool, npool);
    g_n = {};
    exe();
    const Counts nExe = g_n;
    rExe = g_r, mExe = g_m;
    std::memcpy(recExe, g_rec, nrec);
    std::memcpy(poolExe, g_pool, npool);
    g_r = r0, g_m = m0;
    std::memcpy(g_rec, rec0, nrec);
    std::memcpy(g_pool, pool0, npool);
    g_n = {};
    port();
    rExe.fa14 = g_r.fa14;
    for (int i = 0; full && i < kPool; i++) poolExe[i].fa14 = g_pool[i].fa14;
    const bool same = nExe == g_n && std::memcmp(&rExe, &g_r, sizeof g_r) == 0 &&
                      std::memcmp(&mExe, &g_m, sizeof g_m) == 0 && std::memcmp(recExe, g_rec, nrec) == 0 &&
                      std::memcmp(poolExe, g_pool, npool) == 0;
    if (!same) {
      std::printf("case %ld %s mismatch: kind %d flags %02x user %x slot %d fixed %u\n", n, what, r0.kind, r0.flags,
                  r0.user, r0.slot, r0.fixed_count);
      const Counts* cs[2] = {&nExe, &g_n};
      for (const Counts* k : cs)
        std::printf("  counts refresh %d splat %d arrived %d effects %d release %d velocity %d inst %d fade %d "
                    "dissolve %d callback %d submit %d\n",
                    k->refresh, k->splat, k->arrived, k->effects, k->release, k->velocity, k->inst, k->fade,
                    k->dissolve, k->callback, k->submit);
      diff("rope", &rExe, &g_r, sizeof g_r, 12);
      diff("mgr", &mExe, &g_m, sizeof g_m, 8);
      diff("rec", recExe, g_rec, nrec, 8);
      for (int i = 0; i < (full ? kPool : 0); i++) {
        char name[16];
        std::snprintf(name, sizeof name, "pool[%d]", i);
        diff(name, &poolExe[i], &g_pool[i], sizeof(Rope), 8);
      }
    }
    g_n = nExe;
    return same;
  };
  for (long n = 0; n < cases; n++) {
    Rng rng(uint64_t(n) + 1);
    float dt;
    make_case(rng, &dt);
    const int first = 1 + int(rng.next() % 4);
    const Vec3 up = rng.dir(), side = rng.dir(), near = rng.vec(10);
    const float amp = rng.uni(0, 1);
    const Rope start = g_r;
    const RopeManager mstart = g_m;
    static HeroRope recStart[kRecords];
    static Rope poolStart[kPool];
    std::memcpy(recStart, g_rec, kUnitRecords * sizeof(HeroRope));
    const auto reset = [&] {
      g_r = start, g_m = mstart;
      std::memcpy(g_rec, recStart, kUnitRecords * sizeof(HeroRope));
    };
    if (g_r.count > first && unitFailed[0] < 4 &&
        !check("strands", n, false, [&] { strands(&g_m, &g_r, first, &up, &side); },
               [&] { Strands(g_m, g_r, first, up, side, g_calls); }))
      unitFailed[0]++;
    reset();
    int f1 = 2 + int(rng.next() % 2), f2 = f1;
    if (uint32_t(g_r.slot) > 10) {
    } else if (unitFailed[1] < 4 && !check("hand curve", n, false, [&] { handCurve(&g_m, &g_r, dt, &f1); },
                                           [&] { HandCurve(g_m, g_r, dt, &f2, g_calls); }))
      unitFailed[1]++;
    else if (f1 != f2 && unitFailed[1]++ < 4)
      std::printf("case %ld hand curve first exe %d port %d\n", n, f1, f2);
    reset();
    if (unitFailed[2] < 4 && !check("sway", n, false, [&] { sway(&g_m, &g_r, dt, &near, first, amp); },
                                    [&] { Sway(g_m, g_r, dt, near, first, g_calls); }))
      unitFailed[2]++;
    reset();

    if (!check("update", n, false, [&] { update(&g_m, &g_r, dt); }, [&] { UpdateRope(g_m, g_r, dt, g_calls); })) {
      if (++failed >= 8) break;
      continue;
    }
    killed += g_n.release > 0;
    released += (r0.flags & 0x22) != 0;
    arrived += g_n.arrived > 0;
    fixed += r0.fixed_count != 0 && g_n.release == 0;
    swayed += g_n.velocity > 0;
    hand += std::memcmp(r0.hand, g_r.hand, sizeof r0.hand) != 0;
    strandUpd += std::memcmp(&rec0[r0.index].strand, &g_rec[r0.index].strand, sizeof rec0[0].strand) != 0;

    // The manager: create, acquire, the far end and slot setters, release, the per-frame update.
    if (n % 4 != 0) continue;
    reset();
    make_pool(rng);
    std::memcpy(recStart, g_rec, sizeof recStart);
    std::memcpy(poolStart, g_pool, sizeof poolStart);
    const RopeManager mpool = g_m;
    const auto resetPool = [&] {
      g_m = mpool;
      std::memcpy(g_rec, recStart, sizeof recStart);
      std::memcpy(g_pool, poolStart, sizeof poolStart);
    };
    const auto random_slot = [&] { return rng.chance(90) ? int32_t(rng.next() % 11) : -1; };
    const auto random_cfg = [&] { return rng.chance(75) ? reinterpret_cast<uint64_t>(&g_cfg) : 0; };

    const int32_t kind = int32_t(1 + rng.next() % 7), slot = random_slot();
    const uint64_t cfg = random_cfg();
    uint32_t hExe = 0, hPort = 0;
    g_splatObjOn = rng.chance(60);
    if (unitFailed[3] < 4 && (!check("create", n, true, [&] { hExe = create(&g_m, kind, slot, cfg); },
                                     [&] { hPort = Create(g_m, kind, slot, cfg, g_calls); }) ||
                              hExe != hPort)) {
      std::printf("case %ld create handle exe %x port %x\n", n, hExe, hPort);
      unitFailed[3]++;
    }
    created += hExe != 0;
    reused += hExe != 0 && g_n.release > 0;
    resetPool();

    const uint32_t a0 = rng.chance(30) ? pool_handle(rng) : uint32_t(rng.next());
    const int32_t akind = int32_t(1 + rng.next() % 7), aslot = random_slot();
    const uint64_t acfg = random_cfg();
    const uint32_t user = uint32_t(rng.next()), f984 = uint32_t(rng.next());
    uint32_t aExe = a0, aPort = a0;
    bool okExe = false, okPort = false;
    if (unitFailed[4] < 4 &&
        (!check("acquire", n, true, [&] { okExe = acquire(&g_m, &aExe, akind, aslot, acfg, user, f984); },
                [&] { okPort = Acquire(g_m, &aPort, akind, aslot, acfg, user, f984, g_calls); }) ||
         aExe != aPort || okExe != okPort)) {
      std::printf("case %ld acquire exe %x/%d port %x/%d\n", n, aExe, okExe, aPort, okPort);
      unitFailed[4]++;
    }
    acquiredNew += okExe && aExe != a0;
    g_splatObjOn = false;
    resetPool();

    const uint32_t h1 = pool_handle(rng), h2 = pool_handle(rng), h3 = pool_handle(rng), h4 = pool_handle(rng);
    const uint32_t entity = kHandles[rng.next() % 5], joint = uint32_t(rng.next());
    const Vec3 p1 = rng.vec(20), p2 = rng.vec(20);
    const bool local = rng.chance(30);
    const int32_t slot4 = rng.chance(80) ? int32_t(rng.next() % 3) : random_slot();
    if (unitFailed[5] < 4 && !check("setters", n, true,
                                    [&] {
                                      farEntity(&g_m, h1, entity, &p1, local);
                                      farPoint(&g_m, h2, &p2);
                                      farJoint(&g_m, h3, entity, joint);
                                      setSlot(&g_m, h4, slot4);
                                    },
                                    [&] {
                                      SetFarEntity(g_m, h1, entity, p1, local, g_calls);
                                      SetFarPoint(g_m, h2, p2);
                                      SetFarJoint(g_m, h3, entity, joint);
                                      SetSlot(g_m, h4, slot4, g_calls);
                                    }))
      unitFailed[5]++;
    resetPool();

    const uint32_t r0h = pool_handle(rng);
    const bool now = rng.chance(20), keep = rng.chance(30);
    uint32_t rhExe = r0h, rhPort = r0h;
    g_fadeOn = true;
    if (unitFailed[6] < 4 && (!check("release", n, true, [&] { releaseHandle(&g_m, &rhExe, now, keep); },
                                     [&] { ReleaseHandle(g_m, &rhPort, now, keep, g_calls); }) ||
                              rhExe != rhPort))
      unitFailed[6]++;
    fades += g_n.fade > 0;
    dissolves += g_n.dissolve > 0;
    g_fadeOn = false;
    resetPool();

    if (unitFailed[8] < 4 && !check("release delayed", n, true, [&] { releaseDelayed(&g_m); },
                                    [&] { ReleaseDelayed(g_m, g_calls); }))
      unitFailed[8]++;
    resetPool();

    const uint32_t g1 = pool_handle(rng), g2 = pool_handle(rng), g3 = pool_handle(rng);
    const float specials[4] = {0.0f, 5e-5f, -0.3f, std::numeric_limits<float>::quiet_NaN()};
    const float gt = rng.chance(25) ? specials[rng.next() % 4] : rng.uni(0, 1);
    const auto pick = [&] { return rng.chance(40) ? g_m.delayed[rng.next() % 2] : pool_handle(rng); };
    const uint32_t d0 = pick(), d1 = pick();
    const float dtime = rng.chance(20) ? specials[rng.next() % 4] : rng.uni(0, 4);
    if (unitFailed[9] < 4 && !check("hand calls", n, true,
                                    [&] {
                                      singleHand(&g_m, g1);
                                      twoHands(&g_m, g2);
                                      setGrabTime(&g_m, g3, gt);
                                      delayRelease(&g_m, d0, d1, dtime);
                                      releaseAfter(&g_m, &g1, gt);
                                    },
                                    [&] {
                                      SingleHand(g_m, g1, g_calls);
                                      TwoHands(g_m, g2, g_calls);
                                      SetGrabTime(g_m, g3, gt, g_calls);
                                      DelayRelease(g_m, d0, d1, dtime, g_calls);
                                      ReleaseAfter(g_m, &g1, gt);
                                    }))
      unitFailed[9]++;
    resetPool();

    // The asset table 0x9f0c528 (0x3093c20) for the rope events' HeroRopeConfig, the zip's, the slingshot's, the ledge
    // crest's and the jumps' RopeConfig refs: g_assetRef resolves to an entry of a random kind whose +0x30 is the config.
    const auto assetRef = [&] { return uint64_t(0x80000000u | uint32_t(rng.next())) << 32 | uint32_t(rng.next()); };
    g_assetRef = assetRef();
    g_assetCfg = g_cfg;
    const uint64_t vt = reinterpret_cast<uint64_t>(g_assetVt), cfgp = reinterpret_cast<uint64_t>(&g_assetCfg);
    std::memcpy(&g_assetCfg, &vt, 8);
    g_assetEntry[0] = rng.chance(85) ? 4 : uint8_t(rng.next());
    std::memcpy(g_assetEntry + 0x30, &cfgp, 8);
    g_assetTypeId = rng.chance(50) ? kRopeTypeId : uint32_t(rng.next());
    g_assetIsA = rng.chance(50);
    g_assetIndex = uint32_t(rng.next() % 4);
    o.exe.ref<uint64_t>(0x9f0c560) = reinterpret_cast<uint64_t>(g_assetEntry) - g_assetIndex * sizeof g_assetEntry;

    // HeroRopeAttachEvent 0xaae010 and HeroRopeReleaseEvent 0xaae380 on a pool with kind-7 ropes; the attach's
    // HeroRopeConfig asset ref (+0x144): none, g_assetRef or another ref.
    for (int i = 0; i < kPool; i++)
      if (g_pool[i].kind != 0 && rng.chance(40)) {
        g_pool[i].kind = 7;
        g_pool[i].slot = rng.chance(80) ? int32_t(rng.next() % 3) : random_slot();
      }
    {
      alignas(16) static uint8_t ev[0x160];
      std::memset(ev, 0, sizeof ev);
      const int32_t hand = rng.chance(80) ? int32_t(rng.next() % 3) : (rng.chance(50) ? -1 : random_slot());
      const float autoRelease = rng.chance(40) ? -1.0f : rng.uni(0, 1);
      const uint64_t ropeRef = rng.chance(40) ? 0 : rng.chance(80) ? g_assetRef : assetRef();
      std::memcpy(ev + 0x144, &ropeRef, 8);
      std::memcpy(ev + 0x150, &hand, 4);
      std::memcpy(ev + 0x154, &autoRelease, 4);
      const int32_t releaseHand = rng.chance(80) ? int32_t(rng.next() % 3) : (rng.chance(50) ? -1 : random_slot());
      if (unitFailed[15] < 4 &&
          !check("rope events", n, true,
                 [&] {
                   ropeAttach(&g_m, ev);
                   std::memcpy(ev + 0x138, &releaseHand, 4);
                   ropeRelease(&g_m, ev);
                   std::memset(ev + 0x138, 0, 4);
                 },
                 [&] {
                   RopeAttachEvent(g_m, hand, autoRelease, g_stateCalls.RopeAsset(ropeRef), g_calls);
                   RopeReleaseEvent(g_m, releaseHand, g_calls);
                 }))
        unitFailed[15]++;
      attachEvents += g_n.release > 0;
      attachAssets += g_stateCalls.RopeAsset(ropeRef) != 0;
    }
    resetPool();

    std::memset(&g_zip, 0, sizeof g_zip);
    zip::WebZipProc& z = g_zip;
    const uint64_t cache = reinterpret_cast<uint64_t>(g_zipCache), mgr = reinterpret_cast<uint64_t>(&g_m);
    std::memcpy(z.state_base + 0xf0, &cache, 8);
    std::memcpy(g_zipCache + 0x2e8, &mgr, 8);
    z.rope_ref = rng.chance(60) ? (rng.chance(80) ? g_assetRef : assetRef())
                                : (rng.chance(50) ? 0 : rng.next() & 0x7fffffffffffffffull);
    z.target_entity = kHandles[rng.next() % 5];
    z.left_entity = kHandles[rng.next() % 5];
    z.right_entity = kHandles[rng.next() % 5];
    z.td_2b = rng.chance(40) ? uint32_t(rng.next()) | 1 : 0;
    for (uint32_t& h : z.lines) h = rng.chance(50) ? pool_handle(rng) : rng.chance(50) ? 0 : uint32_t(rng.next());
    z.p168 = rng.vec(20);
    z.p174 = rng.vec(20);
    z.anim_time = rng.uni(0, 1);
    g_phaseTime = rng.chance(5) ? NAN : rng.uni(0, 1.2f);
    g_phaseOwner = &g_zip;
    z.b1bb = uint8_t(rng.chance(85));
    z.b1ba = uint8_t(rng.chance(15));
    z.has168 = uint8_t(rng.chance(60));
    z.has174 = uint8_t(rng.chance(60));
    z.line_hands = uint32_t(rng.next() % 5);
    const zip::WebZipProc zStart = z;
    static zip::WebZipProc zExe;
    if (unitFailed[10] < 4 &&
        (!check("zip lines", n, true, [&] { g_zip = zStart, zipLines(&g_zip), zExe = g_zip; },
                [&] { g_zip = zStart, ZipLines(g_zip, g_phaseTime, g_stateCalls); }) ||
         std::memcmp(&zExe, &g_zip, sizeof g_zip) != 0)) {
      diff("zip", &zExe, &g_zip, sizeof g_zip, 8);
      unitFailed[10]++;
    }
    zipShots += zExe.b1ba && !zStart.b1ba;
    zipLinesShot += (zExe.lines[0] != zStart.lines[0]) + (zExe.lines[1] != zStart.lines[1]);
    zipAsset += g_stateCalls.RopeAsset(zStart.rope_ref) != 0 && zExe.b1ba && !zStart.b1ba;
    resetPool();

    std::memset(&g_sling, 0, sizeof g_sling);
    abilities::SlingshotProc& s = g_sling;
    std::memcpy(s.base + 0xf0, &cache, 8);
    s.lineAsset = rng.chance(50) ? (rng.chance(80) ? g_assetRef : assetRef())
                                 : (rng.chance(50) ? 0 : rng.next() & 0x7fffffffffffffffull);
    s.leftId = kHandles[rng.next() % 5];
    s.rightId = kHandles[rng.next() % 5];
    s.leftBone = rng.chance(40) ? uint32_t(rng.next()) | 1 : 0;
    s.rightBone = rng.chance(40) ? uint32_t(rng.next()) | 1 : 0;
    s.left = rng.vec(20);
    s.right = rng.vec(20);
    for (uint32_t* h : {&s.lineLeft, &s.lineRight})
      *h = rng.chance(50) ? pool_handle(rng) : rng.chance(50) ? 0 : uint32_t(rng.next());
    s.lineTime = rng.chance(10) ? 0.0f : rng.uni(0, 1);
    s.linesFired = uint8_t(rng.chance(15));
    g_phaseTime = rng.chance(5) ? NAN : rng.uni(0, 1.2f);
    g_phaseOwner = &g_sling;
    const abilities::SlingshotProc sStart = s;
    static abilities::SlingshotProc sExe;
    if (unitFailed[11] < 4 &&
        (!check("sling lines", n, true, [&] { g_sling = sStart, slingLines(&g_sling), sExe = g_sling; },
                [&] { g_sling = sStart, SlingshotLinesFire(g_sling, g_phaseTime, g_stateCalls); }) ||
         std::memcmp(&sExe, &g_sling, sizeof g_sling) != 0)) {
      diff("sling", &sExe, &g_sling, sizeof g_sling, 8);
      unitFailed[11]++;
    }
    slingShots += sExe.linesFired && !sStart.linesFired;
    slingJoints += sExe.linesFired && !sStart.linesFired && (sStart.leftBone || sStart.rightBone);
    resetPool();

    std::memset(&g_crest, 0, sizeof g_crest);
    zip::LedgeCrestProc& lc = g_crest;
    const uint64_t actor = reinterpret_cast<uint64_t>(&g_crestActorSlot);
    const float dtScale = rng.uni(0.5f, 2.0f);
    std::memcpy(lc.base + 0x10, &actor, 8);
    std::memcpy(lc.base + 0x18, &dtScale, 4);
    std::memcpy(lc.base + 0xf0, &cache, 8);
    lc.base[0x25] = 1;
    lc.ledge_h[0] = uint32_t(rng.next());
    lc.ledge_h[1] = rng.chance(80) ? 0 : uint32_t(rng.next());
    lc.ledge_t = rng.uni(0, 1);
    lc.ledge_flag = uint8_t(rng.chance(50) ? 0 : rng.next());
    if (rng.chance(50))
      lc.lines[0] = lc.lines[1] = ~0u;
    else
      for (uint32_t& h : lc.lines) h = rng.chance(60) ? pool_handle(rng) : rng.chance(50) ? 0 : uint32_t(rng.next());
    lc.line_start = rng.chance(40) ? 0xff : uint8_t(rng.chance(85) ? 1 + rng.next() % 3 : rng.next());
    lc.line_stop = rng.chance(60) ? 0xff : uint8_t(rng.next() % 4);
    for (uint32_t& h : g_m.delayed) h = rng.chance(60) ? pool_handle(rng) : 0;
    g_m.delay_timer = rng.chance(30) ? -1.0f : rng.uni(0, 2);
    g_ledge = {rng.vec(30), rng.chance(10) ? Vec3{0, 1, 0} : rng.dir()};
    std::memcpy(&g_ledgeH, lc.ledge_h, 8);
    g_ledgeT = lc.ledge_t;
    g_ledgeFlag = lc.ledge_flag != 0;
    fill_floats(rng, g_crestActor, sizeof g_crestActor, 5);
    g_crestActor[0x5f] = 0;
    fill_floats(rng, &g_jointMat, sizeof g_jointMat, 2);
    g_phaseOwner = &g_crest;
    const float crestDt = rng.uni(0, 0.05f);
    const bool crestPair = g_m.delayed[0] || g_m.delayed[1];
    const zip::LedgeCrestProc cStart = lc;
    static zip::LedgeCrestProc cExe;
    zip::LedgeCrestProc* const crestList[2] = {&g_crest, &g_crest};
    if (unitFailed[12] < 4 &&
        (!check("ledge crest lines", n, true,
                [&] {
                  g_crest = cStart, g_crestJoints = true;
                  crestBatch(crestList, 1, crestDt);
                  g_crestJoints = false, cExe = g_crest;
                },
                [&] { g_crest = cStart, LedgeCrestLines(g_crest, g_crestWorld, g_stateCalls); }) ||
         std::memcmp(&cExe, &g_crest, sizeof g_crest) != 0)) {
      diff("crest", &cExe, &g_crest, sizeof g_crest, 8);
      unitFailed[12]++;
    }
    crestShots += cStart.line_start != 0xff;
    crestTaken += cStart.lines[0] == ~0u && crestPair;
    crestStops += cStart.line_stop != 0xff;
    resetPool();

    const bool hasNext = rng.chance(85);
    g_nextIsJump = rng.chance(50);
    for (uint32_t& h : g_crest.lines) h = rng.chance(70) ? pool_handle(rng) : rng.chance(50) ? ~0u : 0;
    const zip::LedgeCrestProc eStart = g_crest;
    if (unitFailed[13] < 4 &&
        (!check("ledge crest exit", n, true,
                [&] { g_crest = eStart, crestExit(&g_crest, hasNext ? g_nextClass : nullptr), cExe = g_crest; },
                [&] { g_crest = eStart, LedgeCrestExitLines(g_crest, hasNext && g_nextIsJump, g_stateCalls); }) ||
         std::memcmp(&cExe, &g_crest, sizeof g_crest) != 0)) {
      diff("crest exit", &cExe, &g_crest, sizeof g_crest, 8);
      unitFailed[13]++;
    }
    crestDrops += hasNext && g_nextIsJump;
    resetPool();

    std::memset(&g_jump, 0, sizeof g_jump);
    state::FallProc& jp = g_jump;
    jp.vtable = reinterpret_cast<uint64_t>(g_jumpVt);
    jp.cache = cache;
    const auto timer = [&] { return rng.chance(30) ? -1.0f : rng.chance(5) ? NAN : rng.uni(0, 1.2f); };
    jp.webTimer1 = timer();
    jp.webTimer2 = timer();
    jp.webCfg = rng.chance(50) ? (rng.chance(80) ? g_assetRef : assetRef())
                               : (rng.chance(50) ? 0 : rng.next() & 0x7fffffffffffffffull);
    g_phaseTime = rng.chance(5) ? NAN : rng.uni(0, 1.2f);
    g_phaseOwner = &g_jump;
    g_far = rng.vec(40);
    g_farEntity = kHandles[rng.next() % 5];
    for (uint32_t& h : g_m.delayed) h = rng.chance(60) ? pool_handle(rng) : 0;
    g_m.delay_timer = rng.chance(30) ? -1.0f : rng.uni(0, 2);
    const state::FallProc jStart = jp;
    static state::FallProc jExe;
    long farExe = 0, farPort = 0;
    if (unitFailed[14] < 4 &&
        (!check("jump lines", n, true,
                [&] { g_jump = jStart, g_farCalls = 0, jumpLines(&g_jump), farExe = g_farCalls, jExe = g_jump; },
                [&] {
                  g_jump = jStart, g_farCalls = 0;
                  JumpVf35(g_jump, g_phaseTime, g_stateCalls, g_farEnd);
                  farPort = g_farCalls;
                }) ||
         farExe != farPort || std::memcmp(&jExe, &g_jump, sizeof g_jump) != 0)) {
      diff("jump", &jExe, &g_jump, sizeof g_jump, 8);
      unitFailed[14]++;
    }
    jumpShots += farExe;
    jumpReleases += jStart.webTimer2 >= 0.0f && g_phaseTime >= jStart.webTimer2;
    resetPool();

    fill_floats(rng, &g_jumpActor, sizeof g_jumpActor, 30);
    g_jumpActorSlot = rng.chance(10) ? nullptr : &g_jumpActor;
    const uint64_t actorSlot = reinterpret_cast<uint64_t>(&g_jumpActorSlot);
    std::memcpy(g_overLedge + 0x10, &actorSlot, 8);
    {
      Vec3 at{};
      uint32_t entity = 0x5a5a5a5a;
      jumpFarEnd(g_overLedge, &at, &entity);
      static const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      const Vec3 want = state::JumpFarEndPoint(g_jumpActorSlot ? *g_jumpActorSlot : kIdentity);
      if (entity != 0 || std::memcmp(&at, &want, sizeof at) != 0) {
        if (unitFailed[15]++ < 4)
          std::printf("case %ld jump far end mismatch: exe %a %a %a port %a %a %a\n", n, at.x, at.y, at.z, want.x,
                      want.y, want.z);
      }
    }

    state::OverLedgeLine ol{kHandles[rng.next() % 5], rng.vec(10)};
    std::memcpy(g_overLedge + 0x498, &ol, sizeof ol);
    {
      Vec3 at{};
      uint32_t entity = 0;
      overLedgeFarEnd(g_overLedge, &at, &entity);
      const Vec3 want = state::OverLedgeFarEndPoint(ol, platformOf(ol.entity));
      if (entity != ol.entity || std::memcmp(&at, &want, sizeof at) != 0) {
        if (unitFailed[15]++ < 4)
          std::printf("case %ld over-ledge far end mismatch: exe %a %a %a port %a %a %a\n", n, at.x, at.y, at.z,
                      want.x, want.y, want.z);
      }
    }

    state::OverLedgeData od{};
    g_ledgeH = rng.next();
    g_ledgeT = rng.uni(0, 1);
    g_ledgeFlag = rng.chance(50);
    std::memcpy(od.handle, &g_ledgeH, 8);
    od.t = g_ledgeT;
    od.flag = g_ledgeFlag ? uint8_t(1 + rng.next() % 255) : 0;
    g_ledgeEntity = 0x101 + uint32_t(rng.next() % 3);  // 0x12f2f90 does not check 0x28a8970 for null
    g_ledge = {rng.vec(30), rng.dir()};
    g_actorPos = rng.vec(30);
    g_actorPosProc = g_overLedge;
    std::memset(g_overLedge + 0x498, 0xcd, 0x10);
    overLedgeEnter(g_overLedge, &od);
    g_actorPosProc = nullptr;
    {
      state::LedgeRef r{};
      r.point = g_ledge.point;
      const state::OverLedgeLine want = state::OverLedgeLineEnter(r, g_ledgeEntity, platformOf(g_ledgeEntity));
      if (std::memcmp(g_overLedge + 0x498, &want, sizeof want) != 0) {
        if (unitFailed[15]++ < 4) {
          std::printf("case %ld over-ledge enter mismatch\n", n);
          diff("over-ledge", g_overLedge + 0x498, &want, sizeof want, 4);
        }
      }
    }
    overLedgeEnters++;

    if (unitFailed[7] < 4 && !check("manager update", n, true, [&] { updateManager(&g_m, dt); },
                                    [&] { UpdateManager(g_m, dt, g_calls); }))
      unitFailed[7]++;
    callbacks += g_n.callback > 0;
    delayed += mpool.delay_timer > 0 && g_m.delay_timer == -1.0f;
  }
  for (long f : unitFailed) failed += f;
  std::printf("%ld cases, %ld failed; %ld killed, %ld released or retracting, %ld arrived, %ld fixed polylines, "
              "%ld sway motion, %ld hand curves, %ld strand updates\n",
              cases, failed, killed, released, arrived, fixed, swayed, hand, strandUpd);
  std::printf("manager: %ld created (%ld reusing a released rope), %ld acquired new, %ld fades, %ld dissolve sounds, "
              "%ld callbacks, %ld delayed releases\n",
              created, reused, acquiredNew, fades, dissolves, callbacks, delayed);
  std::printf("zip lines: %ld shots, %ld new line handles, %ld shots on an asset config\n", zipShots, zipLinesShot,
              zipAsset);
  std::printf("sling lines: %ld shots, %ld with a joint far end\n", slingShots, slingJoints);
  std::printf("ledge crest lines: %ld shots, %ld delayed pairs taken, %ld stops; exit: %ld drops into a jump\n", crestShots, crestTaken, crestStops,
              crestDrops);
  std::printf("jump lines: %ld shots, %ld delayed releases; far ends and %ld over-ledge enters checked\n", jumpShots,
              jumpReleases, overLedgeEnters);
  std::printf("rope events: %ld attach/release pairs releasing a rope, %ld attaches with a HeroRopeConfig asset, %ld mismatches\n",
              attachEvents, attachAssets, unitFailed[15]);
  return failed || unitFailed[15] ? 1 : 0;
}

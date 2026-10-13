// Oracle test of HeroStateSyncedThrow's event step 0x1276d30, batch B 0x12767b0 (its loop and the per-instance direction step),
// SetThrow 0x1276a60 with the facing request 0x1276f10 (real in the exe, port: StSetThrow) and the Local's step 0x1277da0
// (port/state/synced_throw_run.cpp, msm2/state_synced_throw_run.h): the originals from Spider-Man2.exe next to the port on random
// instance bytes, caches, entities, directions (zero / NaN / huge) and engine answers. Every engine call is a logging stub; the hero's id
// 0x29ba730 is replaced by the same code (the swing oracle's stub would otherwise answer). Compares the instance bytes of both objects, the
// message and manager bytes the functions write, and the call logs.
// Usage: state_synced_throw_run_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_synced_throw_run.h"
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
  kTip = 1, kTis, kEntity, kHit, k145, kPost, kVf6, kCombat, k995, kPos, kPlat, kResolve, kVf48, kIsA, kTravel, kAlign, kFaceE, kFaceD, kFaceM,
  kBlend, k14563, kEvent, k10def, kTarget, kTargetDir, kEntityPos, kFind, kWindow, k10478, kGt, kClip, kPlaying, kCreate, kMotion, k0f0cb, k1458, kMove,
  kPoseAttach, kPoseRelease, kPriusNew, kPriusInit, kAddGuest, kCreateMgr, kPriusDtor1, kPriusDtor2, k29ba570, kGraphReq, kStart, kHandleGet, kLookup, kCfgBegin, kCfgFloat,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t proc[0x148] = {}, local[0x188] = {}, cache[0x300] = {}, actor[0x100] = {}, object[0x40] = {}, plat[0x20] = {}, camObj[0x20] = {},
                      entity[0x40] = {}, mod[0x20] = {}, mgr[0xd00] = {}, msg[0x200] = {}, sam[0xc00] = {}, blendObj[0x20] = {}, mover[0x800] = {}, poseObj[0x20] = {}, animComp[0x100] = {}, localX[2][0x188] = {}, newObj[0x40] = {}, graph[0x20] = {}, c128[0x20] = {},
                      c1f0[0x20] = {}, tgtEnt[0x40] = {};
  const void* procVt[0x40] = {};
  const void* modVt[0x40] = {};
  const void* poseVt[0x20] = {};
  float pos[3], epos[3], tdir[3];
  float tip, tis, ev, ev2, gt, clip, mdisp[3], mhead[3];
  bool playing, check1458;
  float cf[5];
  uint32_t graphHandle;
  bool vf6, hasEntity, hasMod, hasMgr, hasTarget, hasState, hasSam, window, combat;
  uint32_t modKind;  // 0 neither, 1 0xc24e950, 2 0xc24e750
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
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }
uint32_t idOf(const uint8_t* a) {
  return uint32_t(ld<uint16_t>(a + 8) & 0x7ff) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff);
}

MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI float s_tip(void*, uint32_t) { return val(kTip), c.tip; }
MSABI float s_tis(void*) { return val(kTis), c.tis; }
MSABI void* s_entity(const uint32_t* id) {
  val(kEntity), val(*id);
  return *id & 1 ? (c.hasEntity ? static_cast<void*>(c.entity) : nullptr) : nullptr;
}
MSABI void s_hit(uint32_t t, uint32_t kind, uint32_t hero) { val(kHit), val(t), val(kind), val(hero); }
MSABI void s_145(void* actor, uint32_t e, void* entity) { need(actor == c.actor), val(k145), val(e), val(uint64_t(entity)); }
MSABI void* s_post(void*, uint32_t key, uint32_t hero, uint32_t r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(key), val(hero), val(r9), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
  return c.msg;
}
MSABI bool s_vf6(void*) { return val(kVf6), c.vf6; }
MSABI void* s_combat(void* comp) { return val(kCombat), comp == c.camObj ? (c.combat ? static_cast<void*>(c.camObj + 8) : nullptr) : nullptr; }
MSABI void s_995(void* comp, uint32_t id, float one) { val(k995), val(uint64_t(comp)), val(id), val(one); }
MSABI float* s_pos(void*) { return val(kPos), c.pos; }
MSABI float* s_plat(void* plat, float* out, const float* from, const float* dir) {
  need(plat == c.plat);
  val(kPlat), put_bytes(from, 12), put_bytes(dir, 12);
  for (int i = 0; i < 3; i++) out[i] = dir[i] * 0.5f + from[i];
  return out;
}
uint8_t* g_extra[2];  // the batch test's other instances
MSABI void* s_resolve(const uint8_t* handle) {
  size_t off = size_t(handle - c.proc);
  for (uint8_t* e : g_extra)
    if (handle >= e && handle < e + 0x148) off = size_t(handle - e);
  val(kResolve), val(uint32_t(off));
  if (off == 0x108) return c.hasMod ? static_cast<void*>(c.mod) : nullptr;
  if (off == 0x100) return c.hasMgr ? static_cast<void*>(c.mgr) : nullptr;
  need(false);
  return nullptr;
}
MSABI const void* s_vf48(void* comp) { return need(comp == c.mod), val(kVf48), reinterpret_cast<const void*>(img() + 0x1000); }
MSABI bool s_isA(const void* cls, const void* target) {
  need(cls == reinterpret_cast<const void*>(img() + 0x1000));
  val(kIsA), val(rva(target));
  return (rva(target) == 0xc24e950 && c.modKind == 1) || (rva(target) == 0xc24e750 && c.modKind == 2);
}
MSABI void s_travel(void* comp, const float* d) { need(comp == c.mod), val(kTravel), put_bytes(d, 12); }
MSABI void s_align(void* comp, const float* d) { need(comp == c.mod), val(kAlign), put_bytes(d, 12); }
MSABI void s_faceE(void* self, void* e, uint32_t, uint32_t, float blend, uint64_t) { need(self == c.proc), val(kFaceE), val(uint64_t(e)), val(blend); }
MSABI void s_faceD(void* self, const uint8_t* d, uint32_t, uint32_t, float blend, uint64_t) {
  need(self == c.proc);
  val(kFaceD), put_bytes(d, 12), val(blend);
}
MSABI void s_faceM(void* c1f0, void* m, uint32_t a, uint32_t b) { need(c1f0 == c.c1f0 && m == c.mgr), val(kFaceM), val(a), val(b); }
MSABI void s_blend(void* o, float v) { need(o == c.blendObj), val(kBlend), val(v); }
MSABI void s_14563(void* actor, void* p, uint32_t z) {
  need(actor == c.actor);
  const uint8_t* q = reinterpret_cast<uint8_t*>(p);
  size_t off = size_t(q - c.local);
  for (auto& x : c.localX)
    if (q >= x && q < x + 0x188) off = size_t(q - x);
  val(k14563), val(uint32_t(off)), val(z);
}
float evFor(uint32_t hash) { return hash == 0xf31c709e ? c.ev2 : c.ev; }  // the two release events answer differently
MSABI float s_event(void* actor, uint32_t hash, uint32_t z) { return need(actor == c.actor), val(kEvent), val(hash), val(z), evFor(hash); }
MSABI void s_10def(void* o) { need(o == c.camObj), val(k10def); }
MSABI void* s_target(void* o, uint32_t four, uint8_t one) { return need(o == c.c128), val(kTarget), val(four), val(one), c.hasTarget ? static_cast<void*>(c.tgtEnt) : nullptr; }
MSABI void s_targetDir(void* o, float* out, uint32_t four) {
  need(o == c.c128);
  val(kTargetDir), val(four);
  std::memcpy(out, c.tdir, 12);
}
MSABI float* s_epos(void* e) { return val(kEntityPos), val(uint64_t(e)), c.epos; }
void* find(uint32_t path, const void* cls) {
  val(kFind), val(path), val(rva(cls));
  if (rva(cls) == 0xba9e3a0) return c.animComp;
  return rva(cls) == 0xb23e310 ? (c.hasState ? static_cast<void*>(c.proc) : nullptr) : (c.hasSam ? static_cast<void*>(c.sam) : nullptr);
}
MSABI void* s_find1(void* a, const void* cls) { return need(a == c.actor + 0x80), find(1, cls); }
MSABI void* s_find2(void* a, const void* cls) { return need(a == c.actor + 0x58), find(2, cls); }
MSABI bool s_window(void* m, uint32_t id) { return need(m == c.sam), val(kWindow), val(id), c.window; }
MSABI void s_10478(void* o) { need(o == c.c128), val(k10478); }

MSABI float s_gt(void* g, uint32_t z) { return need(g == c.graph), val(kGt), val(z), c.gt; }
MSABI float s_clip(void* g, uint32_t z) { return need(g == c.graph || g == c.animComp), val(kClip), val(uint64_t(g == c.animComp)), val(z), c.clip; }
MSABI bool s_playing(void* m, uint32_t id) { return need(m == c.sam), val(kPlaying), val(id), c.playing; }
MSABI void* s_create(void* actor, const void* cls, const uint8_t* desc) {
  need(actor == c.actor);
  if (rva(cls) == 0xb87e080) {
    val(kCreateMgr), val(ld<uint32_t>(desc + 8)), val(ld<uint32_t>(desc + 0x20)), val(ld<uint32_t>(desc + 0x28)), val(ld<uint32_t>(desc + 0x2c));
    return c.newObj;
  }
  val(kCreate), val(rva(cls)), put_bytes(desc, rva(cls) == 0xc24e950 ? 0x18 : 0x1e);
  return c.newObj;
}
MSABI void s_motion(void* m, uint32_t id, float* disp, float* heading, void* five) {
  need(m == c.sam && five == nullptr);
  val(kMotion), val(id), put_bytes(disp, 12), put_bytes(heading, 12);
  std::memcpy(disp, c.mdisp, 12), std::memcpy(heading, c.mhead, 12);
}
MSABI void s_0f0cb(void* actor, const float* d) { need(actor == c.actor), val(k0f0cb), put_bytes(d, 12); }
MSABI bool s_1458(void* actor, float a, float b) { return need(actor == c.actor), val(k1458), val(a), val(b), c.check1458; }
MSABI void s_move(void* mover, const float* d, const float* h, uint8_t one, uint8_t z) {
  need(mover == c.mover);
  val(kMove), put_bytes(d, 12), put_bytes(h, 12), val(one), val(z);
}
MSABI void s_poseAttach(void* o, uint32_t a) { need(o == c.poseObj), val(kPoseAttach), val(a); }
MSABI void s_poseRelease(void* o, uint32_t a) { need(o == c.poseObj), val(kPoseRelease), val(a); }

MSABI void* s_priusNew(void* d) { return val(kPriusNew), d; }
MSABI void s_priusInit(void*) { val(kPriusInit); }
MSABI void s_addGuest(void*, uint32_t id, uint32_t a, uint32_t z) { val(kAddGuest), val(id), val(a), val(z); }
MSABI void s_priusDtor1(void*) { val(kPriusDtor1); }
MSABI void s_priusDtor2(void*) { val(kPriusDtor2); }
MSABI void s_29ba570(void* comp, uint32_t z) { need(comp == c.sam), val(k29ba570), val(z); }
MSABI void s_graphReq(void* comp, void*, uint32_t anim, uint32_t r9, float st20, uint64_t st28) {
  need(comp == c.animComp);
  val(kGraphReq), val(anim), val(r9), val(st20), val(st28);
}
MSABI void s_start(void* m, uint32_t id) { need(m == c.newObj), val(kStart), val(id); }
MSABI void s_handleGet(void* comp70, uint32_t* slot, uint32_t z) {
  need(comp70 == c.animComp + 0x70);
  val(kHandleGet), val(z);
  *slot = c.graphHandle;
}
MSABI void* s_lookup(void*, uint32_t handle) { return val(kLookup), val(handle), c.object + 0x10; }
MSABI void s_cfgBegin(void*, void* actor, void* owner, float x3, float st20) {
  need(actor == c.actor);
  val(kCfgBegin), val(uint64_t(owner)), val(x3), val(st20);
}
MSABI float s_cfgFloat(void*, uint32_t hash) {
  val(kCfgFloat), val(hash);
  return hash == 0x737a70ab ? c.cf[0] : hash == 0x5c8c0ec0 ? c.cf[1] : hash == 0x7452c742 ? c.cf[2] : hash == 0xf7b9026f ? c.cf[3] : c.cf[4];
}

struct Port final : SyncedThrowRunEnv {
  float TimeInPhase() override { return val(kTip), c.tip; }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), id & 1 && c.hasEntity ? c.entity : nullptr; }
  uint32_t HeroId() override { return idOf(c.actor); }
  void AddHit(uint32_t t, uint32_t kind, uint32_t hero) override { val(kHit), val(t), val(kind), val(hero); }
  void Call145a610(const uint8_t* e) override { val(k145), val(uint32_t(0xe)), val(uint64_t(e)); }
  uint8_t* PostMessage(uint32_t key, uint32_t hero) override {
    val(kPost), val(key), val(hero), val(uint32_t(0)), val(uint32_t(0)), val(uint8_t(0)), val(uint64_t(0)), val(uint32_t(0)), val(uint8_t(1)),
        val(0.0f), val(0.0f), val(uint64_t(0)), val(uint64_t(0));
    return c.msg;
  }
  bool Vf6() override { return val(kVf6), c.vf6; }
  uint64_t CombatComp() override { return val(kCombat), c.combat ? uint64_t(c.camObj + 8) : 0; }
  void Call995b20(uint64_t comp, uint32_t id) override { val(k995), val(comp), val(id), val(1.0f); }
  Vec3 ActorPosition() override { return val(kPos), ld<Vec3>(reinterpret_cast<uint8_t*>(c.pos)); }
  Vec3 PlatformDir(const Vec3& from, const Vec3& dir) override {
    val(kPlat), put_bytes(&from, 12), put_bytes(&dir, 12);
    return {dir.x * 0.5f + from.x, dir.y * 0.5f + from.y, dir.z * 0.5f + from.z};
  }
  uint64_t Modifier() override { return val(kResolve), val(uint32_t(0x108)), c.hasMod ? uint64_t(c.mod) : 0; }
  bool ModifierIsA(uint64_t, uint32_t cls) override { return val(kVf48), val(kIsA), val(cls), (cls == 0xc24e950 && c.modKind == 1) || (cls == 0xc24e750 && c.modKind == 2); }
  void SetTravelDir(uint64_t, const Vec3& d) override { val(kTravel), put_bytes(&d, 12); }
  void SetAlignPos(uint64_t, const Vec3& d) override { val(kAlign), put_bytes(&d, 12); }
  void FaceEntity(const uint8_t* e, float blend) override { val(kFaceE), val(uint64_t(e)), val(blend); }
  void FaceDir(const uint8_t* d, float blend) override { val(kFaceD), put_bytes(d, 12), val(blend); }
  uint64_t Manager() override { return val(kResolve), val(uint32_t(0x100)), c.hasMgr ? uint64_t(c.mgr) : 0; }
  void FaceManager(uint64_t) override { val(kFaceM), val(uint32_t(0)), val(uint32_t(0)); }
  void ManagerOr2(uint64_t) override { c.mgr[0xc8c] |= 2; }
  float TimeInState() override { return val(kTis), c.tis; }
  void Blend(float v) override { val(kBlend), val(v); }
  void Call14563e0() override { val(k14563), val(uint32_t(0x148)), val(uint32_t(0)); }
  float EventTime(uint32_t hash) override { return val(kEvent), val(hash), val(uint32_t(0)), evFor(hash); }
  void Call10def50() override { val(k10def); }
  const uint8_t* TargetOf() override { return val(kTarget), val(uint32_t(4)), val(uint8_t(1)), c.hasTarget ? c.tgtEnt : nullptr; }
  Vec3 TargetDir() override { return val(kTargetDir), val(uint32_t(4)), ld<Vec3>(reinterpret_cast<uint8_t*>(c.tdir)); }
  Vec3 EntityPosition(const uint8_t* e) override { return val(kEntityPos), val(uint64_t(e)), ld<Vec3>(reinterpret_cast<uint8_t*>(c.epos)); }
  Vec3 ActorFacing() override {
    const uint8_t* o = ld<uint64_t>(c.actor) ? c.object : reinterpret_cast<const uint8_t*>(img() + 0xa019980);
    return ld<Vec3>(o + 0x20);
  }
  SyncedThrowProc* ThrowState() override {
    val(kFind), val(uint32_t(ld<uint16_t>(c.actor + 0x88) > 0 ? 1 : 2)), val(uint32_t(0xb23e310));
    return c.hasState ? reinterpret_cast<SyncedThrowProc*>(c.proc) : nullptr;
  }
  uint64_t Sam() override {
    val(kFind), val(uint32_t(ld<uint16_t>(c.actor + 0x88) > 0 ? 1 : 2)), val(uint32_t(0xb87e080));
    return c.hasSam ? uint64_t(c.sam) : 0;
  }
  bool WindowOpen(uint64_t, uint32_t id) override { return val(kWindow), val(id), c.window; }
  void Call10478d0() override { val(k10478); }
  void Call29ba570(uint64_t) override { val(k29ba570), val(uint32_t(0)); }
  uint64_t CreateManager(uint32_t anim, uint32_t f13c, uint32_t f140, uint32_t target, uint32_t* handle) override {
    val(kPriusNew), val(kPriusInit), val(kAddGuest), val(target), val(anim), val(uint32_t(0));
    val(kCreateMgr), val(anim), val(f13c), val(f140), val(uint32_t(1));
    *handle = ld<uint32_t>(c.newObj + 0x1c);
    return uint64_t(c.newObj);
  }
  void DestroyDescriptor() override { val(kPriusDtor1), val(kPriusDtor2); }
  uint64_t AnimController() override {
    val(kFind), val(uint32_t(ld<uint16_t>(c.actor + 0x88) > 0 ? 1 : 2)), val(uint32_t(0xba9e3a0));
    return uint64_t(c.animComp);
  }
  void GraphRequest(uint64_t, uint32_t anim) override { val(kGraphReq), val(anim), val(uint32_t(0)), val(-1.0f), val(uint64_t(0)); }
  void StartManager(uint64_t, uint32_t hero) override { val(kStart), val(hero); }
  uint64_t OwnerRecord(uint64_t) override { return val(kHandleGet), val(uint32_t(0)), val(kLookup), val(c.graphHandle), uint64_t(c.object + 0x10); }
  void ConfigBegin(uint64_t owner) override { val(kCfgBegin), val(owner), val(0.0f), val(1e30f); }
  float ConfigFloat(uint32_t hash) override {
    val(kCfgFloat), val(hash);
    return hash == 0x737a70ab ? c.cf[0] : hash == 0x5c8c0ec0 ? c.cf[1] : hash == 0x7452c742 ? c.cf[2] : hash == 0xf7b9026f ? c.cf[3] : c.cf[4];
  }
  float ClipLengthOf(uint64_t) override { return val(kClip), val(uint64_t(1)), val(uint32_t(0)), c.clip; }
  float GraphTime() override { return val(kGt), val(uint32_t(0)), c.gt; }
  float ClipLength() override { return val(kClip), val(uint64_t(0)), val(uint32_t(0)), c.clip; }
  void MoverOr(uint32_t bits) override { put<uint32_t>(c.mover + 0x77c, ld<uint32_t>(c.mover + 0x77c) | bits); }
  void MoverAnd(uint32_t keep) override { put<uint32_t>(c.mover + 0x77c, ld<uint32_t>(c.mover + 0x77c) & keep); }
  void PoseAttach() override { val(kPoseAttach), val(uint32_t(0x20)); }
  void PoseRelease() override { val(kPoseRelease), val(uint32_t(0x20)); }
  bool IsPlaying(uint64_t, uint32_t id) override { return val(kPlaying), val(id), c.playing; }
  uint32_t CreateModifier(uint32_t cls, const uint8_t* desc, uint32_t size) override {
    val(kCreate), val(cls), put_bytes(desc, size);
    return ld<uint32_t>(c.newObj + 0x1c);
  }
  void SamClearBa8(uint64_t) override { put<uint32_t>(c.sam + 0xba8, 0); }
  void Motion(uint64_t, uint32_t id, Vec3* disp, Vec3* heading) override {
    val(kMotion), val(id), put_bytes(disp, 12), put_bytes(heading, 12);
    std::memcpy(disp, c.mdisp, 12), std::memcpy(heading, c.mhead, 12);
  }
  void Call0f0cb50(const Vec3& d) override { val(k0f0cb), put_bytes(&d, 12); }
  bool Check1458ce0() override { return val(k1458), val(-1.0f), val(-1.0f), c.check1458; }
  void MoverMove(const Vec3& d, const Vec3& h) override { val(kMove), put_bytes(&d, 12), put_bytes(&h, 12), val(uint8_t(1)), val(uint8_t(0)); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_synced_throw_run_oracle"};
  Rng r(66);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0x3673d20, (const void*)&s_tip},      {0x3673d70, (const void*)&s_tis},    {0x28a8970, (const void*)&s_entity},
      {0xbe0df0, (const void*)&s_hit},     {0x145a610, (const void*)&s_145},      {0x2a3eea0, (const void*)&s_post},   {0x10395b0, (const void*)&s_combat},
      {0x995b20, (const void*)&s_995},     {0x29ba760, (const void*)&s_pos},      {0x3533ae0, (const void*)&s_plat},   {0x29bd7b0, (const void*)&s_resolve},
      {0x29ba530, (const void*)&s_isA},    {0x369bbf0, (const void*)&s_travel},   {0x369a930, (const void*)&s_align},  {0x119eb30, (const void*)&s_faceE},
      {0x119ed90, (const void*)&s_faceD},  {0xfb9900, (const void*)&s_faceM},     {0x113a470, (const void*)&s_blend},  {0x14563e0, (const void*)&s_14563},
      {0x3256ed0, (const void*)&s_event},  {0x10def50, (const void*)&s_10def},   {0x10481a0, (const void*)&s_target}, {0x1048170, (const void*)&s_targetDir},
      {0x378800, (const void*)&s_epos},    {0x29bd860, (const void*)&s_find1},    {0x29bea20, (const void*)&s_find2},  {0x36a1040, (const void*)&s_window},
      {0x10478d0, (const void*)&s_10478},   {0x28cc750, (const void*)&s_gt},     {0x28cc330, (const void*)&s_clip},   {0x36a0d30, (const void*)&s_playing},
      {0x28a42c0, (const void*)&s_create},  {0x369f210, (const void*)&s_motion}, {0xf0cb50, (const void*)&s_0f0cb},   {0x1458ce0, (const void*)&s_1458},
      {0x35145b0, (const void*)&s_move},    {0x1c6c910, (const void*)&s_priusNew}, {0x1c6c9e0, (const void*)&s_priusInit}, {0x369cf80, (const void*)&s_addGuest},
      {0x1c6c9d0, (const void*)&s_priusDtor1}, {0x1c6c950, (const void*)&s_priusDtor2}, {0x29ba570, (const void*)&s_29ba570}, {0x28c7080, (const void*)&s_graphReq},
      {0x369cc80, (const void*)&s_start},   {0x28d2480, (const void*)&s_handleGet}, {0x28b6720, (const void*)&s_lookup},   {0x3256630, (const void*)&s_cfgBegin},
      {0x3256e90, (const void*)&s_cfgFloat},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.procVt[0x30 / 8] = (const void*)&s_vf6;
  c.modVt[0x48 / 8] = (const void*)&s_vf48;
  put64(c.proc, c.procVt);
  put64(c.mod, c.modVt);
  c.poseVt[0x50 / 8] = (const void*)&s_poseAttach;
  c.poseVt[0x58 / 8] = (const void*)&s_poseRelease;
  put64(c.poseObj, c.poseVt);
  StRunGlobals g{};
  g.blendMax = o.exe.ref<float>(0x99e7ab4) = 0.4f;
  g.faceBlend = o.exe.ref<float>(0x5311d7c);
  g.pointDistance = o.exe.ref<float>(0x52f9bec);
  g.releaseFraction = o.exe.ref<float>(0x52f7df0);
  auto o_stepA = o.fn<MSABI void (*)(void*, float)>(0x1277180);
  auto o_setup = o.fn<MSABI void (*)(void*)>(0x1276ab0);
  auto o_batchA = o.fn<MSABI void (*)(void*, int, float)>(0x1276710);
  auto o_lbatch = o.fn<MSABI void (*)(void*, int, float)>(0x1277b90);
  auto o_step = o.fn<MSABI void (*)(void*)>(0x1276d30);
  auto o_batchB = o.fn<MSABI void (*)(void*, int, float)>(0x12767b0);
  auto o_lstep = o.fn<MSABI void (*)(void*, float)>(0x1277da0);
  uint8_t* fallback = &o.exe.ref<uint8_t>(0xa019980);
  Port port;
  static const uint32_t specials[] = {0, 0x80000000, 0x7fc00000, 0x7f800000, 0xff800000, 0x3f800000, 0xbf800000, 0x00000001, 0x7f7fffff, 0xffc00000, 0x7fc12345};
  auto rf = [&](bool sp) {
    uint32_t u = sp ? specials[r.next() % 11] : uint32_t(r.next());
    if (!sp && r.chance(60)) u = __builtin_bit_cast(uint32_t, float(int(r.next() % 200) - 100) * 0.25f);
    return __builtin_bit_cast(float, u);
  };
  for (int i = 0; i < n; ++i) {
    for (int w = 0; w < 0x148; w += 8) put<uint64_t>(c.proc + w, r.next());
    for (int w = 0; w < 0x188; w += 8) put<uint64_t>(c.local + w, r.next());
    put64(c.proc, c.procVt), put64(c.proc + 0x10, c.actor), put64(c.proc + 0xf0, c.cache);
    put64(c.local + 0x10, c.actor), put64(c.local + 0x128, c.cache), put64(c.local + 0x110, c.blendObj);
    put64(c.cache + 0x100, c.plat), put64(c.cache + 0x110, c.camObj), put64(c.cache + 0x128, c.c128), put64(c.cache + 0x138, c.camObj);
    put64(c.cache + 0x1f0, c.c1f0), put64(c.cache + 0x50, c.graph), put64(c.cache + 0xf8, c.mover), put64(c.cache + 0xa8, c.poseObj);
    for (int w = 0; w < 0x800; w += 8) put<uint64_t>(c.mover + w, r.next());
    for (int w = 0; w < 0xc00; w += 8) put<uint64_t>(c.sam + w, r.next());
    for (int w = 0; w < 0x40; w += 8) put<uint64_t>(c.newObj + w, r.next());
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.actor + w, r.next());
    put64(c.actor, r.chance(70) ? c.object : nullptr);
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 1);
    for (int w = 0; w < 0x40; w += 8) put<uint64_t>(c.object + w, r.next()), put<uint64_t>(fallback + w, r.next()), put<uint64_t>(c.entity + w, r.next()), put<uint64_t>(c.tgtEnt + w, r.next());
    for (int w = 0; w < 0x200; w += 8) put<uint64_t>(c.msg + w, r.next());
    for (int w = 0; w < 0xd00; w += 8) put<uint64_t>(c.mgr + w, r.next());
    c.gt = rf(r.chance(15)), c.clip = rf(r.chance(10)), c.playing = r.chance(70), c.check1458 = r.chance(40);
    for (int w = 0; w < 3; w++) c.mdisp[w] = rf(r.chance(20)), c.mhead[w] = rf(r.chance(20));
    put<float>(c.proc + 0x130, rf(r.chance(25))), put<float>(c.proc + 0x134, rf(r.chance(35))), put<float>(c.proc + 0x138, rf(r.chance(35)));
    c.proc[0x120] = r.chance(70), c.proc[0x121] = r.chance(25), c.proc[0x122] = r.chance(50);
    static const uint32_t modes[] = {1, 2, 0, 3};
    put<uint32_t>(c.proc + 0x144, modes[r.next() % 4]);
    if (r.chance(30)) put<float>(c.proc + 0x134, c.gt + float(int(r.next() % 8) - 4) * 0.25f);
    for (int w = 0; w < 3; w++) {
      c.pos[w] = rf(r.chance(25)), c.epos[w] = rf(r.chance(25)), c.tdir[w] = rf(r.chance(40));
      put<float>(c.object + 0x20 + 4 * w, rf(r.chance(10))), put<float>(fallback + 0x20 + 4 * w, rf(r.chance(10)));
      put<float>(c.proc + 0x114 + 4 * w, rf(r.chance(20)));
    }
    if (r.chance(15)) std::memcpy(c.epos, c.pos, 12);
    if (r.chance(20)) std::memset(c.tdir, 0, 12);
    c.tip = rf(r.chance(15)), c.tis = rf(r.chance(10)), c.ev = rf(r.chance(10)), c.ev2 = rf(r.chance(30));
    put<float>(c.proc + 0x12c, rf(r.chance(30))), put<float>(c.local + 0x17c, rf(r.chance(30))), put<float>(c.local + 0x184, rf(r.chance(30)));
    if (r.chance(30)) put<uint32_t>(c.local + 0x184, __builtin_bit_cast(uint32_t, float(r.next() % 8) * 0.25f));
    static const uint32_t kinds[] = {0x37, 0x5b, 0x26, 0x1};
    if (r.chance(60)) put<uint32_t>(c.proc + 0x128, kinds[r.next() % 4]);
    c.proc[0x25] = uint8_t(r.next()), put<uint32_t>(c.proc + 0x110, r.chance(60) ? 0 : uint32_t(r.next()));
    c.local[0x178] = r.chance(50);
    c.vf6 = r.chance(50), c.hasEntity = r.chance(70), c.hasMod = r.chance(70), c.hasMgr = r.chance(70), c.hasTarget = r.chance(60);
    c.hasState = true /* the exe calls SetThrow on the lookup unchecked */, c.hasSam = r.chance(80), c.window = r.chance(70), c.combat = r.chance(60), c.modKind = uint32_t(r.next() % 3);
    for (auto& x : c.localX) {
      for (int w = 0; w < 0x188; w += 8) put<uint64_t>(x + w, r.next());
      put64(x + 0x10, c.actor), put64(x + 0x128, c.cache), put64(x + 0x110, c.blendObj);
      x[0x25] = uint8_t(r.next()), x[0x178] = r.chance(50), put<float>(x + 0x18, rf(r.chance(15)));
      put<float>(x + 0x17c, rf(r.chance(30))), put<float>(x + 0x184, rf(r.chance(30)));
    }
    c.local[0x25] = uint8_t(r.next()), put<float>(c.local + 0x18, rf(r.chance(15))), put<float>(c.proc + 0x18, rf(r.chance(15)));
    for (float& f : c.cf) f = rf(r.chance(25));
    c.graphHandle = uint32_t(r.next());
    for (auto& l2 : c.log) l2.clear();

    const int fn = i % 8;
    uint8_t startP[0x148], startL[0x188], startM[0xd00], startMsg[0x200], startMover[0x800], startSam[0xc00];
    std::memcpy(startMover, c.mover, sizeof startMover), std::memcpy(startSam, c.sam, sizeof startSam);
    std::memcpy(startP, c.proc, sizeof startP), std::memcpy(startL, c.local, sizeof startL), std::memcpy(startM, c.mgr, sizeof startM), std::memcpy(startMsg, c.msg, sizeof startMsg);
    const float dt = rf(r.chance(15));
    who = 0;
    uint8_t extra[2][0x148];  // two more instances for the batch loop
    for (auto& e : extra) {
      for (int w = 0; w < 0x148; w += 8) put<uint64_t>(e + w, r.next());
      put64(e, c.procVt), put64(e + 0x10, c.actor), put64(e + 0xf0, c.cache);
      e[0x25] = uint8_t(r.next()), put<uint32_t>(e + 0x110, r.chance(60) ? 0 : uint32_t(r.next()));
    }
    for (auto& e : extra) put<float>(e + 0x18, rf(r.chance(15)));
    uint8_t extra0[2][0x148], lx0[2][0x188], wantLx[2][0x188];
    std::memcpy(extra0, extra, sizeof extra), std::memcpy(lx0, c.localX, sizeof lx0);
    g_extra[0] = extra[0], g_extra[1] = extra[1];
    void* ptrs[3] = {c.proc, extra[0], extra[1]};
    void* lptrs[3] = {c.local, c.localX[0], c.localX[1]};
    if (fn == 0) o_step(c.proc);
    if (fn == 1) o_batchB(ptrs, 3, 0.0f);
    if (fn == 2) o_lstep(c.local, dt);  // fn 2 and 3 differ in the answers drawn above
    if (fn == 3) o_lstep(c.local, dt);
    if (fn == 4) o_stepA(c.proc, dt);
    if (fn == 5) o_setup(c.proc);
    if (fn == 6) o_batchA(ptrs, 3, dt);
    if (fn == 7) o_lbatch(lptrs, 3, dt);
    std::memcpy(wantLx, c.localX, sizeof wantLx);
    uint8_t wantP[0x148], wantL[0x188], wantM[0xd00], wantMsg[0x200], wantE[2][0x148], wantMover[0x800], wantSam[0xc00];
    std::memcpy(wantMover, c.mover, sizeof wantMover), std::memcpy(wantSam, c.sam, sizeof wantSam);
    std::memcpy(wantP, c.proc, sizeof wantP), std::memcpy(wantL, c.local, sizeof wantL), std::memcpy(wantM, c.mgr, sizeof wantM), std::memcpy(wantMsg, c.msg, sizeof wantMsg);
    std::memcpy(wantE, extra, sizeof extra);
    std::memcpy(c.proc, startP, sizeof startP), std::memcpy(c.local, startL, sizeof startL), std::memcpy(c.mgr, startM, sizeof startM), std::memcpy(c.msg, startMsg, sizeof startMsg);
    std::memcpy(c.mover, startMover, sizeof startMover), std::memcpy(c.sam, startSam, sizeof startSam);
    std::memcpy(extra, extra0, sizeof extra), std::memcpy(c.localX, lx0, sizeof lx0);
    who = 1;
    SyncedThrowProc p0, p1, p2;
    SyncedThrowLocal l, lq1, lq2;
    std::memcpy(lq1.b, c.localX[0], 0x188), std::memcpy(lq2.b, c.localX[1], 0x188);
    std::memcpy(p0.b, c.proc, 0x148), std::memcpy(p1.b, extra[0], 0x148), std::memcpy(p2.b, extra[1], 0x148), std::memcpy(l.b, c.local, 0x188);
    // the port's instances reference the same fake world through the env; the batch's three instances share it
    SyncedThrowProc* plist[3] = {&p0, &p1, &p2};
    if (fn == 0) StStepEvent(p0, port);
    if (fn == 1) StBatchB(plist, 3, g, port);
    if (fn == 4) StStep(p0, g, port);
    if (fn == 5) StSetupManager(p0, g, port);
    if (fn == 6) StBatchA(plist, 3, g, port);
    SyncedThrowLocal* llist[3] = {&l, &lq1, &lq2};
    if (fn == 7) StlBatch(llist, 3, dt, g, port);
    if (fn == 2 || fn == 3) StlStep(l, dt, g, port);  // SetThrow reaches the processor through the env: c.proc itself
    if (fn < 2 || (fn >= 4 && fn <= 6)) std::memcpy(c.proc, p0.b, 0x148);
    std::memcpy(c.localX[0], lq1.b, 0x188), std::memcpy(c.localX[1], lq2.b, 0x188);
    std::memcpy(c.local, l.b, 0x188), std::memcpy(extra[0], p1.b, 0x148), std::memcpy(extra[1], p2.b, 0x148);
    static const char* names[] = {"event step 0x1276d30", "batch B 0x12767b0", "Local step 0x1277da0", "Local step 0x1277da0", "step 0x1277180", "setup 0x1276ab0", "batch A 0x1276710", "Local batch 0x1277b90"};
    // the Local's step runs SetThrow on the processor object: it must have become the port's p0 too
    k.eq_bytes({c.proc, sizeof wantP}, wantP, names[fn], i);
    k.eq_bytes({c.local, sizeof wantL}, wantL, "Local bytes", i);
    k.eq_bytes({extra[0], 0x148}, wantE[0], "batch instance 1", i);
    k.eq_bytes({extra[1], 0x148}, wantE[1], "batch instance 2", i);
    k.eq_bytes({c.localX[0], 0x188}, wantLx[0], "Local batch instance 1", i);
    k.eq_bytes({c.localX[1], 0x188}, wantLx[1], "Local batch instance 2", i);
    k.eq_bytes({c.mgr, sizeof wantM}, wantM, "manager bytes", i);
    k.eq_bytes({c.msg, sizeof wantMsg}, wantMsg, "message bytes", i);
    k.eq_bytes({c.mover, sizeof wantMover}, wantMover, "mover bytes", i);
    k.eq_bytes({c.sam, sizeof wantSam}, wantSam, "manager component bytes", i);
    k.eq_bytes(c.log[1], c.log[0], "engine calls", i);
  }
  return k.report();
}

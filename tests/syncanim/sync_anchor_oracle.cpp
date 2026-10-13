// Oracle test of the manager's sync anchor (port/syncanim/sync_anchor.cpp): the original 0x36a0340 (SyncAnchor) and 0x43ef00 (Orthonormalize) from
// Spider-Man2.exe next to the port on random managers. The math library (QuatToMatrix4, Mat4_Mul, InverseAffine) runs for real; the entity lookup
// 0x28a8970 and the actor matrix 0x3967b0 are logging stubs (an entity lives when its id's bit is in the case's live mask, and its object is never null:
// the null object reads a thread-local guard the Linux process cannot run). Compares the result, the manager, the call logs byte for byte.
// Usage: syncanim_sync_anchor_oracle <recordings> <test set> [cases]
#include <cmath>

#include "sam_case.h"

using namespace sam;

namespace {

enum { kSaEntity = 1, kSaMatrix };

struct FWorld {
  alignas(16) uint8_t mgr[0xcb0];
  alignas(16) uint8_t ents[4][0x100];
  alignas(16) uint8_t objs[4][0x100];
  uint32_t live;
};
FWorld fw, fpre, fpost;

const uint8_t* EntityFake(const uint32_t* id) {
  Script& s = S();
  s.call(kSaEntity);
  s.put<uint32_t>(*id);
  return (fw.live >> (*id & 7) & 1) != 0 ? fw.ents[*id & 3] : nullptr;
}
Mat4 MatrixFake() {
  Script& s = S();
  Rng r(s.ans(kSaMatrix));
  return xform(r, 6.0f);
}
MSABI const uint8_t* m_entity(const uint32_t* id) { return EntityFake(id); }
MSABI void* m_actorMatrix(const uint8_t* entity, Mat4* out) {
  S().call(kSaMatrix);
  S().put<uint64_t>(uint64_t(entity));
  *out = MatrixFake();
  return out;
}

struct PEnv final : SyncedEnv {
  // only the two calls the sync anchor makes; the rest is never reached
#define UNUSED __builtin_trap()
  void* Resolve(const uint32_t*) override { UNUSED; }
  uint32_t GraphHandle(void*, int) override { UNUSED; }
  const uint8_t* LookupOwner(uint32_t) override { UNUSED; }
  uint32_t InstanceHandle(void*, uint32_t) override { UNUSED; }
  void SetGraphTag(void*, uint32_t, uint32_t) override { UNUSED; }
  Mat4 JointMatrix(const uint8_t*, const void*, float, uint32_t) override { UNUSED; }
  void SetSyncFlag(void*, uint32_t) override { UNUSED; }
  void IterBegin(const void*, ComponentIter*, uint32_t) override { UNUSED; }
  void IterNext(ComponentIter*) override { UNUSED; }
  void SetComponentTag(void*, uint32_t, uint32_t) override { UNUSED; }
  const uint8_t* CurrentInstance(void*, uint32_t) override { UNUSED; }
  void SetClipRate(void*, float) override { UNUSED; }
  void ReleaseGraph(void*, uint8_t) override { UNUSED; }
  const uint8_t* Entity(const uint32_t* id) override { return EntityFake(id); }
  float LayerDuration(void*, int) override { UNUSED; }
  float LayerRate(void*, int) override { UNUSED; }
  void SetLayerTime(void*, float) override { UNUSED; }
  float LayerTime(void*, int) override { UNUSED; }
  EventList ConfigBegin(const uint8_t*, const uint8_t*, float) override { UNUSED; }
  uint32_t EventsOfType(const uint8_t*, const uint8_t**, const uint8_t*, float, uint32_t) override { UNUSED; }
  const uint8_t* EventBegin(EventClass, const uint8_t*) override { UNUSED; }
  void EventEnd(EventClass, const uint8_t*) override { UNUSED; }
  void SamplePose(const uint8_t*, float, uint8_t*) override { UNUSED; }
  uint8_t* AppendEntry(void*) override { UNUSED; }
  void OrientationHints(SyncedAnimManager&) override { UNUSED; }
  void* ComponentFromList(const void*, uint32_t) override { UNUSED; }
  void* ComponentFromTable(const void*, uint32_t) override { UNUSED; }
  bool QueryTag(void*, uint32_t) override { UNUSED; }
  Mat4 ActorMatrix(const uint8_t* entity) override {
    S().call(kSaMatrix);
    S().put<uint64_t>(uint64_t(entity));
    return MatrixFake();
  }
  bool PlatformQuery(Vec3*) override { UNUSED; }
  Vec3 PlatformPoint(void*, const Vec3&) override { UNUSED; }
  Vec3 PlatformDir(void*, const Vec3&, const Vec3&) override { UNUSED; }
  float ConfigRange(const uint8_t*, const uint8_t*, uint32_t) override { UNUSED; }
  void RootDelta(void*, uint8_t*, float, float) override { UNUSED; }
  float StateDt(const SyncedAnimManager&) override { UNUSED; }
  Vec3 ActorPosition(const SyncedAnimManager&) override { UNUSED; }
  void* ComponentFromListB(const void*, uint32_t) override { UNUSED; }
  bool Faa950(void*, float*) override { UNUSED; }
  float E28a5370(const uint8_t*) override { UNUSED; }
  Vec3 Afa230(void*, float, const Vec3&) override { UNUSED; }
  Vec3 E9d9a60(void*) override { UNUSED; }
  void* E3f6410() override { UNUSED; }
  void* E3675360() override { UNUSED; }
  void* E3675a90(void*, void*) override { UNUSED; }
  const uint8_t* E3f68c0() override { UNUSED; }
  const uint8_t* E3f5ba0() override { UNUSED; }
  bool E3674f80(void*, uint32_t) override { UNUSED; }
  Vec3 E8a2e70(void*) override { UNUSED; }
  uint64_t E354cbb0(void*) override { UNUSED; }
  Vec3 E3f8490(const Vec3&, const Vec3&, uint64_t, uint32_t) override { UNUSED; }
  const uint8_t* GuestEntry(const void*, uint32_t) override { UNUSED; }
  void LocationJoint(uint8_t*, const uint8_t*, uint32_t) override { UNUSED; }
  void AddHandler(uint32_t, uint32_t, uint32_t) override { UNUSED; }
  bool EventIgnored(const uint8_t*) override { UNUSED; }
  void ModifierInit(void*, const SyncedAnimManager*, const Mat4*, void*) override { UNUSED; }
  const Mat4* ModifierSolve(void*, float, const SyncedAnimManager*, const Mat4*, void*) override { UNUSED; }
#undef UNUSED
};

void Setup(Rng& r) {
  Script& s = S();
  s.seed = r.next();
  for (size_t o = 0; o < sizeof fw; o += 4) put<uint32_t>(reinterpret_cast<uint8_t*>(&fw) + o, uint32_t(r.next()));
  fw.live = uint32_t(r.next());
  SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(fw.mgr);
  for (int i = 0; i < kMaxParticipants; i++) {
    fill_participant(r, m.part[i], i);
    m.part[i].id = r.below(8);
  }
  for (int k = 0; k < 4; k++) {
    put<uint64_t>(fw.ents[k], uint64_t(fw.objs[k]));
    for (int o = 0x30; o < 0x3c; o += 4) put<float>(fw.objs[k] + o, pick(r, -50.0f, 50.0f));
  }
  m.count = r.chance(90) ? int(1 + r.below(3)) : int(r.below(4));
  static const int kinds[] = {0, 0, 1, 1, 2, -1};
  static const int modes[] = {0, 1, 1, 2, 3, 7};
  m.kind = r.chance(90) ? kinds[r.below(6)] : int(r.next());
  m.mode = r.chance(90) ? modes[r.below(6)] : int(r.next());
  m.hostIndex = int(r.below(3));
  m.owner = fw.ents[3];
  for (auto& p : m.part) {
    p.flags = uint8_t(r.next());
    if (r.chance(30)) p.flags &= uint8_t(~0x41);
    if (r.chance(30)) p.flags |= 0x41;
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  auto& o = ts::Oracle::get();
  auto& e = o.exe;
  e.patch_jump(0x28a8970, (void*)&m_entity);
  e.patch_jump(0x3967b0, (void*)&m_actorMatrix);
  using FAnchor = MSABI void* (*)(void*, void*, int, uint8_t, uint8_t);
  using FOrtho = MSABI void* (*)(void*, const void*);
  const auto o_anchor = o.fn<FAnchor>(0x36a0340);
  const auto o_ortho = o.fn<FOrtho>(0x43ef00);
  ts::Checker k{"syncanim_sync_anchor_oracle"};
  uint64_t used[4] = {}, byLookups[6] = {}, fallbackToOwner = 0;
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    Script& s = S();
    if (r.chance(25)) {  // Orthonormalize alone
      Mat4 in = xform(r, 6.0f);
      float* f = &in.r[0].x;
      if (r.chance(15)) for (int j = 4; j < 8; j++) f[j] = 0.0f;
      if (r.chance(15)) for (int j = 8; j < 12; j++) f[j] = 0.0f;
      if (r.chance(10)) for (int j = 0; j < 3; j++) f[8 + j] = f[4 + j] * (r.chance(50) ? 2.0f : -0.5f);
      if (r.chance(10)) for (int j = 0; j < 3; j++) f[j] = r.chance(50) ? 0.0f : ext(r);
      if (r.chance(5)) f[r.below(16)] = ext(r);
      alignas(16) Mat4 want{}, got;
      o_ortho(&want, &in);
      got = Orthonormalize(in);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 64}, {reinterpret_cast<const uint8_t*>(&want), 64}, "orthonormalize", i);
      continue;
    }
    Setup(r);
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(fw.mgr);
    const uint32_t id = r.chance(75) ? m.part[r.below(3)].id : r.below(8);
    const bool a = r.chance(30), b = r.chance(40);
    std::memcpy(&fpre, &fw, sizeof fw);
    alignas(16) Mat4 want{};
    s.reset();
    o_anchor(fw.mgr, &want, int(id), a, b);
    std::memcpy(&fpost, &fw, sizeof fw);
    const std::vector<uint8_t> wantLog = s.log;
    std::memcpy(&fw, &fpre, sizeof fw);
    s.reset();
    PEnv env;
    const Mat4 got = SyncAnchor(m, id, a, b, env);
    k.eq_bytes({fw.mgr, sizeof fw.mgr}, {fpost.mgr, sizeof fpost.mgr}, "manager", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 64}, {reinterpret_cast<const uint8_t*>(&want), 64}, "anchor", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    // coverage: the entity lookups before the actor matrix (the route taken), and the fallback to the owner's entity
    int lookups = 0;
    bool owner = false;
    for (size_t at = 0; at + 4 <= wantLog.size();) {
      if (ld<uint32_t>(wantLog.data() + at) == 0xca110000u + kSaEntity) lookups++, at += 8;
      else owner = ld<uint64_t>(wantLog.data() + at + 4) == uint64_t(fw.ents[3]), at += 12;
    }
    ++byLookups[lookups < 6 ? lookups : 5];
    fallbackToOwner += owner;
    ++used[(a ? 1 : 0) + (b ? 2 : 0)];
  }
  std::fprintf(stderr, "sync anchor cases by (flagA, flagB): %llu %llu %llu %llu\n", (unsigned long long)used[0], (unsigned long long)used[1], (unsigned long long)used[2],
               (unsigned long long)used[3]);
  std::fprintf(stderr, "entity lookups before the actor matrix: 0:%llu 1:%llu 2:%llu 3:%llu 4:%llu 5+:%llu; the owner's entity (fallback): %llu\n", (unsigned long long)byLookups[0],
               (unsigned long long)byLookups[1], (unsigned long long)byLookups[2], (unsigned long long)byLookups[3], (unsigned long long)byLookups[4],
               (unsigned long long)byLookups[5], (unsigned long long)fallbackToOwner);
  return k.report();
}

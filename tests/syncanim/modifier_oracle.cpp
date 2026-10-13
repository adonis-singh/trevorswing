// Oracle test of SAAMFixedDistance (port/syncanim/modifier.cpp): the original Init 0x16eb460, the enable function 0x16eb400, Solve 0x16eb600, the creation
// from the Prius 0x16eb3b0 (with the base 0x369bc40) and the base class's per-frame update 0x369bf80 (which calls the enable function through the component's
// vtable) from
// Spider-Man2.exe next to the port on random components, managers and owner objects. The participant lookup 0x369e370 and the owner id 0x29ba730 run
// for real in the exe; the engine calls (the handle resolver, the layer time / duration, the root delta and the component destroy) are logging stubs
// that answer from a per-case stream, and the port's SyncedEnv logs and answers the same way. Compares the component, the manager, the call logs, the
// destroy decision and the result matrix byte for byte. The frame of an owner without an object is .data 0xa019980 / 0xa0199a0 (the identity at run time,
// set in the exe image).
// Usage: syncanim_modifier_oracle <recordings> <test set> [cases]
#include <cmath>

#include "sam_fixture.h"
#include "sam_replay.h"

using namespace sam;

namespace {

enum { kResolve = 1, kLayerTime, kLayerDur, kRootDelta, kDestroy, kFromList, kFromTable };

struct FWorld {
  alignas(16) uint8_t mgr[0xcb0];
  alignas(16) uint8_t mod[0xb0];
  alignas(16) uint8_t ent[0x100];
  alignas(16) uint8_t obj[0x100];
  alignas(16) uint8_t comps[4][0x600];
  alignas(16) uint8_t found[4][0x40];  // the components the entity's class lookups return (+0x1c their handle)
  alignas(16) float prius[4];
  const void* vt[16];                  // the component's vtable: +0x50 is the enable function
};
FWorld fw, fpre, fpost;

float StreamFloat(int id, bool timeLike) {
  Script& s = S();
  const uint64_t a = s.ans(id);
  switch (a & 15) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return 0.01f;
    case 3: return std::nextafter(0.01f, 1.0f);
    case 4: return std::nextafter(0.01f, 0.0f);
    case 5: return -0.01f;
    case 6: return NAN;
    case 7: return INFINITY;
    default: break;
  }
  Rng r(a >> 4);
  return timeLike ? r.uni(-0.5f, 2.0f) : r.uni(-3.0f, 3.0f);
}

// A handle resolves to the manager (index 0) or one of the anim components, or to nothing (bit 8).
void* ResolveFake(uint32_t h) {
  Script& s = S();
  s.call(kResolve);
  s.put<uint32_t>(h);
  if ((h & 0x100) != 0) return nullptr;
  return (h >> 9 & 3) == 0 ? static_cast<void*>(fw.mgr) : static_cast<void*>(fw.comps[h >> 9 & 3]);
}
void* FromClass(int id, const void* list, uint32_t cls) {
  Script& s = S();
  s.call(id);
  s.put<uint64_t>(uint64_t(list));
  s.put<uint32_t>(cls);
  const uint64_t a = s.ans(id);
  return (a & 3) == 0 ? nullptr : fw.found[a >> 2 & 3];
}
MSABI void* m_resolve(const uint32_t* handle) { return ResolveFake(*handle); }
MSABI void* m_fromList(const void* list, const void* cls) { return FromClass(kFromList, list, rva(cls)); }
MSABI void* m_fromTable(const void* list, const void* cls) { return FromClass(kFromTable, list, rva(cls)); }
MSABI float m_layerTime(void* comp, int layer) {
  Script& s = S();
  s.call(kLayerTime);
  s.put<uint64_t>(uint64_t(comp));
  s.put<int32_t>(layer);
  return StreamFloat(kLayerTime, true);
}
MSABI float m_layerDur(void* comp, int layer) {
  Script& s = S();
  s.call(kLayerDur);
  s.put<uint64_t>(uint64_t(comp));
  s.put<int32_t>(layer);
  return StreamFloat(kLayerDur, true);
}
void FillBlock(uint8_t* block) {
  for (int o = 0; o < 0x78; o += 4) put<float>(block + o, StreamFloat(kRootDelta, false));
}
MSABI void m_rootDelta(void* comp, uint8_t* block, float t0, float t1) {
  Script& s = S();
  s.call(kRootDelta);
  s.put<uint64_t>(uint64_t(comp));
  s.put(bits(t0));
  s.put(bits(t1));
  FillBlock(block);
}
MSABI void m_destroy(void* comp, uint8_t flag) {
  Script& s = S();
  s.call(kDestroy);
  s.put<uint64_t>(uint64_t(comp));
  s.put<uint8_t>(flag);
}

struct ModEnv final : samreplay::ReplayEnv {
  void* Resolve(const uint32_t* handle) override { return ResolveFake(*handle); }
  void* ComponentFromList(const void* list, uint32_t cls) override { return FromClass(kFromList, list, cls); }
  void* ComponentFromTable(const void* table, uint32_t cls) override { return FromClass(kFromTable, table, cls); }
  float LayerTime(void* comp, int layer) override {
    Script& s = S();
    s.call(kLayerTime);
    s.put<uint64_t>(uint64_t(comp));
    s.put<int32_t>(layer);
    return StreamFloat(kLayerTime, true);
  }
  float LayerDuration(void* comp, int layer) override {
    Script& s = S();
    s.call(kLayerDur);
    s.put<uint64_t>(uint64_t(comp));
    s.put<int32_t>(layer);
    return StreamFloat(kLayerDur, true);
  }
  void RootDelta(void* comp, uint8_t* block, float t0, float t1) override {
    Script& s = S();
    s.call(kRootDelta);
    s.put<uint64_t>(uint64_t(comp));
    s.put(bits(t0));
    s.put(bits(t1));
    FillBlock(block);
  }
};

float MaybeSpecial(Rng& r, float lo, float hi) { return r.chance(6) ? ext(r) : r.chance(8) ? 0.01f : r.uni(lo, hi); }

// which: 0 Init (the exe tests the participant lookup), 1 Enable, 2 Solve and 4 Update (the exe dereferences it: the case always names a participant), 3 Create.
void Setup(Rng& r, int which) {
  Script& s = S();
  s.seed = r.next();
  for (size_t o = 0; o < sizeof fw; o += 4) put<uint32_t>(reinterpret_cast<uint8_t*>(&fw) + o, uint32_t(r.next()));
  SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(fw.mgr);
  m.count = r.chance(90) || which != 0 ? int(1 + r.below(3)) : int(r.below(4));
  // the component: its entity record, object and configured values
  put<uint64_t>(fw.mod + kFixedDistanceEntity, uint64_t(fw.ent));
  put<uint64_t>(fw.ent, r.chance(85) ? uint64_t(fw.obj) : 0);
  if (r.chance(50)) put<uint16_t>(fw.ent + 0x88, 0);  // the class lookups take the list (selector 0) or the table
  for (auto& f : fw.found) put<uint32_t>(f + 0x1c, uint32_t(r.next()));
  std::memset(fw.vt, 0, sizeof fw.vt);
  fw.vt[0x50 / 8] = reinterpret_cast<const void*>(img() + 0x16eb400);
  put<uint64_t>(fw.mod, uint64_t(fw.vt));
  for (float& f : fw.prius) f = MaybeSpecial(r, -1.0f, 3.0f);
  if (which == 4) {  // the manager handle resolves to the manager (or to nothing): the enable function runs on it
    put<uint32_t>(fw.mod + kModifierManager, r.chance(85) ? (uint32_t(r.next()) & ~0xe00u) : (uint32_t(r.next()) | 0x100u));
    put<uint32_t>(fw.mod + kModifierAnim, r.chance(85) ? (uint32_t(r.next()) & ~0x100u) : (uint32_t(r.next()) | 0x100u));
  }
  if (which == 4 && r.chance(40)) put<float>(fw.mod + kModifierStart, r.chance(50) ? 0.0f : 0.01f);
  const uint32_t id = EntityView{fw.ent}.ParticipantId();
  if (which != 0 || r.chance(88)) m.part[r.below(uint32_t(m.count > 0 ? m.count : 1))].id = id;
  for (int i = 0; i < kMaxParticipants; i++) {
    m.part[i].flags = uint8_t(r.next());
    if (r.chance(60)) m.part[i].handle &= ~0x100u;
  }
  fw.mod[kModifierFlags] = r.chance(85) ? uint8_t(r.next() & 3) : uint8_t(r.next());
  put<float>(fw.mod + kFixedDistanceEnd, r.chance(40) ? -1.0f : MaybeSpecial(r, -0.2f, 2.0f));
  for (size_t o : {kFixedDistanceHorizontal, kFixedDistanceVertical}) put<float>(fw.mod + o, r.chance(15) ? -1.0f : MaybeSpecial(r, -0.5f, 8.0f));
  for (size_t o : {kFixedDistanceHorizontalScale, kFixedDistanceVerticalScale}) put<float>(fw.mod + o, MaybeSpecial(r, -4.0f, 4.0f));
  // the owner object's frame: rows and scale components
  for (int o = 0; o < 0x30; o += 4) put<float>(fw.obj + o, MaybeSpecial(r, -1.0f, 1.0f));
  for (int o = 0x70; o <= 0x78; o += 4) put<float>(fw.obj + o, r.chance(10) ? ext(r) : r.chance(8) ? 0.0f : r.uni(0.2f, 3.0f));
  // the owner component's accumulated root travel
  for (auto& c : fw.comps)
    for (int o = 0x54c; o <= 0x554; o += 4) put<float>(c + o, MaybeSpecial(r, -6.0f, 6.0f));
  // the participants' locators
  for (int i = 0; i < kMaxParticipants; i++) m.part[i].locator2.r[3] = {MaybeSpecial(r, -9, 9), MaybeSpecial(r, -9, 9), MaybeSpecial(r, -9, 9), 1.0f};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  auto& o = ts::Oracle::get();
  auto& e = o.exe;
  e.patch_jump(0x29bd7b0, (void*)&m_resolve);
  e.patch_jump(0x28cc750, (void*)&m_layerTime);
  e.patch_jump(0x28cc330, (void*)&m_layerDur);
  e.patch_jump(0x28cbd60, (void*)&m_rootDelta);
  e.patch_jump(0x29ba570, (void*)&m_destroy);
  e.patch_jump(0x29bea20, (void*)&m_fromList);
  e.patch_jump(0x29bd860, (void*)&m_fromTable);
  e.patch_jump(0x29ba730, (void*)&s_ownerId);  // the leaf itself (the library's swing oracle patches it with a stub)
  float* const frame = &e.ref<float>(0xa019980);  // the frame of an owner without an object: the identity matrix (the runtime value, sam_fixture.h patch_engine)
  for (int i = 0; i < 16; i++) frame[i] = (i % 5 == 0) ? 1.0f : 0.0f;
  using FInit = MSABI void (*)(void*, void*);
  using FEnable = MSABI void (*)(void*, void*, void*);
  using FSolve = MSABI void* (*)(void*, void*, float, void*, void*, void*);
  using FCreate = MSABI void (*)(void*, const void*);
  using FUpdate = MSABI void (*)(void*, float);
  const auto o_init = o.fn<FInit>(0x16eb460);
  const auto o_enable = o.fn<FEnable>(0x16eb400);
  const auto o_solve = o.fn<FSolve>(0x16eb600);
  const auto o_create = o.fn<FCreate>(0x16eb3b0);
  const auto o_update = o.fn<FUpdate>(0x369bf80);
  ts::Checker k{"syncanim_modifier_oracle"};
  static const char* kNames[] = {"Init", "Enable", "Solve", "Create", "Update"};
  int counts[5] = {};
  uint64_t destroyed = 0, enabled = 0, updated = 0, updateEnabled = 0;
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    const int which = int(r.below(5));
    counts[which]++;
    Setup(r, which);
    Script& s = S();
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(fw.mgr);
    uint8_t* const owner = fw.comps[r.below(4)];
    const float dt = MaybeSpecial(r, 0, 0.05f);
    const Mat4 anchor = xform(r, 5);
    if (std::getenv("DBG")) std::fprintf(stderr, "case %d which %d count %d id %08x ids %08x %08x %08x\n", i, which, m.count, EntityView{fw.ent}.ParticipantId(), m.part[0].id, m.part[1].id, m.part[2].id);
    std::memcpy(&fpre, &fw, sizeof fw);
    alignas(16) uint8_t outBuf[64] = {};
    s.reset();
    switch (which) {
      case 0: o_init(fw.mod, fw.mgr); break;
      case 1: o_enable(fw.mod, nullptr, fw.mgr); break;
      case 2: o_solve(fw.mod, outBuf, dt, fw.mgr, const_cast<Mat4*>(&anchor), owner); break;
      case 3: o_create(fw.mod, fw.prius); break;
      case 4: o_update(fw.mod, dt); break;
    }
    std::memcpy(&fpost, &fw, sizeof fw);
    const std::vector<uint8_t> wantLog = s.log;
    alignas(16) uint8_t wantOut[64];
    std::memcpy(wantOut, outBuf, 64);
    std::memcpy(&fw, &fpre, sizeof fw);

    s.reset();
    ModEnv env;
    alignas(16) uint8_t gotOut[64] = {};
    switch (which) {
      case 0:
        if (!FixedDistanceInit(fw.mod, m, env)) {
          destroyed++;
          s.call(kDestroy);
          s.put<uint64_t>(uint64_t(fw.mod));
          s.put<uint8_t>(0);
        }
        break;
      case 1: FixedDistanceEnable(fw.mod, m); break;
      case 3: FixedDistanceCreate(fw.mod, fw.prius, env); break;
      case 4:
        if (!FixedDistanceUpdate(fw.mod, dt, env)) {
          destroyed++;
          s.call(kDestroy);
          s.put<uint64_t>(uint64_t(fw.mod));
          s.put<uint8_t>(0);
        }
        break;
      case 2: {
        const Mat4 res = FixedDistanceSolve(fw.mod, m, anchor, owner);
        std::memcpy(gotOut, &res, 64);
        break;
      }
    }
    enabled += which == 2 && (fw.mod[kModifierFlags] & 2);
    updated += which == 4 && (fw.mod[kModifierFlags] & 2) != 0;  // the window test passed and the enable function ran
    updateEnabled += which == 4 && (fw.mod[kModifierFlags] & 2) != 0 && m.kindOverride == 0;
    k.eq_bytes({fw.mgr, sizeof fw.mgr}, {fpost.mgr, sizeof fpost.mgr}, "manager", i);
    k.eq_bytes({fw.mod, sizeof fw.mod}, {fpost.mod, sizeof fpost.mod}, "component", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(fw.comps), sizeof fw.comps}, {reinterpret_cast<const uint8_t*>(fpost.comps), sizeof fw.comps}, "owner", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    if (which == 2) k.eq_bytes({gotOut, 64}, {wantOut, 64}, "result", i);
  }
  for (int q = 0; q < 5; q++) std::fprintf(stderr, "%s: %d cases\n", kNames[q], counts[q]);
  std::fprintf(stderr, "Init / Update destroyed the component in %llu cases, solve ran enabled in %llu, update left it enabled in %llu (%llu with the kind override set)\n", (unsigned long long)destroyed,
               (unsigned long long)enabled, (unsigned long long)updated, (unsigned long long)updateEnabled);
  return k.report();
}

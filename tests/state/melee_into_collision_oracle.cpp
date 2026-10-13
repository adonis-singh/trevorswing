// Oracle test of HeroStateMeleeIntoCollision's own virtuals (port/state/melee_into_collision.cpp) against Spider-Man2.exe: 0x124d6a0, vf11 0x124c280, vf25
// 0x124c4c0, the update 0x124d8e0, vf30 0x124cc00, vf13 0x124c480, vf20 0x124c4a0 and vf42 0x124cfb0, each next to the port on byte-identical 0x4f8-byte
// processor images (and manager images, for the anchor at +0xc08). Everything they call of HeroStateMeleeBase (0x1247170, 0x1247bd0, 0x29ba030, 0x12474f0,
// 0x1247640, 0x1248a60, vf9 / vf29 through a fake vtable) and of the engine (0x28a8970, 0x29bd7b0, 0x29bd730, 0x29bd860 / 0x29bea20, 0x29ba570, 0xfbe2c0,
// 0x29ba760, 0x378800, 0x28ce180, 0x28b6720, 0x28d79e0, the prius' 0x1c6c910 / 0x1c6c9e0 / 0x1c6c9d0 / 0x1c6c950, 0x369cf80, 0x28a42c0, 0x16ed1a0, 0xfb9900,
// 0x29ba730, 0x369cc80, 0x369f210, 0x36a10e0, 0xfbbbc0, 0xfc2a60, the damage application type's IsA) is a logging stub over fake objects; the engine's math
// (QuatFromTo, QuatToAxisAngle, AxisAngle, Rotate, RotateInverse, BasisFromDirectionPos / Y, Mat4_InverseAffine) runs in the exe. Compared: the images and
// the call logs, and vf30's outputs.
// Usage: state_melee_into_collision_oracle [cases] [seed]
#include "../rangedtarget/rt_oracle.h"
#include "msm2/state_melee_into_collision.h"

using namespace rtest;
using namespace msm2;

namespace {

enum Call : uint32_t { kEntity = 1, kTarget, kFindMgr, kRemove, kHeroPos, kPos, kClipId, kClip, kSample, kIsA, kGuest, kAdd, kF34, kUserMgr, kStart, kBaseEnter,
                       kPlace, kVf29, kThrash, kBase25, kBaseUpdate, kMgr, kMotion, kBaseExit, kBase20, kBase42, kRelease, kMgrRelease };
constexpr size_t kState = state::kMeleeIntoCollisionSize;

alignas(32) uint8_t g_s[2][kState];
alignas(32) uint8_t g_comp[2][0xcb0];
Log g_log[2];
struct World {
  void* vtable[64];
  void* typeVtable[16];
  alignas(32) uint8_t actor[0x100], transform[0x80], target[0x100], cache[0x200], graph[0x5c0], move[0x1c0], action[0x2a0], animDef[0x40];
  alignas(32) uint8_t groundObj[0x10], oldComp[0x40], clip[0x408];
  alignas(32) float groundMat[16];
  void* typeObj[2][1];  // the two DamageApplicationType objects: the move's own, the action's
  bool hasTransform, hasTarget, hasGround, groundHasMat, oldManager, hasClip, synced, exact, hasManager;
  alignas(16) float heroPos[4], targetPos[4];
  uint32_t clipId, newHandle, clock;
  float travel;
  alignas(16) float motion[2][4];
} g;

void Put(int side, uint32_t call, uint32_t a = 0, uint32_t b = 0) { g_log[side].put(call), g_log[side].put(a), g_log[side].put(b); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
int WhichType() { return g.move[0x1b8] & 4 ? 0 : 1; }

// ---- the original's stubs
MSABI const void* s_resolve(const uint32_t* handle) {
  const ptrdiff_t off = reinterpret_cast<const uint8_t*>(handle) - g_s[0];
  if (off == 0x460) {
    Put(0, kEntity, *handle);
    return g.hasGround ? g.groundObj : nullptr;
  }
  if (off != 0x13c) std::abort();
  Put(0, kTarget, *handle);
  return g.hasTarget ? g.target : nullptr;
}
MSABI const void* s_component(const uint32_t* handle) {
  if (reinterpret_cast<const uint8_t*>(handle) - g_s[0] != 0x458) std::abort();
  Put(0, kMgr, *handle);
  return g.hasManager ? g_comp[0] : nullptr;
}
MSABI void s_releaseHandle(const uint32_t* handle) { Put(0, kRelease, uint32_t(reinterpret_cast<const uint8_t*>(handle) - g_s[0])); }
const void* FindOld(const uint8_t* actor, const void* cls) {
  if (actor != g.actor || uint64_t(cls) - ts::Oracle::get().exe.base != 0xb87e080) std::abort();
  Put(0, kFindMgr);
  return g.oldManager ? g.oldComp : nullptr;
}
MSABI const void* s_findFast(const uint8_t* p, const void* cls) { return FindOld(p - 0x80, cls); }
MSABI const void* s_findSlow(const uint8_t* p, const void* cls) { return FindOld(p - 0x58, cls); }
MSABI void s_removeComp(const uint8_t* comp, uint32_t) {
  if (comp != g.oldComp) std::abort();
  Put(0, kRemove);
}
MSABI const uint8_t* s_move(const uint32_t*) { return g.move; }
MSABI const float* s_heroPos(const uint8_t*) {
  Put(0, kHeroPos);
  return g.heroPos;
}
MSABI const float* s_pos(const uint8_t* actor) {
  if (actor != g.target) std::abort();
  Put(0, kPos);
  return g.targetPos;
}
MSABI uint32_t* s_clipId(const uint8_t* graph, uint32_t* out, uint32_t id, uint8_t flag) {
  if (graph != g.graph || flag != 1) std::abort();
  Put(0, kClipId, id);
  *out = g.clipId;
  return out;
}
MSABI const uint8_t* s_lookup(const void*, uint32_t id) {
  Put(0, kClip, id);
  return g.hasClip ? g.clip : nullptr;
}
MSABI void s_sample(const uint8_t* clip, uint8_t* out, float from, float to, uint64_t zero) {
  if (clip != g.clip || zero) std::abort();
  Put(0, kSample, Bits(from), Bits(to));
  put<float>(out + 0x3c, g.travel);
}
MSABI void s_priusCtor(uint8_t* prius) { std::memset(prius, 0, 0x60); }
MSABI void s_nothing(uint8_t*) {}
MSABI uint8_t s_isA(void** object, uint32_t hash) {
  if (hash != 0x65f62a4b) std::abort();
  Put(0, kIsA, object == g.typeObj[0] ? 0u : object == g.typeObj[1] ? 1u : 9u);
  return g.synced;
}
MSABI void s_guest(uint8_t*, uint32_t target, uint32_t anim, uint32_t sub) { Put(0, kGuest, target, anim), g_log[0].put(sub); }
void LogPrius(int side, uint32_t animClass, uint32_t f20, uint32_t f24, uint32_t f28, uint32_t mode, uint8_t f30) {
  Put(side, kAdd, animClass, mode);
  g_log[side].put(f20), g_log[side].put(f24), g_log[side].put(f28), g_log[side].put(f30);
}
MSABI uint8_t* s_addComp(const uint8_t* actor, const void* cls, const uint8_t* prius) {
  if (actor != g.actor || uint64_t(cls) - ts::Oracle::get().exe.base != 0xb87e080) std::abort();
  LogPrius(0, get<uint32_t>(prius + 8), get<uint32_t>(prius + 0x20), get<uint32_t>(prius + 0x24), get<uint32_t>(prius + 0x28), get<uint32_t>(prius + 0x2c), prius[0x30]);
  put<uint32_t>(g_comp[0] + 0x1c, g.newHandle);
  return g_comp[0];
}
MSABI void s_f34(const uint8_t*, uint32_t v) { Put(0, kF34, v); }
MSABI void s_userMgr(const uint8_t* user, const uint8_t* comp, uint64_t a, uint64_t b) {
  if (user != g.cache + 0x1f8 || comp != g_comp[0]) std::abort();
  Put(0, kUserMgr, uint32_t(a), uint32_t(b));
}
MSABI uint32_t* s_clock(const uint8_t*, uint32_t* out) {
  *out = g.clock;
  return out;
}
MSABI void s_start(const uint8_t* comp, uint32_t clock) {
  Put(0, kStart, clock);
  g_log[0].bytes(comp + 0xc08, 0x40);
}
MSABI void s_baseEnter(const uint8_t*, const uint8_t* data) {
  Put(0, kBaseEnter);
  g_log[0].bytes(data, 0x67);
}
MSABI void s_place(const uint8_t* user, const uint8_t* place) {
  if (user != g.cache + 0x1f8) std::abort();
  Put(0, kPlace);
  g_log[0].bytes(place, 0x28);
}
MSABI const void* s_vf9(const uint8_t*) { return reinterpret_cast<const void*>(ts::Oracle::get().exe.base + (g.exact ? 0xb23b2c0 : 0xb23b0c0)); }
MSABI void s_vf29(const uint8_t*) { Put(0, kVf29); }
MSABI void s_thrash(const uint8_t*, const uint8_t* cache) {
  if (cache != g.cache) std::abort();
  Put(0, kThrash);
}
MSABI void s_base25(const uint8_t*) { Put(0, kBase25); }
MSABI void s_baseUpdate(const uint8_t*, const void* cls, uint32_t slot, float dt) {
  if (uint64_t(cls) - ts::Oracle::get().exe.base != 0xb23b2c0 || slot != 2) std::abort();
  Put(0, kBaseUpdate, Bits(dt));
}
MSABI void s_motion(const uint8_t* comp, uint32_t clock, float* disp, float* face, uint64_t zero) {
  if (comp != g_comp[0] || zero) std::abort();
  Put(0, kMotion, clock);
  std::memcpy(disp, g.motion[0], 12), std::memcpy(face, g.motion[1], 12);
}
MSABI void s_baseExit(const uint8_t*) { Put(0, kBaseExit); }
MSABI void s_base20(const uint8_t*) { Put(0, kBase20); }
MSABI void s_base42(const uint8_t*) { Put(0, kBase42); }
MSABI void s_mgrRelease(const uint8_t* comp, uint32_t target) {
  if (comp != g_comp[0]) std::abort();
  Put(0, kMgrRelease, target);
}

struct PortEngine : state::MeleeIntoCollisionEngine {
  uint8_t* s = g_s[1];
  bool Entity(uint32_t handle, const uint8_t** transform) override {
    Put(1, kEntity, handle);
    *transform = get<const uint8_t*>(g.groundObj);
    return g.hasGround;
  }
  void BaseEnter(const state::MeleeIntoCollisionData& d) override {
    Put(1, kBaseEnter);
    g_log[1].bytes(&d, 0x67);
  }
  void UserPlace(const uint8_t place[0x28]) override {
    Put(1, kPlace);
    g_log[1].bytes(place, 0x28);
  }
  bool ExactClass() override { return g.exact; }
  void Vf29() override { Put(1, kVf29); }
  void WallThrashHelper() override { Put(1, kThrash); }
  void BaseVf25() override { Put(1, kBase25); }
  void RemoveManager() override {
    Put(1, kFindMgr);
    if (g.oldManager) Put(1, kRemove);
  }
  uint64_t Target() override {
    Put(1, kTarget, get<uint32_t>(s + 0x13c));
    return g.hasTarget ? uint64_t(g.target) : 0;
  }
  Vec3 TargetPosition(uint64_t) override {
    Put(1, kPos);
    return {g.targetPos[0], g.targetPos[1], g.targetPos[2]};
  }
  Vec3 HeroPosition() override {
    Put(1, kHeroPos);
    return {g.heroPos[0], g.heroPos[1], g.heroPos[2]};
  }
  bool ClipTravel(float* v) override {
    Put(1, kClipId, get<uint32_t>(s + 0x150));
    Put(1, kClip, g.clipId);
    if (!g.hasClip) return false;
    Put(1, kSample, 0, get<uint32_t>(g.clip + 0x400));
    *v = g.travel;
    return true;
  }
  bool DamageSynced() override {
    Put(1, kIsA, uint32_t(WhichType()));
    return g.synced;
  }
  uint32_t AddManager(uint32_t mode, bool hasTarget, const Mat4& anchor) override {
    Put(1, kGuest, get<uint32_t>(s + 0x13c), get<uint32_t>(g.animDef + 0x24)), g_log[1].put(get<uint32_t>(s + 0x158));
    LogPrius(1, get<uint32_t>(g.animDef + 0x14), 1, 4, 0, mode, hasTarget);
    Put(1, kF34, get<uint32_t>(g.action + 0x34));
    Put(1, kUserMgr, 0, 0);
    put<uint32_t>(g_comp[1] + 0x1c, g.newHandle);
    std::memcpy(g_comp[1] + 0xc08, &anchor, 0x40);
    Put(1, kStart, g.clock);
    g_log[1].bytes(&anchor, 0x40);
    return g.newHandle;
  }
  void BaseUpdate(float dt) override { Put(1, kBaseUpdate, Bits(dt)); }
  uint8_t* ManagerAnchor() override {
    Put(1, kMgr, get<uint32_t>(s + 0x458));
    return g.hasManager ? g_comp[1] + 0xc08 : nullptr;
  }
  bool ManagerMotion(Vec3* disp, Vec3* face) override {
    Put(1, kMgr, get<uint32_t>(s + 0x458));
    if (!g.hasManager) return false;
    Put(1, kMotion, g.clock);
    std::memcpy(disp, g.motion[0], 12), std::memcpy(face, g.motion[1], 12);
    return true;
  }
  const uint8_t* ActorTransform() override { return g.hasTransform ? g.transform : nullptr; }
  void GraphRoot(Quat* rot, Vec3* move) override {
    std::memcpy(rot, g.graph + 0x53c, 16);
    std::memcpy(move, g.graph + 0x54c, 12);
  }
  void BaseExit() override { Put(1, kBaseExit); }
  void BaseVf20() override { Put(1, kBase20); }
  void BaseVf42() override { Put(1, kBase42); }
  void ReleaseManager() override { Put(1, kRelease, 0x458); }
  void ManagerRelease(uint32_t target) override { Put(1, kMgrRelease, target); }
  bool Manager() override {
    Put(1, kMgr, get<uint32_t>(s + 0x458));
    return g.hasManager;
  }
};

template <class T> void Both(size_t off, T v) {
  put<T>(g_s[0] + off, v);
  put<T>(g_s[1] + off, v);
}
void BothVec(Rng& r, size_t off, float lo, float hi, int special = 3) {
  for (size_t k = 0; k < 12; k += 4) Both<float>(off + k, r.f(lo, hi, special));
}
void Affine(Rng& r, float* m) {
  for (int k = 0; k < 16; ++k) m[k] = k % 5 == 0 ? r.f(0.5f, 1.5f, 2) : k < 12 ? r.f(-0.4f, 0.4f, 2) : r.f(-20.0f, 20.0f, 2);
  m[3] = m[7] = m[11] = 0.0f, m[15] = 1.0f;
}

void RandomCase(Rng& r) {
  for (size_t b = 0; b < kState; b += 8) Both<uint64_t>(b, r.next());
  put64(g_s[0], g.vtable), put64(g_s[1], g.vtable);
  put64(g_s[0] + 0x10, g.actor), put64(g_s[1] + 0x10, g.actor);
  put64(g_s[0] + 0xf0, g.cache), put64(g_s[1] + 0xf0, g.cache);
  for (auto* buf : {g_comp[0], g_comp[1]}) (void)buf;
  for (size_t b = 0; b < sizeof g_comp[0]; b += 8) {
    const uint64_t v = r.next();
    put<uint64_t>(g_comp[0] + b, v), put<uint64_t>(g_comp[1] + b, v);
  }
  float anchor[16];
  Affine(r, anchor);
  std::memcpy(g_comp[0] + 0xc08, anchor, 64), std::memcpy(g_comp[1] + 0xc08, anchor, 64);
  for (size_t b = 0; b < 0x80; b += 4) put<float>(g.transform + b, r.f(-1.5f, 1.5f, 3));
  for (size_t b = 0x70; b < 0x7c; b += 4) put<float>(g.transform + b, r.chance(75) ? 1.0f : r.f(-1.0f, 3.0f, 20));
  g.hasTransform = r.chance(90);
  put64(g.actor, g.hasTransform ? g.transform : nullptr);
  put<uint16_t>(g.actor + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
  put64(g.cache + 0x50, g.graph), put64(g.cache + 0x1f0, g.cache + 0x1f8);
  for (size_t b = 0x538; b < 0x5b0; b += 4) put<float>(g.graph + b, r.f(-1.0f, 1.0f, 3));
  for (size_t b = 0; b < sizeof g.move; b += 8) put<uint64_t>(g.move + b, r.next());
  put64(g.move + 0x90, g.action), put64(g.move + 0x98, g.animDef);
  put64(g.move + 0x138 + 0x28, g.typeObj[0]), put64(g.action + 0x268 + 0x28, g.typeObj[1]);
  put<uint32_t>(g.action + 0x34, uint32_t(r.next()));
  put<uint32_t>(g.animDef + 0x14, uint32_t(r.next())), put<uint32_t>(g.animDef + 0x24, uint32_t(r.next()));
  g.hasTarget = r.chance(85), g.hasGround = r.chance(45), g.groundHasMat = r.chance(85), g.oldManager = r.chance(30), g.hasClip = r.chance(85);
  g.synced = r.chance(50), g.exact = r.chance(80), g.hasManager = r.chance(75);
  Affine(r, g.groundMat);
  put64(g.groundObj, g.groundHasMat ? g.groundMat : nullptr);
  put<float>(g.clip + 0x400, r.f(0.1f, 3.0f));
  g.travel = r.chance(10) ? 0.0f : r.f(-2.0f, 2.0f, 8);
  g.clipId = uint32_t(r.next()), g.newHandle = uint32_t(r.next()), g.clock = uint32_t(r.next());
  for (int k = 0; k < 3; ++k) {
    g.heroPos[k] = r.f(-30.0f, 30.0f, 2);
    g.targetPos[k] = r.chance(92) ? g.heroPos[k] + (k == 1 ? r.uni(-0.5f, 0.5f) : r.uni(-2.5f, 2.5f)) : r.chance(50) ? g.heroPos[k] : r.f(-30.0f, 30.0f);
    g.motion[0][k] = r.f(-1.0f, 1.0f), g.motion[1][k] = r.f(-1.0f, 1.0f);
  }
  // the state's own fields
  float ground[16];
  if (r.chance(50)) Affine(r, ground);
  else
    for (int k = 0; k < 16; ++k) ground[k] = k % 5 == 0 ? 1.0f : 0.0f;
  for (int k = 0; k < 16; ++k) Both<float>(0x490 + 4 * size_t(k), ground[k]);
  BothVec(r, 0x468, -30.0f, 30.0f), BothVec(r, 0x4d0, -30.0f, 30.0f);
  // the normal mostly faces the hero from beyond the target, give or take
  const float dx = g.targetPos[0] - g.heroPos[0], dz = g.targetPos[2] - g.heroPos[2], len = std::sqrt(dx * dx + dz * dz) + 1e-3f;
  const float spread = r.chance(60) ? 0.25f : 1.5f;
  const float n[3] = {-dx / len + r.uni(-spread, spread), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), -dz / len + r.uni(-spread, spread)};
  for (size_t k = 0; k < 3; ++k) {
    Both<float>(0x474 + 4 * k, r.chance(96) ? n[k] : r.f(-1.0f, 1.0f, 40));
    Both<float>(0x4dc + 4 * k, r.chance(96) ? n[k] : r.f(-1.0f, 1.0f, 40));
  }
  BothVec(r, 0x480, -1.0f, 1.0f), BothVec(r, 0x4e8, -1.0f, 1.0f), BothVec(r, 0x144, -1.0f, 1.0f, 8);
  Both<int32_t>(0x138, int32_t(r.u(3)));
  Both<uint8_t>(0x25, 1);
  g.move[0x1b8] = uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // the identity a static initializer writes
  o.exe.patch_jump(0x28a8970, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x29bd730, (const void*)&s_releaseHandle);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29ba570, (const void*)&s_removeComp);
  o.exe.patch_jump(0xfbe2c0, (const void*)&s_move);
  o.exe.patch_jump(0x29ba760, (const void*)&s_heroPos);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x28ce180, (const void*)&s_clipId);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28d79e0, (const void*)&s_sample);
  o.exe.patch_jump(0x1c6c910, (const void*)&s_priusCtor);
  o.exe.patch_jump(0x1c6c9e0, (const void*)&s_nothing);
  o.exe.patch_jump(0x1c6c9d0, (const void*)&s_nothing);
  o.exe.patch_jump(0x1c6c950, (const void*)&s_nothing);
  o.exe.patch_jump(0x369cf80, (const void*)&s_guest);
  o.exe.patch_jump(0x28a42c0, (const void*)&s_addComp);
  o.exe.patch_jump(0x16ed1a0, (const void*)&s_f34);
  o.exe.patch_jump(0xfb9900, (const void*)&s_userMgr);
  o.exe.patch_jump(0x29ba730, (const void*)&s_clock);
  o.exe.patch_jump(0x369cc80, (const void*)&s_start);
  o.exe.patch_jump(0x1247170, (const void*)&s_baseEnter);
  o.exe.patch_jump(0xfbbbc0, (const void*)&s_place);
  o.exe.patch_jump(0xfc2a60, (const void*)&s_thrash);
  o.exe.patch_jump(0x1247bd0, (const void*)&s_base25);
  o.exe.patch_jump(0x29ba030, (const void*)&s_baseUpdate);
  o.exe.patch_jump(0x369f210, (const void*)&s_motion);
  o.exe.patch_jump(0x12474f0, (const void*)&s_baseExit);
  o.exe.patch_jump(0x1247640, (const void*)&s_base20);
  o.exe.patch_jump(0x1248a60, (const void*)&s_base42);
  o.exe.patch_jump(0x36a10e0, (const void*)&s_mgrRelease);
  g.vtable[9] = (void*)&s_vf9, g.vtable[29] = (void*)&s_vf29;
  g.typeVtable[8] = (void*)&s_isA;
  g.typeObj[0][0] = g.typeVtable, g.typeObj[1][0] = g.typeVtable;
  const auto world = o.fn<MSABI void (*)(uint8_t*)>(0x124d6a0);
  const auto enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x124c280);
  const auto vf25 = o.fn<MSABI void (*)(uint8_t*)>(0x124c4c0);
  const auto update = o.fn<MSABI void (*)(uint8_t*, float)>(0x124d8e0);
  const auto vf30 = o.fn<MSABI void (*)(uint8_t*, float*, float*, uint8_t*)>(0x124cc00);
  const auto vf13 = o.fn<MSABI void (*)(uint8_t*)>(0x124c480);
  const auto vf20 = o.fn<MSABI void (*)(uint8_t*)>(0x124c4a0);
  const auto vf42 = o.fn<MSABI void (*)(uint8_t*)>(0x124cfb0);
  PortEngine engine;
  Tally t{"HeroStateMeleeIntoCollision 0x124d6a0 / vf11 / vf25 / update / vf30 / vf13 / vf20 / vf42"};
  long clamped = 0, reversed = 0, grounded = 0, anchored = 0, rootMotion = 0, noTarget = 0;
  alignas(16) float out[2][2][4];
  uint8_t flag[2];
  auto compare = [&](const char* what, long i, bool outputs = false) {
    ++t.checks;
    const bool same = !std::memcmp(g_s[0], g_s[1], kState) && !std::memcmp(g_comp[0], g_comp[1], sizeof g_comp[0]) && g_log[0].v == g_log[1].v &&
                      (!outputs || (!std::memcmp(out[0][0], out[1][0], 12) && !std::memcmp(out[0][1], out[1][1], 12) && flag[0] == flag[1]));
    if (!same) {
      ++t.bad;
      if (t.shown++ < 6) {
        std::fprintf(stderr, "%s case %ld: logs %zu / %zu bytes\n", what, i, g_log[0].v.size(), g_log[1].v.size());
        int budget = 6;
        DiffReport("state", g_s[0], g_s[1], kState, &budget);
        DiffReport("manager", g_comp[0], g_comp[1], sizeof g_comp[0], &budget);
        if (outputs) DiffReport("outputs", reinterpret_cast<uint8_t*>(out[0]), reinterpret_cast<uint8_t*>(out[1]), sizeof out[0], &budget);
        for (size_t k = 0; k + 4 <= g_log[0].v.size() && k + 4 <= g_log[1].v.size(); k += 4)
          if (get<uint32_t>(g_log[0].v.data() + k) != get<uint32_t>(g_log[1].v.data() + k)) {
            std::fprintf(stderr, "  log word %zu: orig %08x port %08x\n", k / 4, get<uint32_t>(g_log[0].v.data() + k), get<uint32_t>(g_log[1].v.data() + k));
            break;
          }
      }
      std::memcpy(g_s[1], g_s[0], kState), std::memcpy(g_comp[1], g_comp[0], sizeof g_comp[0]);
    }
    g_log[0].clear(), g_log[1].clear();
  };
  for (long i = 0; i < n; ++i) {
    RandomCase(r);
    world(g_s[0]);
    state::MeleeIntoCollisionWorld(g_s[1]);
    compare("0x124d6a0", i);

    alignas(16) uint8_t data[0x70];
    for (size_t b = 0; b < sizeof data; b += 4) put<float>(data + b, r.f(-20.0f, 20.0f));
    for (size_t b = 0x3f; b < 0x4b; b += 4) put<uint32_t>(data + b, uint32_t(r.next()));
    state::MeleeIntoCollisionData d;
    std::memcpy(&d, data, sizeof d);
    enter(g_s[0], data);
    state::MeleeIntoCollisionEnter(g_s[1], d, engine);
    grounded += g.hasGround && g.groundHasMat;
    compare("vf11", i);

    // vf25 on the case's own state (the normal toward the hero)
    RandomCase(r);
    float before[3];
    std::memcpy(before, g_s[0] + 0x474, 12);
    vf25(g_s[0]);
    state::MeleeIntoCollisionVf25(g_s[1], engine);
    noTarget += !g.hasTarget;
    reversed += g.hasClip && g.travel > 0.0f;
    {  // the direction ended more than 10.5 degrees from minus the normal: the turn was limited
      const float* dir = reinterpret_cast<const float*>(g_s[0] + 0x480);
      const float len = std::sqrt(before[0] * before[0] + before[2] * before[2]) + 1e-6f;
      const float c = std::fabs(dir[0] * before[0] + dir[2] * before[2]) / len;
      clamped += c < 0.98f;
    }
    compare("vf25", i);

    const float dt = r.f(0.0f, 0.05f);
    update(g_s[0], dt);
    state::MeleeIntoCollisionUpdate(g_s[1], dt, engine);
    anchored += g.hasManager;
    compare("update", i);

    for (int side = 0; side < 2; ++side) {
      for (int k = 0; k < 2; ++k) std::memcpy(out[side][k], g.motion[1 - k], 16);
      flag[side] = 0x5a;
    }
    vf30(g_s[0], out[0][0], out[0][1], &flag[0]);
    Vec3 disp, face;
    std::memcpy(&disp, out[1][0], 12), std::memcpy(&face, out[1][1], 12);
    state::MeleeIntoCollisionVf30(g_s[1], &disp, &face, &flag[1], engine);
    std::memcpy(out[1][0], &disp, 12), std::memcpy(out[1][1], &face, 12);
    rootMotion += !g.hasManager;
    compare("vf30", i, true);

    vf13(g_s[0]);
    state::MeleeIntoCollisionExit(g_s[1], engine);
    vf20(g_s[0]);
    state::MeleeIntoCollisionVf20(g_s[1], engine);
    vf42(g_s[0]);
    state::MeleeIntoCollisionVf42(g_s[1], engine);
    compare("vf13 / vf20 / vf42", i);
    ++t.cases;
  }
  t.report();
  std::printf("  vf11: %ld with a ground object's transform; vf25: %ld without a target, %ld turns limited to 10 deg, %ld reversed by the clip; update: %ld anchors "
              "rebuilt; vf30: %ld from the root motion\n",
              grounded, noTarget, clamped, reversed, anchored, rootMotion);
  return t.bad ? 1 : 0;
}

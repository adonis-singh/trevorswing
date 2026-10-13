// Oracle test of port/rangedtarget/collider.cpp: the originals 0x10d4340 (HeroRangedTargetCollider::IssueDirectPath) and 0x10d6a70 (the test of a resolved direct check)
// from Spider-Man2.exe next to the port. One collider image (read only: the cached frame at +0x2b458 .. +0x2b54c, random per case), a random slot (0x568 bytes) and a
// random check record (0x20 bytes) per side. Coll_IssueSweep 0x2c00900, Coll_GetResult 0x2beea10, the hit's actor 0x2bf1720 and position 0x2bf1a40, the handle lookup
// 0x28a8970 and the actor position 0x378800 are logging stubs over the same fake answers. Compared: the check record, the slot (unchanged), the returned byte and the call
// logs (the sweep's manager, request, both points, radius, kind byte and name).
// 0x10d2f80 (the issue pass) for slots with request bits within 1 .. 0x20 next to rt::IssueDirectPaths: two collider images kept identical, up to six slots of the frame per
// case (some with a handle that does not resolve, some actors without a transform), the hero's position and the rest of the cached frame random; the CollRequest's
// constructor 0x2bcdee0 writes its preset into the object so the sweep stub logs which request a sweep carries; 0x2bd6cd0 / 0x2bd6bc0 / 0x2bd6b90 (filter, actor, destructor)
// do nothing, 0x29bd7b0 answers the collider's own component and no second one; EngineAtan2 0x3126910 and 0x10d4340 run as the exe has them.
// The pass's own request bits are within 1 .. 0x20 (Coll_IssueRay 0x2c006d0 a logging stub as the sweep's).
// 0x10d3d60 (the second issue pass) for request bits 0x2000 / 0x8000 next to rt::IssueCameraChecks on the same images: the request's ignore test, add and remove (0x2bd7240,
// 0x2bd6dd0, 0x2bd7490), the TargetData lookup, its joint of kind 5 (0x36a8830), the joint record (0x36a8730) and its position (0x5b4cf0), the camera object 0x2c97530 and the
// visibility request 0x2c86430 are logging stubs.
// 0x10d7950 (the cached frame) next to rt::UpdateColliderFrame on the same images: the HeroPointerCache's objects are fakes with their own vtables (the macro state's vf
// 0x60, the swing collider's vf 0x58, the camera manager's vf 0x80), the mover an image; 0x107dbf0, the component lookups 0x29bd860 / 0x29bea20, EntityHandle_Resolve
// 0x34d2d20 and 0x11486a0 are logging stubs.
// Usage: rangedtarget_collider_oracle [cases] [seed] [function]: a fifth of the cases each, or all of them for one function (0 .. 4 in the report's order).
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr uint32_t kSweepManagerGlobal = 0x9f57530, kSweepNameRva = 0x542d2c0;
enum Call : uint32_t { kMacro = 100, kSwing, kCameraMatrix, kConfig, kFind, kResolve, kPerch };
enum Call2 : uint32_t { kSweep = 1, kResult, kHitActor, kHitPos, kActor, kPos, kRay, kIgnores, kIgnore, kUnignore, kCamera, kTargetData, kJointKind, kJointRecord, kJointPos, kQueue };

alignas(32) uint8_t g_collider[0x2bbf0];
alignas(32) uint8_t g_pass[2][0x2bbf0];  // the issue pass's collider images
alignas(16) uint8_t g_component[0x800];
alignas(16) uint8_t g_camera[0x2000], g_targetData[0x40], g_jointRecord[0x40];
// The cached frame's world.
alignas(16) uint8_t g_cache[0x300], g_mover[0x780], g_config[0x100], g_swing[0x2e80], g_frameComp[4][0x100], g_perch[0x80];
alignas(16) float g_cameraMatrix[16];
uint64_t g_macroObject[1], g_swingVtable[16], g_macroVtable[16], g_cameraVtable[32], g_cameraObject[1];
constexpr uint32_t kFrameClass[4] = {0xb25af40, 0xb215be0, 0xb1f8b70, 0xae9da20};
struct FrameWorld {
  bool macro[4];   // the masks 0x10000, 0x4000, 0x40000, 0x180000
  bool comp[4];    // the components of kFrameClass (the first two on the hero, the others on the held entity)
  bool other, perch;
} gf;
int MacroIndex(uint32_t mask) { return mask == 0x10000 ? 0 : mask == 0x4000 ? 1 : mask == 0x40000 ? 2 : mask == 0x180000 ? 3 : (std::abort(), 0); }
uint32_t g_issued[2];  // jobs issued by each side in this case (a job's handle is the case's base handle + its number)
long g_jobs;
struct Side {
  alignas(16) uint8_t slot[0x568];
  alignas(16) uint8_t check[0x20];
  Log log;
} g_s[2];
struct World {
  uint64_t manager;
  uint32_t handleOut;       // the sweep's handle
  bool hasResult;
  int hitActor;             // -1 none, else an actor index
  int targetActor;          // -1: the slot's handle resolves to nothing
  alignas(16) uint8_t actor[3][0x100];
  alignas(16) float actorPos[3][4];
  alignas(16) float hitPos[4];
  alignas(16) uint8_t result[0x40];
  // the issue pass
  bool pass;                // the sweep's request is a CollRequest object (its preset is logged), handles go through actorOf
  int actorOf[16];          // handle -> actor index + 1 (0: does not resolve)
  bool hasTransform[3];
  alignas(32) uint8_t transform[3][0x80];
  uint32_t requestSeq;      // the pass's CollRequest constructions so far
  bool ignores[8], queued[3];
  bool targetDataOf[4];
  int32_t jointKind;
  alignas(16) float jointPos[4];
} g;

int ActorIndex(const void* a) {
  for (int i = 0; i < 3; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}

// ---- the original's callees (side 0)
MSABI uint32_t* s_sweep(uint64_t manager, uint32_t* out, uint64_t request, const float* from, const float* to, float radius, uint8_t kind, const char* name) {
  Log& l = g_s[0].log;
  if (g.pass) request = get<uint32_t>(reinterpret_cast<const uint8_t*>(request));
  l.put(uint32_t(kSweep)), l.put(manager), l.put(request), l.bytes(from, 12), l.bytes(to, 12), l.put(radius), l.put(kind);
  l.put(uint32_t(uint64_t(name) - ts::Oracle::get().exe.base));
  *out = g.handleOut + g_issued[0]++;
  ++g_jobs;
  return out;
}
MSABI uint32_t* s_ray(uint64_t manager, uint32_t* out, const uint8_t* request, const float* from, const float* to, uint8_t a, uint8_t b, const char*) {
  Log& l = g_s[0].log;
  l.put(uint32_t(kRay)), l.put(manager), l.put(uint64_t(get<uint32_t>(request))), l.bytes(from, 12), l.bytes(to, 12), l.put(a), l.put(b);
  *out = g.handleOut + g_issued[0]++;
  ++g_jobs;
  return out;
}
MSABI uint8_t s_ignores(const uint8_t* request, uint32_t entity) {
  g_s[0].log.put(uint32_t(kIgnores)), g_s[0].log.put(get<uint32_t>(request)), g_s[0].log.put(entity);
  return g.ignores[entity & 7];
}
MSABI void s_ignore(const uint8_t* request, uint32_t entity) { g_s[0].log.put(uint32_t(kIgnore)), g_s[0].log.put(get<uint32_t>(request)), g_s[0].log.put(entity); }
MSABI void s_unignore(const uint8_t* request, uint32_t entity) { g_s[0].log.put(uint32_t(kUnignore)), g_s[0].log.put(get<uint32_t>(request)), g_s[0].log.put(entity); }
MSABI const uint8_t* s_camera(const void*, uint32_t id) {
  g_s[0].log.put(uint32_t(kCamera)), g_s[0].log.put(id);
  return g_camera;
}
MSABI int32_t s_jointKind(const uint8_t* td, int32_t kind) {
  if (td != g_targetData) std::abort();
  g_s[0].log.put(uint32_t(kJointKind)), g_s[0].log.put(kind);
  return g.jointKind;
}
MSABI const uint8_t* s_jointRecord(const uint8_t* td, uint8_t index, uint8_t one) {
  if (td != g_targetData || one != 1) std::abort();
  g_s[0].log.put(uint32_t(kJointRecord)), g_s[0].log.put(uint32_t(index));
  return g_jointRecord;
}
MSABI const float* s_jointPos(const uint8_t* record, void*) {
  if (record != g_jointRecord) std::abort();
  g_s[0].log.put(uint32_t(kJointPos));
  return g.jointPos;
}
int TransformIndex(const void* xf) {
  for (int i = 0; i < 3; ++i)
    if (xf == g.transform[i]) return i;
  std::abort();
}
MSABI uint8_t s_queue(const uint8_t* view, const uint8_t* xf) {
  if (view != g_camera + 0x1c78) std::abort();
  g_s[0].log.put(uint32_t(kQueue)), g_s[0].log.put(uint32_t(TransformIndex(xf)));
  return g.queued[TransformIndex(xf)];
}
MSABI const uint8_t* s_result(const uint8_t* check) {
  if (check != g_s[0].check) std::abort();
  g_s[0].log.put(uint32_t(kResult)), g_s[0].log.put(get<uint32_t>(check));
  return g.hasResult ? g.result : nullptr;
}
MSABI const uint8_t* s_hitActor(const uint8_t* result, uint32_t hit) {
  if (result != g.result) std::abort();
  g_s[0].log.put(uint32_t(kHitActor)), g_s[0].log.put(hit);
  return g.hitActor < 0 ? nullptr : g.actor[g.hitActor];
}
MSABI const float* s_hitPos(const uint8_t* result, uint32_t hit) {
  if (result != g.result) std::abort();
  g_s[0].log.put(uint32_t(kHitPos)), g_s[0].log.put(hit);
  return g.hitPos;
}
MSABI const uint8_t* s_actor(const uint32_t* handle) {
  g_s[0].log.put(uint32_t(kActor)), g_s[0].log.put(*handle);
  if (g.pass) {
    const uint8_t* h = reinterpret_cast<const uint8_t*>(handle);
    if (h < g_pass[0] + 0x58 || h >= g_pass[0] + 0x2b458 || (h - g_pass[0] - 0x58) % 0x568 != 0xc) std::abort();
    const int i = g.actorOf[*handle & 15];
    return i ? g.actor[i - 1] : nullptr;
  }
  if (reinterpret_cast<const uint8_t*>(handle) != g_s[0].slot + 0xc) std::abort();
  return g.targetActor < 0 ? nullptr : g.actor[g.targetActor];
}
// The cached frame's callees.
Log& FrameLog(int side) { return g_s[side].log; }
bool FrameFind(int side, const void* actor, uint32_t cls) {
  int i = -1;
  for (int k = 0; k < 4; ++k)
    if (kFrameClass[k] == cls) i = k;
  if (i < 0 || actor != g.actor[i < 2 ? 0 : 1]) std::abort();
  FrameLog(side).put(uint32_t(kFind)), FrameLog(side).put(uint32_t(i));
  return gf.comp[i];
}
MSABI uint8_t s_macro(const uint64_t* self, uint32_t mask) {
  if (self != g_macroObject) std::abort();
  FrameLog(0).put(uint32_t(kMacro)), FrameLog(0).put(mask);
  return gf.macro[MacroIndex(mask)];
}
MSABI void s_swingUpdate(const uint8_t* self) {
  if (self != g_swing) std::abort();
  FrameLog(0).put(uint32_t(kSwing));
}
MSABI const float* s_cameraMatrix(const uint64_t* self, void*) {
  if (self != g_cameraObject) std::abort();
  FrameLog(0).put(uint32_t(kCameraMatrix));
  return g_cameraMatrix;
}
MSABI const uint8_t* s_config(uint64_t source) {
  FrameLog(0).put(uint32_t(kConfig)), FrameLog(0).put(source);
  return g_config;
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) {
  const uint32_t rva = uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base);
  for (int k = 0; k < 4; ++k)
    if (kFrameClass[k] == rva) return FrameFind(0, p - 0x80, rva) ? g_frameComp[k] : nullptr;
  std::abort();
}
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return s_findFast(p + 0x28, cls); }
MSABI const uint8_t* s_resolve(const uint64_t* handle) {
  FrameLog(0).put(uint32_t(kResolve)), FrameLog(0).put(*handle);
  return gf.other ? g.actor[1] : nullptr;
}
MSABI const uint8_t* s_perch(const uint8_t* object) {
  if (object != g_perch) std::abort();
  FrameLog(0).put(uint32_t(kPerch));
  return gf.perch ? g_perch : nullptr;
}
// The issue pass's engine objects.
MSABI uint8_t* s_component(const uint8_t* handle) {
  if (handle == g_pass[0] + 0x50) return g_component;
  if (handle >= g_pass[0] + 0x58 && handle < g_pass[0] + 0x2b458 && (handle - g_pass[0] - 0x58) % 0x568 == 0x10) {  // a slot's TargetData handle
    g_s[0].log.put(uint32_t(kTargetData)), g_s[0].log.put(get<uint32_t>(handle));
    return g.targetDataOf[get<uint32_t>(handle) & 3] ? g_targetData : nullptr;
  }
  return nullptr;  // collider +0x2b540: no second component
}
MSABI uint8_t* s_request(uint8_t* request, uint32_t preset) {
  put<uint32_t>(request, preset | g.requestSeq++ << 8);
  return request;
}
MSABI void s_nothing() {}
MSABI const float* s_pos(const uint8_t* actor) {
  const int i = ActorIndex(actor);
  g_s[0].log.put(uint32_t(kPos)), g_s[0].log.put(uint32_t(i));
  return g.actorPos[i];
}

struct PortEngine : rt::Engine {
  Side& s = g_s[1];
  uint32_t IssueSweep(uint64_t request, const Vec3& from, const Vec3& to, float radius) override {
    s.log.put(uint32_t(kSweep)), s.log.put(g.manager), s.log.put(request), s.log.bytes(&from, 12), s.log.bytes(&to, 12), s.log.put(radius), s.log.put(uint8_t(2));
    s.log.put(kSweepNameRva);
    return g.handleOut + g_issued[1]++;
  }
  uint32_t IssueRay(uint64_t request, const Vec3& from, const Vec3& to) override {
    s.log.put(uint32_t(kRay)), s.log.put(g.manager), s.log.put(request), s.log.bytes(&from, 12), s.log.bytes(&to, 12), s.log.put(uint8_t(0)), s.log.put(uint8_t(2));
    return g.handleOut + g_issued[1]++;
  }
  bool MacroBits(uint64_t macro, uint32_t mask) override {
    if (macro != uint64_t(g_macroObject)) std::abort();
    s.log.put(uint32_t(kMacro)), s.log.put(mask);
    return gf.macro[MacroIndex(mask)];
  }
  const uint8_t* SwingFrame(uint64_t object) override {
    if (object != uint64_t(g_swing)) std::abort();
    s.log.put(uint32_t(kSwing));
    return g_swing + 0x2dcc;
  }
  const uint8_t* CameraMatrix(uint64_t camera) override {
    if (camera != uint64_t(g_cameraObject)) std::abort();
    s.log.put(uint32_t(kCameraMatrix));
    return reinterpret_cast<const uint8_t*>(g_cameraMatrix);
  }
  const uint8_t* MoverConfigOf(uint64_t source) override {
    s.log.put(uint32_t(kConfig)), s.log.put(source);
    return g_config;
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override {
    for (int k = 0; k < 4; ++k)
      if (kFrameClass[k] == cls) return FrameFind(1, reinterpret_cast<const void*>(actor), cls) ? uint64_t(g_frameComp[k]) : 0;
    std::abort();
  }
  const uint8_t* ComponentData(uint64_t component, uint32_t offset) override { return reinterpret_cast<const uint8_t*>(component) + offset; }
  uint64_t ResolveEntity(uint64_t handle) override {
    s.log.put(uint32_t(kResolve)), s.log.put(handle);
    return gf.other ? uint64_t(g.actor[1]) : 0;
  }
  const uint8_t* PerchPoint(uint64_t object) override {
    if (object != uint64_t(g_perch)) std::abort();
    s.log.put(uint32_t(kPerch));
    return gf.perch ? g_perch : nullptr;
  }
  bool RequestIgnores(uint64_t request, uint32_t entity) override {
    s.log.put(uint32_t(kIgnores)), s.log.put(uint32_t(request)), s.log.put(entity);
    return g.ignores[entity & 7];
  }
  void RequestIgnore(uint64_t request, uint32_t entity) override { s.log.put(uint32_t(kIgnore)), s.log.put(uint32_t(request)), s.log.put(entity); }
  void RequestUnignore(uint64_t request, uint32_t entity) override { s.log.put(uint32_t(kUnignore)), s.log.put(uint32_t(request)), s.log.put(entity); }
  uint32_t ActorEntityId(uint64_t actor) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(actor) + 0x14); }
  const uint8_t* CameraObject(uint32_t id) override {
    s.log.put(uint32_t(kCamera)), s.log.put(id);
    return g_camera;
  }
  uint64_t ComponentFromHandle(uint32_t handle) override {
    s.log.put(uint32_t(kTargetData)), s.log.put(handle);
    return g.targetDataOf[handle & 3] ? uint64_t(g_targetData) : 0;
  }
  int32_t JointOfKind(uint64_t, int32_t kind) override {
    s.log.put(uint32_t(kJointKind)), s.log.put(kind);
    return g.jointKind;
  }
  const uint8_t* JointRecord(uint64_t, uint8_t index) override {
    s.log.put(uint32_t(kJointRecord)), s.log.put(uint32_t(index));
    return g_jointRecord;
  }
  Vec3 JointPosition(const uint8_t* record) override {
    if (record != g_jointRecord) std::abort();
    s.log.put(uint32_t(kJointPos));
    return {g.jointPos[0], g.jointPos[1], g.jointPos[2]};
  }
  bool QueueVisibility(const uint8_t* view, const uint8_t* xf) override {
    if (view != g_camera + 0x1c78) std::abort();
    s.log.put(uint32_t(kQueue)), s.log.put(uint32_t(TransformIndex(xf)));
    return g.queued[TransformIndex(xf)];
  }
  uint64_t CollResult(const uint8_t* check) override {
    if (check != s.check) std::abort();
    s.log.put(uint32_t(kResult)), s.log.put(get<uint32_t>(check));
    return g.hasResult ? uint64_t(g.result) : 0;
  }
  uint64_t CollHitActor(uint64_t result, uint32_t hit) override {
    if (result != uint64_t(g.result)) std::abort();
    s.log.put(uint32_t(kHitActor)), s.log.put(hit);
    return g.hitActor < 0 ? 0 : uint64_t(g.actor[g.hitActor]);
  }
  Vec3 CollHitPosition(uint64_t result, uint32_t hit) override {
    if (result != uint64_t(g.result)) std::abort();
    s.log.put(uint32_t(kHitPos)), s.log.put(hit);
    return {g.hitPos[0], g.hitPos[1], g.hitPos[2]};
  }
  uint64_t ActorFromHandle(uint32_t handle) override {
    s.log.put(uint32_t(kActor)), s.log.put(handle);
    if (g.pass) {
      const int i = g.actorOf[handle & 15];
      return i ? uint64_t(g.actor[i - 1]) : 0;
    }
    return g.targetActor < 0 ? 0 : uint64_t(g.actor[g.targetActor]);
  }
  const uint8_t* ActorTransform(uint64_t actor) override { return get<const uint8_t*>(reinterpret_cast<const uint8_t*>(actor)); }
  const uint8_t* DefaultTransform() override { return reinterpret_cast<const uint8_t*>(ts::Oracle::get().exe.base + 0xa019980); }
  Vec3 ActorPosition(uint64_t actor) override {
    const int i = ActorIndex(reinterpret_cast<const void*>(actor));
    s.log.put(uint32_t(kPos)), s.log.put(uint32_t(i));
    return {g.actorPos[i][0], g.actorPos[i][1], g.actorPos[i][2]};
  }
};

template <class T> void Both(size_t off, T v) {
  put<T>(g_s[0].slot + off, v);
  put<T>(g_s[1].slot + off, v);
}
template <class T> void BothCheck(size_t off, T v) {
  put<T>(g_s[0].check + off, v);
  put<T>(g_s[1].check + off, v);
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  const int only = argc > 3 ? std::atoi(argv[3]) : -1;  // one function for all the cases (its index in the report)
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_hitActor);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hitPos);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  const auto issue = o.fn<MSABI void (*)(uint8_t*, uint64_t, uint8_t*, uint8_t*, uint32_t, float, float, float)>(0x10d4340);
  const auto resolve = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint8_t*)>(0x10d6a70);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_request);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_nothing);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_nothing);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_nothing);
  o.exe.patch_jump(0x2c006d0, (const void*)&s_ray);
  o.exe.patch_jump(0x2bd7240, (const void*)&s_ignores);
  o.exe.patch_jump(0x2bd6dd0, (const void*)&s_ignore);
  o.exe.patch_jump(0x2bd7490, (const void*)&s_unignore);
  o.exe.patch_jump(0x2c97530, (const void*)&s_camera);
  o.exe.patch_jump(0x36a8830, (const void*)&s_jointKind);
  o.exe.patch_jump(0x36a8730, (const void*)&s_jointRecord);
  o.exe.patch_jump(0x5b4cf0, (const void*)&s_jointPos);
  o.exe.patch_jump(0x2c86430, (const void*)&s_queue);
  const auto cameraPass = o.fn<MSABI void (*)(uint8_t*)>(0x10d3d60);
  o.exe.patch_jump(0x107dbf0, (const void*)&s_config);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x11486a0, (const void*)&s_perch);
  const auto frame = o.fn<MSABI void (*)(uint8_t*)>(0x10d7950);
  g_macroVtable[0x60 / 8] = uint64_t(&s_macro), g_macroObject[0] = uint64_t(g_macroVtable);
  g_swingVtable[0x58 / 8] = uint64_t(&s_swingUpdate);
  g_cameraVtable[0x80 / 8] = uint64_t(&s_cameraMatrix), g_cameraObject[0] = uint64_t(g_cameraVtable);
  long frameWall = 0, frameHeld = 0, frameLean = 0, framePerch = 0;
  const auto pass = o.fn<MSABI void (*)(uint8_t*)>(0x10d2f80);
  for (size_t b = 0; b < sizeof g_pass[0]; b += 8) {
    const uint64_t v = r.next();
    put<uint64_t>(g_pass[0] + b, v), put<uint64_t>(g_pass[1] + b, v);
  }
  long passSlots = 0, passSweeps = 0, passCarried = 0;
  PortEngine engine;
  Tally t[5] = {{"IssueDirectPath 0x10d4340"}, {"direct check test 0x10d6a70"}, {"issue pass 0x10d2f80 (bits 1 .. 0x20)"}, {"issue pass 0x10d3d60 (bits 0x2000, 0x8000)"}, {"cached frame 0x10d7950"}};
  long cameraSlots = 0, cameraJobs = 0;
  for (size_t b = 0; b < sizeof g_collider; b += 8) put<uint64_t>(g_collider + b, r.next());
  long leaned = 0, defaultRadius = 0, set = 0, beyond = 0, noResult = 0, onTarget = 0;
  for (long i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof g_s[0].slot; b += 8) Both<uint64_t>(b, r.next());
    for (size_t b = 0; b < 0x20; b += 8) BothCheck<uint64_t>(b, r.next());
    g.manager = r.next();
    o.exe.ref<uint64_t>(kSweepManagerGlobal) = g.manager;
    g.handleOut = uint32_t(r.next());
    g_s[0].log.clear(), g_s[1].log.clear();
    const int which = only >= 0 ? only : int(i % 5);
    g.pass = which == 2 || which == 3;
    g.requestSeq = 0;
    g_issued[0] = g_issued[1] = 0;
    g_jobs = 0;
    uint8_t want = 0, got = 0;
    if (which == 0) {
      // the cached frame: the swing collider's up axis and position, the camera's forward, the default radius and the flags
      for (size_t off : {0x2b4a8, 0x2b4ac, 0x2b4b0}) put<float>(g_collider + off, r.chance(80) ? r.f(-1.0f, 1.0f) : r.f(-50.0f, 50.0f, 20));
      for (size_t off : {0x2b4c8, 0x2b4cc, 0x2b4d0}) put<float>(g_collider + off, r.f(-200.0f, 200.0f));
      for (size_t off : {0x2b524, 0x2b528, 0x2b52c}) put<float>(g_collider + off, r.chance(85) ? r.f(-1.0f, 1.0f) : r.f(-1e-3f, 1e-3f, 30));
      put<float>(g_collider + 0x2b544, r.f(0.0f, 1.0f, 10));
      g_collider[0x2b548] = uint8_t(r.next());
      // the slot's target: near the hero's frame half of the time (the zero-length and short-path cases), else anywhere
      const bool close = r.chance(50);
      for (int k = 0; k < 3; ++k) {
        const float base = get<float>(g_collider + 0x2b4c8 + 4 * size_t(k));
        Both<float>(0x44 + 4 * size_t(k), r.chance(5) ? base : close ? base + r.f(-2.0f, 2.0f) : r.f(-200.0f, 200.0f));
      }
      Both<float>(0x54, r.chance(70) ? 1.0f : r.f(0.0f, 3.0f, 15));
      const float radius = r.chance(40) ? 0.0f : r.f(-0.5f, 1.5f, 10), startUp = r.chance(25) ? 0.0f : r.f(-1.0f, 3.0f, 10), endUp = r.chance(25) ? 0.0f : r.f(-1.0f, 3.0f, 10);
      const uint64_t request = r.next();
      const uint32_t flags = uint32_t(r.next());
      leaned += (g_collider[0x2b548] & 0x40) != 0;
      defaultRadius += !(radius > 0.0f);
      issue(g_collider, request, g_s[0].slot, g_s[0].check, flags, radius, startUp, endUp);
      rt::IssueDirectPath(g_collider, request, g_s[1].slot, g_s[1].check, radius, startUp, endUp, engine);
    } else if (which == 4) {
      const auto both = [&](size_t off, auto v) { put(g_pass[0] + off, v), put(g_pass[1] + off, v); };
      for (auto& b : g_mover) b = uint8_t(r.next());
      for (size_t off : {0x4c, 0x50, 0x54, 0x60c, 0x610, 0x614}) put<float>(g_mover + off, r.f(-3.0f, 3.0f));
      g_mover[0x89] = r.chance(50) ? 0 : uint8_t(r.next());
      for (auto& b : g_config) b = uint8_t(r.next());
      put<float>(g_config + 0x70, r.f(0.0f, 1.0f, 10));
      for (size_t b = 0; b < sizeof g_swing; b += 8) put<uint64_t>(g_swing + b, r.next());
      put64(g_swing, g_swingVtable);
      for (int k = 0; k < 16; ++k) put<float>(g_swing + 0x2dcc + 4 * k, r.f(-60.0f, 60.0f)), g_cameraMatrix[k] = r.f(-60.0f, 60.0f);
      for (auto& comp : g_frameComp)
        for (auto& b : comp) b = uint8_t(r.next());
      for (int a = 0; a < 2; ++a) {
        for (auto& b : g.actor[a]) b = uint8_t(r.next());
        for (int k = 0; k < 16; ++k) put<float>(g.transform[a] + 4 * k, r.f(-60.0f, 60.0f));
        put<uint16_t>(g.actor[a] + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
      }
      put64(g.actor[0], r.chance(90) ? g.transform[0] : nullptr);
      for (bool& b : gf.macro) b = r.chance(40);
      for (bool& b : gf.comp) b = r.chance(65);
      gf.other = r.chance(75), gf.perch = r.chance(60);
      for (auto& b : g_cache) b = uint8_t(r.next());
      put64(g_cache + 0x80, reinterpret_cast<const void*>(r.next()));
      put64(g_cache + 0xa8, g_macroObject), put64(g_cache + 0x108, g_cameraObject), put64(g_cache + 0x140, g_swing), put64(g_cache + 0xf8, g_mover);
      put64(g_cache + 0x258, r.chance(70) ? g_perch : nullptr);
      for (auto& b : g_perch) b = uint8_t(r.next());
      both(size_t(0x48), uint64_t(g_cache));
      both(size_t(0x10), uint64_t(g.actor[0]));
      for (size_t off = 0x2b458; off < 0x2b54c; off += 4) both(off, r.f(-60.0f, 60.0f));
      both(size_t(0x2b548), uint8_t(r.next()));
      both(size_t(0x2bbe8), uint8_t(r.next()));
      frame(g_pass[0]);
      rt::UpdateColliderFrame(g_pass[1], engine);
      const uint8_t flags = g_pass[0][0x2b548];
      frameWall += (flags >> 5) & 1, frameHeld += (flags >> 3) & 1, frameLean += (flags >> 6) & 1, framePerch += flags & 1;
    } else if (which >= 2) {
      const auto both = [&](size_t off, auto v) { put(g_pass[0] + off, v), put(g_pass[1] + off, v); };
      const uint32_t frame = uint32_t(r.next());
      both(0x2b54c, frame);
      for (size_t off = 0x2b458; off < 0x2b54c; off += 4) both(off, r.chance(90) ? r.f(-60.0f, 60.0f) : r.f(-1.0f, 1.0f, 40));
      for (size_t off : {0x2b4a8, 0x2b4ac, 0x2b4b0, 0x2b524, 0x2b528, 0x2b52c}) both(off, r.f(-1.0f, 1.0f));
      both(0x2b544, r.f(0.0f, 1.0f, 10));
      both(size_t(0x2b548), uint8_t(r.next()));
      for (int a = 0; a < 3; ++a) {
        g.hasTransform[a] = r.chance(85);
        for (int k = 0; k < 32; ++k) put<float>(g.transform[a] + 4 * k, r.f(-60.0f, 60.0f));
        g.transform[a][0x5f] = r.chance(80) ? 0 : uint8_t(r.next());
        put<uint32_t>(g.actor[a] + 0x14, r.u(8));
        g.queued[a] = r.chance(75);
        // the target's position: level with the hero now and then (elevation 0), right above or below (no flat distance), else anywhere
        const int kind = int(r.u(8));
        for (int k = 0; k < 3; ++k) {
          const float hero = get<float>(g_pass[0] + 0x2b488 + 4 * size_t(k));
          if ((kind == 0 && k == 1) || (kind == 1 && k != 1) || kind == 2) put<float>(g.transform[a] + 0x30 + 4 * k, hero);
        }
        put64(g.actor[a], g.hasTransform[a] ? g.transform[a] : nullptr);
      }
      for (int& a : g.actorOf) a = r.chance(15) ? 0 : 1 + int(r.u(3));
      for (uint32_t k = 0; k < 0x80; ++k) both(0x58 + size_t(k) * 0x568, frame - 1 - r.u(4));  // no slot of this frame ..
      const int slots = int(r.u(7));
      for (int j = 0; j < slots; ++j) {  // .. but these
        const size_t slot = 0x58 + size_t(r.u(0x80)) * 0x568;
        both(slot, frame);
        // the first pass's bits and the second's, each with the other's bits it must not act on
        const uint32_t own = which == 2 ? r.u(64) : (r.chance(70) ? 0x2000u : 0u) | (r.chance(60) ? 0x8000u : 0u);
        const uint32_t others = which == 2 ? uint32_t(r.next()) & 0xa0c0u : uint32_t(r.next()) & 0x5f3fu;
        both(slot + 4, own | others);
        both(slot + 0xc, uint32_t(r.next()));
        both(slot + 0x10, uint32_t(r.next()));
        both(slot + 0x54, r.chance(70) ? 1.0f : r.f(0.0f, 3.0f, 15));
        both(slot + 0x560, uint32_t(r.next()));
        both(slot + 0x564, uint8_t(r.chance(60) ? 0 : r.u(4)));
      }
      for (bool& b : g.ignores) b = r.chance(40);
      for (bool& b : g.targetDataOf) b = r.chance(70);
      g.jointKind = r.chance(20) ? -1 - int32_t(r.u(3)) : int32_t(r.u(40));
      for (float& f : g.jointPos) f = r.f(-60.0f, 60.0f);
      if (which == 2) {
        pass(g_pass[0]);
        rt::IssueDirectPaths(g_pass[1], engine);
        passSlots += slots, passSweeps += g_jobs, passCarried += slots > 1;
      } else {
        cameraPass(g_pass[0]);
        rt::IssueCameraChecks(g_pass[1], engine);
        cameraSlots += slots, cameraJobs += g_jobs;
      }
    } else {
      g.hasResult = r.chance(75);
      g.targetActor = r.chance(15) ? -1 : int(r.u(3));
      g.hitActor = r.chance(20) ? -1 : r.chance(40) && g.targetActor >= 0 ? g.targetActor : int(r.u(3));
      for (auto& a : g.actorPos)
        for (int k = 0; k < 3; ++k) a[k] = r.f(-100.0f, 100.0f);
      const int tgt = g.targetActor < 0 ? 0 : g.targetActor;
      const int kind = int(r.u(10));
      for (int k = 0; k < 3; ++k) {
        const float a = r.f(-100.0f, 100.0f), b = kind == 0 ? a : r.f(-100.0f, 100.0f);  // kind 0: a zero-length line
        BothCheck<float>(4 + 4 * size_t(k), a);
        BothCheck<float>(0x10 + 4 * size_t(k), b);
        g.hitPos[k] = kind == 1 ? g.actorPos[tgt][k] : r.f(-100.0f, 100.0f);  // kind 1: the hit at the target's position (a zero product)
      }
      if (kind == 2) {  // the hit off the target only across the line's zero components
        for (int k = 0; k < 3; ++k) {
          const bool flat = r.chance(60);
          if (flat) BothCheck<float>(0x10 + 4 * size_t(k), get<float>(g_s[0].check + 4 + 4 * size_t(k)));
          else g.hitPos[k] = g.actorPos[tgt][k];
        }
      }
      const uint8_t before = g_s[0].check[0x1d];
      want = resolve(g_collider, g_s[0].slot, g_s[0].check);
      got = uint8_t(rt::ResolveDirectCheck(g_s[1].slot, g_s[1].check, engine));
      noResult += !g.hasResult;
      onTarget += g.hasResult && g.hitActor == g.targetActor;
      beyond += want != 0;
      set += g_s[0].check[0x1d] == 1 && before != 1;
    }
    ++t[which].cases, t[which].checks += 4;
    const bool passBad = which >= 2 && std::memcmp(g_pass[0], g_pass[1], sizeof g_pass[0]) != 0;
    const bool bad = std::memcmp(g_s[0].check, g_s[1].check, 0x20) != 0 || std::memcmp(g_s[0].slot, g_s[1].slot, sizeof g_s[0].slot) != 0 || want != got ||
                     g_s[0].log.v != g_s[1].log.v || passBad;
    if (bad) {
      ++t[which].bad;
      if (t[which].shown++ < 4) {
        std::fprintf(stderr, "%s case %ld: ret orig %u port %u, logs %zu / %zu bytes\n", t[which].name, i, want, got, g_s[0].log.v.size(), g_s[1].log.v.size());
        int budget = 6;
        DiffReport("check", g_s[0].check, g_s[1].check, 0x20, &budget);
        DiffReport("slot", g_s[0].slot, g_s[1].slot, sizeof g_s[0].slot, &budget);
        if (passBad) DiffReport("collider", g_pass[0], g_pass[1], sizeof g_pass[0], &budget);
        if (g_s[0].log.v.size() == g_s[1].log.v.size()) DiffReport("log", g_s[0].log.v.data(), g_s[1].log.v.data(), g_s[0].log.v.size(), &budget);
      }
      if (passBad) std::memcpy(g_pass[1], g_pass[0], sizeof g_pass[0]);
    }
  }
  t[0].report();
  t[1].report();
  t[2].report();
  t[3].report();
  t[4].report();
  std::printf("  cached frame: %ld in the wall mode, %ld with a held entity, %ld with the lean, %ld with a perch point\n", frameWall, frameHeld, frameLean, framePerch);
  std::printf("  camera pass: %ld slots of the frame, %ld rays\n", cameraSlots, cameraJobs);
  std::printf("  issue pass: %ld slots of the frame, %ld sweeps and rays, %ld cases with more than one slot\n", passSlots, passSweeps, passCarried);
  std::printf("  issue: %ld with the camera lean, %ld with the default radius; test: %ld without a result, %ld hits on the target, %ld beyond it, %ld result bytes set\n", leaned,
              defaultRadius, noResult, onTarget, beyond, set);
  return t[0].bad + t[1].bad + t[2].bad + t[3].bad + t[4].bad ? 1 : 0;
}

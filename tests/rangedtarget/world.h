// The fake MSM2 world the pick oracles share (scene.h's actors, plus components): logging stubs patched into the executable image for the engine
// calls the original makes (handle lookups 0x28a8970 / 0x29bd7b0, actor position 0x378800, bone position 0x36b0b70, stick direction 0x14144e4f0) and
// the port's Engine answering the same calls from the same data. Both sides append to `calls[side]`; the logs are compared byte for byte.
#pragma once
#include "scene.h"

namespace rtest::world {

using namespace msm2;

inline Scene scene;
inline Log calls[2];
alignas(16) inline uint8_t component[4][0x120];  // flag words at +0x108 / +0x10c
inline int componentOf[0x40];                     // handle & 0x3f -> component index + 1
enum Call : uint32_t { kActor = 1, kComponent, kPosition, kBone, kStickAt };

inline int ActorIndex(const uint8_t* a) {
  for (int i = 0; i < Scene::kActors; ++i)
    if (a == scene.actor[i]) return i;
  std::abort();
}
// Bone and stick answers are plain functions of their arguments, shared by both sides.
inline Vec3 BonePosition(const uint8_t* actor, int32_t joint) {
  const Vec3 p = get<Vec3>(actor + 0x80);
  return {float(sf(p.x) + sf(float(joint)) * sf(0.25f)), p.y, float(sf(p.z) - sf(float(joint)) * sf(0.125f))};
}
inline Vec3 StickDirection(float base, float angle) {
  return {float(sf(base) * sf(2.0f) + sf(angle)), float(sf(angle) - sf(0.5f)), float(sf(base) * sf(angle))};
}

MSABI inline uint8_t* StubActor(const uint32_t* handle) {
  calls[0].put(uint32_t(kActor)), calls[0].put(*handle);
  const int i = scene.actorOf[*handle & 0x3f];
  return i ? scene.actor[i - 1] : nullptr;
}
MSABI inline uint8_t* StubComponent(const uint32_t* handle) {
  calls[0].put(uint32_t(kComponent)), calls[0].put(*handle);
  const int i = componentOf[*handle & 0x3f];
  return i ? component[i - 1] : nullptr;
}
MSABI inline const float* StubPosition(const uint8_t* actor) {
  calls[0].put(uint32_t(kPosition)), calls[0].put(uint32_t(ActorIndex(actor)));
  return reinterpret_cast<const float*>(actor + 0x80);
}
MSABI inline Vec3* StubBone(Vec3* out, const uint8_t* actor, int32_t joint) {
  calls[0].put(uint32_t(kBone)), calls[0].put(uint32_t(ActorIndex(actor))), calls[0].put(joint);
  *out = BonePosition(actor, joint);
  return out;
}
MSABI inline Vec3* StubStick(Vec3* out, uint64_t object, float base, float angle, uint8_t one, const void* null, uint8_t zero) {
  if (one != 1 || null != nullptr || zero != 0) std::abort();  // the constants the one call site passes
  calls[0].put(uint32_t(kStickAt)), calls[0].put(object), calls[0].put(base), calls[0].put(angle);
  *out = StickDirection(base, angle);
  return out;
}

struct PortEngine : rt::Engine {
  rt::PickGlobals globals;
  const rt::PickGlobals& Globals() override { return globals; }
  uint64_t ActorFromHandle(uint32_t handle) override {
    calls[1].put(uint32_t(kActor)), calls[1].put(handle);
    const int i = scene.actorOf[handle & 0x3f];
    return i ? uint64_t(scene.actor[i - 1]) : 0;
  }
  uint64_t ComponentFromHandle(uint32_t handle) override {
    calls[1].put(uint32_t(kComponent)), calls[1].put(handle);
    const int i = componentOf[handle & 0x3f];
    return i ? uint64_t(component[i - 1]) : 0;
  }
  uint32_t ComponentFlagWords(uint64_t c) override {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(c);
    return get<uint32_t>(b + 0x10c) | get<uint32_t>(b + 0x108);
  }
  Vec3 ActorPosition(uint64_t actor) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    calls[1].put(uint32_t(kPosition)), calls[1].put(uint32_t(ActorIndex(a)));
    return get<Vec3>(a + 0x80);
  }
  uint32_t ActorHandle(uint64_t actor) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu);
  }
  Vec3 ActorBonePosition(uint64_t actor, int32_t joint) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    calls[1].put(uint32_t(kBone)), calls[1].put(uint32_t(ActorIndex(a))), calls[1].put(joint);
    return BonePosition(a, joint);
  }
  Vec3 StickAtAngle(uint64_t object, float base, float angle) override {
    calls[1].put(uint32_t(kStickAt)), calls[1].put(object), calls[1].put(base), calls[1].put(angle);
    return StickDirection(base, angle);
  }
};

inline void Install(ts::Oracle& o) {
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x28a8970, reinterpret_cast<const void*>(&StubActor));
  o.exe.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&StubComponent));
  o.exe.patch_jump(0x378800, reinterpret_cast<const void*>(&StubPosition));
  o.exe.patch_jump(0x36b0b70, reinterpret_cast<const void*>(&StubBone));
  o.exe.patch_jump(0x144e4f0, reinterpret_cast<const void*>(&StubStick));
}

inline void Both(size_t off, const void* v, size_t n) {
  for (auto& p : scene.proc) std::memcpy(p + off, v, n);
}
template <class T> void Both(size_t off, T v) { Both(off, &v, sizeof v); }

// The fields the stage 9 picks read beyond Scene::Randomize's: the type gate, pick modes, persistent records and result slots, the thrown-object
// state (+0xe530 .. +0xe5a8), the components of the traversal strike pick. Both sides' processors get the same values. `aimMode` is the hero's aim mode (+0xa0f4).
inline void RandomizePicks(Rng& r, int32_t aimMode) {
  using namespace msm2;
  Both<uint16_t>(0xa194, uint16_t(r.chance(80) ? 0xffffu : uint32_t(r.next())));
  Both<uint8_t>(0x9fd8, uint8_t(r.chance(75) ? r.next() & ~0xcu : r.next()));
  Both<uint8_t>(0xa068, uint8_t(r.next()));
  Both<uint8_t>(0x1000c, uint8_t(r.next()));
  if (r.chance(5)) Both<float>(0x9fec, 0.0001f);  // exactly the stick threshold of the narrow picks (0x38d1b717)
  Both<int32_t>(0xa0f4, aimMode);
  const bool mostlyThree = r.chance(30);
  for (int k = 0; k < 13; ++k) {
    Both<int32_t>(0xd7f8 + 4 * k, int32_t(mostlyThree && r.chance(50) ? 3 : r.chance(95) ? r.u(9) : r.next()));
    Both<int32_t>(0xd82c + 4 * k, int32_t(mostlyThree && r.chance(50) ? 3 : r.chance(95) ? r.u(9) : r.next()));
    Both<int32_t>(0xd860 + 4 * k, int32_t(r.chance(80) ? r.u(2) : r.u(4)));
    uint8_t rec[0xe0];
    for (auto& b : rec) b = uint8_t(r.next());
    rec[0x7b] = uint8_t(r.chance(80) ? r.u(2) : r.u(5));  // an index past the instance-type array reads garbage exponents
    put<uint32_t>(rec + 0x10, r.chance(50) ? get<uint32_t>(scene.proc[0] + rt::off::kCandidates + 0x24) : r.u(6));
    put<uint64_t>(rec + 0x30, 0);
    Both(0xd898 + size_t(k) * 0xe0, rec, 0xe0);
    uint8_t res[12];
    for (auto& b : res) b = uint8_t(r.next());
    if (r.chance(75)) put<uint32_t>(res, 0);  // no previous pick: the driver tries its setups only then
    put<int32_t>(res + 4, r.chance(85) ? int32_t(r.u(8)) : r.chance(50) ? -1 - int32_t(r.u(4)) : int32_t(r.u(0x80)));
    Both(0xe3f8 + size_t(k) * 12, res, 12);
  }
  for (auto& c : component)
    for (int b = 0; b < 0x120; ++b) c[b] = uint8_t(r.next());
  for (int h = 0; h < 0x40; ++h) componentOf[h] = r.chance(70) ? 1 + int(r.u(4)) : 0;
  for (int k = 0; k < Scene::kCandidates; ++k) {
    const size_t cand = rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
    Both<uint32_t>(cand + 8, r.u(6));
    Both<uint32_t>(cand + 0x24, r.u(6));
    Both<uint8_t>(cand + 0x2c, uint8_t(r.chance(70) ? r.next() | 4 : r.next()));
  }
  // the thrown-object state
  for (size_t o : {0xe594, 0xe564, 0xe595, 0xe5a0}) Both<uint8_t>(o, uint8_t(r.chance(50)));
  Both<uint32_t>(0xe568, r.u(6));
  Both<int32_t>(0xe56c, int32_t(r.u(5)));
  Both<uint32_t>(0xe530, r.u(6));
  const double t = r.uni(0.0f, 10.0f);
  Both<double>(0xa000, t);
  Both<double>(0xe538, r.chance(50) ? t + r.uni(0.0f, 2.0f) : t - r.uni(0.0f, 2.0f));
  if (r.chance(10)) Both<double>(0xe538, t);
  const Vec3 zero3 = {0, 0, 0};
  Both<Vec3>(0xe540, r.chance(30) ? zero3 : Scene::DirectionOf(r));
  Both<Vec3>(0xe558, Scene::DirectionOf(r));
  Both<Vec3>(0xe54c, Scene::DirectionOf(r));
  Both<Vec3>(0xa014, Scene::DirectionOf(r));
  Both<float>(0xe57c, r.f(-1, 180));
  Both<float>(0xe580, r.f(0, 5));
  Both<float>(0xe584, r.chance(25) ? 0.0f : r.f(-1, 20));
  Both<float>(0xe58c, r.f(0, 1.2f));
  Both<float>(0xe590, r.f(0, 10));
  Both<float>(0xe5a4, r.chance(20) ? 0.0f : r.f(0, 60));
  Both<float>(0xe5a8, r.chance(20) ? 0.0f : r.f(0, 90));
  Both<float>(0xa020, r.f(-3, 3));
  Both<float>(0xa024, r.f(-3.5f, 3.5f));
  if (r.chance(6)) Both<float>(0x9fec, r.chance(60) ? 0.7f : std::nextafter(0.7f, r.chance(50) ? 0.0f : 1.0f));  // the 0.7 stick threshold of the thrown pick
  if (r.chance(8)) {  // the band edges of the angle blend equal to the angle exactly (0xe5a4 is the band, +-)
    const sf deg = sf(get<float>(scene.proc[0] + 0xa024)) * sf(FloatFromBits(0x42652ee0));
    Both<float>(0xe5a4, r.chance(50) ? float(deg) : float(-deg));
  }
  Both<float>(0xa118, r.f(0, 20));
  Both<float>(0xa11c, r.f(0, 20));
  Both<float>(0xa170, r.f(0, 4));
  Both<uint32_t>(0xffd0, r.chance(40) ? 0 : r.u(5));
  Both<uint64_t>(0x10, r.next());
  for (size_t o = 0xdc18; o < 0xdc18 + 0xe0; o += 8) {  // the type 4 record is zero when stage 9 reaches it, sometimes with leftovers
    if (r.chance(70)) Both<uint64_t>(o, 0);
  }
  Both<uint64_t>(0xdc18 + 0x30, 0);
  Both<uint8_t>(0xdc18 + 0x7b, uint8_t(r.u(4)));
}

// Random exe globals for the pick code, set in the image and in the port's engine.
inline void RandomizeGlobals(ts::Oracle& o, PortEngine& engine, Rng& r, uint16_t type) {
  uint8_t* const image = reinterpret_cast<uint8_t*>(o.exe.base);
  rt::PickGlobals& g = engine.globals;
  for (int k = 0; k < 4; ++k) g.viewCone.f[k] = (k % 2 ? 1.0f : -1.0f) * r.f(0.2f, 1.5f);
  for (int k = 0; k < 4; ++k) put<float>(image + 0x99e78f0 + 4 * k, g.viewCone.f[k]);
  g.aimViewBlend = uint8_t(r.u(3) ? r.u(2) : r.next());
  g.overrideType = r.chance(60) ? type : r.u(13);
  g.overrideModeA = r.chance(70) ? 0 : int32_t(r.u(9));
  g.overrideModeB = r.chance(70) ? 0 : int32_t(r.u(9));
  g.stickTurnEnabled = uint8_t(r.chance(50) ? r.u(2) : r.next());
  image[0x99e7970] = g.aimViewBlend;
  put<uint32_t>(image + 0x99e7974, g.overrideType);
  put<int32_t>(image + 0xb223088, g.overrideModeA);
  put<int32_t>(image + 0xb22308c, g.overrideModeB);
  image[0xb222651] = g.stickTurnEnabled;
}

}  // namespace rtest::world

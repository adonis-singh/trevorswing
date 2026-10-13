// Oracle test of port/camera/combat_context_blender.cpp against Spider-Man2.exe (docs/re/combat-camera.md): the context blender's channel blend for
// the six blended parts (0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9cfb00 DynamicPitch, 0x9cee80 BasePivot, 0x9d07a0 PitchLimits, 0x9cf4c0
// CollisionSource) with the parts' lerps and copies, the fade's spring setup 0x9d2410, the ceiling context's mix 0x9d18c0, BoomMod's mix 0x9c8da0 and
// the update's blend 0x9d1180 whole; the put 0x9cc9f0 (with the fade 0x9c4840 and the eight parts' puts), the puts' start 0x9c6c40 (with the six
// parts' starts and 0x9c7090), the lookup 0x9c93b0, the base context's step 0x9d1e80, the external state's 0x9d1b30 and the update 0x9d2360 whole.
// The originals run on random images (NaN, infinities and signed zeros included). Stubs, for what the functions
// read of the world: the handle resolve 0x29bd7b0, the hero 0x994180 and its matrix (vf11), the component lookups 0x29bd860 / 0x29bea20, the hero's
// joint 0x2b16f20 / 0x2b15dc0, the mover's components 0x994a40 / 0x9d8a90, the target actor 0x28a8970, the positions 0x378800; and, logged, the
// strings (text 0x3098730, crc 0x307b620, assign 0x30c9440, the joint's 0x1edcbb0) and the pitch framing's 0x9d6d30 / 0x9d6cd0. The frame number
// 0xc10e6f4 is set. For the update's steps: the hero's state component (class 0xb1f26d0: the +0xf8 object's vf16, the flags object 0xfb94e0 reads),
// the named contexts' map 0x3093b20 and array 0x1ed9af0, the active camera 0x3361940; set: the clocks 0xc10e6a0 / 0xc10e6e0 / 0xc10e6e8, the hero's
// handle 0x99c92c0, the float 0x9f97444, the trace bit 0x99371ec (0). Compared: the images, the results, the logged calls.
// Usage: combat_context_blender_oracle <recordings dir> <test set file> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_context_blender.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {
constexpr size_t kMaxChannel = 0xc00, kMaxPart = 0x80;
alignas(16) uint8_t g_channel[2][kMaxChannel], g_result[2][kMaxPart], g_set[2][kMaxPart], g_blender[2][kBlenderSize], g_before[kBlenderSize], g_config[kBlenderConfigSize];
alignas(16) uint8_t g_mover[0x1130], g_hero[0x20], g_heroActor[0x100], g_ceiling[0x500], g_dirComp[0x100], g_pitchComp[0x20], g_target[0x20], g_cameraActor[0x20];
alignas(16) float g_heroMatrix[16], g_actorPos[4], g_targetPos[4], g_cameraPos[4];
bool g_haveMover = true, g_havePitchComp, g_haveTarget, g_haveHeroActor, g_hasJoint;
alignas(16) uint8_t g_node[0x80];
alignas(16) float g_jointMatrix[16];
uint8_t g_directed;
uint64_t g_vtable[32];
char g_text[16] = "Zoom";
uint64_t g_base;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)
bool g_haveHero, g_haveCeiling;
// The update's steps: a context to put, the config's named contexts (the map knows a name by its bit; its index), the hero's state component.
alignas(16) uint8_t g_ctx[kContextSize], g_named[8][0x400], g_stateComp[0x200], g_stateObj[0x10], g_flagsObj[0x100];
alignas(16) float g_stateVec[4];
uint64_t g_stateVtable[32];
bool g_haveState, g_active;
const uint32_t kNames[4] = {0x11111111u, 0x22222222u, 0x33333333u, kExternalTimed};
uint8_t g_mapKnown, g_mapIndex[4];
uint32_t g_ownHandle;  // the handle bits of the blender's actor

MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0 on the blender's handle +0x48 (the mover) and the mover's +0xff8
  if (reinterpret_cast<uint8_t*>(handle) == g_blender[0] + 0x48) return g_haveMover ? g_mover : nullptr;
  if (reinterpret_cast<uint8_t*>(handle) == g_mover + 0xff8) return g_havePitchComp ? g_pitchComp : nullptr;
  ERR;
  return nullptr;
}
MSABI uint8_t* s_hero(uint8_t* mover) {  // 0x994180
  if (mover != g_mover) ERR;
  return g_haveHero ? g_hero : nullptr;
}
uint8_t* LookupOf(uint8_t* table, const void* cls, int delta) {
  const uint64_t rva = reinterpret_cast<uint64_t>(cls) - g_base;
  if (table - delta != g_heroActor || (get<uint16_t>(g_heroActor, 0x88) != 0) != (delta == 0x80) || (rva != 0xc22b320 && rva != 0xb1f26d0)) ERR;
  if (rva == 0xb1f26d0) return g_haveState ? g_stateComp : nullptr;
  return g_haveCeiling ? g_ceiling : nullptr;
}
MSABI float* s_stateVec(uint8_t* object, void*, uint8_t one) {  // the state object's vf16
  if (object != g_stateObj || one != 1) ERR;
  return g_stateVec;
}
MSABI uint8_t* s_mapFind(uint8_t* map, uint32_t name) {  // 0x3093b20 on the blender's map +0x8490
  if (map != g_blender[0] + 0x8490) ERR;
  for (int q = 0; q < 4; q++)
    if (name == kNames[q] && (g_mapKnown >> q & 1)) return &g_mapIndex[q];
  return nullptr;
}
MSABI uint8_t* s_namedAt(uint8_t* config, uint32_t index) {  // 0x1ed9af0: the config's NamedContexts entry
  if (config != g_config || index >= 8) {
    ERR;
    return g_named[0];
  }
  return g_named[index];
}
MSABI uint32_t* s_ownHandle(uint8_t* component, uint32_t* out) {  // 0x29ba730: the handle bits of the component's actor (the oracle's own stub answers 0)
  const uint8_t* actor = get<const uint8_t*>(component, 0x10);
  if (component != g_blender[0] || actor != g_cameraActor) ERR;
  *out = (get<uint32_t>(actor, 0xc) & 0xfffff) | (uint32_t(get<uint16_t>(actor, 8)) & 0x7ff) << 20;
  return out;
}
MSABI uint8_t s_isActive(uint32_t handle, uint32_t a, uint8_t b) {  // 0x3361940
  if (handle != g_ownHandle || a != 1 || b != 1) ERR;
  return g_active;
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x80); }
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x58); }
// The world calls of the blender's functions, logged: {which, where (Where), numbers}.
struct BlendCall {
  uint32_t id;
  size_t at[3];
  float v[4];
};
std::vector<BlendCall> g_calls[2];
bool SameCalls() {
  bool same = g_calls[0].size() == g_calls[1].size();
  for (size_t q = 0; same && q < g_calls[0].size(); q++)
    same = g_calls[0][q].id == g_calls[1][q].id && std::memcmp(g_calls[0][q].at, g_calls[1][q].at, sizeof g_calls[0][q].at) == 0 && std::memcmp(g_calls[0][q].v, g_calls[1][q].v, sizeof g_calls[0][q].v) == 0;
  return same;
}
// A part's place for the logs: its offset in the blender, the channel, the result part, the set part or the config, whichever buffer holds it.
size_t Where(const uint8_t* p, int side) {
  const struct {
    const uint8_t* base;
    size_t size;
  } buffers[] = {{g_blender[side], kBlenderSize}, {g_channel[side], kMaxChannel}, {g_result[side], kMaxPart}, {g_set[side], kMaxPart}, {g_config, kBlenderConfigSize}};
  for (size_t q = 0; q < std::size(buffers); q++)
    if (p >= buffers[q].base && p < buffers[q].base + buffers[q].size) return q << 20 | size_t(p - buffers[q].base);
  ERR;
  return 0;
}
// CollisionSource's joint: the lerp's string set 0x1edcbb0 (logged), the hero's joint 0x2b16f20 / 0x2b15dc0.
MSABI void s_setJoint(uint8_t* part, const char* text) {
  if (text && text != g_text) ERR;
  g_calls[0].push_back({4, {Where(part, 0), size_t(text != nullptr), 0}, {0, 0, 0, 0}});
}
MSABI uint8_t s_hasJoint(uint8_t* node, uint32_t) {
  if (node && node != g_node) ERR;
  return g_hasJoint;
}
MSABI void s_jointMatrix(uint8_t* node, float* out, uint32_t) {
  if (node && node != g_node) ERR;
  std::memcpy(out, g_jointMatrix, sizeof g_jointMatrix);
}
// BoomMix's world: the hero's matrix (vf11), the mover's direction component, the target actor, the positions, the pitch framing's two calls (logged).
MSABI float* s_heroMatrix(uint8_t* hero, void*) {
  if (hero != g_hero) ERR;
  return g_heroMatrix;
}
MSABI uint8_t* s_dirComp(uint8_t* mover) {  // 0x994a40
  if (mover != g_mover) ERR;
  return g_dirComp;
}
MSABI uint8_t s_directed(uint8_t* comp) {  // 0x9d8a90
  if (comp != g_dirComp) ERR;
  return g_directed;
}
MSABI uint8_t* s_actorOf(uint32_t* handle) {  // 0x28a8970 on a copy of the mover's handle +0xcc8
  if (*handle != get<uint32_t>(g_mover, 0xcc8)) ERR;
  return g_haveTarget ? g_target : nullptr;
}
MSABI float* s_position(uint8_t* actor) {  // 0x378800
  if (actor == g_heroActor) return g_actorPos;
  if (actor == g_target) return g_targetPos;
  if (actor == g_cameraActor) return g_cameraPos;
  ERR;
  return g_actorPos;
}
MSABI void s_pitchOn(uint8_t* comp, uint32_t bits) {  // 0x9d6d30
  if (comp != g_pitchComp || bits != ((get<uint32_t>(g_target, 0xc) & 0xfffff) | (uint32_t(get<uint16_t>(g_target, 8)) & 0x7ff) << 20)) ERR;
  g_calls[0].push_back({2, {1, 0, 0}, {0, 0, 0, 0}});
}
MSABI void s_pitchOff(uint8_t* comp) {  // 0x9d6cd0
  if (comp != g_pitchComp) ERR;
  g_calls[0].push_back({2, {0, 0, 0}, {0, 0, 0, 0}});
}
MSABI const char* s_text(const uint8_t* string) { return get<const char*>(string, 0); }  // 0x3098730: the string's text
MSABI uint32_t s_crc(const char*, uint32_t) { return 0x1234; }                             // 0x307b620
MSABI void s_assign(uint8_t* string, const char* text, uint64_t, uint32_t crc, void*, void*) {  // 0x30c9440
  if (text != g_text || crc != 0x1234) ERR;
  g_calls[0].push_back({3, {Where(string, 0), 0, 0}, {0, 0, 0, 0}});
}
struct PortWorld final : BlenderWorld {
  void JointName(uint8_t* part, const uint8_t* from, bool always) override {
    const bool text = get<uint64_t>(from, 0x30) != 0;
    if (always) g_calls[1].push_back({4, {Where(part, 1), size_t(text), 0}, {0, 0, 0, 0}});
    else if (text) g_calls[1].push_back({3, {Where(part + 0x30, 1), 0, 0}, {0, 0, 0, 0}});
  }
  bool JointHeight(uint32_t, float* y) override {
    if (!g_haveHero || !g_haveHeroActor || !g_hasJoint) return false;
    *y = g_jointMatrix[13];
    return true;
  }
  FramingScene Framing() override {
    FramingScene f;
    f.hero = g_haveMover && g_haveHero && g_haveHeroActor;
    f.heroForward = {g_heroMatrix[8], g_heroMatrix[9], g_heroMatrix[10]}, f.heroPosition = {g_heroMatrix[12], g_heroMatrix[13], g_heroMatrix[14]};
    f.directed = g_directed >= 1, f.direction = get<msm2::Vec3>(g_dirComp, 0x88);
    f.target = g_haveTarget;
    f.actorPosition = {g_actorPos[0], g_actorPos[1], g_actorPos[2]}, f.targetPosition = {g_targetPos[0], g_targetPos[1], g_targetPos[2]};
    f.cameraPosition = {g_cameraPos[0], g_cameraPos[1], g_cameraPos[2]};
    return f;
  }
  void PitchFraming(bool on) override {
    if (!g_haveMover || !g_havePitchComp) return;
    g_calls[1].push_back({2, {size_t(on && g_haveTarget), 0, 0}, {0, 0, 0, 0}});
  }
  void CopyName(uint8_t* part, const uint8_t* from) override {
    if (get<uint64_t>(from, 0x28) != 0) g_calls[1].push_back({3, {Where(part + 0x28, 1), 0, 0}, {0, 0, 0, 0}});
  }
  const uint8_t* NamedContext(uint32_t name) override {
    for (int q = 0; q < 4; q++)
      if (name == kNames[q] && (g_mapKnown >> q & 1)) return g_mapIndex[q] < get<uint32_t>(g_config, 0x1630) ? g_named[g_mapIndex[q]] + 0x18 : nullptr;
    return nullptr;
  }
};
uint64_t g_rng_next64();
void FastBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i + 8 <= n; i += 8) put<uint64_t>(p, i, g_rng_next64());
}
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
alignas(16) uint8_t g_threadData[0x2000];
MSABI void* s_tls(uint32_t) { return g_threadData; }  // the CRT's per-thread block: a domain error writes errno into it
Rng* g_rng;
float F(float scale) { return g_rng->f(scale); }
void RandomBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) p[i] = uint8_t(g_rng->next());
}
uint64_t g_rng_next64() { return uint64_t(g_rng->next()) << 32 | uint32_t(g_rng->next()); }
float Pick(std::initializer_list<float> values) { return values.begin()[g_rng->next() % values.size()]; }

// A channel as a fight leaves it: layers in use or free, fading in, held or fading out, by the clock or by the spring.
void RandomChannel(uint8_t* ch, const ContextPart& part, float dt) {
  Rng& r = *g_rng;
  const size_t v = part.size;
  RandomBytes(ch, ChannelSize(v));
  for (int layer = 0; layer < 5; layer++) {
    ch[ChannelAsked(v, layer) + part.modified] = uint8_t(r.chance(35) ? 0 : r.chance(85) ? 1 : r.next());
    uint8_t* f = ch + ChannelFade(v, layer);
    put<int32_t>(f, kFadeClock, r.chance(45) ? 0 : r.chance(80) ? 1 : int32_t(r.next()));
    for (size_t off : {kFadeIn, kFadeOut, kFadeOutTime}) put<float>(f, off, r.chance(10) ? Pick({0.0f, 0.00005f, 0.0001f, -0.0f, 0.00015f}) : r.chance(85) ? r.uni(0.0f, 0.8f) : F(1.0f));
    put<float>(f, kFadeGain, r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 3.0f}) : r.chance(85) ? r.uni(-20.0f, 5.0f) : F(10.0f));
    put<float>(f, kFadeHold, r.chance(40) ? 0.0f : r.chance(20) ? Pick({dt, -0.0f, -1.0f, 0.001f}) : r.chance(85) ? r.uni(0.0f, 0.1f) : F(1.0f));
    put<float>(f, kFadeTimer, r.chance(25) ? -1.0f : r.chance(20) ? Pick({0.0f, dt, -0.0f, 0.00005f}) : r.chance(85) ? r.uni(0.0f, 0.8f) : F(1.0f));
    put<float>(f, kFadeSpringGain, r.chance(85) ? r.uni(-15.0f, 0.0f) : F(10.0f));
    put<float>(f, kFadeSpringDamp, r.chance(85) ? r.uni(-150.0f, -15.0f) : F(100.0f));
    put<float>(f, kFadeSpringVel, r.chance(40) ? 0.0f : r.chance(85) ? r.uni(-3.0f, 3.0f) : F(3.0f));
    put<float>(f, kFadeSpringRate, r.chance(85) ? r.uni(0.0f, 30.0f) : F(30.0f));
    put<float>(f, kFadeTarget, r.chance(50) ? 1.0f : r.chance(80) ? 0.0f : r.chance(50) ? Pick({-0.0f, 0.5f, 2.0f, -1.0f}) : F(1.0f));
    put<float>(f, kFadeWeight, r.chance(25) ? Pick({0.0f, 1.0f, 0.01f, 0.99f, 0.005f, 0.995f}) : r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
    put<float>(f, kFadePeak, r.chance(25) ? Pick({0.0f, 1.0f, 0.00005f, 0.0001f}) : r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
    f[kFadeSpring] = uint8_t(r.chance(70) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(ch, ChannelWeight(v, layer), r.chance(30) ? Pick({0.0f, 1.0f}) : r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
  }
}
// CollisionSource's parts in a channel: the joint's name (a text or none), its hash, and the hero's joint.
void RandomJoints(uint8_t* ch) {
  Rng& r = *g_rng;
  for (size_t at = 0; at < 20 * kCollisionSourcePart.size; at += kCollisionSourcePart.size) {
    put<uint64_t>(ch, at + 0x30, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
    put<uint32_t>(ch, at + 0x3c, r.chance(30) ? 0 : uint32_t(r.next()));
    if (r.chance(60)) put<float>(ch, at + 0x48, r.chance(50) ? -1.0f : r.uni(0.5f, 2.0f));
  }
  g_haveMover = true, g_haveHero = r.chance(92), g_haveHeroActor = r.chance(92), g_hasJoint = r.chance(80);
  put<uint64_t>(g_hero, 0x10, g_haveHeroActor ? reinterpret_cast<uint64_t>(g_heroActor) : 0);
  put<uint64_t>(g_heroActor, 0, r.chance(90) ? reinterpret_cast<uint64_t>(g_node) : 0);
  g_node[0x5f] = uint8_t(r.chance(85) ? 0 : 1);
  for (float& v : g_jointMatrix) v = r.chance(85) ? r.uni(0.0f, 2.5f) : F(3.0f);
}
// The layers of a part that is not blended (BoomMod, ZoomToFitEnemiesByName): in use or free, a hold time running or not.
void RandomPick(uint8_t* ch, size_t v, size_t modified, float dt) {
  Rng& r = *g_rng;
  for (int layer = 0; layer < 5; layer++) {
    ch[v * size_t(layer) + modified] = uint8_t(r.chance(45) ? 0 : r.chance(85) ? 1 : r.next());
    uint8_t* f = ch + PickFade(v, layer);
    put<int32_t>(f, kFadeClock, r.chance(45) ? 0 : r.chance(80) ? 1 : int32_t(r.next()));
    put<float>(f, kFadeHold, r.chance(35) ? 0.0f : r.chance(30) ? Pick({dt, -0.0f, -1.0f, 0.001f}) : r.chance(85) ? r.uni(0.0f, 0.1f) : F(1.0f));
    put<float>(f, kFadeGain, r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 3.0f}) : r.chance(85) ? r.uni(-20.0f, 5.0f) : F(10.0f));
    f[kFadeSpring] = uint8_t(r.chance(60) ? 0 : r.chance(85) ? 1 : r.next());
  }
}
// A context as a config or a move has it: the header's enums and times, the parts' Modify bytes, the two strings.
void RandomContext(uint8_t* c) {
  Rng& r = *g_rng;
  put<int32_t>(c, kCtxPriority, r.chance(88) ? int32_t(r.next() % 9) - 1 : int32_t(r.next()));
  const int m = int(r.next() % 100);
  put<uint32_t>(c, kCtxModifyType, m < 30 ? 0 : m < 65 ? 1 : m < 77 ? 2 : m < 89 ? 3 : m < 94 ? 4 : uint32_t(r.next()));
  put<uint32_t>(c, kCtxBlendType, r.chance(45) ? 0 : r.chance(85) ? 1 : uint32_t(r.next()));
  put<uint32_t>(c, kCtxDurationType, r.chance(45) ? 0 : r.chance(85) ? 1 : uint32_t(r.next()));
  put<float>(c, kCtxDuration, r.chance(30) ? 0.0f : r.chance(10) ? -0.0f : r.chance(88) ? r.uni(0.0f, 2.0f) : F(2.0f));
  for (size_t off : {kCtxGainIn, kCtxGainOut}) put<float>(c, off, r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 3.0f}) : r.chance(85) ? r.uni(-20.0f, 5.0f) : F(10.0f));
  for (size_t off : {kCtxTimeIn, kCtxTimeOut}) put<float>(c, off, r.chance(10) ? Pick({0.0f, 0.00005f, -0.0f}) : r.chance(85) ? r.uni(0.0f, 0.8f) : F(1.0f));
  for (size_t modify : {size_t(0x4c), size_t(0xc0), size_t(0x128), size_t(0x188), size_t(0x1d0), size_t(0x218), size_t(0x270), size_t(0x2b8)})
    c[modify] = uint8_t(r.chance(45) ? 0 : r.chance(90) ? 1 : r.next());
  put<uint64_t>(c, kCtxCollisionSource + 0x30, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
  put<uint64_t>(c, kCtxZoom + 0x28, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
}
uint32_t RandomName() {
  Rng& r = *g_rng;
  const uint32_t names[] = {0, kNames[0], kNames[1], kNames[0], kNames[1], kNames[2], kNames[3], kBaseGround, kBaseGroundWithAirBias, kBaseAir, kBaseAirWithGroundBias, kBasePerch, kBaseBeam};
  return r.chance(3) ? uint32_t(r.next()) : names[r.next() % std::size(names)];
}
constexpr uint32_t kHeroHandle = 0x00600456u, kCameraHandle = 0x00500123u;
uint32_t RandomRequestor() {
  Rng& r = *g_rng;
  const uint32_t ids[] = {0, kCameraHandle, kCameraHandle, kHeroHandle, 0x00700789u};
  return r.chance(3) ? uint32_t(r.next()) : ids[r.next() % std::size(ids)];
}
// The puts waiting in a channel and who holds its layers (after RandomChannel).
void RandomWaiting(uint8_t* ch, const ContextPart& p) {
  Rng& r = *g_rng;
  const size_t v = p.size;
  ch[ChannelWaiting(v)] = uint8_t(r.chance(40) ? 0 : r.chance(92) ? 1 : r.next());
  for (int layer = 0; layer < 5; layer++) {
    for (uint8_t* part : {ch + v * size_t(layer), ch + ChannelAsked(v, layer)}) {
      put<uint32_t>(part, p.name, RandomName()), put<uint32_t>(part, p.requestor, RandomRequestor());
      put<int32_t>(part, p.priority, r.chance(92) ? int32_t(r.next() % 9) - 1 : int32_t(r.next()));
    }
    ch[v * size_t(layer) + p.modified] = uint8_t(r.chance(50) ? 0 : r.chance(92) ? 1 : r.next());
    uint8_t* fade = ch + ChannelWaitingFade(v, layer);
    put<uint32_t>(fade, kFadeKind, r.chance(94) ? uint32_t(r.next() % 4) : uint32_t(r.next()));
    fade[kFadeKeep] = uint8_t(r.chance(60) ? 0 : r.chance(90) ? 1 : r.next());
    fade[kFadeSpring] = uint8_t(r.chance(50) ? 0 : r.chance(90) ? 1 : r.next());
    put<float>(fade, kFadeGain, r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 3.0f}) : r.chance(85) ? r.uni(-20.0f, 5.0f) : F(10.0f));
    put<float>(fade, kFadeOutTime, r.chance(85) ? r.uni(0.0f, 0.8f) : F(1.0f));
  }
}
// The strings of the parts a copy reads or writes in a context: CollisionSource's joint and ZoomToFit's name (a text or none), the objects' vtables.
void ContextStrings(uint8_t* c) {
  Rng& r = *g_rng;
  put<uint64_t>(c, kCtxCollisionSource, reinterpret_cast<uint64_t>(g_vtable)), put<uint64_t>(c, kCtxZoom, reinterpret_cast<uint64_t>(g_vtable));
  put<uint64_t>(c, kCtxCollisionSource + 0x30, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
  put<uint64_t>(c, kCtxZoom + 0x28, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 2000000;
  ts::Checker k{"combat_context_blender_oracle"};
  Rng r(71);
  g_rng = &r;
  // The CRT's error path (SpringStep's pow and exp on a NaN or an infinity) reaches kernel32 through Wine's debug channel: answered as
  // combat_camera_oracle does.
  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
    if (name == "TlsGetValue") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_tls);
  }
  using Blend = MSABI uint8_t (*)(void*, void*, void*, void*, float, float);
  struct Channel {
    const char* name;
    Blend exe;
    const ContextPart* part;
  };
  const Channel channels[] = {{"0x9d0150 FOV", o.fn<Blend>(0x9d0150), &kNumberPart},
                              {"0x9ce830 BaseCameraDistance", o.fn<Blend>(0x9ce830), &kNumberPart},
                              {"0x9cfb00 DynamicPitch", o.fn<Blend>(0x9cfb00), &kNumberPart},
                              {"0x9cee80 BasePivot", o.fn<Blend>(0x9cee80), &kPivotPart},
                              {"0x9d07a0 PitchLimits", o.fn<Blend>(0x9d07a0), &kPitchLimitsPart},
                              {"0x9cf4c0 CollisionSource", o.fn<Blend>(0x9cf4c0), &kCollisionSourcePart}};
  const auto oSpring = o.fn<MSABI void (*)(void*, float)>(0x9d2410);
  const auto oCeiling = o.fn<MSABI void (*)(void*, float)>(0x9d18c0);
  g_base = o.exe.base;
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  o.exe.patch_jump(0x994180, (const void*)&s_hero);
  o.exe.patch_jump(0x29bd860, (const void*)&s_look80);
  o.exe.patch_jump(0x29bea20, (const void*)&s_look58);
  o.exe.patch_jump(0x1edcbb0, (const void*)&s_setJoint);
  o.exe.patch_jump(0x2b16f20, (const void*)&s_hasJoint);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_jointMatrix);
  const auto oContexts = o.fn<MSABI void (*)(void*, float, float)>(0x9d1180);
  o.exe.patch_jump(0x994a40, (const void*)&s_dirComp);
  o.exe.patch_jump(0x9d8a90, (const void*)&s_directed);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actorOf);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  o.exe.patch_jump(0x9d6d30, (const void*)&s_pitchOn);
  o.exe.patch_jump(0x9d6cd0, (const void*)&s_pitchOff);
  static uint64_t heroVtable[32];
  for (auto& slot : heroVtable) slot = uint64_t(&s_zero);
  heroVtable[11] = uint64_t(&s_heroMatrix);
  uint32_t& frameNumber = o.exe.ref<uint32_t>(0xc10e6f4);
  const auto oBoom = o.fn<MSABI void (*)(void*, float, float, float, float)>(0x9c8da0);
  // BoomMod's layers, the second context's BoomMod and the scene BoomMix reads. plain: numbers a fight has, else any bits where the bytes are random.
  const auto randomBoom = [&](uint8_t* b, bool special) {
    const auto f = [&](float lo, float hi, float scale) { return special ? F(scale) : r.uni(lo, hi); };
    frameNumber = r.chance(90) ? 1000 + uint32_t(r.next() % 100000) : uint32_t(r.next());
    for (int layer = 0; layer < 5; layer++) {
      put<uint32_t>(b, kBoomStamp + 4 * size_t(layer), r.chance(25) ? 0 : r.chance(40) ? frameNumber - 1 : r.chance(30) ? frameNumber : frameNumber - uint32_t(r.next() % 50));
      put<float>(b, kChBoom + PickWeight(kBoomSize, layer), r.chance(50) ? 0.0f : r.chance(80) ? 1.0f : F(1.0f));
      uint8_t* fade = b + kChBoom + PickFade(kBoomSize, layer);
      fade[kFadeSpring] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
      put<float>(fade, kFadeSpringGain, r.chance(85) ? r.uni(-15.0f, -0.5f) : F(10.0f));
      put<float>(fade, kFadeTarget, r.chance(45) ? 1.0f : r.chance(80) ? 0.0f : F(1.0f));
      for (size_t off : {kFadeIn, kFadeOut}) put<float>(fade, off, r.chance(20) ? Pick({0.0f, 0.1f, 0.05f, 0.15f, 0.1535f}) : r.chance(85) ? r.uni(0.0f, 1.5f) : F(1.0f));
    }
    uint8_t* set = b + kBlenderSet + kCtxBoom;
    b[kBlenderSet + kCtxBoom - 8] = uint8_t(r.chance(25) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(b, kBlenderSet + kCtxDistance + 0x28, f(2.0f, 10.0f, 10.0f));
    put<float>(set, 0x28, r.chance(25) ? Pick({0.0f, -0.0f}) : f(-4.0f, 4.0f, 4.0f)), put<float>(set, 0x2c, f(1.0f, 5.0f, 5.0f)), put<float>(set, 0x30, f(4.0f, 12.0f, 12.0f));
    set[0x34] = uint8_t(r.chance(25) ? 0 : r.chance(85) ? 1 : r.next()), set[0x40] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(set, 0x38, r.chance(25) ? Pick({0.0f, -0.0f}) : f(-1.5f, 1.5f, 1.5f)), put<float>(set, 0x3c, r.chance(25) ? Pick({0.0f, -0.0f}) : f(-1.5f, 1.5f, 1.5f));
    put<float>(set, 0x44, f(-1.5f, 1.5f, 1.5f));
    put<uint32_t>(b, kBlenderSideAsked, r.chance(70) ? 0 : r.chance(80) ? 1 + uint32_t(r.next() % 2) : uint32_t(r.next()));
    b[kBlenderSide] = uint8_t(r.chance(90) ? r.next() % 3 : r.next());
    b[kBlenderSideRetry] = uint8_t(r.chance(75) ? 0 : r.chance(85) ? 1 : r.next());
    for (int q = 0; q < 3; q++) put<float>(b, kBlenderSideDir + 4 * size_t(q), r.chance(70) ? 0.0f : r.chance(10) ? -0.0f : f(-1.0f, 1.0f, 1.0f));
    put<uint64_t>(b, 0x10, reinterpret_cast<uint64_t>(g_cameraActor));
    RandomBytes(g_mover + 0xcc8, 4), RandomBytes(g_target, sizeof g_target), RandomBytes(g_dirComp, sizeof g_dirComp);
    put<uint64_t>(g_hero, 0, reinterpret_cast<uint64_t>(heroVtable));
    g_haveMover = r.chance(95), g_haveHero = r.chance(93), g_haveHeroActor = r.chance(93), g_havePitchComp = r.chance(90), g_haveTarget = r.chance(75);
    put<uint64_t>(g_hero, 0x10, g_haveHeroActor ? reinterpret_cast<uint64_t>(g_heroActor) : 0);
    g_directed = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
    for (int q = 0; q < 16; q++) g_heroMatrix[q] = f(-1.0f, 1.0f, 1.0f);
    for (int q = 0; q < 3; q++) {
      const float at = r.uni(-700.0f, 700.0f);
      g_heroMatrix[12 + q] = special ? F(700.0f) : at, g_actorPos[q] = special ? F(700.0f) : at + r.uni(-0.1f, 0.1f);
      g_targetPos[q] = special ? F(700.0f) : at + r.uni(-8.0f, 8.0f), g_cameraPos[q] = special ? F(700.0f) : at + r.uni(-8.0f, 8.0f);
      put<float>(g_dirComp, 0x88 + 4 * size_t(q), r.chance(30) ? Pick({0.0f, 0.00005f, -0.0002f}) : f(-1.0f, 1.0f, 1.0f));
    }
  };
  int sides[4] = {}, retries = 0, scenes = 0;
  // The update's steps.
  using PutFn = MSABI void (*)(void*, const void*, uint32_t, int32_t, int32_t, uint32_t, uint8_t, uint8_t, uint8_t, uint8_t, const char*, const char*);
  const auto oPut = o.fn<PutFn>(0x9cc9f0);
  const auto oStart = o.fn<MSABI void (*)(void*)>(0x9c6c40);
  const auto oFind = o.fn<MSABI uint8_t* (*)(void*, uint32_t, uint8_t, uint64_t*)>(0x9c93b0);
  const auto oBase = o.fn<MSABI void (*)(void*)>(0x9d1e80);
  const auto oExternal = o.fn<MSABI void (*)(void*)>(0x9d1b30);
  const auto oUpdate = o.fn<MSABI void (*)(void*, float)>(0x9d2360);
  o.exe.patch_jump(0x3093b20, (const void*)&s_mapFind);
  o.exe.patch_jump(0x1ed9af0, (const void*)&s_namedAt);
  o.exe.patch_jump(0x3361940, (const void*)&s_isActive);
  o.exe.patch_jump(0x29ba730, (const void*)&s_ownHandle);
  for (auto& slot : g_stateVtable) slot = uint64_t(&s_zero);
  g_stateVtable[16] = uint64_t(&s_stateVec);
  uint32_t& heroHandle = o.exe.ref<uint32_t>(0x99c92c0);
  double& timeScale = o.exe.ref<double>(0xc10e6a0);
  double& gameClock = o.exe.ref<double>(0xc10e6e0);
  double& frameTime = o.exe.ref<double>(0xc10e6e8);
  float& externalScale = o.exe.ref<float>(0x9f97444);
  o.exe.ref<uint8_t>(0x99371ec) = 0;  // bit 0: 0x9d1b30 traces the external state's put
  struct {
    size_t at;
    const ContextPart* part;
  } const allChannels[] = {{kChPivot, &kPivotPart},       {kChCollisionSource, &kCollisionSourcePart}, {kChFov, &kNumberPart},     {kChDistance, &kNumberPart},
                           {kChPitchLimits, &kPitchLimitsPart}, {kChDynamicPitch, &kNumberPart},             {kChBoomWhole, &kBoomPart}, {kChZoomWhole, &kZoomPart}};
  const uint32_t bases[] = {kBaseGround, kBaseGroundWithAirBias, kBaseAir, kBaseAirWithGroundBias, kBasePerch, kBaseBeam};
  // A blender in a fight with everything the update's steps read round it: the channels with puts waiting, the states, the contexts put on by name,
  // the config (base, ceiling and named contexts), the mover's framing targets and clock, the hero's state, the handles and the clocks.
  const auto randomBlender = [&](uint8_t* b, bool special, float unscaled) {
    const auto text = [&] { return r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : uint64_t(0); };
    FastBytes(b, kBlenderSize);
    for (const auto& q : allChannels) {
      RandomChannel(b + q.at, *q.part, unscaled);
      for (int layer = 0; layer < 5; layer++)
        if (r.chance(35)) b[q.at + ChannelAsked(q.part->size, layer) + q.part->modified] = 0;
      RandomWaiting(b + q.at, *q.part);
    }
    randomBoom(b, special);
    g_haveMover = true;
    put<float>(g_mover, 0x55c, r.chance(85) ? r.uni(2.0f, 10.0f) : F(10.0f));
    RandomJoints(b + kChCollisionSource);
    for (size_t at = 0; at < 20 * kCollisionSourcePart.size; at += kCollisionSourcePart.size) put<uint64_t>(b, kChCollisionSource + at, reinterpret_cast<uint64_t>(g_vtable));
    for (size_t at = 0; at < 20 * kZoomSize; at += kZoomSize) put<uint64_t>(b, kChZoomWhole + at, reinterpret_cast<uint64_t>(g_vtable)), put<uint64_t>(b, kChZoomWhole + at + 0x28, text());
    for (size_t ctx : {kBlenderResult, kBlenderSet}) ContextStrings(b + ctx);
    for (size_t modify : {kCtxPivot - 4, kCtxCollisionSource - 8, kCtxFov - 8}) b[kBlenderResult + modify] = uint8_t(r.chance(40) ? 0 : r.chance(90) ? 1 : r.next());
    put<uint32_t>(b, kBlenderBase, r.chance(92) ? bases[r.next() % 6] : RandomName());
    put<uint32_t>(b, kBlenderExternal, r.chance(40) ? 0 : r.chance(30) ? kExternalTimed : RandomName());
    put<uint32_t>(b, kBlenderExternalAsked, r.chance(40) ? get<uint32_t>(b, kBlenderExternal) : r.chance(40) ? 0 : RandomName());
    for (size_t at : {kBlenderBaseAgain, kBlenderExternalAgain}) b[at] = uint8_t(r.chance(75) ? 0 : r.chance(90) ? 1 : r.next());
    for (size_t at : {kBlenderActive, kBlenderSnap}) b[at] = uint8_t(r.chance(50) ? 0 : r.chance(92) ? 1 : r.next());
    gameClock = double(r.uni(100.0f, 5000.0f));
    for (size_t at : {kBlenderBaseClock, kBlenderExternalClock}) put<double>(b, at, r.chance(15) ? gameClock - 0.5 : r.chance(90) ? gameClock - double(r.uni(0.0f, 1.0f)) : double(F(1.0f)));
    put<uint64_t>(b, kBlenderCustomMask, r.chance(50) ? 0 : r.next() & 0xffff);
    for (size_t q = 0; q < 16; q++) put<uint32_t>(b, kBlenderCustom + 0x328 * q, RandomName()), RandomContext(b + kBlenderCustom + 0x328 * q + 8);
    put<uint64_t>(b, 0x50, reinterpret_cast<uint64_t>(g_config));
    FastBytes(g_config, sizeof g_config);
    for (size_t q = 0; q < 6; q++) RandomContext(g_config + 0x30 + kContextSize * q);
    RandomContext(g_config + kCfgCeilingContext);
    for (size_t part : {kCtxPivot, kCtxPitchLimits, kCtxFov, kCtxDistance, kCtxDynamicPitch, kCtxCollisionSource})
      for (size_t off = 0x28; off < 0x60; off += 4)
        if (!(part == kCtxCollisionSource && off >= 0x30 && off < 0x40)) put<float>(g_config, kCfgCeilingContext + part + off, special ? F(50.0f) : r.uni(-50.0f, 50.0f));
    put<float>(g_config, kCfgCeilingBegin, r.chance(60) ? 5.0f : r.uni(0.0f, 8.0f)), put<float>(g_config, kCfgCeilingEnd, r.chance(60) ? 3.0f : r.uni(0.0f, 8.0f));
    put<float>(g_config, kCfgCeilingGainIn, r.chance(85) ? r.uni(-6.0f, 0.0f) : F(6.0f)), put<float>(g_config, kCfgCeilingGainOut, r.chance(85) ? r.uni(-6.0f, 0.0f) : F(6.0f));
    put<uint32_t>(g_config, 0x1630, uint32_t(r.next() % 9));
    for (auto& entry : g_named) FastBytes(entry, sizeof entry), RandomContext(entry + 0x18);
    g_mapKnown = uint8_t(r.chance(50) ? 0xf : r.next() & 0xf);
    for (uint8_t& index : g_mapIndex) index = uint8_t(r.next() % 8);
    put<uint32_t>(g_mover, 0xcb8, r.chance(25) ? 0 : uint32_t(r.next() % 52));
    const int flagged = r.chance(40) ? 100 : r.chance(50) ? 0 : 60;
    for (size_t q = 0; q < 51; q++) put<uint32_t>(g_mover, 0x580 + 0x24 * q + 0x1c, (uint32_t(r.next()) & ~0x800u) | (r.chance(flagged) ? 0x800u : 0u));
    put<uint32_t>(g_mover, 0xcc0, r.chance(60) ? 0 : r.chance(90) ? 1 + uint32_t(r.next() % 3) : uint32_t(r.next()));
    put<double>(g_mover, 0xcb0, r.chance(15) ? gameClock - double(0.2f) : r.chance(90) ? gameClock - double(r.uni(0.0f, 0.4f)) : double(F(1.0f)));
    g_haveState = r.chance(92);
    put<uint64_t>(g_stateComp, 0xf8, r.chance(92) ? reinterpret_cast<uint64_t>(g_stateObj) : 0), put<uint64_t>(g_stateComp, 0x1f0, r.chance(92) ? reinterpret_cast<uint64_t>(g_flagsObj) : 0);
    put<uint64_t>(g_stateObj, 0, reinterpret_cast<uint64_t>(g_stateVtable));
    put<uint32_t>(g_flagsObj, 0xec, (uint32_t(r.next()) & ~0x60au) | (r.chance(8) ? 0x400u : 0u) | (r.chance(8) ? 0x200u : 0u) | (r.chance(40) ? 2u : 0u) | (r.chance(45) ? 8u : 0u));
    for (float& v : g_stateVec) v = r.chance(25) ? Pick({0.0f, -0.0f}) : special ? F(5.0f) : r.uni(-5.0f, 5.0f);
    put<uint16_t>(g_heroActor, 0x88, r.chance(50) ? uint16_t(1 + r.next() % 5) : uint16_t(0));
    heroHandle = r.chance(92) ? kHeroHandle : uint32_t(r.next());
    const uint32_t own = r.chance(92) ? kCameraHandle : uint32_t(r.next());
    put<uint16_t>(g_cameraActor, 8, uint16_t((own >> 20 & 0x7ff) | (r.next() & 0xf800))), put<uint32_t>(g_cameraActor, 0xc, (own & 0xfffff) | uint32_t(r.next()) << 20);
    g_ownHandle = (get<uint32_t>(g_cameraActor, 0xc) & 0xfffff) | (uint32_t(get<uint16_t>(g_cameraActor, 8)) & 0x7ff) << 20;
    externalScale = r.chance(60) ? 1.0f : r.chance(60) ? 0.5f : F(1.0f);
    std::memcpy(g_before, b, kBlenderSize);
    std::memcpy(g_blender[1], b, kBlenderSize);
  };
  // What the port is told of the scene the stubs hold.
  const auto inputNow = [&] {
    UpdateInput in;
    in.mover = g_mover, in.requestor = g_ownHandle, in.hero = heroHandle, in.clock = gameClock, in.frame = frameNumber, in.externalScale = externalScale;
    const bool comp = g_haveHero && g_haveHeroActor && g_haveState;
    if (comp && get<uint64_t>(g_stateComp, 0xf8) != 0) in.stateY = g_stateVec[1];
    const uint32_t bits = comp && get<uint64_t>(g_stateComp, 0x1f0) != 0 ? get<uint32_t>(g_flagsObj, 0xec) : 0;
    in.flag2 = bits & 2, in.flag8 = bits & 8, in.flag400 = bits & 0x400, in.flag200 = bits & 0x200;
    return in;
  };
  const auto verdict = [&](const char* name, int i) {
    k.eq_bytes({g_blender[1], kBlenderSize}, {g_blender[0], kBlenderSize}, name, uint64_t(i));
    k.eq_u32(SameCalls(), 1, "the strings' assigns and the world calls in order", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  };
  const auto waitingNow = [&] {  // the channels with a put waiting
    int n = 0;
    for (const auto& q : allChannels) n += g_blender[1][q.at + ChannelWaiting(q.part->size)] != 0;
    return n;
  };
  int nPut = 0, nStart = 0, nFind = 0, nBase = 0, nExternal = 0, nUpdate = 0;
  int putsLeft = 0, putParts = 0, putLayerBits = 0, startsMoved = 0, startStamps = 0, found[4] = {}, baseChanged = 0, basePuts = 0, baseNames[7] = {}, externalChanged = 0, externalPuts = 0, externalEnded = 0,
      updatesActive = 0, updatesStarted = 0;
  o.exe.patch_jump(0x3098730, (const void*)&s_text);
  o.exe.patch_jump(0x307b620, (const void*)&s_crc);
  o.exe.patch_jump(0x30c9440, (const void*)&s_assign);
  for (auto& slot : g_vtable) slot = uint64_t(&s_zero);
  int ceilings = 0, ceilingOn = 0, ceilingMixes = 0, heldTaken = 0, boomTaken = 0, zoomTaken = 0, names = 0;
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f, 0.1f};
  int counts[6] = {}, nSpring = 0, nCeiling = 0, nContexts = 0, nBoom = 0, used = 0, layersUsed = 0, mixed = 0, sets = 0, freed = 0, springs = 0, holdsEnded = 0, tops[6] = {};
  for (int i = 0; i < n; ++i) {
    const bool special = r.chance(15);
    const float dt = r.chance(70) ? dts[r.next() % 9] : special ? F(0.05f) : r.uni(0.0f, 0.05f);
    const float unscaled = r.chance(60) ? dt : r.chance(70) ? dts[r.next() % 9] : special ? F(0.05f) : r.uni(0.0f, 0.05f);
    const int kind = int(r.next() % 32);
    if (kind == 0) {  // 0x9d2410
      nSpring++;
      uint8_t fade[2][0x48];
      RandomBytes(fade[0], 0x48);
      std::memcpy(fade[1], fade[0], 0x48);
      const float gain = r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 15.0f, -1.5f, -16.0f}) : r.chance(85) ? r.uni(-20.0f, 20.0f) : F(20.0f);
      oSpring(fade[0], gain);
      FadeSpring(fade[1], gain);
      k.eq_bytes({fade[1], 0x48}, {fade[0], 0x48}, "0x9d2410", uint64_t(i));
      continue;
    }
    if (kind == 1) {  // 0x9d18c0
      nCeiling++;
      uint8_t* b = g_blender[0];
      RandomBytes(b, 0x400), RandomBytes(g_config, sizeof g_config), RandomBytes(g_ceiling, sizeof g_ceiling), RandomBytes(g_heroActor, sizeof g_heroActor);
      for (auto& l : g_calls) l.clear();
      const auto f = [&](float lo, float hi, float scale) { return special ? F(scale) : r.uni(lo, hi); };
      put<float>(b, kBlenderCeiling, r.chance(40) ? 0.0f : r.chance(15) ? Pick({1.0f, -0.0f, 0.5f}) : f(0.0f, 1.0f, 1.0f));
      for (size_t part : {kCtxPivot, kCtxPitchLimits, kCtxFov, kCtxDistance, kCtxDynamicPitch}) {
        for (size_t off = 0x28; off < 0x60; off += 4) put<float>(b, kBlenderResult + part + off, f(-50.0f, 50.0f, 50.0f)), put<float>(g_config, kCfgCeilingContext + part + off, f(-50.0f, 50.0f, 50.0f));
      }
      for (size_t modify : {kCtxPivot - 4, kCtxCollisionSource - 8, kCtxFov - 8, kCtxDistance - 8, kCtxPitchLimits - 8, kCtxDynamicPitch - 8})
        g_config[kCfgCeilingContext + modify] = uint8_t(r.chance(45) ? 0 : r.chance(85) ? 1 : r.next());
      put<float>(g_config, kCfgCeilingBegin, r.chance(60) ? 5.0f : f(0.0f, 8.0f, 8.0f));
      put<float>(g_config, kCfgCeilingEnd, r.chance(60) ? 3.0f : r.chance(30) ? get<float>(g_config, kCfgCeilingBegin) + Pick({0.0f, 0.00005f, -0.00005f, 0.0002f}) : f(0.0f, 8.0f, 8.0f));
      put<float>(g_config, kCfgCeilingGainIn, r.chance(85) ? r.uni(-6.0f, 0.0f) : F(6.0f)), put<float>(g_config, kCfgCeilingGainOut, r.chance(85) ? r.uni(-6.0f, 0.0f) : F(6.0f));
      put<uint64_t>(b, 0x50, reinterpret_cast<uint64_t>(g_config));
      put<uint64_t>(g_hero, 0x10, reinterpret_cast<uint64_t>(g_heroActor));
      put<uint16_t>(g_heroActor, 0x88, r.chance(50) ? uint16_t(1 + r.next() % 5) : uint16_t(0));
      RandomJoints(g_channel[0]);  // the scene of the joint; the ceiling context's own joint below
      put<uint64_t>(g_config, kCfgCeilingContext + kCtxCollisionSource + 0x30, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
      g_haveHero = r.chance(92), g_haveCeiling = r.chance(90), g_haveHeroActor = true;  // 0x9d18c0 reads the hero's actor without a test
      put<uint64_t>(g_hero, 0x10, reinterpret_cast<uint64_t>(g_heroActor));
      g_ceiling[0x2bc + 0x1a5] = uint8_t(r.chance(30) ? 0 : r.chance(85) ? 1 : r.next());
      put<float>(g_ceiling, 0x2bc + 0x18c, r.chance(20) ? Pick({3.0f, 5.0f, 4.0f}) : f(0.0f, 9.0f, 9.0f));
      std::memcpy(g_blender[1], b, 0x400);
      oCeiling(b, unscaled);
      const bool found = g_haveHero && g_haveCeiling && g_ceiling[0x2bc + 0x1a5] != 0;
      PortWorld world;
      CeilingMix(g_blender[1], g_config, found, get<float>(g_ceiling, 0x2bc + 0x18c), unscaled, world);
      ceilings += found, ceilingOn += get<float>(g_blender[1], kBlenderCeiling) > 0.0f, ceilingMixes += int(g_calls[1].size());
      k.eq_bytes({g_blender[1], 0x400}, {b, 0x400}, "0x9d18c0", uint64_t(i));
      k.eq_u32(SameCalls(), 1, "0x9d18c0's joint name", uint64_t(i));
      if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
      k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
      g_err = 0;
      continue;
    }
    if (kind == 4 || kind == 5) {  // 0x9c8da0
      nBoom++;
      uint8_t* b = g_blender[0];
      FastBytes(b, 0x6e0), FastBytes(b + kChBoom, 0x4c0), FastBytes(b + 0x8ec0, 0x18);
      for (auto& l : g_calls) l.clear();
      randomBoom(b, special);
      const float before[3] = {special ? F(4.0f) : r.uni(-4.0f, 4.0f), r.chance(30) ? 0.0f : special ? F(1.5f) : r.uni(-1.5f, 1.5f), special ? F(1.5f) : r.uni(-1.5f, 1.5f)};
      std::memcpy(g_blender[1], b, kBlenderSize);
      oBoom(b, before[0], before[1], before[2], unscaled);
      struct Counting final : BlenderWorld {
        PortWorld inner;
        int scenes = 0;
        void JointName(uint8_t*, const uint8_t*, bool) override {}
        bool JointHeight(uint32_t, float*) override { return false; }
        void CopyName(uint8_t*, const uint8_t*) override {}
        const uint8_t* NamedContext(uint32_t) override { return nullptr; }
        FramingScene Framing() override { return ++scenes, inner.Framing(); }
        void PitchFraming(bool on) override { inner.PitchFraming(on); }
      } world;
      BoomMix(g_blender[1], before[0], before[1], before[2], unscaled, frameNumber, world);
      scenes += world.scenes, retries += g_blender[1][kBlenderSideRetry] != 0;
      sides[g_blender[1][kBlenderSide] < 3 ? g_blender[1][kBlenderSide] : 3]++;
      k.eq_bytes({g_blender[1], kBlenderSize}, {b, kBlenderSize}, "0x9c8da0", uint64_t(i));
      k.eq_u32(SameCalls(), 1, "0x9c8da0's pitch framing calls", uint64_t(i));
      if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
      k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
      g_err = 0;
      continue;
    }
    if (kind == 2 || kind == 3) {  // 0x9d1180
      nContexts++;
      uint8_t* b = g_blender[0];
      FastBytes(b, kBlenderSize);
      for (auto& l : g_calls) l.clear();
      struct {
        size_t at;
        const ContextPart* part;
      } const blended[] = {{kChPivot, &kPivotPart}, {kChCollisionSource, &kCollisionSourcePart}, {kChFov, &kNumberPart}, {kChDistance, &kNumberPart}, {kChPitchLimits, &kPitchLimitsPart}, {kChDynamicPitch, &kNumberPart}};
      for (const auto& q : blended) {
        // Fewer layers in use than the channels' own cases have: the result is then often not modified.
        RandomChannel(b + q.at, *q.part, unscaled);
        for (int layer = 0; layer < 5; layer++)
          if (r.chance(50)) b[q.at + ChannelAsked(q.part->size, layer) + q.part->modified] = 0;
      }
      RandomPick(b + kChBoom, kBoomSize, kBoomModified, unscaled), RandomPick(b + kChZoom, kZoomSize, kZoomModified, unscaled);
      for (int layer = 0; layer < 5; layer++) put<uint64_t>(b, kChZoom + kZoomSize * size_t(layer) + 0x28, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
      put<uint64_t>(b, kBlenderResult + kCtxZoom, reinterpret_cast<uint64_t>(g_vtable)), put<uint64_t>(b, kBlenderSet + kCtxZoom, reinterpret_cast<uint64_t>(g_vtable));
      randomBoom(b, special);
      g_haveMover = true;  // 0x9d1180 reads the mover's held distance without a test
      put<float>(g_mover, 0x55c, r.chance(85) ? r.uni(2.0f, 10.0f) : F(10.0f));
      RandomJoints(b + kChCollisionSource);
      for (size_t ctx : {kBlenderResult, kBlenderSet}) put<uint64_t>(b, ctx + kCtxCollisionSource, reinterpret_cast<uint64_t>(g_vtable));
      std::memcpy(g_blender[1], b, kBlenderSize);
      oContexts(b, unscaled, dt);
      PortWorld world;
      ContextsBlend(g_blender[1], get<float>(g_mover, 0x55c), unscaled, dt, frameNumber, world);
      heldTaken += !g_blender[1][kBlenderSet + kCtxDistance + 0x2c], boomTaken += g_blender[1][kBlenderResult + kCtxBoom - 8] != 0, zoomTaken += g_blender[1][kBlenderResult + kCtxZoom - 8] != 0;
      for (const auto& call : g_calls[1]) names += call.id == 3;
      k.eq_bytes({g_blender[1], kBlenderSize}, {b, kBlenderSize}, "0x9d1180", uint64_t(i));
      k.eq_u32(SameCalls(), 1, "0x9d1180's joint names, pitch framing and name assigns", uint64_t(i));
      if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
      k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
      g_err = 0;
      continue;
    }
    if (kind >= 20) {
      uint8_t* b = g_blender[0];
      for (auto& l : g_calls) l.clear();
      randomBlender(b, special, unscaled);
      const auto flag = [&](int pct) { return uint8_t(r.chance(100 - pct) ? 0 : r.chance(90) ? 1 : r.next()); };
      PortWorld world;
      if (kind <= 23) {  // 0x9cc9f0
        nPut++;
        FastBytes(g_ctx, sizeof g_ctx), RandomContext(g_ctx);
        const uint32_t name = RandomName(), requestor = RandomRequestor();
        const int layer = r.chance(90) ? int(r.next() % 5) : r.chance(50) ? -1 : 5 + int(r.next() % 3);
        const int priority = r.chance(50) ? 0 : r.chance(92) ? int(r.next() % 9) - 1 : int(r.next());
        const uint8_t takeOff = flag(35), every = flag(30), byName = flag(45), byRequestor = flag(45);
        oPut(b, g_ctx, name, layer, priority, requestor, takeOff, every, byName, byRequestor, nullptr, nullptr);
        const int before = waitingNow();
        ContextPut(g_blender[1], {g_ctx, name, layer, priority, requestor, takeOff != 0, every != 0, byName != 0, byRequestor != 0}, heroHandle, world);
        putsLeft += std::memcmp(g_blender[1], g_before, kBlenderSize) != 0, putParts += waitingNow() - before;
        putLayerBits += get<uint32_t>(g_blender[1], kBlenderPutLayers) != get<uint32_t>(g_before, kBlenderPutLayers);
        verdict("0x9cc9f0", i);
      } else if (kind <= 25) {  // 0x9c6c40
        nStart++;
        oStart(b);
        PutsStart(g_blender[1], frameNumber, world);
        startsMoved += std::memcmp(g_blender[1], g_before, kBlenderPutLayers) != 0;
        for (const auto& q : allChannels)
          for (int layer = 0; layer < 5; layer++)
            startStamps += get<uint32_t>(g_blender[1], q.at + ChannelStamp(q.part->size, layer)) != get<uint32_t>(g_before, q.at + ChannelStamp(q.part->size, layer));
        verdict("0x9c6c40", i);
      } else if (kind == 26) {  // 0x9c93b0
        nFind++;
        const uint32_t name = RandomName();
        const uint8_t custom = flag(60);
        uint64_t out = 0x5555;
        const uint8_t* theirs = oFind(b, name, custom, r.chance(80) ? &out : nullptr);
        const uint8_t* mine = FindContext(g_blender[1], g_config, name, custom != 0, world);
        // Where a context lies: in the blender (one put on by name), the config, the named contexts; 0 for none.
        const auto place = [&](const uint8_t* at, const uint8_t* blender) -> size_t {
          if (!at) return 0;
          if (at >= blender && at < blender + kBlenderSize) return size_t(1) << 28 | size_t(at - blender);
          if (at >= g_config && at < g_config + sizeof g_config) return size_t(2) << 28 | size_t(at - g_config);
          if (at >= g_named[0] && at < g_named[0] + sizeof g_named) return size_t(3) << 28 | size_t(at - g_named[0]);
          return ERR, size_t(~0ull);
        };
        found[place(mine, g_blender[1]) >> 28]++;
        k.eq_u32(uint32_t(place(mine, g_blender[1])), uint32_t(place(theirs, b)), "0x9c93b0's context", uint64_t(i));
        verdict("0x9c93b0", i);
      } else if (kind <= 28) {  // 0x9d1e80
        nBase++;
        oBase(b);
        BaseContextStep(g_blender[1], g_config, inputNow(), world);
        const uint32_t base = get<uint32_t>(g_blender[1], kBlenderBase);
        baseChanged += base != get<uint32_t>(g_before, kBlenderBase), basePuts += std::memcmp(g_blender[1] + kChPivot, g_before + kChPivot, kBlenderPutLayers - kChPivot) != 0;
        size_t which = 0;
        while (which < 6 && bases[which] != base) which++;
        baseNames[which]++;
        verdict("0x9d1e80", i);
      } else if (kind == 29) {  // 0x9d1b30
        nExternal++;
        oExternal(b);
        ExternalStateStep(g_blender[1], g_config, inputNow(), world);
        externalChanged += get<uint32_t>(g_blender[1], kBlenderExternal) != get<uint32_t>(g_before, kBlenderExternal);
        externalEnded += get<uint32_t>(g_blender[1], kBlenderExternalAsked) != get<uint32_t>(g_before, kBlenderExternalAsked);
        externalPuts += std::memcmp(g_blender[1] + kChPivot, g_before + kChPivot, kBlenderPutLayers - kChPivot) != 0;
        verdict("0x9d1b30", i);
      } else {  // 0x9d2360
        nUpdate++;
        g_active = r.chance(70);
        g_haveHeroActor = true, put<uint64_t>(g_hero, 0x10, reinterpret_cast<uint64_t>(g_heroActor));  // 0x9d18c0 reads the hero's actor without a test
        g_haveCeiling = r.chance(90);
        FastBytes(g_ceiling, sizeof g_ceiling);
        g_ceiling[0x2bc + 0x1a5] = uint8_t(r.chance(30) ? 0 : r.chance(85) ? 1 : r.next());
        put<float>(g_ceiling, 0x2bc + 0x18c, r.chance(20) ? Pick({3.0f, 5.0f, 4.0f}) : special ? F(9.0f) : r.uni(0.0f, 9.0f));
        timeScale = r.chance(70) ? 1.0 : double(Pick({0.5f, 0.0f, -0.0f, -1.0f, 2.0f, 0.25f, __builtin_bit_cast(float, 0x7fc00000u)}));
        frameTime = double(unscaled);
        oUpdate(b, dt);
        UpdateInput in = inputNow();
        in.active = g_active, in.dt = dt, in.timeScale = timeScale, in.frameTime = frameTime;
        in.ceiling = g_haveHero && g_haveCeiling && g_ceiling[0x2bc + 0x1a5] != 0, in.ceilingDistance = get<float>(g_ceiling, 0x2bc + 0x18c);
        BlenderUpdate(g_blender[1], g_config, in, world);
        updatesActive += g_active;
        for (const auto& q : allChannels)
          for (int layer = 0; layer < 5; layer++)
            updatesStarted += get<uint32_t>(g_blender[1], q.at + ChannelStamp(q.part->size, layer)) != get<uint32_t>(g_before, q.at + ChannelStamp(q.part->size, layer));
        verdict("0x9d2360", i);
      }
      continue;
    }
    const Channel& c = channels[size_t(kind) % std::size(channels)];
    counts[size_t(kind) % std::size(channels)]++;
    const ContextPart& part = *c.part;
    const size_t size = ChannelSize(part.size);
    RandomChannel(g_channel[0], part, unscaled);
    RandomBytes(g_result[0], part.size), RandomBytes(g_set[0], part.size);
    for (auto& l : g_calls) l.clear();
    if (c.part == &kCollisionSourcePart) {
      RandomJoints(g_channel[0]);
      put<uint64_t>(g_result[0], 0, reinterpret_cast<uint64_t>(g_vtable)), put<uint64_t>(g_set[0], 0, reinterpret_cast<uint64_t>(g_vtable));
      put<uint64_t>(g_result[0], 0x30, r.chance(70) ? reinterpret_cast<uint64_t>(g_text) : 0);
    }
    std::memcpy(g_channel[1], g_channel[0], size), std::memcpy(g_result[1], g_result[0], part.size), std::memcpy(g_set[1], g_set[0], part.size);
    const uint8_t any = c.exe(g_channel[0], g_result[0], g_set[0], g_blender[0], unscaled, dt);
    int springsBefore = 0;
    for (int layer = 0; layer < 5; layer++) {
      const uint8_t* ch = g_channel[1];
      const bool on = ch[ChannelAsked(part.size, layer) + part.modified] != 0;
      layersUsed += on, springsBefore += on && ch[ChannelFade(part.size, layer) + kFadeSpring];
    }
    PortWorld world;
    const bool got = ChannelBlend(g_channel[1], g_result[1], g_set[1], unscaled, dt, part, world);
    used += got, mixed += g_result[1][part.modified] != 0, sets += g_set[1][part.modified] != 0, springs += springsBefore;
    for (int layer = 0; layer < 5; layer++) {
      const bool on = g_channel[1][ChannelAsked(part.size, layer) + part.modified] != 0;
      freed += !on && get<float>(g_channel[1], ChannelFade(part.size, layer) + kFadeTimer) == -1.0f && get<uint32_t>(g_channel[1], ChannelWeight(part.size, layer)) == 0;
      holdsEnded += on && get<uint32_t>(g_channel[1], ChannelFade(part.size, layer) + kFadeHold) == 0 && get<uint32_t>(g_channel[1], ChannelFade(part.size, layer) + kFadeTarget) == 0;
    }
    const int32_t top = get<int32_t>(g_channel[1], ChannelTop(part.size));
    tops[top < 0 || top > 4 ? 5 : top]++;
    k.eq_u32(got, any, c.name, uint64_t(i));
    k.eq_u32(SameCalls(), 1, c.name, uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
    k.eq_bytes({g_channel[1], size}, {g_channel[0], size}, c.name, uint64_t(i));
    k.eq_bytes({g_result[1], part.size}, {g_result[0], part.size}, c.name, uint64_t(i));
    k.eq_bytes({g_set[1], part.size}, {g_set[0], part.size}, c.name, uint64_t(i));
  }
  std::fprintf(stderr, "%d cases: %d FOV, %d BaseCameraDistance, %d DynamicPitch, %d BasePivot, %d PitchLimits, %d CollisionSource, %d 0x9d2410; a layer in use in %d (%d layers, %d on the spring), the result mixed in %d, the set part taken in %d, "
                       "layers free after %d, hold times ended (or none) %d, the top layer 0..4 / none %d/%d/%d/%d/%d/%d\n",
               n, counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], nSpring, used, layersUsed, springs, mixed, sets, freed, holdsEnded, tops[0], tops[1], tops[2], tops[3], tops[4], tops[5]);
  std::fprintf(stderr, "%d cases of 0x9d18c0: a ceiling found in %d, the weight above 0 after in %d, the CollisionSource lerp called in %d\n", nCeiling, ceilings, ceilingOn, ceilingMixes);
  std::fprintf(stderr, "%d cases of 0x9d1180: the mover's held distance taken in %d, a BoomMod layer picked in %d, a ZoomToFit layer in %d, %d names assigned\n", nContexts, heldTaken, boomTaken, zoomTaken, names);
  std::fprintf(stderr, "%d cases of 0x9c8da0: the scene asked for in %d, the side after 0 / 1 / 2 / other %d/%d/%d/%d, a retry left in %d\n", nBoom, scenes, sides[0], sides[1], sides[2], sides[3], retries);
  std::fprintf(stderr, "%d cases of 0x9cc9f0: the blender changed in %d, %d parts more left waiting, the layers' bits changed in %d\n", nPut, putsLeft, putParts, putLayerBits);
  std::fprintf(stderr, "%d cases of 0x9c6c40: the channels changed in %d, %d layers put on\n", nStart, startsMoved, startStamps);
  std::fprintf(stderr, "%d cases of 0x9c93b0: none / one put on by name / a base context / a named one %d/%d/%d/%d\n", nFind, found[0], found[1], found[2], found[3]);
  std::fprintf(stderr, "%d cases of 0x9d1e80: the base context changed in %d, a put left in %d; after: Ground / GroundWithAirBias / Air / AirWithGroundBias / Perch / Beam / other %d/%d/%d/%d/%d/%d/%d\n", nBase,
               baseChanged, basePuts, baseNames[0], baseNames[1], baseNames[2], baseNames[3], baseNames[4], baseNames[5], baseNames[6]);
  std::fprintf(stderr, "%d cases of 0x9d1b30: the state changed in %d, asked off by itself in %d, a put left in %d\n", nExternal, externalChanged, externalEnded, externalPuts);
  std::fprintf(stderr, "%d cases of 0x9d2360: active in %d, %d layers put on\n", nUpdate, updatesActive, updatesStarted);
  return k.report();
}

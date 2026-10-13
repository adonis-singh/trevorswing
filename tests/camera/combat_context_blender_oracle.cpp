// Oracle test of port/camera/combat_context_blender.cpp against Spider-Man2.exe (docs/re/combat-camera.md): the context blender's channel blend for
// the six blended parts (0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9cfb00 DynamicPitch, 0x9cee80 BasePivot, 0x9d07a0 PitchLimits, 0x9cf4c0
// CollisionSource) with the parts' lerps and copies, the fade's spring setup 0x9d2410, the ceiling context's mix 0x9d18c0, BoomMod's mix 0x9c8da0 and
// the update's blend 0x9d1180 whole. The originals run on random images (NaN, infinities and signed zeros included). Stubs, for what the functions
// read of the world: the handle resolve 0x29bd7b0, the hero 0x994180 and its matrix (vf11), the component lookups 0x29bd860 / 0x29bea20, the hero's
// joint 0x2b16f20 / 0x2b15dc0, the mover's components 0x994a40 / 0x9d8a90, the target actor 0x28a8970, the positions 0x378800; and, logged, the
// strings (text 0x3098730, crc 0x307b620, assign 0x30c9440, the joint's 0x1edcbb0) and the pitch framing's 0x9d6d30 / 0x9d6cd0. The frame number
// 0xc10e6f4 is set. Compared: the images, the results, the logged calls.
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
alignas(16) uint8_t g_channel[2][kMaxChannel], g_result[2][kMaxPart], g_set[2][kMaxPart], g_blender[2][kBlenderSize], g_config[kBlenderConfigSize];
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
  if (table - delta != g_heroActor || (get<uint16_t>(g_heroActor, 0x88) != 0) != (delta == 0x80) || reinterpret_cast<uint64_t>(cls) - g_base != 0xc22b320) ERR;
  return g_haveCeiling ? g_ceiling : nullptr;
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
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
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
    const int kind = int(r.next() % 20);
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
  return k.report();
}

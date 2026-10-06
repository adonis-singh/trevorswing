// HeroSpiderSenseManager port (msm2/spider_sense.h) against Spider-Man2.exe: 0x10f50a0, 0x10f4b90, 0x10f5110,
// 0x10f4c10, 0x10f54a0, 0x10f5700 and the update 0x10f5a60 on random managers and engine answers; the manager bytes,
// the counted object, the events and messages sent and the ordered call log must match.
#include "msm2/spider_sense.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> void put(void* p, const T& v) { std::memcpy(p, &v, sizeof v); }
template <class T> T get(const void* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
uint64_t rng = 0x77b2c1d5e4f60391;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
float value() {
  const uint32_t special[] = {0, 0x80000000, 1, 0x7fc01234, 0x7f800000, 0xff800000, 0x3f800000, 0xbf800000};
  if (next() & 1) return std::bit_cast<float>(special[next() % std::size(special)]);
  if (next() & 1) return float(int32_t(next() % 4000) - 1000) / 100.0f;
  return std::bit_cast<float>(uint32_t(next()));
}
ts::Oracle* O;
alignas(16) uint8_t cache[0x200], obj[0x300], effect[0x10], camObj[0x10], susObj[0x10], actor[0x10], anim[0x100];
void* senseVt[16];
void* camVt[16];
void* susVt[16];
struct Ctx {
  SpiderSense s, original, expected;
  uint8_t objExp[0x300], objOrig[0x300];
  std::vector<uint8_t> log[2];
  std::vector<std::vector<uint8_t>> msgs[2];
  std::vector<uint8_t> events[2];
  int side = 0;
  uint32_t heroId;
  bool hasEffect, hasObj, hasCam, hasAnim, hasJoint, alert, audioEnabled, notLocal, vf3a;
  float cam[3], head[3], actorPos[3];
  double clock;
  uint8_t evbuf[2][0x200];
} c;
template <class T> void append(const T& v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  c.log[c.side].insert(c.log[c.side].end(), p, p + sizeof v);
}
void tag(uint32_t k) { append(k); }
uint8_t* post(uint32_t hash, uint32_t target, uint32_t payload, bool fields) {
  tag(3); append(hash); append(target); append(payload); append(uint8_t(fields));
  auto& pool = c.msgs[c.side];
  pool.emplace_back(0x200);
  uint64_t s = pool.size() * 0x9e3779b97f4a7c15ull;
  for (size_t i = 0; i < 0x200; i += 8) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; std::memcpy(pool.back().data() + i, &s, 8); }
  return pool.back().data();
}
void fillEvent(uint8_t* e, int kind) {
  uint64_t s = 0x1234567 + kind;
  for (size_t i = 8; i < 0x140; i += 8) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; std::memcpy(e + i, &s, 8); }
}
void sendLog(const uint8_t* e, uint32_t target, size_t size) {
  tag(9); append(target);
  c.log[c.side].insert(c.log[c.side].end(), e + 8, e + size);
}

struct Env final : SpiderSenseEnv {
  uint32_t HeroId() override { tag(1); return c.heroId; }
  uint8_t* Post(uint32_t hash, uint32_t target, uint32_t payload) override { return post(hash, target, payload, true); }
  void PostAudio(uint32_t hash, uint32_t target, uint32_t payload) override { post(hash, target, payload, false); }
  uint64_t FindEffect(uint32_t h) override { tag(4); append(h); return c.hasEffect ? reinterpret_cast<uint64_t>(effect) : 0; }
  void EffectParam(uint64_t e, uint32_t hash, float v) override { tag(5); append(e); append(hash); append(std::bit_cast<uint32_t>(v)); }
  uint8_t* NewEvent(Event e) override {
    uint8_t* b = c.evbuf[c.side];
    tag(6); append(int(e));
    fillEvent(b, int(e));
    b[e == Event::WarningStart ? 0x140 : e == Event::ImminentStart ? 0x140 : 0x138] = 1;
    tag(7); append(int(e));
    return b;
  }
  void Send(uint8_t* e, uint32_t target) override {
    if (e == c.evbuf[c.side]) sendLog(e, target, 0x140);
    else { tag(9); append(target); append(uint64_t(0x55)); }
  }
  void FreeEvent(uint8_t*, Event e) override { tag(10); append(int(e)); tag(11); append(int(e)); }
  double Clock() override { tag(12); return c.clock; }
  bool AlertSetting() override { tag(13); return c.alert; }
  uint64_t FindHandleObject(uint32_t h) override { tag(14); append(h); return c.hasObj ? reinterpret_cast<uint64_t>(obj) : 0; }
  void ObjectCount(uint64_t o, int d) override { reinterpret_cast<uint8_t*>(o)[0x235] += uint8_t(d); }
  bool CameraPosition(Vec3* out) override {
    if (!c.hasCam) return false;
    tag(15);
    *out = {c.cam[0], c.cam[1], c.cam[2]};
    return true;
  }
  Vec3 HeadPosition() override {
    if (c.hasAnim && !anim[0x5f]) {
      tag(16);
      if (c.hasJoint) { tag(17); tag(18); return {c.head[0], c.head[1], c.head[2]}; }
    }
    tag(19);
    return {c.actorPos[0], c.actorPos[1], c.actorPos[2]};
  }
  bool AudioFocusOn() override { return *O->exe.at(0xb223522) != 0; }
  void SetAudioFocusOn(bool on) override { *O->exe.at(0xb223522) = on; }
  bool AudioFocusEnabled() override { tag(20); return c.audioEnabled; }
  void AudioFocus() override { tag(21); }
  bool Suppressed() override {
    HeroId();
    tag(22);
    if (c.notLocal) return true;
    tag(23);
    return c.vf3a;
  }
  int32_t DebugDraw() override { return get<int32_t>(O->exe.at(0xb22042c)); }
} env;

MSABI uint32_t* sHeroId(void*, uint32_t* out) { *out = env.HeroId(); return out; }
MSABI uint8_t* sPost(void* bus, uint32_t hash, uint32_t target, const uint32_t* payload, uint32_t count, uint8_t b5,
                     void* p6, uint32_t w7, uint8_t b8, float f9, float f10, void* p11, void* p12) {
  need(bus == O->exe.at(0xbb51c20) && count == 1 && b5 == 0 && !p6 && w7 == 0 && b8 == 0 && f9 == 0 && f10 == 0 && !p11 && !p12);
  // The audio posts (0x45b76776 / 0xbe522ee) set no fields; the others do. Both log the same.
  return post(hash, target, *payload, hash != 0x45b76776 && hash != 0xbe522ee);
}
MSABI void* sEffect(const uint32_t* h) { return reinterpret_cast<void*>(env.FindEffect(*h)); }
MSABI void sParam(void* e, uint32_t hash, const float* v, uint32_t n) { need(n == 4); env.EffectParam(uint64_t(e), hash, *v); }
MSABI void* sCtorStart(uint8_t* e) { tag(6); append(int(SpiderSenseEnv::Event::WarningStart)); fillEvent(e, 0); return e; }
MSABI void* sCtorImmOn(uint8_t* e) { tag(6); append(int(SpiderSenseEnv::Event::ImminentStart)); fillEvent(e, 1); return e; }
MSABI void* sCtorImmOff(uint8_t* e) { tag(6); append(int(SpiderSenseEnv::Event::ImminentStop)); fillEvent(e, 2); return e; }
MSABI void sVf10Start(uint8_t*) { tag(7); append(int(SpiderSenseEnv::Event::WarningStart)); }
MSABI void sVf10ImmOn(uint8_t*) { tag(7); append(int(SpiderSenseEnv::Event::ImminentStart)); }
MSABI void sVf10ImmOff(uint8_t*) { tag(7); append(int(SpiderSenseEnv::Event::ImminentStop)); }
MSABI void sSend(uint8_t* e, uint32_t target) {
  if (c.msgs[c.side].empty() || e != c.msgs[c.side].back().data()) sendLog(e, target, 0x140);
  else { tag(9); append(target); append(uint64_t(0x55)); }
}
MSABI void sVf12(int kind) { tag(10); append(kind); }
MSABI void sVf12Start(uint8_t*) { sVf12(0); }
MSABI void sVf12ImmOn(uint8_t*) { sVf12(1); }
MSABI void sVf12ImmOff(uint8_t*) { sVf12(2); }
MSABI void sDtorStart(uint8_t*) { tag(11); append(0); }
MSABI void sDtorImmOn(uint8_t*) { tag(11); append(1); }
MSABI void sDtorImmOff(uint8_t*) { tag(11); append(2); }
MSABI double sClock(void* s) { need(s == &c.s); return env.Clock(); }
MSABI bool sAlert(void* o) { need(o == O->exe.at(0xac3d400)); return env.AlertSetting(); }
MSABI void* sHandleObj(const uint32_t* h) { return reinterpret_cast<void*>(env.FindHandleObject(*h)); }
MSABI float* sCamVf(void* o, float* out) { need(o == camObj); tag(15); std::memcpy(out, c.cam, 12); return out; }
MSABI bool sHasJoint(void* a, uint32_t j) { need(a == anim && j == 0xd3491188); tag(16); return c.hasJoint; }
MSABI float* sJoint(void* a, float* out, uint32_t j) { need(a == anim && j == 0xd3491188); tag(17); return out; }
MSABI float* sMatMul(const float*, float* out, void* a) { need(a == anim); tag(18); std::memset(out, 0, 64); std::memcpy(out + 12, c.head, 12); return out; }
MSABI float* sActorPos(void* s) { need(s == &c.s); tag(19); return c.actorPos; }
MSABI bool sAudioEnabled(void* s) { need(s == &c.s); return env.AudioFocusEnabled(); }
MSABI void sAudio(void* s, float) { need(s == &c.s); env.AudioFocus(); }
MSABI bool sLocal(uint32_t id) { need(id == c.heroId); tag(22); return !c.notLocal; }
MSABI bool sSusVf(void* o, uint32_t k) { need(o == susObj && k == 0x3a); tag(23); return c.vf3a; }

void randomCase() {
  for (size_t i = 0; i < sizeof c.original.b; i += 8) put(c.original.b + i, next());
  put(c.original.b, static_cast<void*>(senseVt));
  put(c.original.b + 0x10, static_cast<void*>(actor));
  put(c.original.b + 0x378, static_cast<void*>(cache));
  put(c.original.b + 0x388, (next() % 4) ? 0 : int32_t(next() % 3));
  put(c.original.b + 0x38c, int32_t(next() % 4) - 1);
  put(c.original.b + 0x390, int32_t(next() % 4) - 1);
  c.original.b[0x3a0] = next() & 1;
  c.original.b[0x3a1] = (next() % 4) != 0;
  c.original.b[0x3a2] = (next() % 4) == 0;
  c.clock = double(int64_t(next() % 100000)) / 64.0;
  put(c.original.b + 0x398, (next() & 1) ? c.clock - double(next() % 600) / 1000.0 : std::bit_cast<double>(next()));
  for (size_t i = 0; i < sizeof c.objOrig; i += 8) put(c.objOrig + i, next());
  c.heroId = uint32_t(next());
  c.hasEffect = next() & 1; c.hasObj = next() & 1; c.hasCam = next() & 1; c.hasAnim = next() & 1;
  c.hasJoint = next() & 1; c.alert = next() & 1; c.audioEnabled = next() & 1; c.notLocal = (next() % 4) == 0;
  c.vf3a = (next() % 4) == 0;
  for (auto* v : {c.cam, c.head, c.actorPos}) for (int i = 0; i < 3; ++i) v[i] = value();
  put(cache + 0x108, c.hasCam ? static_cast<void*>(camObj) : nullptr);
  put(actor, c.hasAnim ? static_cast<void*>(anim) : nullptr);
  anim[0x5f] = (next() % 4) == 0;
  *O->exe.at(0xb223522) = next() & 1;
}
void begin(int side) {
  c.side = side;
  c.log[side].clear();
  c.msgs[side].clear();
  std::memcpy(obj, c.objOrig, sizeof obj);
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& oracle = ts::Oracle::get();
  O = &oracle;
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)sHeroId}, {0x2a3eea0, (const void*)sPost}, {0x2cf6280, (const void*)sEffect},
      {0x2ddb9f0, (const void*)sParam}, {0x222db90, (const void*)sCtorStart}, {0x222dad0, (const void*)sCtorImmOn},
      {0x222db00, (const void*)sCtorImmOff}, {0x2230280, (const void*)sVf10Start}, {0x2230220, (const void*)sVf10ImmOn},
      {0x2230250, (const void*)sVf10ImmOff}, {0x29ba8d0, (const void*)sSend}, {0x222f510, (const void*)sVf12Start},
      {0x222f4d0, (const void*)sVf12ImmOn}, {0x222f4e0, (const void*)sVf12ImmOff}, {0x222dd10, (const void*)sDtorStart},
      {0x222dcd0, (const void*)sDtorImmOn}, {0x222dce0, (const void*)sDtorImmOff}, {0x29ba810, (const void*)sClock},
      {0x382370, (const void*)sAlert}, {0x29bd7b0, (const void*)sHandleObj}, {0x2b16f60, (const void*)sHasJoint},
      {0x2b15fe0, (const void*)sJoint}, {0x31151c0, (const void*)sMatMul}, {0x29ba760, (const void*)sActorPos},
      {0x10f5d80, (const void*)sAudio}, {0x34711b0, (const void*)sLocal}};
  for (const auto& [rva, fn] : patches) oracle.exe.patch_jump(rva, fn);
  senseVt[6] = reinterpret_cast<void*>(sAudioEnabled);
  camVt[14] = reinterpret_cast<void*>(sCamVf);
  put(camObj, static_cast<void*>(camVt));
  susVt[14] = reinterpret_cast<void*>(sSusVf);
  put(susObj, static_cast<void*>(susVt));
  put(cache + 0x60, static_cast<void*>(susObj));
  put(oracle.exe.at(0xb22042c), 0);
  using F1 = void (MSABI*)(void*);
  using F2 = void (MSABI*)(void*, uint32_t);
  uint64_t checked = 0, failed = 0, starts = 0, stops = 0;
  const char* names[] = {"add", "release", "imminent_on", "imminent_off", "start", "stop", "update"};
  for (uint32_t test = 0; test < 700000; ++test) {
    randomCase();
    const int which = int(test % 7);
    const uint32_t handle = (next() & 1) ? 0 : uint32_t(next());
    const uint8_t focus = *oracle.exe.at(0xb223522);
    begin(0); c.s = c.original;
    switch (which) {
      case 0: SpiderSenseAdd(c.s, handle, env); break;
      case 1: SpiderSenseRelease(c.s, handle, env); break;
      case 2: SpiderSenseImminentOn(c.s, env); break;
      case 3: SpiderSenseImminentOff(c.s, env); break;
      case 4: SpiderSenseStart(c.s, env); break;
      case 5: SpiderSenseStop(c.s, env); break;
      default: SpiderSenseUpdate(c.s, env); break;
    }
    c.expected = c.s;
    std::memcpy(c.objExp, obj, sizeof obj);
    const uint8_t focusPort = *oracle.exe.at(0xb223522);
    *oracle.exe.at(0xb223522) = focus;
    begin(1); c.s = c.original;
    switch (which) {
      case 0: oracle.fn<F2>(0x10f50a0)(&c.s, handle); break;
      case 1: oracle.fn<F2>(0x10f4b90)(&c.s, handle); break;
      case 2: oracle.fn<F1>(0x10f5110)(&c.s); break;
      case 3: oracle.fn<F1>(0x10f4c10)(&c.s); break;
      case 4: oracle.fn<F1>(0x10f54a0)(&c.s); break;
      case 5: oracle.fn<F1>(0x10f5700)(&c.s); break;
      default: oracle.fn<F1>(0x10f5a60)(&c.s); break;
    }
    const bool same[] = {std::memcmp(c.expected.b, c.s.b, sizeof c.s.b) == 0, c.log[0] == c.log[1], c.msgs[0] == c.msgs[1],
                         std::memcmp(c.objExp, obj, sizeof obj) == 0, focusPort == *oracle.exe.at(0xb223522)};
    for (size_t f = 0; f < std::size(same); ++f) {
      ++checked;
      if (!same[f] && failed++ < 12) {
        std::printf("FAIL %s case%u comparison%zu\n", names[which], test, f);
        if (f == 1) {
          size_t i = 0;
          while (i < c.log[0].size() && i < c.log[1].size() && c.log[0][i] == c.log[1][i]) ++i;
          std::printf("  logs %zu / %zu, first difference at %zu\n", c.log[0].size(), c.log[1].size(), i);
        }
      }
    }
    if (which == 6) { starts += !c.original.b[0x3a0] && c.s.b[0x3a0]; stops += c.original.b[0x3a0] && !c.s.b[0x3a0]; }
  }
  std::printf("spider_sense_oracle: %llu checks / %llu mismatches; updates that started %llu, stopped %llu\n",
              (unsigned long long)checked, (unsigned long long)failed, (unsigned long long)starts, (unsigned long long)stops);
  return failed ? 1 : 0;
}

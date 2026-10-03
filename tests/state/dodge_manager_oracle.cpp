// Complete dirty manager bytes and ordered boundary snapshots against native Continue and direction queries.
#include "msm2/dodge_manager.h"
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
struct Context {
  DodgeManager manager, original, expected;
  uint8_t cache[0x348]{}, settings[1]{}, config[0xb8]{}, fx;
  float cap;
  uint32_t actor;
  bool hasFx;
  Vec3 direction;
  std::vector<uint8_t> log[2];
  int side;
  uint64_t continues = 0, targetQueries = 0, fxStops = 0;
} c;
void need(bool ok) { if (!ok) std::abort(); }
template<class T> void put(void* p, const T& v) { std::memcpy(p, &v, sizeof v); }
template<class T> void append(const T& v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  c.log[c.side].insert(c.log[c.side].end(), p, p + sizeof v);
}
void boundary(uint32_t kind) {
  append(kind);
  c.log[c.side].insert(c.log[c.side].end(), c.manager.b, c.manager.b + sizeof c.manager.b);
}
struct Env final : DodgeManagerEnv {
  void ClearDebugValue() override { boundary(0); if (c.side) ++c.continues; }
  float RecoveryCap() override { boundary(1); return c.cap; }
  bool HasFx() override { return c.hasFx; }
  void StopFx(uint32_t hash) override { boundary(2); append(hash); if (c.side) ++c.fxStops; }
  uint32_t ActorId() override { boundary(3); return c.actor; }
  void SendEndEvent(uint32_t actor) override { boundary(4); append(actor); }
  Vec3 TargetDirection(std::span<const uint8_t> target, const Vec3& dir, float scale) override {
    boundary(5); append(uint32_t(target.data() - c.manager.b)); append(dir); append(scale);
    if (c.side) ++c.targetQueries;
    return c.direction;
  }
} env;
MSABI void clearDebug(void* obj, uint32_t key, int value) {
  need(obj == ts::Oracle::get().exe.at(0x9f97420) && key == 10 && value == 0);
  env.ClearDebugValue();
}
MSABI void* config(void* settings) { need(settings == c.settings); env.RecoveryCap(); return c.config; }
MSABI void stopFx(void* fx, uint32_t hash) { need(fx == &c.fx); env.StopFx(hash); }
MSABI void* actorId(void* mgr, void* out) {
  need(mgr == &c.manager); put(out, env.ActorId()); return out;
}
MSABI void sendEvent(void* bus, uint32_t hash, uint32_t actor, const uint32_t* payload, uint32_t kind,
                    uint8_t b6, void* p7, uint32_t w8, uint8_t b9, float f10, float f11, void* p12, void* p13) {
  need(bus == ts::Oracle::get().exe.at(0xbb51c20) && hash == 0x23727292 && *payload == actor && kind == 1 &&
       b6 == 0 && p7 == nullptr && w8 == 0 && b9 == 0 && f10 == 0 && f11 == 0 && p12 == nullptr && p13 == nullptr);
  env.SendEndEvent(actor);
}
MSABI void targetDirection(void* mgr, Vec3* out, const uint8_t* target, const Vec3* dir, float scale) {
  need(mgr == &c.manager); *out = env.TargetDirection({target, 0xa0}, *dir, scale);
}
uint64_t rng = 0x9bc5784094c22daa;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
float value() {
  const uint32_t special[] = {0,0x80000000,1,0x80000001,0x7fc01234,0xffc12345,0x7f801234,0x7f800000,0xff800000};
  return std::bit_cast<float>((next() & 1) ? special[next() % std::size(special)] : uint32_t(next()));
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& oracle = ts::Oracle::get();
  oracle.exe.patch_jump(0x2db0240, reinterpret_cast<const void*>(clearDebug));
  oracle.exe.patch_jump(0x107db10, reinterpret_cast<const void*>(config));
  oracle.exe.patch_jump(0x3294980, reinterpret_cast<const void*>(stopFx));
  oracle.exe.patch_jump(0x29ba730, reinterpret_cast<const void*>(actorId));
  oracle.exe.patch_jump(0x2a3eea0, reinterpret_cast<const void*>(sendEvent));
  oracle.exe.patch_jump(0x1085330, reinterpret_cast<const void*>(targetDirection));
  put(c.cache + 0x80, static_cast<void*>(c.settings));
  using Continue = void (MSABI *)(void*);
  using Hint = Vec3* (MSABI *)(const void*, Vec3*);
  using Direction = Vec3* (MSABI *)(const void*, Vec3*, const Vec3*);
  uint64_t checked = 0, failed = 0;
  for (uint32_t test = 0; test < 200000; ++test) {
    for (size_t i = 0; i < sizeof c.original.b; i += 8) put(c.original.b + i, next());
    put(c.original.b + 0x48, static_cast<void*>(c.cache));
    put(c.original.b + 0xa58, uint32_t(next() % 17));
    put(c.original.b + 0x1ce0, uint32_t(next() % 33));
    put(c.original.b + 0x1d30, next() & 1 ? uint32_t(1 + next() % 100) : 0);
    put(c.original.b + 0x1d34, uint32_t(next() & 1 ? next() : next() % 4));
    c.hasFx = next() & 1;
    put(c.cache + 0x340, c.hasFx ? static_cast<void*>(&c.fx) : nullptr);
    c.cap = value(); put(c.config + 0xb4, c.cap); c.actor = uint32_t(next());
    const double now = std::bit_cast<double>(next()); put(oracle.exe.at(0xc10e6e0), now);
    c.log[0].clear(); c.log[1].clear();
    c.side = 0; c.manager = c.original;
    DodgeManagerContinue(c.manager, now, env); c.expected = c.manager;
    c.side = 1; c.manager = c.original;
    oracle.fn<Continue>(0x1089220)(&c.manager);
    const bool sameContinue[] = {std::memcmp(&c.expected, &c.manager, sizeof c.manager) == 0, c.log[0] == c.log[1]};
    for (size_t field = 0; field < std::size(sameContinue); ++field) {
      ++checked;
      if (!sameContinue[field] && failed++ < 8) std::printf("FAIL Continue case%u comparison%zu\n", test, field);
    }
    Vec3 hint;
    const Vec3 portHint = DodgeManagerDirectionHint(c.manager);
    need(oracle.fn<Hint>(0x1087220)(&c.manager, &hint) == &hint);
    ++checked;
    if (std::memcmp(&portHint, &hint, sizeof hint) != 0 && failed++ < 8) std::printf("FAIL hint case%u\n", test);
    const Vec3 dir{value(),value(),value()}; c.direction = {value(),value(),value()};
    c.log[0].clear(); c.log[1].clear(); c.side = 0;
    const Vec3 portDir = DodgeManagerDirection(c.manager, dir, env);
    c.side = 1;
    Vec3 nativeDir;
    need(oracle.fn<Direction>(0x1085810)(&c.manager, &nativeDir, &dir) == &nativeDir);
    const bool sameDirection[] = {std::memcmp(&portDir, &nativeDir, sizeof nativeDir) == 0, c.log[0] == c.log[1]};
    for (size_t field = 0; field < std::size(sameDirection); ++field) {
      ++checked;
      if (!sameDirection[field] && failed++ < 8) std::printf("FAIL direction case%u comparison%zu\n", test, field);
    }
  }
  std::printf("dodge_manager_oracle: %llu checks/%llu mismatches; continues%llu fxStops%llu targetQueries%llu\n",
      (unsigned long long)checked, (unsigned long long)failed, (unsigned long long)c.continues,
      (unsigned long long)c.fxStops, (unsigned long long)c.targetQueries);
  return failed ? 1 : 0;
}

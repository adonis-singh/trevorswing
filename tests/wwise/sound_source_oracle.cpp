// Native SoundSource set/reset with real hash search, full cache guards and ordered boundary calls.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "msm2/sound_source.h"
#include "oracle.h"
#include "tse/simd.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<char*>(p) + at, &v, sizeof v); }
template<class T> T Get(const void* p, size_t at) { T v; std::memcpy(&v, static_cast<const char*>(p) + at, sizeof v); return v; }
struct Call {
  uint32_t kind, target, hash, value, time, curve;
  uint64_t owner;
  std::string name, context;
  bool operator==(const Call&) const = default;
};
struct Env : SourceParameterEnv, SourceSwitchEnv {
  bool directThread;
  std::vector<Call> calls;
  bool OnDirectThread() override {
    calls.push_back({0, uint32_t(directThread), 0, 0, 0, 0, 0, {}, {}});
    return directThread;
  }
  void Add(uint32_t kind, uint32_t target, uint32_t hash, float value, const char* name,
           const char* context, float time, uint32_t curve) {
    calls.push_back({kind, target, hash, std::bit_cast<uint32_t>(value), std::bit_cast<uint32_t>(time),
                     curve, 0, name, context});
  }
  void SetSource(uint32_t s, uint32_t h, float v, const char* n, const char* c, float t, uint32_t f) override {
    Add(1, s, h, v, n, c, t, f);
  }
  void QueueSet(uint32_t s, uint32_t h, float v, const char* n, const char* c, float t, uint32_t f) override {
    Add(2, s, h, v, n, c, t, f);
  }
  void ResetSource(uint32_t s, uint32_t h, const char* n, const char* c, float t, uint32_t f) override {
    Add(3, s, h, 0, n, c, t, f);
  }
  void QueueReset(uint32_t s, uint32_t h, const char* n, const char* c, float t, uint32_t f) override {
    Add(4, s, h, 0, n, c, t, f);
  }
  void CapacityExceeded(uint64_t owner, const char* name, uint32_t cap) override {
    calls.push_back({5, cap, 0, 0, 0, 0, owner, name, {}});
  }
  void SetSwitchSource(uint32_t source, uint32_t group, uint32_t value, const char* name,
                       const char* valueName, const char* context) override {
    calls.push_back({6, source, group, value, 0, 0, 0, std::string(name) + ":" + valueName, context});
  }
  void QueueSwitch(uint32_t source, uint32_t group, uint32_t value, const char* name,
                    const char* valueName, const char* context) override {
    calls.push_back({7, source, group, value, 0, 0, 0, std::string(name) + ":" + valueName, context});
  }
  void SwitchCapacityExceeded(uint64_t owner, const char* name, uint32_t cap) override {
    CapacityExceeded(owner, name, cap);
  }
} nativeEnv;
MSABI bool Thread() { return nativeEnv.OnDirectThread(); }
MSABI void Set(uint32_t s, uint32_t h, float v, const char* n, const char* c, float t, uint32_t f) {
  nativeEnv.SetSource(s, h, v, n, c, t, f);
}
MSABI void QueueSet(uint32_t s, uint32_t h, float v, const char* n, const char* c, float t, uint32_t f) {
  nativeEnv.QueueSet(s, h, v, n, c, t, f);
}
MSABI void Reset(uint32_t s, uint32_t h, const char* n, const char* c, float t, uint32_t f) {
  nativeEnv.ResetSource(s, h, n, c, t, f);
}
MSABI void QueueReset(uint32_t s, uint32_t h, const char* n, const char* c, float t, uint32_t f) {
  nativeEnv.QueueReset(s, h, n, c, t, f);
}
MSABI void Overflow(uint64_t owner, const char*, const char*, const char* name, uint32_t cap) {
  nativeEnv.CapacityExceeded(owner, name, cap);
}
MSABI void Switch(uint32_t s, uint32_t g, uint32_t v, const char* n, const char* value, const char* c) {
  nativeEnv.SetSwitchSource(s, g, v, n, value, c);
}
MSABI void QueueSwitch(uint32_t s, uint32_t g, uint32_t v, const char* n, const char* value, const char* c) {
  nativeEnv.QueueSwitch(s, g, v, n, value, c);
}
}
int main() {
  auto& o = ts::Oracle::get();
  o.exe.set_import("api-ms-win-crt-string-l1-1-0.dll!tolower", o.crt<const void*>("tolower"));
  const auto hashName = o.fn<MSABI uint32_t (*)(const char*)>(0x307b760);
  o.exe.patch_jump(0x30838d0, (const void*)&Thread);
  o.exe.patch_jump(0x2d53300, (const void*)&Set);
  o.exe.patch_jump(0x2d4c400, (const void*)&QueueSet);
  o.exe.patch_jump(0x2d52830, (const void*)&Reset);
  o.exe.patch_jump(0x2d4c390, (const void*)&QueueReset);
  o.exe.patch_jump(0x3c6900, (const void*)&Overflow);
  o.exe.patch_jump(0x2d536a0, (const void*)&Switch);
  o.exe.patch_jump(0x2d4c480, (const void*)&QueueSwitch);
  const auto set = o.fn<MSABI void (*)(void*, uint32_t, float, const char*, const char*, float, uint32_t)>(0x2d38870);
  const auto reset = o.fn<MSABI void (*)(void*, uint32_t, const char*, const char*, float, uint32_t)>(0x2d38590);
  const auto setSwitch = o.fn<MSABI void (*)(void*, uint32_t, uint32_t, const char*, const char*, const char*)>(0x2d38b30);
  std::mt19937 rng(0x2d38900);
  size_t checks = 0, bad = 0, calls = 0;
  const auto check = [&](bool good, unsigned n, unsigned step, const char* what) {
    ++checks;
    if (!good && bad++ < 16) std::printf("case %u step %u %s differs\n", n, step, what);
  };
  constexpr const char* names[] = {"Velocity", "FallTime", "FallDistance", "LandVelocity", "stored-name"};
  const uint32_t oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 100000; ++n) {
      std::array<uint8_t, 0x1a0> component;
      for (auto& x : component) x = uint8_t(rng());
      std::array<SourceParameter, 18> a, b;
      for (auto& p : a) {
        p.hash = rng() % 9;
        p.value = std::bit_cast<float>(uint32_t(rng()));
        p.flags = rng(); p.reserved = rng(); p.name = names[rng() % 5];
      }
      b = a;
      std::array<SourceSwitch, 18> switchesA, switchesB;
      for (auto& sw : switchesA) {
        sw.group = rng() % 9; sw.value = rng() % 9; sw.name = names[rng() % 5];
        for (auto& v : sw.data) v = uint8_t(rng());
      }
      switchesB = switchesA;
      const uint32_t capacity = rng() % 17, count = rng() % (capacity + 1), sourceCount = rng() % 17;
      std::array<uint32_t, 17> sources;
      for (unsigned i = 0; i < sources.size(); ++i) {
        sources[i] = rng(); Put(component.data(), 0x48 + 12 * i, sources[i]);
      }
      Put(component.data(), 0x154, sourceCount);
      Put(component.data(), 0x178, a.data());
      Put(component.data(), 0x180, capacity);
      Put(component.data(), 0x184, count);
      Put(component.data(), 0x168, switchesA.data());
      Put(component.data(), 0x170, capacity);
      Put(component.data(), 0x174, count);
      auto expectedComponent = component;
      SoundSource source{Get<uint64_t>(component.data(), 0x10), Get<uint32_t>(component.data(), 0x1c),
                         std::span(sources).first(sourceCount), std::span(b).first(capacity), count};
      source.switches = std::span(switchesB).first(capacity);
      source.switchCount = count;
      Env portEnv;
      for (unsigned step = 0; step < 12; ++step) {
        nativeEnv.directThread = portEnv.directThread = (rng() % 4 != 0);
        nativeEnv.calls.clear(); portEnv.calls.clear();
        const uint32_t hash = rng() % 12, curve = rng();
        float value = std::bit_cast<float>(uint32_t(rng())), time = std::bit_cast<float>(uint32_t(rng()));
        const char* name = names[rng() % 5];
        if (step % 4 == 0) value = std::bit_cast<float>(0x7fc12345u);
        if (step % 4 == 1 && source.count) value = b[0].value;
        if (step % 4 == 2) value = std::bit_cast<float>(uint32_t(rng()) & 0x807fffffu);
        if (rng() % 3) {
          set(component.data(), hash, value, name, "Hero Jump Update", time, curve);
          SetParameter(source, hash, value, name, "Hero Jump Update", time, curve, portEnv);
        } else {
          reset(component.data(), hash, name, "Hero Jump Deinit", time, curve);
          ResetParameter(source, hash, name, "Hero Jump Deinit", time, curve, portEnv);
        }
        calls += nativeEnv.calls.size();
        check(nativeEnv.calls == portEnv.calls, n, step, "calls");
        Put(expectedComponent.data(), 0x184, source.count);
        check(component == expectedComponent, n, step, "component");
        bool same = true;
        for (unsigned i = 0; i < a.size(); ++i) {
          same &= std::memcmp(&a[i], &b[i], 16) == 0;
          same &= std::strcmp(a[i].name, b[i].name) == 0;
        }
        check(same, n, step, "cache/guards");
        nativeEnv.calls.clear(); portEnv.calls.clear();
        const uint32_t switchValue = rng() % 9;
        setSwitch(component.data(), hash, switchValue, name, "suit-value", "SkinManager::ApplySwitchGroup");
        SetSwitch(source, hash, switchValue, name, "suit-value", "SkinManager::ApplySwitchGroup", portEnv);
        calls += nativeEnv.calls.size();
        check(nativeEnv.calls == portEnv.calls, n, step, "switch calls");
        Put(expectedComponent.data(), 0x174, source.switchCount);
        check(component == expectedComponent, n, step, "switch component");
        same = true;
        for (unsigned i = 0; i < switchesA.size(); ++i) {
          same &= std::memcmp(&switchesA[i], &switchesB[i], 8) == 0;
          same &= switchesA[i].data == switchesB[i].data;
          same &= std::strcmp(switchesA[i].name, switchesB[i].name) == 0;
        }
      check(same, n, step, "switch cache/guards");
      }
      std::array<char, 81> text{};
      const auto length = rng() % 81;
      for (size_t i = 0; i < length; ++i) text[i] = char(1 + rng() % 255);
      const char* name = n % 17 ? text.data() : nullptr;
      check(hashName(name) == NameHash(name), n, 12, "name hash");
    }
  }
  simd::setcsr(oldCsr);
  std::printf("sound-source: 200000 scenes/4800000 operations/%zu calls/%zu checks/%zu mismatches\n", calls, checks, bad);
  return bad ? 1 : 0;
}

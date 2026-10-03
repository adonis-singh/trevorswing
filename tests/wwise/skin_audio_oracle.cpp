// SkinManager3654250 against native priority/cache code; asset/controller/component lookups are services.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "msm2/skin_audio.h"
#include "msm2/sound_source.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<char*>(p) + at, &v, sizeof v); }
template<class T> T Get(const void* p, size_t at) { T v; std::memcpy(&v, static_cast<const char*>(p) + at, sizeof v); return v; }
std::string Text(const char* p) { return p ? p : "<null>"; }
struct Call {
  uint32_t kind, hash, value;
  std::string name, valueName;
  bool operator==(const Call&) const = default;
};
struct Env : SkinAudioEnv {
  uint32_t index = 0;
  bool actorPresent = true, sourcePresent = true;
  std::vector<Call> calls;
  uint32_t PartIndex(uint32_t type) override {
    calls.push_back({0, type, index, {}, {}});
    return index;
  }
  void Switch(uint32_t group, uint32_t value, const char* name, const char* valueName) override {
    if (actorPresent && sourcePresent) calls.push_back({1, group, value, Text(name), Text(valueName)});
  }
  void Parameter(uint32_t hash, float value, const char* name) override {
    if (actorPresent && sourcePresent) calls.push_back({2, hash, std::bit_cast<uint32_t>(value), Text(name), {}});
  }
  void RemoveSwitch(uint32_t group, const char* name) override {
    if (actorPresent && sourcePresent) calls.push_back({3, group, 0, Text(name), "0"});
  }
} nativeEnv;
std::array<std::array<uint8_t, 96>, 8> switchRecords;
std::array<std::array<uint8_t, 40>, 8> parameterRecords;
std::array<uint8_t, 0x90> actor{};
int source;
size_t boundaryErrors = 0, switchReads = 0, parameterReads = 0;
MSABI uint32_t PartIndex(void*, uint32_t type) { return nativeEnv.PartIndex(type); }
MSABI const void* SwitchRecord(void*, uint32_t i) { ++switchReads; return switchRecords[i].data(); }
MSABI const void* ParameterRecord(void*, uint32_t i) { ++parameterReads; return parameterRecords[i].data(); }
MSABI const char* String(const void* p) { return Get<const char*>(p, 0); }
MSABI void* Component(void* p, const void* cls) {
  const auto& o = ts::Oracle::get();
  const auto offset = Get<uint16_t>(actor.data(), 0x88) ? 0x80 : 0x58;
  if (p != actor.data() + offset || cls != reinterpret_cast<const void*>(o.exe.base + 0xc0db720)) ++boundaryErrors;
  return nativeEnv.sourcePresent ? &source : nullptr;
}
MSABI void CaptureSwitch(void* p, uint32_t group, uint32_t value, const char* name,
                     const char* valueName, const char* context) {
  if (p != &source) ++boundaryErrors;
  if (!std::strcmp(context, "SkinManager::RemoveSwitchGroup")) {
    if (value != 0 || std::strcmp(valueName, "0")) ++boundaryErrors;
    nativeEnv.RemoveSwitch(group, name);
  } else {
    if (std::strcmp(context, "SkinManager::ApplySwitchGroup")) ++boundaryErrors;
    nativeEnv.Switch(group, value, name, valueName);
  }
}
MSABI void CaptureParameter(void* p, uint32_t hash, float value, const char* name,
                        const char* context, float time, uint32_t curve) {
  if (p != &source || std::strcmp(context, "SkinManager::ApplyRTPCValue") ||
      std::bit_cast<uint32_t>(time) != 0 || curve != 0) ++boundaryErrors;
  nativeEnv.Parameter(hash, value, name);
}
MSABI void StringUnbind(void*, const void*) {}
}
int main() {
  auto& o = ts::Oracle::get();
  o.exe.set_import("api-ms-win-crt-string-l1-1-0.dll!tolower", o.crt<const void*>("tolower"));
  o.exe.set_import("vcruntime140.dll!memcpy", o.crt<const void*>("memcpy"));
  o.exe.patch_jump(0x3655120, (const void*)&PartIndex);
  o.exe.patch_jump(0x3950ea0, (const void*)&SwitchRecord);
  o.exe.patch_jump(0x3950d90, (const void*)&ParameterRecord);
  o.exe.patch_jump(0x3098730, (const void*)&String);
  o.exe.patch_jump(0x29bd860, (const void*)&Component);
  o.exe.patch_jump(0x29bea20, (const void*)&Component);
  o.exe.patch_jump(0x2d38b30, (const void*)&CaptureSwitch);
  o.exe.patch_jump(0x2d38870, (const void*)&CaptureParameter);
  o.exe.patch_jump(0x30c9170, (const void*)&StringUnbind);
  const auto apply = o.fn<MSABI void (*)(void*, const void*)>(0x3654250);
  const auto remove = o.fn<MSABI void (*)(void*, const void*)>(0x3658310);
  const auto defaults = o.fn<MSABI void (*)(void*)>(0x39550d0);
  std::mt19937 rng(0x3654250);
  size_t checks = 0, bad = 0, calls = 0;
  const auto check = [&](bool good, unsigned n, unsigned step, const char* what) {
    ++checks;
    if (!good && bad++ < 16) std::printf("case %u step %u %s differs\n", n, step, what);
  };
  std::array<std::string, 8> names = {"", "Suit", "Hero_Type", "PETER", "miles", "SPIM_MysterioSuit",
                                     std::string(100, 'A'), std::string(150, char(0xc9))};
  std::array<const char*, 9> text{};
  for (size_t i = 0; i < names.size(); ++i) text[i] = names[i].c_str();
  text.back() = nullptr;
  for (unsigned n = 0; n < 20000; ++n) {
    std::array<uint8_t, 0x1a0> manager;
    std::array<uint8_t, 8 * 0x758 + 32> nativeParts;
    std::array<SkinAudioPart, 8> portParts;
    for (auto& x : manager) x = uint8_t(rng());
    for (auto& x : nativeParts) x = uint8_t(rng());
    for (unsigned i = 0; i < 8; ++i) {
      std::memcpy(&portParts[i], nativeParts.data() + i * 0x758 + 0x630, sizeof(SkinAudioPart));
      for (unsigned s = 0; s < 2; ++s) {
        portParts[i].switches[s].groupName.back() = 0;
        portParts[i].switches[s].valueName.back() = 0;
        portParts[i].switches[s].group = NameHash(text[rng() % text.size()]);
      }
      std::memcpy(nativeParts.data() + i * 0x758 + 0x630, &portParts[i], sizeof(SkinAudioPart));
    }
    auto expectedParts = nativeParts;
    std::array<uint32_t, 13> active{};
    for (auto& x : active) x = rng() % 11;
    const uint32_t count = rng() % 9, activeCount = rng() % 14;
    Put(manager.data(), 0x4c, count);
    Put(manager.data(), 0x50, nativeParts.data());
    Put(manager.data(), 0x68, active.data());
    Put(manager.data(), 0x70, activeCount);
    SkinAudioState state{std::span(portParts).first(count), std::span(active).first(activeCount)};
    Env portEnv;
    for (unsigned step = 0; step < 10; ++step) {
      std::array<uint8_t, 0x128> config{};
      std::array<SkinSwitchConfig, 8> switches;
      std::array<SkinParameterConfig, 8> parameters;
      for (unsigned i = 0; i < 8; ++i) {
        switches[i] = {text[rng() % text.size()], text[rng() % text.size()]};
        parameters[i] = {text[rng() % text.size()], std::bit_cast<float>(uint32_t(rng())),
                         std::bit_cast<float>(uint32_t(rng()))};
        Put(switchRecords[i].data(), 0x30, switches[i].group);
        Put(switchRecords[i].data(), 0x40, switches[i].value);
        Put(parameterRecords[i].data(), 8, parameters[i].name);
        Put(parameterRecords[i].data(), 0x18, parameters[i].onAdd);
        Put(parameterRecords[i].data(), 0x1c, parameters[i].onRemove);
      }
      const uint32_t type = rng(), switchCount = rng() % 9, parameterCount = rng() % 9;
      nativeEnv.index = portEnv.index = rng() % 11;
      nativeEnv.actorPresent = portEnv.actorPresent = rng() % 5 != 0;
      nativeEnv.sourcePresent = portEnv.sourcePresent = rng() % 5 != 0;
      Put(actor.data(), 0x88, uint16_t(rng() % 2));
      Put(manager.data(), 0x10, nativeEnv.actorPresent ? actor.data() : nullptr);
      state.skipSwitchRestoration = rng() % 4 == 0;
      Put(manager.data(), 0xa9, uint8_t(state.skipSwitchRestoration));
      const auto expectedManager = manager;
      Put(config.data(), 0x8c, type);
      Put(config.data(), 0x110, switchCount);
      Put(config.data(), 0x120, parameterCount);
      SkinAudioConfig input{type, std::span(switches).first(switchCount), std::span(parameters).first(parameterCount)};
      const bool haveConfig = step % 7 != 0;
      nativeEnv.calls.clear(); portEnv.calls.clear(); switchReads = parameterReads = 0;
      apply(manager.data(), haveConfig ? config.data() : nullptr);
      ApplySkinAudio(state, haveConfig ? &input : nullptr, portEnv);
      calls += nativeEnv.calls.size();
      check(nativeEnv.calls == portEnv.calls, n, step, "calls/order");
      check(manager == expectedManager, n, step, "manager guards");
      for (unsigned i = 0; i < 8; ++i)
        std::memcpy(expectedParts.data() + i * 0x758 + 0x630, &portParts[i], sizeof(SkinAudioPart));
      check(nativeParts == expectedParts, n, step, "all part bytes/guards");
      const bool valid = haveConfig && nativeEnv.index < count;
      check(switchReads == (valid ? std::min(switchCount, 2u) : 0u) &&
            parameterReads == (valid ? parameterCount : 0u), n, step, "authored record reads");
      nativeEnv.calls.clear(); portEnv.calls.clear(); switchReads = parameterReads = 0;
      remove(manager.data(), haveConfig ? config.data() : nullptr);
      RemoveSkinAudio(state, haveConfig ? &input : nullptr, portEnv);
      calls += nativeEnv.calls.size();
      check(nativeEnv.calls == portEnv.calls, n, step, "remove calls/order");
      check(manager == expectedManager && nativeParts == expectedParts, n, step, "remove state/guards");
      check(switchReads == 0 && parameterReads == (valid ? parameterCount : 0u), n, step, "remove record reads");
    }
    std::array<uint8_t, 40> initialized;
    for (auto& x : initialized) x = uint8_t(rng());
    Put(initialized.data(), 0, o.exe.base + 0x849bf40);
    Put(initialized.data(), 0x20, uint64_t(1)); // caller-owned reflection context, no allocation fallback
    auto expected = initialized;
    Put(expected.data(), 8, uint64_t(0)); Put(expected.data(), 16, uint64_t(0));
    const SkinParameterConfig blank;
    Put(expected.data(), 0x18, blank.onAdd); Put(expected.data(), 0x1c, blank.onRemove);
    defaults(initialized.data());
    check(initialized == expected, n, 10, "native RTPC defaults/guards");
  }
  check(boundaryErrors == 0, 20000, 10, "source boundary arguments");
  std::printf("skin-audio: 20000 retained scenes/400000 add-removes/%zu calls/%zu checks/%zu mismatches\n",
              calls, checks, bad);
  return bad ? 1 : 0;
}

// Native locator acquisition plus original cache init/clear/context construction; only root source creation and final dispatch controlled.
#include "msm2/sound_source.h"
#include "oracle.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p, size_t offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof value); }
template<class T> T Get(const void* p, size_t offset) { T out; std::memcpy(&out, static_cast<const uint8_t*>(p) + offset, sizeof out); return out; }
std::string Text(const char* s) { return s ? s : "<null>"; }
struct Call {
  uint32_t kind, source, hash, value, prior, count;
  std::string name, valueName, context;
  bool operator==(const Call&) const = default;
};
struct Env : SourceParameterEnv, SourceSwitchEnv, SourceLocatorEnv {
  SoundSource* caches = nullptr;
  SourceLocators* locators = nullptr;
  const char* ownerName = nullptr;
  uint32_t createdSource = 0;
  std::vector<Call> calls;
  bool OnDirectThread() override { std::abort(); }
  void SetSource(uint32_t source, uint32_t hash, float value, const char* name, const char* context, float time, uint32_t curve) override {
    calls.push_back({1, source, hash, std::bit_cast<uint32_t>(value), std::bit_cast<uint32_t>(time), curve, Text(name), {}, Text(context)});
  }
  void SetSwitchSource(uint32_t source, uint32_t group, uint32_t value, const char* name, const char* valueName, const char* context) override {
    calls.push_back({2, source, group, value, 0, 0, Text(name), Text(valueName), Text(context)});
  }
  void CreateSource(uint32_t& source) override {
    calls.push_back({0, createdSource, 0, 0, source, locators->count, {}, {}, {}});
    source = createdSource;
  }
  void InitializeSwitches(uint32_t source) override { InitializeCachedSwitches(*caches, source, ownerName, *this); }
  void InitializeParameters(uint32_t source) override { InitializeCachedParameters(*caches, source, ownerName, *this); }
  void QueueSet(uint32_t,uint32_t,float,const char*,const char*,float,uint32_t) override { std::abort(); }
  void ResetSource(uint32_t,uint32_t,const char*,const char*,float,uint32_t) override { std::abort(); }
  void QueueReset(uint32_t,uint32_t,const char*,const char*,float,uint32_t) override { std::abort(); }
  void CapacityExceeded(uint64_t,const char*,uint32_t) override { std::abort(); }
  void QueueSwitch(uint32_t,uint32_t,uint32_t,const char*,const char*,const char*) override { std::abort(); }
  void SwitchCapacityExceeded(uint64_t,const char*,uint32_t) override { std::abort(); }
} nativeEnv;
void* nativeComponent;
size_t badCreateIdentity = 0;
MSABI uint32_t* Create(void* component, uint32_t* output) {
  badCreateIdentity += component != nativeComponent;
  nativeEnv.locators->count = Get<uint32_t>(component, 0x154);
  nativeEnv.CreateSource(*output);
  return output;
}
MSABI void Parameter(uint32_t s,uint32_t h,float v,const char* n,const char* c,float t,uint32_t f) { nativeEnv.SetSource(s,h,v,n,c,t,f); }
MSABI void Switch(uint32_t s,uint32_t g,uint32_t v,const char* n,const char* value,const char* c) { nativeEnv.SetSwitchSource(s,g,v,n,value,c); }
}
int main() {
  auto& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memcpy", o.crt<const void*>("memcpy"));
  o.exe.patch_jump(0x2d37330, (const void*)&Create);
  o.exe.patch_jump(0x2d53300, (const void*)&Parameter);
  o.exe.patch_jump(0x2d536a0, (const void*)&Switch);
  const auto acquire = o.fn<MSABI uint32_t* (*)(void*,uint32_t*,uint32_t,const char*)>(0x2d360f0);
  const auto initSwitch = o.fn<MSABI void (*)(void*,uint32_t)>(0x2d36320);
  const auto initParameter = o.fn<MSABI void (*)(void*,uint32_t)>(0x2d361f0);
  const auto clearSwitch = o.fn<MSABI void (*)(void*,uint32_t)>(0x2d38220);
  std::mt19937 rng(0x2d360f0);
  std::array<std::string, 7> names{{"", "Peter", "Miles", "SpiderHero_Vanity", "Param", std::string(100,'X'), std::string(70,char(0xf1))}};
  size_t checks = 0, bad = 0, callCount = 0, acquisitions = 0;
  const auto check = [&](bool equal, unsigned scene, unsigned step, const char* what) {
    ++checks;
    if (!equal && bad++ < 12) std::printf("scene%u step%u %s differs\n", scene, step, what);
  };
  for (unsigned scene = 0; scene < 10000; ++scene) {
    alignas(16) std::array<uint8_t, 0x1d8> a, b;
    for (auto& byte : a) byte = uint8_t(rng());
    std::array<uint8_t, 0xc0> actor{};
    const char* owner = rng() % 7 ? names[rng() % names.size()].c_str() : nullptr;
    Put(actor.data(),0xb8,owner);
    std::array<SourceParameter, 8> parameters;
    std::array<SourceSwitch, 8> switches;
    for (auto& p : parameters)
      p = {uint32_t(rng()),std::bit_cast<float>(uint32_t(rng())),uint32_t(rng()),uint32_t(rng()),names[rng()%names.size()].c_str()};
    for (auto& s : switches) {
      s.group = rng(); s.value = rng(); s.name = names[rng()%names.size()].c_str();
      for (auto& byte : s.data) byte = uint8_t(1 + rng()%254);
      s.data[rng()%32] = 0; s.data[31] = 0;
    }
    const auto beforeParameters = parameters;
    const auto beforeSwitches = switches;
    SoundSource cache{uint64_t(actor.data()),uint32_t(rng()),{},parameters,uint32_t(rng()%9),switches,uint32_t(rng()%9)};
    Put(a.data(),0x10,actor.data());
    Put(a.data(),0x168,switches.data()); Put(a.data(),0x174,cache.switchCount);
    Put(a.data(),0x178,parameters.data()); Put(a.data(),0x184,cache.count);
    const uint32_t initial = rng()%17;
    Put(a.data(),0x154,initial);
    for (uint32_t i = 0; i < 16; ++i) Put(a.data(),0x4c+i*12,uint32_t(rng()%24));
    b = a;
    SourceLocators nativeState{std::span(reinterpret_cast<SourceLocator*>(a.data()+0x48),16),initial};
    SourceLocators portState{std::span(reinterpret_cast<SourceLocator*>(b.data()+0x48),16),initial};
    Env portEnv;
    nativeEnv.caches = portEnv.caches = &cache;
    nativeEnv.ownerName = portEnv.ownerName = owner;
    nativeEnv.locators = &nativeState; portEnv.locators = &portState;
    nativeComponent = a.data();
    for (unsigned step = 0; step < 20; ++step) {
      nativeEnv.createdSource = portEnv.createdSource = rng()%4 ? rng() : 0x8001;
      nativeEnv.calls.clear(); portEnv.calls.clear();
      const uint32_t locator = rng()%24, handle = rng();
      const unsigned operation = step%4;
      if (operation == 0) {
        ++acquisitions;
        std::array<uint32_t,2> expected{uint32_t(rng()),uint32_t(rng())}, actual = expected;
        const auto* result = acquire(a.data(),expected.data(),locator,"unused native locator name");
        actual[0] = AcquireLocator(portState,locator,portEnv);
        Put(b.data(),0x154,portState.count);
        check(expected == actual && result == expected.data(),scene,step,"acquire return/guard");
      } else if (operation == 1) {
        initSwitch(a.data(),handle); InitializeCachedSwitches(cache,handle,owner,portEnv);
      } else if (operation == 2) {
        initParameter(a.data(),handle); InitializeCachedParameters(cache,handle,owner,portEnv);
      } else {
        clearSwitch(a.data(),handle); ClearCachedSwitches(cache,handle,owner,portEnv);
      }
      callCount += nativeEnv.calls.size();
      check(a == b,scene,step,"complete component/locator rows/guards");
      check(nativeEnv.calls == portEnv.calls,scene,step,"creation/cache calls/context/order");
      check(std::memcmp(parameters.data(),beforeParameters.data(),sizeof parameters)==0 && std::memcmp(switches.data(),beforeSwitches.data(),sizeof switches)==0,scene,step,"retained caches");
    }
  }
  check(badCreateIdentity == 0,0,0,"creation component identity");
  std::printf("source-lifecycle:200000 operations/%zu acquisitions/%zu calls/%zu checks/%zu mismatches\n",acquisitions,callCount,checks,bad);
  return bad ? 1 : 0;
}

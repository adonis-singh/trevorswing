// Complete dirty manager bytes and ordered boundary snapshots against native Continue and direction queries.
#include "msm2/dodge_manager.h"
#include "oracle.h"
#include <algorithm>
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
  uint8_t cache[0x348]{}, settings[1]{}, config[0xdc]{}, fx, notify, selector, cooldown, target;
  uint8_t actorObject[0x90]{}, actorTransform[64]{};
  float cap;
  uint32_t actor;
  bool hasFx;
  Vec3 direction;
  DodgeStartConfig startConfig;
  DodgeStartDecision decision;
  float recoveryTime;
  bool isStart = false, isDecision = false, hasSelector, hasCooldown, existingCooldown, hasTransform, mutateNotify;
  int32_t selectorMode;
  uint32_t notifyMode;
  std::vector<uint8_t> log[2];
  int side;
  uint64_t continues = 0, targetQueries = 0, fxStops = 0, starts = 0, directionNotifies = 0, cooldowns = 0;
} c;
void need(bool ok) { if (!ok) std::abort(); }
template<class T> void put(void* p, const T& v) { std::memcpy(p, &v, sizeof v); }
uint32_t get32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
template<class T> void append(const T& v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  c.log[c.side].insert(c.log[c.side].end(), p, p + sizeof v);
}
void boundary(uint32_t kind) {
  append(kind);
  c.log[c.side].insert(c.log[c.side].end(), c.manager.b, c.manager.b + sizeof c.manager.b);
}
struct Env final : DodgeStartEnv {
  void ClearDebugValue() override { boundary(0); if (c.side) ++c.continues; }
  float RecoveryCap() override { boundary(1); return c.cap; }
  bool HasFx() override { return c.hasFx; }
  void StopFx(uint32_t hash) override { boundary(2); append(hash); if (c.side) ++c.fxStops; }
  uint32_t ActorId() override { boundary(3); return c.actor; }
  void SendEvent(uint32_t hash, uint32_t actor) override { boundary(4); append(hash); append(actor); }
  Vec3 TargetDirection(std::span<const uint8_t> target, const Vec3& dir, float scale) override {
    boundary(5); append(uint32_t(target.data() - c.manager.b)); append(dir); append(scale);
    if (c.side) ++c.targetQueries;
    return c.direction;
  }
  const DodgeStartConfig& StartConfig() override { boundary(6); if (c.side) ++c.starts; return c.startConfig; }
  void ClearWamFlags(uint32_t flags) override { boundary(7); append(flags); }
  void SetWamFlags(uint32_t flags) override { boundary(8); append(flags); }
  DodgeStartDecision Decision(uint32_t target) override { boundary(9); append(target); return c.decision; }
  Vec3 ActorForward() override {
    Vec3 out;
    const void* source = c.hasTransform ? static_cast<void*>(c.actorTransform + 0x20) : ts::Oracle::get().exe.at(0xa0199a0);
    std::memcpy(&out, source, sizeof out);
    return out;
  }
  void NotifyDirection(uint32_t target, const Vec3& dir, uint32_t type, uint32_t mode) override {
    boundary(10); append(target); append(dir); append(type); append(mode);
    if (c.mutateNotify) put(c.manager.b + 0x1d34, c.notifyMode);
    if (c.side) ++c.directionNotifies;
  }
  void DamageImmunity(uint32_t target, uint32_t flags, float duration) override {
    boundary(11); append(target); append(flags); append(duration);
  }
  float ActorRecoveryTime() override { boundary(12); return c.recoveryTime; }
  void SetRecoveryMode(uint8_t mode) override { boundary(13); append(mode); }
  const void* ResolveTarget(uint32_t target) override { boundary(14); append(target); return &c.target; }
  void NotifyTarget(uint32_t kind, const void* target) override { boundary(15); append(kind); append(uint64_t(target)); }
  bool HasSelector() override { return c.hasSelector; }
  int32_t SelectorMode() override { boundary(16); return c.selectorMode; }
  bool FindCooldown() override { boundary(17); return c.hasCooldown; }
  bool HasCooldown(uint32_t hash) override { boundary(18); append(hash); return c.existingCooldown; }
  void RemoveCooldown(uint32_t hash) override { boundary(19); append(hash); }
  void SetCooldown(const char* name, uint32_t hash, float duration) override {
    boundary(20); append(hash); append(duration); need(std::strcmp(name, "Hero Takedown") == 0);
    if (c.side) ++c.cooldowns;
  }
} env;
MSABI void clearDebug(void* obj, uint32_t key, int value) {
  need(obj == ts::Oracle::get().exe.at(0x9f97420) && key == 10 && value == 0);
  env.ClearDebugValue();
}
MSABI void* config(void* settings) {
  need(settings == c.settings);
  if (c.isDecision) boundary(32);
  else if (c.isStart) env.StartConfig(); else env.RecoveryCap();
  return c.config;
}
MSABI void stopFx(void* fx, uint32_t hash) { need(fx == &c.fx); env.StopFx(hash); }
MSABI void* actorId(void* mgr, void* out) {
  need(mgr == &c.manager); put(out, env.ActorId()); return out;
}
MSABI void sendEvent(void* bus, uint32_t hash, uint32_t actor, const uint32_t* payload, uint32_t kind,
                    uint8_t b6, void* p7, uint32_t w8, uint8_t b9, float f10, float f11, void* p12, void* p13) {
  need(bus == ts::Oracle::get().exe.at(0xbb51c20) &&
       (hash == 0x23727292 || hash == 0x5f9ae3a4 || hash == 0x3cd06219 || hash == 0xeedb2021) && *payload == actor && kind == 1 &&
       b6 == 0 && p7 == nullptr && w8 == 0 && b9 == 0 && f10 == 0 && f11 == 0 && p12 == nullptr && p13 == nullptr);
  env.SendEvent(hash, actor);
}
MSABI void targetDirection(void* mgr, Vec3* out, const uint8_t* target, const Vec3* dir, float scale) {
  need(mgr == &c.manager); *out = env.TargetDirection({target, 0xa0}, *dir, scale);
}
MSABI void clearActor(void* actor, uint32_t flags) { need(actor == c.actorObject); env.ClearWamFlags(flags); }
MSABI void setActor(void* actor, uint32_t flags) { need(actor == c.actorObject); env.SetWamFlags(flags); }
MSABI void decision(void* mgr, uint32_t target, void* out) {
  need(mgr == &c.manager); const auto d = env.Decision(target); std::memcpy(out, &d, 10);
}
MSABI void notifyDirection(void* obj, uint32_t target, const Vec3* dir, uint32_t type, uint32_t mode) {
  need(obj == &c.notify); env.NotifyDirection(target, *dir, type, mode);
}
MSABI void immunity(void* mgr, uint32_t target, uint32_t flags, float duration) {
  need(mgr == &c.manager); env.DamageImmunity(target, flags, duration);
}
MSABI float recoveryTime(void* actor, uint32_t hash, uint32_t mode) {
  need(actor == c.actorObject && hash == 0xa1d4a502 && mode == 0); return env.ActorRecoveryTime();
}
MSABI void recoveryMode(void* mgr, uint8_t mode) { need(mgr == &c.manager); env.SetRecoveryMode(mode); }
MSABI const void* resolveTarget(const uint32_t* target) { return env.ResolveTarget(*target); }
MSABI void notifyTarget(void* actor, uint32_t kind, const void* target) { need(actor == c.actorObject); env.NotifyTarget(kind,target); }
MSABI int32_t selectorMode(void* obj) { need(obj == &c.selector); return env.SelectorMode(); }
MSABI void* findCooldown(void* table, const void* info) {
  need((table == c.actorObject + 0x58 || table == c.actorObject + 0x80) && info == ts::Oracle::get().exe.at(0xc205e40));
  return env.FindCooldown() ? &c.cooldown : nullptr;
}
MSABI bool hasCooldown(void* obj, uint32_t hash) { need(obj == &c.cooldown); return env.HasCooldown(hash); }
MSABI void removeCooldown(void* obj, uint32_t hash) { need(obj == &c.cooldown); env.RemoveCooldown(hash); }
MSABI void setCooldown(void* obj, const uint8_t* args) {
  need(obj == &c.cooldown);
  const char* name; uint32_t hash; float duration;
  std::memcpy(&name,args,8); std::memcpy(&hash,args+8,4); std::memcpy(&duration,args+12,4);
  env.SetCooldown(name,hash,duration);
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

struct DecisionCase {
  DodgeReactionEvent initial, reset;
  uint8_t counter[0x91]{};
  struct Step {
    uint32_t result, nextType, flags, nextCount;
    uint8_t mode, output[6];
    bool mutate;
  } steps[16];
  DodgeStartDecision* out = nullptr;
  uint64_t calls = 0, events = 0, nullCases = 0, counterChecks = 0;
  uint64_t types[29]{}, counterKinds[3]{};
} dc;
void eventBoundary(uint32_t kind, const DodgeReactionEvent& event) {
  boundary(kind);
  append(event);
  append(uint8_t(dc.out != nullptr));
  if (dc.out) c.log[c.side].insert(c.log[c.side].end(), reinterpret_cast<const uint8_t*>(dc.out),
                                  reinterpret_cast<const uint8_t*>(dc.out) + 10);
}
struct DecisionEnv final : DodgeReactionEnv {
  void ConstructEvent(DodgeReactionEvent& event) override {
    event = dc.initial;
    eventBoundary(30, event);
  }
  void ResetEvent(DodgeReactionEvent& event) override {
    eventBoundary(31, event);
    event = dc.reset;
  }
  const void* Settings() override { boundary(32); return c.config; }
  uint32_t React(uint32_t index, const void* settings, DodgeReactionEvent& event, DodgeStartDecision* out) override {
    need(settings == c.config && index < 16 && out == dc.out);
    eventBoundary(33, event); append(index);
    const auto& step = dc.steps[index];
    if (out) std::memcpy(out->flags, step.output, sizeof step.output);
    if (step.mutate) {
      put(c.manager.b + 0x1d30, step.nextType);
      put(c.manager.b + index * 0xa0 + 0xe0, step.flags);
      c.manager.b[index * 0xa0 + 0x90] = step.mode;
      put(c.manager.b + 0xa58, step.nextCount);
      event.b[0x50] ^= uint8_t(index + 1);
    }
    if (c.side) ++dc.calls;
    else if (out && step.result >= 2) {
      uint32_t type;
      std::memcpy(&type, c.manager.b + 0x1d30, sizeof type);
      if (type < std::size(dc.types)) ++dc.types[type];
    }
    return step.result;
  }
  bool CounterBlocked() override {
    const void* counter;
    std::memcpy(&counter, c.cache + 0x220, sizeof counter);
    // This cache query is inlined in the original body; count the port's branch.
    ++dc.counterChecks;
    ++dc.counterKinds[counter ? 1 + (dc.counter[0x90] & 1) : 0];
    return counter && (dc.counter[0x90] & 1);
  }
  uint32_t ActorId() override { return env.ActorId(); }
  void SendEvent(const DodgeReactionEvent& event, uint32_t actor) override {
    eventBoundary(34, event); append(actor); if (c.side) ++dc.events;
  }
  void ClearEventFields(DodgeReactionEvent& event) override {
    eventBoundary(35, event); event.b[0x130] ^= 0x35;
  }
  void DestroyEvent(DodgeReactionEvent& event) override { eventBoundary(36, event); }
} decisionEnv;
MSABI void* constructDecision(void* event) {
  decisionEnv.ConstructEvent(*static_cast<DodgeReactionEvent*>(event)); return event;
}
MSABI bool resetDecision(void* event) {
  decisionEnv.ResetEvent(*static_cast<DodgeReactionEvent*>(event)); return true;
}
MSABI uint32_t react(void* manager, const void* settings, DodgeReactionEvent* event, uint32_t index,
                    DodgeStartDecision* out) {
  need(manager == &c.manager); return decisionEnv.React(index, settings, *event, out);
}
MSABI void sendDecision(void* manager, const DodgeReactionEvent* event, uint32_t actor) {
  need(manager == &c.manager); decisionEnv.SendEvent(*event, actor);
}
MSABI void clearDecision(DodgeReactionEvent* event) { decisionEnv.ClearEventFields(*event); }
MSABI void destroyDecision(DodgeReactionEvent* event) { decisionEnv.DestroyEvent(*event); }

void decisionCases(ts::Oracle& oracle, const uint8_t* nativeDecision, uint64_t& checked, uint64_t& failed) {
  // Restore1088a70 after the Start oracle's controlled decision boundary. Its body is unmodified here.
  std::memcpy(oracle.exe.at(0x1088a70), nativeDecision, 12);
  oracle.exe.patch_jump(0x235dc60, reinterpret_cast<const void*>(constructDecision));
  oracle.exe.patch_jump(0x2365a00, reinterpret_cast<const void*>(resetDecision));
  oracle.exe.patch_jump(0x1088650, reinterpret_cast<const void*>(react));
  oracle.exe.patch_jump(0x29ba890, reinterpret_cast<const void*>(sendDecision));
  oracle.exe.patch_jump(0x2363190, reinterpret_cast<const void*>(clearDecision));
  oracle.exe.patch_jump(0x235e510, reinterpret_cast<const void*>(destroyDecision));
  using Decision = void (MSABI *)(void*, uint32_t, DodgeStartDecision*);
  c.isDecision = true;
  for (uint32_t test = 0; test < 200000; ++test) {
    for (size_t off = 0; off < sizeof c.original.b; off += 8) put(c.original.b + off, next());
    for (size_t off = 0; off < sizeof dc.initial.b; off += 8) {
      put(dc.initial.b + off, next()); put(dc.reset.b + off, next());
    }
    put(c.original.b + 0x48, static_cast<void*>(c.cache));
    const bool directed = test < 29 * 16;
    const uint32_t count = directed ? 1 : uint32_t(next() % 17);
    put(c.original.b + 0xa58, count);
    put(c.original.b + 0x1d30, uint32_t(test % 29));
    c.original.b[0x1d95] = uint8_t(next() & 1);
    const bool hasCounter = directed ? (test / 29 % 3 != 0) : (next() & 1);
    put(c.cache + 0x220, hasCounter ? static_cast<void*>(dc.counter) : nullptr);
    dc.counter[0x90] = directed ? uint8_t(test / 29 % 3 == 2) : uint8_t(next());
    c.actor = uint32_t(next());
    const uint32_t target = uint32_t(next());
    for (uint32_t i = 0; i < 16; ++i) {
      // Exercise the equality override of the stale/negative target skip gate.
      if (next() & 1) put(c.original.b + i * 0xa0 + 0x60, target);
      auto& step = dc.steps[i];
      const uint32_t modes[] = {0,1,2,3,0xffffffff};
      step.result = modes[next() % std::size(modes)];
      step.nextType = uint32_t(next() & 1 ? next() % 29 : next());
      step.flags = uint32_t(next()); step.mode = uint8_t(next() % 4);
      step.nextCount = uint32_t(i + 1 + next() % (16 - i));
      step.mutate = next() & 1;
      for (auto& byte : step.output) byte = uint8_t(next());
    }
    if (directed) {
      // Every switch type, including all three cache cases and dirty OR flags.
      put(c.original.b + 0x60, target);
      const uint32_t flags[] = {0,8,0x808,0x408,0xc08,0x800,0x400,0xffffffff};
      put(c.original.b + 0xe0, flags[test / 29 % std::size(flags)]);
      c.original.b[0x90] = uint8_t(test / 29 % 3);
      dc.steps[0].result = 2;
      dc.steps[0].mutate = false;
      dc.steps[0].output[3] = uint8_t(test / 29 % 3 == 0 ? 0 : test / 29 % 3 == 1 ? 1 : 0x80);
    }
    DodgeStartDecision portOut{}, nativeOut{}, input{};
    input.mode = uint32_t(next()); for (auto& flag : input.flags) flag = uint8_t(next());
    const bool hasOut = directed || (next() & 1); if (!hasOut) ++dc.nullCases;
    c.log[0].clear(); c.log[1].clear();
    c.side = 0; c.manager = c.original; portOut = input; dc.out = hasOut ? &portOut : nullptr;
    DodgeManagerDecision(c.manager, target, dc.out, decisionEnv); c.expected = c.manager;
    c.side = 1; c.manager = c.original; nativeOut = input; dc.out = hasOut ? &nativeOut : nullptr;
    oracle.fn<Decision>(0x1088a70)(&c.manager, target, dc.out);
    const bool same[] = {std::memcmp(&c.expected, &c.manager, sizeof c.manager) == 0,
                        !hasOut || std::memcmp(&portOut, &nativeOut, 10) == 0, c.log[0] == c.log[1]};
    for (size_t comparison = 0; comparison < std::size(same); ++comparison) {
      ++checked;
      if (!same[comparison] && failed++ < 8) {
        std::printf("FAIL Decision case%u comparison%zu type%u count%u output%d mode%x/%x\n", test, comparison,
                    test % 29, count, hasOut, portOut.mode, nativeOut.mode);
        if (comparison == 2) for (size_t off = 0; off < std::min(c.log[0].size(), c.log[1].size()); ++off)
          if (c.log[0][off] != c.log[1][off]) { std::printf("first log byte+%zx port%02x native%02x\n",off,c.log[0][off],c.log[1][off]); break; }
      }
    }
  }
  std::printf("decision: targetCalls%llu events%llu nullCases%llu counterChecks%llu\n",
              (unsigned long long)dc.calls, (unsigned long long)dc.events,
              (unsigned long long)dc.nullCases, (unsigned long long)dc.counterChecks);
  for (uint32_t type = 1; type <= 23; ++type) {
    ++checked;
    if (!dc.types[type] && ++failed) std::printf("FAIL missing decision type%u\n", type);
  }
  for (uint32_t kind = 0; kind < 3; ++kind) {
    ++checked;
    if (!dc.counterKinds[kind] && ++failed) std::printf("FAIL missing counter kind%u\n", kind);
  }
  std::printf("decision coverage: types1..23; counter absent%llu/unblocked%llu/blocked%llu\n",
              (unsigned long long)dc.counterKinds[0], (unsigned long long)dc.counterKinds[1],
              (unsigned long long)dc.counterKinds[2]);
}
// 0x108dde0's air dodge cooldown block: the native update with every later callee a no-op and the manager's later
// timers set so their branches skip; only +0x1cf4 / +0x1cf8 are compared.
struct CooldownCase {
  int cls;  // 0 none, 1 Fall, 2 MeleeAir, 3 MeleeTweakSync, 4 Swing, 5 another state
  uint64_t cases = 0, cleared = 0, kept = 0, counted = 0;
} cc;
MSABI bool isA(const void* cls, const void* base) {
  const auto& exe = ts::Oracle::get().exe;
  need(cls == exe.at(0xb000000 + uint32_t(cc.cls)));
  const uint32_t want[] = {0, 0xb244ea0, 0xb23ada0, 0xb23c3e0, 0xb24b740, 0};
  return want[cc.cls] && base == exe.at(want[cc.cls]);
}
MSABI void noop(void*) {}
void cooldownCases(ts::Oracle& oracle, uint64_t& checked, uint64_t& failed) {
  oracle.exe.patch_jump(0x29ba530, reinterpret_cast<const void*>(isA));
  for (uint32_t f : {0x108cb90u, 0x108b1f0u, 0x108c620u, 0x108ceb0u})
    oracle.exe.patch_jump(f, reinterpret_cast<const void*>(noop));
  using Update = void (MSABI *)(void*, float);
  for (uint32_t test = 0; test < 200000; ++test) {
    DodgeManager m{};
    for (size_t i = 0; i < sizeof m.b; i += 8) put(m.b + i, next());
    put(m.b + 0x1cf4, next() & 3 ? std::bit_cast<float>(uint32_t(next() % 0x40400000)) : value());
    put(m.b + 0x1cf8, next() & 3 ? std::bit_cast<float>(uint32_t(next() % 0x40400000)) : value());
    put(m.b + 0x1d30, next() & 3 ? uint32_t(next() % 0x20) : uint32_t(9));
    m.b[0x1d94] = 1;                        // skips the 0x108de03 component lookup
    m.b[0x1d98] = (m.b[0x1d98] & ~4) | 2;   // skips the 0x2daf300 and component branches
    put(m.b + 0x1ce8, 0.0f);
    put(m.b + 0x1cfc, -1.0f);
    put(m.b + 0x1cf0, 0.0f);
    put(m.b + 0x1d88, 0.0f);
    put(m.b + 0x1d90, 0.0f);
    cc.cls = int(next() % 6);
    const void* cls = cc.cls ? oracle.exe.at(0xb000000 + uint32_t(cc.cls)) : nullptr;
    put(oracle.exe.at(0xb223c48), cls);
    float dt = next() & 7 ? std::bit_cast<float>(uint32_t(next() % 0x3e800000)) : value();
    if (!(next() & 7)) {  // the Swing threshold exactly
      dt = 0.0f;
      put(m.b + 0x1cf8, 0.0001f);
    }
    const DodgeCooldownState state{cc.cls == 1, cc.cls == 2 || cc.cls == 3, cc.cls == 4};
    DodgeManager port = m;
    DodgeManagerCooldown(port, dt, state);
    oracle.fn<Update>(0x108dde0)(&m, dt);
    ++checked;
    ++cc.cases;
    if (std::memcmp(port.b + 0x1cf4, m.b + 0x1cf4, 8) != 0 && failed++ < 8)
      std::printf("FAIL cooldown case%u class%d\n", test, cc.cls);
    float before;
    std::memcpy(&before, m.b + 0x1cf4, 4);
    if (get32(m.b + 0x1cf4) == 0 && get32(m.b + 0x1cf8) == 0) ++cc.cleared; else ++cc.kept;
    (void)before;
  }
  std::printf("cooldown: %llu cases, %llu cleared, %llu kept\n", (unsigned long long)cc.cases,
              (unsigned long long)cc.cleared, (unsigned long long)cc.kept);
}
// 0x108dde0's counter recovery block: the native update as cooldownCases runs it (its callees no-ops, the other timers set so their blocks skip, no cooldown
// running), the graph time 0x28cc750 answered from the case and the recovery time scale 0x108a940 recorded; +0x1cfc, +0x1d98 and the calls are compared.
struct RecoveryCase {
  float time;
  DodgeManager* manager;
  uint8_t cache[0x58]{}, graph;
  std::vector<uint32_t> log[2];
  uint64_t cases = 0, started = 0, waiting = 0, off = 0;
} rc;
MSABI float graphTime(void* graph, uint32_t layer) {
  need(graph == &rc.graph && layer == 0);
  rc.log[1].push_back(0x100);
  return rc.time;
}
MSABI void recoveryStart(void* mgr, uint8_t mode) {
  need(mgr == rc.manager);
  rc.log[1].push_back(mode);
}
struct RecoveryEnv final : DodgeRecoveryEnv {
  float GraphTime() override {
    rc.log[0].push_back(0x100);
    return rc.time;
  }
  void SetRecoveryMode(uint8_t mode) override { rc.log[0].push_back(mode); }
};
void recoveryCases(ts::Oracle& oracle, uint64_t& checked, uint64_t& failed) {
  oracle.exe.patch_jump(0x29ba530, reinterpret_cast<const void*>(isA));
  for (uint32_t f : {0x108cb90u, 0x108b1f0u, 0x108c620u, 0x108ceb0u})
    oracle.exe.patch_jump(f, reinterpret_cast<const void*>(noop));
  oracle.exe.patch_jump(0x28cc750, reinterpret_cast<const void*>(graphTime));
  oracle.exe.patch_jump(0x108a940, reinterpret_cast<const void*>(recoveryStart));
  put(rc.cache + 0x50, static_cast<void*>(&rc.graph));
  cc.cls = 0;
  put(oracle.exe.at(0xb223c48), static_cast<const void*>(nullptr));
  using Update = void (MSABI *)(void*, float);
  RecoveryEnv env;
  for (uint32_t test = 0; test < 300000; ++test) {
    DodgeManager m{};
    for (size_t i = 0; i < sizeof m.b; i += 8) put(m.b + i, next());
    put(m.b + 0x48, static_cast<void*>(rc.cache));
    m.b[0x1d94] = 1;                        // as cooldownCases
    m.b[0x1d98] = (m.b[0x1d98] & ~4) | 2;   // bit 0 (the recovery's chase mode) stays random
    for (const size_t off : {0x1ce8u, 0x1cf0u, 0x1cf4u, 0x1d88u, 0x1d90u}) put(m.b + off, 0.0f);
    const uint32_t kind = uint32_t(next() % 8);
    const float at = kind == 0 ? -1.0f : kind == 1 ? value() : kind == 2 ? 0.0f : std::bit_cast<float>(uint32_t(next() % 0x40000000));
    put(m.b + 0x1cfc, at);
    const uint32_t tk = uint32_t(next() % 8);
    rc.time = tk == 0 ? at : tk == 1 ? value() : tk == 2 ? std::nextafter(at, 1e30f) : tk == 3 ? std::nextafter(at, -1e30f)
                                                                                  : std::bit_cast<float>(uint32_t(next() % 0x40000000));
    const float dt = std::bit_cast<float>(uint32_t(next() % 0x3e800000));
    DodgeManager port = m;
    rc.log[0].clear(), rc.log[1].clear();
    DodgeManagerRecovery(port, env);
    rc.manager = &m;
    oracle.fn<Update>(0x108dde0)(&m, dt);
    ++checked, ++rc.cases;
    if ((std::memcmp(port.b + 0x1cfc, m.b + 0x1cfc, 4) != 0 || port.b[0x1d98] != m.b[0x1d98] || rc.log[0] != rc.log[1]) && failed++ < 8)
      std::printf("FAIL recovery case%u at %08x time %08x\n", test, std::bit_cast<uint32_t>(at), std::bit_cast<uint32_t>(rc.time));
    if (rc.log[1].size() == 2) ++rc.started; else if (rc.log[1].size() == 1) ++rc.waiting; else ++rc.off;
  }
  std::printf("recovery: %llu cases, %llu start the time scale, %llu wait for the clip, %llu without a recovery time\n", (unsigned long long)rc.cases,
              (unsigned long long)rc.started, (unsigned long long)rc.waiting, (unsigned long long)rc.off);
  for (const uint64_t n : {rc.started, rc.waiting, rc.off}) {
    ++checked;
    if (!n && ++failed) std::printf("FAIL recovery coverage\n");
  }
}
// HeroStateJump vf37 0x12de090 on a processor whose vf39 answers jumpType, its +0x430 direction and [+0xf0]+0x168 the
// manager; Start and the chain run native (with this file's boundary stubs) against the port's.
uint32_t jumpType;
MSABI uint32_t vf39(void*) { return jumpType; }
void jumpStartCases(ts::Oracle& oracle, uint64_t& checked, uint64_t& failed) {
  using Vf37 = void (MSABI *)(void*);
  oracle.exe.patch_jump(0x1088a70, reinterpret_cast<const void*>(decision));  // decisionCases ran it native
  void* vtable[40] = {};
  vtable[0x138 / 8] = reinterpret_cast<void*>(vf39);
  alignas(16) uint8_t proc[0x440]{};
  put(proc, static_cast<void*>(vtable));
  put(proc + 0xf0, static_cast<void*>(c.cache));
  put(c.cache + 0x168, static_cast<void*>(&c.manager));
  uint64_t starts = 0, chains = 0;
  for (uint32_t test = 0; test < 200000; ++test) {
    for (size_t i = 0; i < sizeof c.original.b; i += 8) put(c.original.b + i, next());
    put(c.original.b + 0x48, static_cast<void*>(c.cache));
    put(c.original.b + 0x10, static_cast<void*>(c.actorObject));
    put(c.original.b + 0xa58, uint32_t(next() % 17));
    put(c.original.b + 0x1d30, next() & 1 ? uint32_t(1 + next() % 100) : 0);
    c.isStart = true;
    c.isDecision = false;
    c.decision.mode = uint32_t(next() % 5);
    for (auto& flag : c.decision.flags) flag = uint8_t(next() & 1);
    c.recoveryTime = value();
    c.mutateNotify = false;
    jumpType = next() & 3 ? uint32_t(next() % 0x40) : 0;
    const Vec3 dir{value(), value(), value()};
    put(proc + 0x430, dir);
    const double now = std::bit_cast<double>(next());
    put(oracle.exe.at(0xc10e6e0), now);
    c.log[0].clear(); c.log[1].clear(); c.side = 0; c.manager = c.original;
    JumpProcDodgeStart(c.manager, now, jumpType, dir, env); c.expected = c.manager;
    c.side = 1; c.manager = c.original;
    oracle.fn<Vf37>(0x12de090)(proc);
    const bool same[] = {std::memcmp(&c.expected, &c.manager, sizeof c.manager) == 0, c.log[0] == c.log[1]};
    for (size_t field = 0; field < std::size(same); ++field) {
      ++checked;
      if (!same[field] && failed++ < 8) std::printf("FAIL JumpDodgeStart case%u comparison%zu\n", test, field);
    }
    if (jumpType) (get32(c.original.b + 0x1d30) ? chains : starts)++;
  }
  std::printf("jump dodge start: %llu starts, %llu chains\n", (unsigned long long)starts, (unsigned long long)chains);
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& oracle = ts::Oracle::get();
  uint8_t nativeDecision[12];
  std::memcpy(nativeDecision, oracle.exe.at(0x1088a70), sizeof nativeDecision);
  oracle.exe.patch_jump(0x2db0240, reinterpret_cast<const void*>(clearDebug));
  oracle.exe.patch_jump(0x107db10, reinterpret_cast<const void*>(config));
  oracle.exe.patch_jump(0x3294980, reinterpret_cast<const void*>(stopFx));
  oracle.exe.patch_jump(0x29ba730, reinterpret_cast<const void*>(actorId));
  oracle.exe.patch_jump(0x2a3eea0, reinterpret_cast<const void*>(sendEvent));
  oracle.exe.patch_jump(0x1085330, reinterpret_cast<const void*>(targetDirection));
  oracle.exe.patch_jump(0xfbb030, reinterpret_cast<const void*>(clearActor));
  oracle.exe.patch_jump(0xfb8ca0, reinterpret_cast<const void*>(setActor));
  oracle.exe.patch_jump(0x1088a70, reinterpret_cast<const void*>(decision));
  oracle.exe.patch_jump(0x103a810, reinterpret_cast<const void*>(notifyDirection));
  oracle.exe.patch_jump(0x108a410, reinterpret_cast<const void*>(immunity));
  oracle.exe.patch_jump(0x3256ed0, reinterpret_cast<const void*>(recoveryTime));
  oracle.exe.patch_jump(0x108a940, reinterpret_cast<const void*>(recoveryMode));
  oracle.exe.patch_jump(0x28a8970, reinterpret_cast<const void*>(resolveTarget));
  oracle.exe.patch_jump(0x145a610, reinterpret_cast<const void*>(notifyTarget));
  oracle.exe.patch_jump(0x1069280, reinterpret_cast<const void*>(selectorMode));
  oracle.exe.patch_jump(0x29bd860, reinterpret_cast<const void*>(findCooldown));
  oracle.exe.patch_jump(0x29bea20, reinterpret_cast<const void*>(findCooldown));
  oracle.exe.patch_jump(0x33834b0, reinterpret_cast<const void*>(hasCooldown));
  oracle.exe.patch_jump(0x3383ae0, reinterpret_cast<const void*>(removeCooldown));
  oracle.exe.patch_jump(0x3383690, reinterpret_cast<const void*>(setCooldown));
  put(c.cache + 0x80, static_cast<void*>(c.settings));
  using Continue = void (MSABI *)(void*);
  using Hint = Vec3* (MSABI *)(const void*, Vec3*);
  using Direction = Vec3* (MSABI *)(const void*, Vec3*, const Vec3*);
  using Start = void (MSABI *)(void*, uint32_t, uint32_t, const Vec3*, bool);
  uint64_t checked = 0, failed = 0;
  for (uint32_t test = 0; test < 200000; ++test) {
    c.isStart = false;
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
    c.isStart = true;
    put(c.original.b + 0x10, static_cast<void*>(c.actorObject));
    put(c.cache + 0x110, static_cast<void*>(&c.notify));
    c.hasSelector = next() & 1; c.hasCooldown = next() & 1; c.existingCooldown = next() & 1;
    c.selectorMode = next() & 1 ? 4 : int32_t(next());
    put(c.cache + 0x78, c.hasSelector ? static_cast<void*>(&c.selector) : nullptr);
    put(c.actorObject + 0x88, uint16_t(next() & 1));
    c.hasTransform = next() & 1;
    put(c.actorObject, c.hasTransform ? static_cast<void*>(c.actorTransform) : nullptr);
    put(c.actorTransform + 0x20, Vec3{value(),value(),value()});
    c.startConfig = {value(),value(),{value(),value(),value(),value(),value()}};
    put(c.config + 0x50, c.startConfig.airDodgeCooldown);
    put(c.config + 0xb0, c.startConfig.counterDamageImmunityTime);
    std::memcpy(c.config + 0xc8, c.startConfig.persistTimes, sizeof c.startConfig.persistTimes);
    c.decision.mode = uint32_t(next() & 1 ? next() % 5 : next());
    for (auto& flag : c.decision.flags) flag = uint8_t(next() & 1);
    c.mutateNotify = next() & 1; c.notifyMode = uint32_t(next() & 1 ? next() % 5 : next());
    c.recoveryTime = value();
    const uint32_t types[] = {0,9,0xd,0x11,0x12,0x20,0x24,0x25,0x26,0xffffffff};
    const uint32_t type = types[next() % std::size(types)], target = next() & 1 ? uint32_t(next()) : 0;
    const bool allow = next() & 1;
    const Vec3* pdir = next() & 1 ? &dir : nullptr;
    c.log[0].clear(); c.log[1].clear(); c.side = 0; c.manager = c.original;
    DodgeManagerStart(c.manager, now, type, target, pdir, allow, env); c.expected = c.manager;
    c.side = 1; c.manager = c.original;
    oracle.fn<Start>(0x1088d40)(&c.manager, type, target, pdir, allow);
    const bool sameStart[] = {std::memcmp(&c.expected, &c.manager, sizeof c.manager) == 0, c.log[0] == c.log[1]};
    for (size_t field = 0; field < std::size(sameStart); ++field) {
      ++checked;
      if (!sameStart[field] && failed++ < 8) {
        std::printf("FAIL Start case%u comparison%zu type%x mode%x\n", test, field, type, c.decision.mode);
        if (field == 0) for (size_t off = 0; off < sizeof c.manager.b; ++off)
          if (c.expected.b[off] != c.manager.b[off]) { std::printf("first byte+%zx port%02x native%02x\n",off,c.expected.b[off],c.manager.b[off]); break; }
      }
    }
  }
  decisionCases(oracle, nativeDecision, checked, failed);
  cooldownCases(oracle, checked, failed);
  jumpStartCases(oracle, checked, failed);
  recoveryCases(oracle, checked, failed);
  std::printf("dodge_manager_oracle: %llu checks/%llu mismatches; continues%llu fxStops%llu targetQueries%llu starts%llu directionNotifies%llu cooldowns%llu\n",
      (unsigned long long)checked, (unsigned long long)failed, (unsigned long long)c.continues,
      (unsigned long long)c.fxStops, (unsigned long long)c.targetQueries, (unsigned long long)c.starts,
      (unsigned long long)c.directionNotifies, (unsigned long long)c.cooldowns);
  return failed ? 1 : 0;
}

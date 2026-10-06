// Native DDL defaults against dirty objects: preserve padding, ordered string/allocator boundaries and selector.
#include "msm2/dodge_config.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
struct Context {
  alignas(16) uint8_t image[0x100], original[0x100], expected[0x100];
  uint8_t tokens[3], manager[0x50]{}, cache[0x88]{}, config[0x1410]{}, settings[8]{};
  const void* vt[14]{};
  const void* groundVt[14]{};
  size_t size;
  int side;
  uint64_t allocatorCalls = 0, clears = 0, sets = 0, queries = 0;
  std::vector<uint8_t> log[2];
  uint8_t typeCache[0x258]{}, typeMover[0x6e4]{}, stateToken, trackerToken;
  std::vector<uint32_t> typeLog[2];
  int typeModeCalls[2]{};
  bool isJump, isDodgeWall, hasTarget;
  int32_t modes[2];
} c;
void need(bool b) { if (!b) std::abort(); }
template<class T> void put(void* p, const T& v) { std::memcpy(p, &v, sizeof v); }
template<class T> void append(const T& v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  c.log[c.side].insert(c.log[c.side].end(), p, p + sizeof v);
}
void boundary(uint32_t kind) {
  append(kind);
  c.log[c.side].insert(c.log[c.side].end(), c.image, c.image + c.size);
}
struct Env final : DodgeConfigEnv {
  void* DefaultAllocator() override {
    boundary(0);
    if (c.side) ++c.allocatorCalls;
    return c.tokens + 2;
  }
  void ClearName(uint8_t* record, void* allocator) override {
    boundary(1);
    append(uint32_t(record - c.image));
    append(uint64_t(allocator));
    if (c.side) ++c.clears;
    std::memset(record, 0, 16);
  }
  void SetName(uint8_t* record, std::string_view name, uint32_t hash, void* allocator) override {
    boundary(2);
    append(uint32_t(record - c.image));
    append(uint64_t(allocator));
    append(uint32_t(name.size()));
    append(hash);
    c.log[c.side].insert(c.log[c.side].end(), name.begin(), name.end());
    if (c.side) ++c.sets;
    std::memset(record, 0, 16);
    put(record + 8, uint32_t(name.size()));
    put(record + 12, hash);
  }
} env;
struct TypeEnv final : DodgeTypeEnv {
  bool StateIsA(DodgeTypeState type) override {
    c.typeLog[c.side].push_back(type == DodgeTypeState::JumpBase ? 0 : 1);
    return type == DodgeTypeState::JumpBase ? c.isJump : c.isDodgeWall;
  }
  bool TrackerTarget() override { c.typeLog[c.side].push_back(2); return c.hasTarget; }
  int32_t TrackerMode() override {
    c.typeLog[c.side].push_back(3);
    const int call = c.typeModeCalls[c.side]++;
    need(call < 2);
    return c.modes[call];
  }
} typeEnv;
MSABI bool stateIsA(void* state, const void* type) {
  need(state == &c.stateToken);
  auto& exe = ts::Oracle::get().exe;
  if (type == exe.at(0xb245fb0)) return typeEnv.StateIsA(DodgeTypeState::JumpBase);
  need(type == exe.at(0xb244c70));
  return typeEnv.StateIsA(DodgeTypeState::DodgeToWall);
}
MSABI bool trackerTarget(void* tracker) { need(tracker == &c.trackerToken); return typeEnv.TrackerTarget(); }
MSABI int32_t trackerMode(void* tracker) { need(tracker == &c.trackerToken); return typeEnv.TrackerMode(); }
MSABI void* defaultAllocator() { return env.DefaultAllocator(); }
MSABI void clearName(uint8_t* record, void* allocator) { env.ClearName(record, allocator); }
MSABI void setName(uint8_t* record, const char* name, uint32_t length, uint32_t hash, void* allocator, void*) {
  env.SetName(record, {name, length}, hash, allocator);
}
MSABI void* config(void* settings) { need(settings == c.settings); ++c.queries; return c.config; }
MSABI bool otherConfigDefaults(void*) { return true; }
MSABI void timeScaleDefaults(void*) {}  // 0x1f223b0: HeroDodgeGround's DodgeTimeScale object, not modelled
uint64_t rng = 0x5bcc51ba5a8e731dull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
}  // namespace

int main() {
  auto& oracle = ts::Oracle::get();
  oracle.exe.patch_jump(0x30a47d0, reinterpret_cast<const void*>(defaultAllocator));
  oracle.exe.patch_jump(0x30c9170, reinterpret_cast<const void*>(clearName));
  oracle.exe.patch_jump(0x30c9440, reinterpret_cast<const void*>(setName));
  oracle.exe.patch_jump(0x107db10, reinterpret_cast<const void*>(config));
  oracle.exe.patch_jump(0x29ba530, reinterpret_cast<const void*>(stateIsA));
  oracle.exe.patch_jump(0xf310a0, reinterpret_cast<const void*>(trackerTarget));
  oracle.exe.patch_jump(0xf30360, reinterpret_cast<const void*>(trackerMode));
  c.vt[9] = oracle.exe.at(0x1f1d390);
  c.groundVt[9] = oracle.exe.at(0x1f1d370);
  oracle.exe.patch_jump(0x1f223b0, reinterpret_cast<const void*>(timeScaleDefaults));
  put(c.manager + 0x48, static_cast<void*>(c.cache));
  put(c.cache + 0x80, static_cast<void*>(c.settings));
  const uint32_t rvas[] = {0x1f1ee30, 0x1f1ec80, 0x1f1e1d0, 0x1f1eb00};
  const size_t sizes[] = {sizeof(DodgeEntry), sizeof(DodgeJumpEntry), sizeof(DodgeAirEntry), sizeof(DodgeGroundEntry)};
  uint64_t checked = 0, failed = 0;
  using Default = bool (MSABI *)(void*);
  using Select = void* (MSABI *)(void*, int32_t);
  using Hash = uint32_t (MSABI *)(const char*, uint32_t);
  using Type = int32_t (MSABI *)(void*, uint8_t, const void*, float, bool);
  // Run the original manager-numeric prefix through both PersistTimes virtual calls. Unrelated ConfigBase
  // and window defaults are boundaries; resume at its original epilogue before the unrelated entries.
  oracle.exe.patch_jump(0x2f3e570, reinterpret_cast<const void*>(otherConfigDefaults));
  oracle.exe.patch_jump(0x1f1e49f, oracle.exe.at(0x1f1eaae));
  const void* windowDefaults[14]{};
  const void* persistDefaults[14]{};
  for (auto& slot : windowDefaults) slot = reinterpret_cast<const void*>(otherConfigDefaults);
  for (auto& slot : persistDefaults) slot = reinterpret_cast<const void*>(otherConfigDefaults);
  persistDefaults[10] = oracle.exe.at(0x1f1ef30);
  const DodgeManagerConfig managerDefaults = DodgeManagerConfigDefaults();
  const DodgeCounterAway away = DodgeCounterAwayDefaults();
  const float expectedManager[] = {managerDefaults.start.airDodgeCooldown,
      managerDefaults.start.counterDamageImmunityTime, managerDefaults.recoveryCap,
      managerDefaults.start.persistTimes[0], managerDefaults.start.persistTimes[1],
      managerDefaults.start.persistTimes[2], managerDefaults.start.persistTimes[3],
      managerDefaults.start.persistTimes[4], away.maxDist, away.testDist, away.maxAngle};
  constexpr uint32_t managerOffsets[] = {0x50, 0xb0, 0xb4, 0xc8, 0xcc, 0xd0, 0xd4, 0xd8, 0x58, 0x5c, 0x60};
  for (uint32_t test = 0; test < 200000; ++test) {
    for (auto& byte : c.config) byte = uint8_t(next());
    put(c.config + 0x30, static_cast<const void*>(windowDefaults));
    put(c.config + 0xc0, static_cast<const void*>(persistDefaults));
    const bool result = oracle.fn<Default>(0x1f1e2f0)(c.config);
    ++checked;
    if (!result && failed++ < 8) std::printf("FAIL manager defaults return case%u\n", test);
    for (size_t i = 0; i < std::size(managerOffsets); ++i) {
      float native;
      std::memcpy(&native, c.config + managerOffsets[i], 4);
      ++checked;
      if (std::bit_cast<uint32_t>(native) != std::bit_cast<uint32_t>(expectedManager[i]) && failed++ < 8)
        std::printf("FAIL manager defaults case%u field%x\n", test, managerOffsets[i]);
    }
  }
  for (uint32_t test = 0; test < 200000; ++test) {
    for (size_t kind = 0; kind < 4; ++kind) {
      c.size = sizes[kind];
      for (auto& byte : c.original) byte = uint8_t(next());
      put(c.original, static_cast<const void*>(kind == 3 ? c.groundVt : c.vt));
      void* baseAlloc = next() & 1 ? c.tokens : nullptr;
      void* jumpAlloc = next() & 1 ? c.tokens + 1 : nullptr;
      if (kind == 3) {
        put(c.original + 0x80, baseAlloc);
      } else {
        put(c.original + 0xa8, baseAlloc);
        put(c.original + 0x90, jumpAlloc);
      }
      c.log[0].clear(); c.log[1].clear();
      c.side = 0;
      std::memcpy(c.image, c.original, sizeof c.image);
      bool port = kind == 0 ? DodgeBaseDefaults(*reinterpret_cast<DodgeEntry*>(c.image), env)
                : kind == 1 ? DodgeJumpDefaults(*reinterpret_cast<DodgeJumpEntry*>(c.image), env)
                : kind == 2 ? DodgeAirDefaults(*reinterpret_cast<DodgeAirEntry*>(c.image), env)
                            : DodgeGroundDefaults(*reinterpret_cast<DodgeGroundEntry*>(c.image), env);
      std::memcpy(c.expected, c.image, sizeof c.image);
      c.side = 1;
      std::memcpy(c.image, c.original, sizeof c.image);
      const bool native = oracle.fn<Default>(rvas[kind])(c.image);
      const bool same[] = {port == native, std::memcmp(c.expected, c.image, sizeof c.image) == 0,
                           c.log[0] == c.log[1]};
      for (size_t field = 0; field < 3; ++field) {
        ++checked;
        if (!same[field]) {
          if (failed++ < 8) std::printf("FAIL case%u kind%zu comparison%zu\n", test, kind, field);
        }
      }
    }
    const int32_t type = test < 96 ? int32_t(test) - 32 : std::bit_cast<int32_t>(uint32_t(next()));
    const auto* native = static_cast<uint8_t*>(oracle.fn<Select>(0x10862e0)(c.manager, type));
    ++checked;
    if (native - c.config != DodgeEntryOffset(type)) {
      if (failed++ < 8) std::printf("FAIL selector%08x\n", uint32_t(type));
    }
    const auto* ground = static_cast<uint8_t*>(oracle.fn<Select>(0x1086f00)(c.manager, type));
    ++checked;
    if ((ground ? uint32_t(ground - c.config) : 0) != DodgeGroundOffset(type)) {
      if (failed++ < 8) std::printf("FAIL ground selector%08x\n", uint32_t(type));
    }
    char name[65];
    const size_t length = next() % 65;
    for (size_t i = 0; i < length; ++i) name[i] = char(1 + next() % 126);
    name[length] = 0;
    ++checked;
    if (msm2::assets::NameHash({name, length}) != oracle.fn<Hash>(0x307b620)(name, 0xedb88320)) {
      if (failed++ < 8) std::printf("FAIL name length%zu\n", length);
    }
  }
  const uint32_t special[] = {0, 0x80000000, 1, 0x80000001, 0x3fc00000, 0x3fbfffff, 0x3fc00001,
                             0x7f800000, 0xff800000, 0x7fc01234, 0xffc12345, 0x7f801234};
  uint64_t typeCounts[0x31]{};
  put(c.manager + 0x48, static_cast<void*>(c.typeCache));
  put(c.typeCache + 0xf8, static_cast<void*>(c.typeMover));
  for (uint32_t test = 0; test < 200000; ++test) {
    auto value = [&] {
      const uint32_t bits = test < 4096 || (next() & 1) ? special[next() % std::size(special)] : uint32_t(next());
      return std::bit_cast<float>(bits);
    };
    const DodgeTypeInput in{value(), value(), value(), uint8_t((next() & 7) ? 0 : 1 + next() % 255),
                           bool(next() & 1), bool(next() & 1), bool(next() & 1)};
    c.isJump = next() & 1; c.isDodgeWall = next() & 1; c.hasTarget = next() & 1;
    for (auto& mode : c.modes) mode = int32_t(next() % 5) - 1;
    put(oracle.exe.at(0xb223c48), in.hasStateClass ? static_cast<void*>(&c.stateToken) : nullptr);
    put(c.typeCache + 0x250, in.hasTracker ? static_cast<void*>(&c.trackerToken) : nullptr);
    put(c.typeMover + 0x6dc, in.contactTime);
    put(c.typeMover + 0x6e0, in.heightAbove);
    c.typeLog[0].clear(); c.typeLog[1].clear(); c.typeModeCalls[0] = c.typeModeCalls[1] = 0;
    c.side = 0;
    const int32_t port = DodgeType(in, typeEnv);
    c.side = 1;
    const int32_t native = oracle.fn<Type>(0x1087060)(c.manager, in.kind,
        reinterpret_cast<const void*>(uintptr_t(next())), in.stickMagnitude, in.targeted);
    const bool same[] = {port == native, c.typeLog[0] == c.typeLog[1]};
    for (size_t field = 0; field < std::size(same); ++field) {
      ++checked;
      if (!same[field] && failed++ < 8) std::printf("FAIL type case%u comparison%zu port%x native%x\n", test, field, port, native);
    }
    need(native >= 0 && native < int32_t(std::size(typeCounts)));
    ++typeCounts[native];
  }
  for (uint32_t type : {0x20u, 0x22u, 0x24u, 0x2bu, 0x2du, 0x2eu, 0x2fu, 0x30u}) {
    need(typeCounts[type] != 0);
    std::printf("dodge_type%02x: %llu calls\n", type, (unsigned long long)typeCounts[type]);
  }
  std::printf("dodge_config_oracle: %llu checks/%llu mismatches; allocator%llu clear%llu set%llu queries%llu\n",
      (unsigned long long)checked, (unsigned long long)failed, (unsigned long long)c.allocatorCalls,
      (unsigned long long)c.clears, (unsigned long long)c.sets, (unsigned long long)c.queries);
  return failed ? 1 : 0;
}

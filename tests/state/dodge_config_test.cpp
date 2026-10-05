// Installed HeroDodgeConfig numeric fields/name hashes versus recorded immutable AirDodge entries.
#include "msm2/dodge_config.h"
#include "recording.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  using namespace msm2::state;
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const DodgeConfig config = LoadDodgeConfig(archives);
  ts::Checker check{"state_dodge_config"};
  uint64_t entries = 0, missing = 0, kinds[3]{};
  const std::set<std::string> hooks = {"AirDodgeLocal_vf25", "AirDodgeLocal_vf27", "AirDodgeLocal_vf56", "AirDodge_vf30"};
  // Only reflected members: allocator/string pointers, DDL presence masks and padding vary by instance.
  constexpr std::pair<size_t, size_t> ranges[] = {
      {0x08, 1}, {0x0c, 0x0e}, {0x40, 0x34}, {0x80, 8}, {0x88, 4}, {0x98, 0x0a}, {0xb8, 8}, {0xc0, 0x14}};
  for (const auto& session : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(session, hooks);
    for (const auto& name : hooks) {
      const auto* hook = rec.hook_by_name(name);
      if (!hook) continue;
      uint16_t id = 0xffff;
      for (const auto& def : hook->dumps) if (def.phase == 0 && def.label == "entry") id = def.id;
      if (id == 0xffff) {
        const auto calls = rec.calls(name);
        missing += calls.size();
        if (!calls.empty()) check.eq_u32(0, 1, "recorded config entry dump", calls.front().frame);
        continue;
      }
      for (const auto& call : rec.calls(name)) {
        const ts::Dump* dump = nullptr;
        for (const auto& d : call.pre->dumps) if (d.id == id) dump = &d;
        if (!dump || !dump->ok || dump->data.size() != sizeof(DodgeAirEntry)) {
          ++missing;
          check.eq_u32(0, 1, "readable config entry", call.frame);
          continue;
        }
        const uint32_t hash = ts::at<uint32_t>(dump->data, 0xbc);
        size_t selected = config.air.size();
        for (size_t i = 0; i < config.air.size(); ++i) {
          uint32_t candidate;
          std::memcpy(&candidate, config.air[i].animName + 12, 4);
          if (hash == candidate) selected = i;
        }
        check.eq_u32(selected < config.air.size(), 1, "native AirDodge entry name", call.frame);
        if (selected == config.air.size()) continue;
        ++entries; ++kinds[selected];
        const auto* bytes = reinterpret_cast<const uint8_t*>(&config.air[selected]);
        for (const auto [offset, length] : ranges)
          check.eq_bytes({bytes + offset, length}, dump->data.subspan(offset, length), "installed dodge config", call.frame);
      }
    }
  }
  std::printf("entries%llu fromAir%llu strafe%llu away%llu missingSchema%llu\n",
      (unsigned long long)entries, (unsigned long long)kinds[0], (unsigned long long)kinds[1],
      (unsigned long long)kinds[2], (unsigned long long)missing);
  // A session without AirDodge entries has no checks: report() then fails it as uncovered, not as a mismatch.
  return check.report();
}

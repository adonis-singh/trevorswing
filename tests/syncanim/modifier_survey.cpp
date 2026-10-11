// Which moves of Peter's WAM graph name an anchor modifier: every WAMActionNodeDef's HeroStateType (def +0x258, its type info +0x260) with its
// anchor modifier flag (+0xaf) and object (+0xb8, the type hash at its +8), as HostMeleeSynced::AnchorModifierType reads them.
// Fails when a move names a modifier type the port does not cover (SAAMFixedDistance 0xdfd5e633 is the only one in the install: the two CarryUp actions;
// the Finisher* and Stealth* actions author no HeroStateType, so no kill move has a modifier).
// Usage: syncanim_modifier_survey <wam_peter.twam>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>

#include "msm2/melee_transition.h"
#include "msm2/wam_graph.h"

namespace {
template <class T> T Get(const void* p, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
  return v;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  std::ifstream f(argv[1], std::ios::binary);
  std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  msm2::wam::Graph g(std::move(file), 0x8e4a3f4bea4223ddull);
  std::map<std::string, int> count;
  int unported = 0;
  for (const auto& n : g.nodes) {
    if (n.cls != msm2::wam::Crc32Name("WAMActionNodeDef")) continue;
    const char* np = Get<const char*>(n.def, 0x28);
    const std::string_view name(np ? np : "(unnamed)", np ? Get<uint32_t>(n.def, 0x30) : 9);
    const uint8_t* hst = Get<const uint8_t*>(n.def, 0x258);
    const uint8_t* info = Get<const uint8_t*>(n.def, 0x260);
    if (!hst) {
      std::printf("%-48s no HeroStateType\n", std::string(name).c_str());
      continue;
    }
    const uint32_t type = info ? Get<uint32_t>(info, 8) : 0;
    const bool synced = type == msm2::state::kWamStateSynced;
    const uint8_t flag = synced ? hst[0xaf] : 0;
    const uint8_t* mod = synced ? Get<const uint8_t*>(hst, 0xb8) : nullptr;
    const uint32_t modType = mod ? Get<uint32_t>(mod, 8) : 0;
    char key[64];
    std::snprintf(key, sizeof key, "state %08x flag %u modifier %08x", type, flag, modType);
    count[key]++;
    if (modType != 0 && modType != 0xdfd5e633) unported++;
    if (flag || mod) {
      const uint8_t* cfg = synced ? Get<const uint8_t*>(hst, 0xb0) : nullptr;  // the config object AddAnchorModifier copies its distances from
      std::printf("%-48s state %08x +0xaf %u +0xb8 %p modifier type %08x, config %p: +0x28 %g +0x2c %g\n", std::string(name).c_str(), type, flag, (const void*)mod, modType,
                  (const void*)cfg, cfg ? Get<float>(cfg, 0x28) : 0.0f, cfg ? Get<float>(cfg, 0x2c) : 0.0f);
    }
  }
  for (const auto& [k, v] : count) std::printf("%4d  %s\n", v, k.c_str());
  std::printf("%d moves name a modifier the port does not cover\n", unported);
  return unported != 0;
}

// BehaviorBotReactGraph's wall-hit check 0x4b2810 (msm2/wall_hit.h), from the disassembly.
#include "msm2/wall_hit.h"

#include <cstring>

namespace msm2::botstate {
namespace {
template <class T> T At(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
constexpr uint32_t kWebbedClass = 0xb87a000, kEntityClassA = 0xbae9a10, kEntityClassB = 0xc1edfb0, kEntityClassC = 0xae988a0;
}  // namespace

bool WallHitCheck(const uint8_t* b, bool checkEntity, WallHitEnv& e) {
  const uint8_t* finder = e.ComponentFromHandle(At<uint32_t>(b, 0x64));
  if (!finder) return false;
  const float left = At<float>(b, 0x3b8), delay = At<float>(b, 0x3b4);
  if (!(left < 0.0f || left > 0.0f)) return false;  // vucomiss 0, left; je: equal or unordered
  if (!(0.0f >= delay)) return false;               // vcomiss 0, delay; jb: below or unordered
  const uint8_t* cfg = e.HitReactConfig();
  const uint8_t* wam = e.ComponentFromHandle(At<uint32_t>(b, 0x70));
  bool webbed = wam && ((wam[0x10c] | wam[0x108]) & 1);
  const uint64_t actor = e.ActorFromHandle(At<uint32_t>(b, 0x48));
  const uint64_t status = e.FindComponent(actor, kWebbedClass);
  const bool wallTypes = (b[0x3b2] && b[0x3b0]) || b[0x3b1];
  webbed = webbed || (b[0x498] & 1);
  const bool effect = status && e.WebbedActive(status);
  const bool webbedKind = (b[0x34] == 0xc || b[0x34] == 0x1f) && (webbed || effect);
  uint32_t mask;
  if (wallTypes && (webbed || effect) && (cfg[0x88] || At<uint32_t>(b, 0x328) == 0x18)) mask = 0xe1;
  else if (b[0x3b1]) mask = 0x1f;
  else mask = b[0x3b0] ? 0xf : 0;
  const uint8_t* feature = e.FinderFeature(finder, cfg[0x89] ? mask : mask & 0xffffffe7u, webbedKind, At<float>(cfg, 0x8c), At<float>(cfg, 0x90));
  if (!feature) return false;
  if (checkEntity) {
    if (const uint64_t entity = e.ActorFromHandle(At<uint32_t>(feature, 0x24))) {
      const uint64_t a = e.FindComponent(entity, kEntityClassA);
      const uint64_t c = e.FindComponent(entity, kEntityClassB);
      if (a || c) {
        const uint64_t gate = e.FindComponent(entity, kEntityClassC);
        if (!gate || e.ComponentData(gate)[0x48]) return false;
      }
    }
  }
  const uint32_t kind = At<uint32_t>(feature, 0x34);
  if (kind - 5 <= 2 && e.WallStick(feature)) return true;
  if (kind == 4 && e.WallKind4(feature)) return true;
  if (b[0x3b1] && kind <= 4 && e.WallHeavy(feature)) return true;
  if (b[0x3b0] && kind <= 3) return e.WallLight(feature);
  return false;
}

}  // namespace msm2::botstate

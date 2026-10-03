#include "msm2/dodge_manager.h"
#include <cstring>

namespace msm2::state {
namespace {
template<class T> T get(const DodgeManager& m, size_t off) {
  T value;
  std::memcpy(&value, m.b + off, sizeof value);
  return value;
}
template<class T> void set(DodgeManager& m, size_t off, T value) { std::memcpy(m.b + off, &value, sizeof value); }
}  // namespace

void DodgeManagerContinue(DodgeManager& m, double now, DodgeManagerEnv& env) {
  if (get<uint32_t>(m, 0x1d30) == 0) return;
  if (get<uint32_t>(m, 0x1d34) >= 2) set(m, 0x1d08, now);
  set<uint64_t>(m, 0x1d30, 0);
  set<uint32_t>(m, 0x1ce8, 0);
  env.ClearDebugValue();
  m.b[0x1d97] &= 0x3f;
  m.b[0x1d98] &= 0xfe;
  set(m, 0x1cfc, -1.0f);
  const float cap = env.RecoveryCap();
  if (!(0.0f > cap)) {
    for (uint32_t i = 0; i < get<uint32_t>(m, 0x1ce0); ++i) {
      const size_t off = 0x1aec + 16u * i;
      set(m, off, float(fmin_sse(sf(get<float>(m, off)), sf(cap))));
    }
  }
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i) {
    const size_t off = 0xe4 + 0xa0u * i;
    const uint32_t flags = get<uint32_t>(m, off);
    if (flags & 1) set(m, off, (flags & ~1u) | 0x100000u);
  }
  if (env.HasFx()) env.StopFx(0x81887476);
  const uint32_t actor = env.ActorId();
  env.SendEndEvent(actor);
  set(m, 0x1cf0, 0.001f);
}

Vec3 DodgeManagerDirectionHint(const DodgeManager& m) { return get<Vec3>(m, 0x1d3c); }

Vec3 DodgeManagerDirection(const DodgeManager& m, const Vec3& dir, DodgeManagerEnv& env) {
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i) {
    const size_t off = 0x58 + 0xa0u * i;
    if ((get<uint32_t>(m, off + 0x88) & 0x2000000) && (get<uint32_t>(m, off + 0x8c) & 8))
      return env.TargetDirection({m.b + off, 0xa0}, dir, get<float>(m, off + 0x68));
  }
  return dir;
}
}  // namespace msm2::state

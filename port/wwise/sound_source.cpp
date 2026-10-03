#include "msm2/sound_source.h"
#include "tse/simd.h"

namespace msm2::audio {
namespace {
uint32_t Find(const SoundSource& s, uint32_t hash) {
  // 0x308e220 returns the first matching hash in native insertion order.
  for (uint32_t i = 0; i < s.count; ++i)
    if (s.parameters[i].hash == hash) return i;
  return s.count;
}
}
void SetParameter(SoundSource& s, uint32_t hash, float value, const char* name,
                  const char* context, float time, uint32_t curve, SourceParameterEnv& env) {
  if (!env.OnDirectThread()) {
    env.QueueSet(s.component, hash, value, name, context, time, curve);
    return;
  }
  const uint32_t index = Find(s, hash);
  if (index != s.count) {
    auto& p = s.parameters[index];
    // Native UCOMISS/JNE: unordered values suppress a write too, when already active.
    if (simd::comi_ss(simd::set_ss(value), simd::set_ss(p.value)).zf && (p.flags & 1)) return;
    p.flags |= 1;
    p.value = value;
    for (uint32_t i = 0; i < s.sources.size(); ++i)
      env.SetSource(s.sources[i], p.hash, value, p.name, context, time, curve);
    return;
  }
  if (s.count >= s.parameters.size()) {
    env.CapacityExceeded(s.owner, name, uint32_t(s.parameters.size()));
    return;
  }
  auto& p = s.parameters[s.count++];
  p.hash = hash;
  p.value = value;
  p.flags = 1;
  p.name = "Final-Build Game Parameter";  // native string0x812d3a8; reserved+0xc stays untouched
  for (uint32_t i = 0; i < s.sources.size(); ++i)
    env.SetSource(s.sources[i], hash, value, name, context, time, curve);
}
void ResetParameter(SoundSource& s, uint32_t hash, const char* name,
                    const char* context, float time, uint32_t curve, SourceParameterEnv& env) {
  if (!env.OnDirectThread()) {
    env.QueueReset(s.component, hash, name, context, time, curve);
    return;
  }
  const uint32_t index = Find(s, hash);
  if (index == s.count || !(s.parameters[index].flags & 1)) return;
  s.parameters[index].flags &= ~1u;
  for (uint32_t i = 0; i < s.sources.size(); ++i)
    env.ResetSource(s.sources[i], hash, name, context, time, curve);
}
}  // namespace msm2::audio

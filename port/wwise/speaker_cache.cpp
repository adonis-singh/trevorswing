// Native4dc4ac0/4dc7bf0 and cache creation4dc2990/4dc2fb0; pool0 memory and critical sections are caller-owned.
#include "msm2/wwise_panner.h"
#include <bit>
#include <cstring>
#include <stdexcept>

namespace msm2::wwise {
namespace {
struct Lock {
  SpeakerCacheEnv& env;
  SpeakerCacheKind kind;
  Lock(SpeakerCacheEnv& e, SpeakerCacheKind k) : env(e), kind(k) { env.Lock(kind); }
  ~Lock() { env.Unlock(kind); }
};
uint32_t Capacity(uint32_t prior) { return prior + (prior ? prior + prior / 2 : 1); }
template<class Entry> void Validate(const SpeakerCacheBuffer<Entry>& cache) {
  if (cache.count > cache.capacity || (cache.capacity && !cache.data))
    throw std::invalid_argument("invalid native speaker cache storage");
}
void MoveSamples(SpreadSampleBuffer& dest, SpreadSampleBuffer& source, SpeakerCacheEnv& env) {
  //4dc9dd0 frees the old destination then clears the source's16 bytes after the move.
  if (dest.data) {
    dest.count = 0;
    env.Free(dest.data);
    dest.data = nullptr;
    dest.capacity = 0;
  }
  dest = source;
  source = {};
}
bool GrowPairs(SpeakerCacheBuffer<SpeakerPairEntry>& cache, SpeakerCacheEnv& env) {
  const uint32_t capacity = Capacity(cache.capacity);
  auto* data = static_cast<SpeakerPairEntry*>(env.ReallocateUnaligned(cache.data, uint64_t(capacity) * sizeof(SpeakerPairEntry)));
  if (!data) return false;
  cache.data = data;
  cache.capacity = capacity;
  return true;
}
bool GrowSpreads(SpeakerCacheBuffer<SpeakerSpreadEntry>& cache, SpeakerCacheEnv& env) {
  const uint32_t capacity = Capacity(cache.capacity);
  auto* data = static_cast<SpeakerSpreadEntry*>(env.Allocate(uint64_t(capacity) * sizeof(SpeakerSpreadEntry)));
  if (!data) return false;
  if (cache.data && cache.data != data) {
    for (uint32_t i = 0; i < cache.count; ++i) {
      data[i].samples = {};
      data[i].key = cache.data[i].key;
      MoveSamples(data[i].samples, cache.data[i].samples, env);
    }
    env.Free(cache.data);
  }
  cache.data = data;
  cache.capacity = capacity;
  return true;
}
}
std::span<const PanVector> GetHorizontalPairs(SpeakerCacheState& state, uint32_t config, SpeakerCacheEnv& env) {
  constexpr uint32_t masks[] = {3,7,0x603,0x607,0x633,0x637};
  const uint32_t channels = config & 255, mask = config >> 12;
  bool validMask = false;
  for (const auto m : masks) validMask |= m == mask;
  if ((config & 0xf00) != 0x100 || channels < 2 || channels > 7 || !validMask || std::popcount(mask) != channels)
    throw std::invalid_argument("unsupported horizontal cache layout");
  Validate(state.pairs);
  Lock lock(env, SpeakerCacheKind::Pairs);
  auto& cache = state.pairs;
  const uint32_t count = channels < 4 ? channels + 2 : channels;
  for (uint32_t i = 0; i < cache.count; ++i)
    if (cache.data[i].config == config)
      return cache.data[i].data ? std::span<const PanVector>(cache.data[i].data, count) : std::span<const PanVector>{};
  if (cache.count >= cache.capacity && !GrowPairs(cache, env)) return {};
  if (cache.count >= cache.capacity) return {};
  auto& entry = cache.data[cache.count++];
  entry.config = config;
  entry.data = nullptr;
  entry.data = static_cast<PanVector*>(env.Allocate(uint64_t(count) * sizeof(PanVector)));
  if (entry.data) {
    BuildHorizontalPairs(channels, state.angles, std::span(entry.data, count));
    return {entry.data, count};
  }
  // Newly appended failed entry is the last one; native rollback leaves its unused bytes intact.
  --cache.count;
  return {};
}
std::span<const PanVector> GetSpreadSamples(SpeakerCacheState& state, uint32_t channels, bool threeDimensional, SpeakerCacheEnv& env) {
  if (channels < 1 || channels > 7) throw std::invalid_argument("unsupported spread cache channels");
  Validate(state.spreads);
  Lock lock(env, SpeakerCacheKind::Spread);
  auto& cache = state.spreads;
  const uint32_t key = channels | (threeDimensional ? 0x80000000u : 0);
  for (uint32_t i = 0; i < cache.count; ++i)
    if (cache.data[i].key == key) return {cache.data[i].samples.data, cache.data[i].samples.count};
  if (cache.count >= cache.capacity && !GrowSpreads(cache, env)) return {};
  if (cache.count >= cache.capacity) return {};
  auto& entry = cache.data[cache.count++];
  entry.key = key;
  entry.samples = {};
  if (BuildSpreadSamples(channels, threeDimensional, state.density, entry.samples, env) == 1)
    return {entry.samples.data, entry.samples.count};
  --cache.count;
  return {};
}
}  // namespace msm2::wwise

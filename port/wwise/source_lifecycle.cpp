// Native SoundSource locator acquisition2d360f0 and cache init/remove2d36320/2d361f0/2d38220.
#include "msm2/sound_source.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace msm2::audio {
namespace {
std::array<char, 64> Context(const char* ownerName, const char* operation) {
  //3082180 concatenates until the first null argument and truncates to63 bytes+NUL.
  std::array<char, 64> out{};
  size_t at = 0;
  const char* pieces[] = {" SoundSourceComponent on ", ownerName, " - ", operation};
  for (const char* piece : pieces) {
    if (!piece) break;
    const size_t count = std::min(std::strlen(piece), out.size() - at - 1);
    std::memcpy(out.data() + at, piece, count);
    at += count;
  }
  return out;
}
void Validate(const SoundSource& source) {
  if (source.count > source.parameters.size() || source.switchCount > source.switches.size())
    throw std::invalid_argument("invalid source cache count");
}
}
uint32_t AcquireLocator(SourceLocators& state, uint32_t locator, SourceLocatorEnv& env) {
  if (state.entries.size() < 16 || state.count > 16) throw std::invalid_argument("invalid source locator storage");
  for (uint32_t i = 0; i < state.count; ++i)
    if (state.entries[i].locator == locator) return state.entries[i].source;
  if (state.count >= 16) return 0x8001;
  const uint32_t index = state.count++;
  auto& entry = state.entries[index];
  env.CreateSource(entry.source);
  entry.locator = locator;
  env.InitializeSwitches(entry.source);
  env.InitializeParameters(entry.source);
  return state.entries[index].source;
}
void InitializeCachedSwitches(const SoundSource& source, uint32_t handle, const char* ownerName, SourceSwitchEnv& env) {
  Validate(source);
  const auto context = Context(ownerName, "Applying Switch Groups");
  for (const auto& entry : source.switches.first(source.switchCount))
    env.SetSwitchSource(handle, entry.group, entry.value, entry.name, reinterpret_cast<const char*>(entry.data.data()), context.data());
}
void InitializeCachedParameters(const SoundSource& source, uint32_t handle, const char* ownerName, SourceParameterEnv& env) {
  Validate(source);
  const auto context = Context(ownerName, "Applying Game Parameters");
  for (const auto& entry : source.parameters.first(source.count))
    env.SetSource(handle, entry.hash, entry.value, entry.name, context.data(), 0, 0);
}
void ClearCachedSwitches(const SoundSource& source, uint32_t handle, const char* ownerName, SourceSwitchEnv& env) {
  Validate(source);
  const auto context = Context(ownerName, "Removing Switch Groups");
  for (const auto& entry : source.switches.first(source.switchCount))
    env.SetSwitchSource(handle, entry.group, 0, entry.name, "0", context.data());
}
}  // namespace msm2::audio

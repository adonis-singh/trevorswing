#include "msm2/wwise_panner.h"
#include "msm2/wwise_position.h"
#include "msm2/wwise_matrix.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <stdexcept>

#include "../../engine/src/core/lifted/crt.h"
#include "tse/simd.h"

namespace msm2::wwise {
namespace speaker {
#include "../../engine/src/core/lifted/runtime.h"
// Return identities and the native literal image-base bit pattern, never a mapped executable dependency.
uint64_t G(uint64_t rva) { return 0x140000000ull + rva; }
[[noreturn]] void unsupportedPanner() { throw std::invalid_argument("unsupported ambisonic/height speaker path"); }

// Native channel rings aaaeb90/aaaec70 and source-direction rows8c1c4e0 used by4dc1d90.
#include "speaker_tables.inc"
struct SpreadRecord { const PanVector* data; uint32_t count, reserved; };
struct Context {
  SpeakerPanEnv& env;
  const void* device;
  std::array<SpreadRecord, 14> spread{};
};
thread_local Context* active = nullptr;
uint64_t speakerCache(uint64_t device, uint32_t config) {
  if (reinterpret_cast<const void*>(device) != active->device) throw std::logic_error("speaker device identity differs");
  const auto pairs = active->env.HorizontalPairs(config);
  if (pairs.empty()) return 0;
  const uint32_t count = config & 255, expected = count < 4 ? count + 2 : count;
  if (count < 2 || count > 7 || pairs.size() < expected) throw std::invalid_argument("invalid horizontal pair cache");
  return reinterpret_cast<uint64_t>(pairs.data());
}
uint64_t spreadCache(uint64_t device, uint32_t channels, uint8_t threeDimensional) {
  if (reinterpret_cast<const void*>(device) != active->device) throw std::logic_error("spread device identity differs");
  const auto samples = active->env.SpreadSamples(channels, threeDimensional != 0);
  if (samples.empty()) return 0;
  if (channels < 1 || channels > 7 || samples.size() % 4 || samples.size() > 256)
    throw std::invalid_argument("invalid spread sample cache");
  auto& entry = active->spread[channels - 1 + (threeDimensional ? 7 : 0)];
  entry = {samples.data(), uint32_t(samples.size()), 0};
  return reinterpret_cast<uint64_t>(&entry);
}
std::array<float, 3> direction(uint64_t p) {
  std::array<float, 3> out;
  std::memcpy(out.data(), reinterpret_cast<const void*>(p), sizeof out);
  return out;
}
void panPairs(LiftCpu& cpu) {
  const auto& g = cpu.g;
  const auto n = uint32_t(g[2]);
  const auto edges = std::span(reinterpret_cast<const SpeakerEdge*>(rd<uint64_t>(g[4] + 0x20)), size_t(n) + 1);
  size_t channels = 0;
  for (const auto& edge : edges) channels = std::max(channels, size_t(edge.channel) + 1);
  PanDirection(std::span(reinterpret_cast<const PanVector*>(g[1]), n), edges, direction(g[8]),
               lane0(cpu.x[3]), std::span(reinterpret_cast<float*>(rd<uint64_t>(g[4] + 0x28)), channels));
}
void panDefault(LiftCpu& cpu) {
  const auto& g = cpu.g;
  DefaultMatrix(uint32_t(g[1]), uint32_t(g[2]),
                std::span(reinterpret_cast<float*>(g[8]), MatrixSize(uint32_t(g[1]), uint32_t(g[2]))));
}
void panBasis(LiftCpu& cpu) {
  const auto basis = DirectionBasis(direction(cpu.g[1]));
  std::memcpy(reinterpret_cast<void*>(cpu.g[2]), basis.data(), sizeof basis);
}
void panTransform(LiftCpu& cpu) {
  const auto& g = cpu.g;
  TransformDirections(std::span(reinterpret_cast<const PanVector*>(g[1]), uint32_t(g[2])), direction(g[8] + 0x18),
                      std::span(reinterpret_cast<PanVector*>(g[9]), uint32_t(g[2])));
}
void panZero(LiftCpu& cpu) {
  const auto& g = cpu.g;
  ZeroSpreadDirections(direction(g[2] + 0x18), std::span(reinterpret_cast<PanVector*>(g[8]), uint32_t(g[1])));
}
#include "speaker.inc"
}
void PanSpeakers(const SpatialFrame& frame, float center, float spread, float focus,
                 uint32_t inputConfig, uint32_t channelMask, uint32_t outputConfig,
                 bool headphones, SpeakerPanEnv& env, std::span<float> matrix) {
  const auto valid = [](uint32_t config,bool output) {
    const uint32_t mask = config >> 12;
    return (config & 0xf00) == 0x100 && std::popcount(mask) == (config & 255) &&
           std::find(std::begin(speaker::kHorizontalMasks), std::end(speaker::kHorizontalMasks),
                     mask&~(output?8u:0u)) != std::end(speaker::kHorizontalMasks);
  };
  if (!valid(inputConfig,false) || !valid(outputConfig,true) || matrix.size() < MatrixSize(inputConfig, outputConfig))
    throw std::invalid_argument("unsupported speaker matrix domain");
  std::array<uint8_t, 0x34> device{};
  device[0x30] = uint8_t(headphones);
  speaker::Context context{env, device.data()};
  struct Scope {
    speaker::Context* prior;
    explicit Scope(speaker::Context* p) : prior(speaker::active) { speaker::active = p; }
    ~Scope() { speaker::active = prior; }
  } scope(&context);
  speaker::f4dc5690::speakerPan(const_cast<SpatialFrame*>(&frame), center, spread, focus, matrix.data(), inputConfig, channelMask,
                               outputConfig, device.data());
}
}  // namespace msm2::wwise

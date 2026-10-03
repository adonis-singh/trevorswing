#include "msm2/wwise_parameter.h"

#include <limits>

#include "tse/simd.h"

namespace msm2::wwise {
namespace {

// UCOMISS followed by JNE tests ZF only: an unordered comparison takes the equal/cache-hit branch too.
bool cacheEqual(float a, float b) {
  return simd::comi_ss(simd::set_ss(a), simd::set_ss(b)).zf;
}

float converted(ParameterBinding& binding, float input) {
  auto& cache = binding.cache;
  constexpr float empty = std::numeric_limits<float>::max();  // 0x53059c0
  float value = empty;
  if (cacheEqual(input, cache.inputs[0])) value = cache.values[0];
  else if (cacheEqual(input, cache.inputs[1])) value = cache.values[1];
  if (cacheEqual(value, empty)) {
    value = binding.table.Eval(input, cache.segment);
    cache.inputs[cache.next] = input;
    cache.values[cache.next] = value;
    cache.next ^= 1;
  }
  return value;
}

}  // namespace

bool ReadParameter(const ParameterNode& first, uint32_t property, uint32_t controlId, uint32_t accumulation,
                   float input, float& value, ParameterEnv& env) {
  bool found = false;
  const auto read = [&](const ParameterNode& node) {
    if ((!node.propertyMask || !(*node.propertyMask & (uint64_t{1} << (property & 63)))) &&
        !env.Contains(node, property)) return false;
    for (ParameterBinding* binding : node.bindings) {
      if (binding->controlId != controlId || binding->property != property) continue;
      found = true;
      const float next = converted(*binding, input);
      switch (accumulation) {
        case 0: value = next; return true;
        case 1: value = simd::add_ss(next, value); break;
        case 2: value = simd::cvtss_f32(simd::max_ss(simd::set_ss(value), simd::set_ss(next))); break;
      }
    }
    return false;
  };
  const ParameterNode* defaults = nullptr;
  for (const ParameterNode* node = &first; node; node = node->parent) {
    if (read(*node)) return true;
    if (!defaults) defaults = node->defaults;
  }
  for (const ParameterNode* node = defaults; node; node = node->defaults)
    if (read(*node)) return true;
  return found;
}

}  // namespace msm2::wwise

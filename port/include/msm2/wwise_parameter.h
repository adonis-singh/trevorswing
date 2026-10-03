// Wwise parameter hierarchy reader 0x4d77560: shared conversion bindings/caches, parent and default nodes.
#pragma once
#include <array>
#include <optional>
#include <span>

#include "msm2/wwise_curve.h"

namespace msm2::wwise {

// Native binding +0x28 cursor, +0x14 next cache slot, +0x30/+0x38 input/output pairs. Caller supplies its actual
// initialized cache state and retains it across queries; binding allocation/initialization is separate.
struct ParameterCache {
  uint32_t segment;
  uint8_t next;
  std::array<float, 2> inputs, values;
};
struct ParameterBinding {
  uint32_t controlId, property;  // native +0/+8, both must match the query
  const CurveTable& table;     // native +0x18
  ParameterCache cache;
};
struct ParameterNode {
  std::span<ParameterBinding*> bindings;  // native +0x48/+0x50; aliases retain shared cache/cursor state
  std::optional<uint64_t> propertyMask;   // native +0x58 -> u64, bit index wraps modulo64
  const ParameterNode* parent = nullptr;    // native +0x78
  const ParameterNode* defaults = nullptr;  // native +0x80
};
struct ParameterEnv {
  // Native embedded subscriber vf3, when the property mask is absent or its bit is clear.
  virtual bool Contains(const ParameterNode& node, uint32_t property) = 0;
};

// Accumulation0 replaces and returns on the first match;1 adds;2 takes native max. Other values preserve the
// output but still report a match, as the executable does. The first nonnull default chain follows all parents.
bool ReadParameter(const ParameterNode& node, uint32_t property, uint32_t controlId, uint32_t accumulation,
                   float input, float& value, ParameterEnv& env);

}  // namespace msm2::wwise

// Wwise parameter hierarchy reader 0x4d77560: shared conversion bindings/caches, parent and default nodes.
#pragma once
#include <array>
#include <optional>
#include <span>

#include "msm2/wwise_curve.h"

namespace msm2::wwise {

// Native node+58 allocation (40 bytes); the reader uses properties, subscriptions use the next word.
struct ParameterMasks {
  uint64_t properties,subscriptions,reserved10,reserved18;
  std::array<uint8_t,8> reserved20;
};
static_assert(sizeof(ParameterMasks)==0x28);
struct ParameterMaskEnv {
  //4cec980(pool2,size28); actual allocator/lifetime remains the caller's service.
  virtual ParameterMasks* Allocate() = 0;
  //4d8b600 ignores its incoming argument registers and invalidates all parameter subscribers.
  virtual void Invalidate() = 0;
};
//4d78670; retained pointers are returned unchanged, allocation failure remains null.
ParameterMasks* EnsureParameterMasks(ParameterMasks*& masks,ParameterMaskEnv& env);
//4d773c0 (properties) or4d77330 (subscriptions). Bit tests wrap modulo64; repeated bits do not notify.
bool AddParameterMask(ParameterMasks*& masks,bool subscription,uint32_t property,void* subscriber,
                      ParameterMaskEnv& env);
//4d77450: bulk OR of the properties mask; the native function emits no subscriber update.
void AddParameterMaskBits(ParameterMasks*& masks,uint64_t bits,ParameterMaskEnv& env);

struct ParameterSubscriber { ParameterSubscriber* next; };
struct ParameterSubscriberEntry { ParameterSubscriberEntry* next;ParameterSubscriber* subscribers; };
struct ParameterInvalidationState {
  std::span<ParameterSubscriberEntry*> buckets;
  uint32_t audioThread;
  uint8_t dirty;
};
struct ParameterInvalidationEnv {
  virtual uint32_t CurrentThread() = 0;  //native GetCurrentThreadId, matched against the actual audio thread
  virtual void Invalidate(ParameterSubscriber&) = 0;  //subscriber vf8; may mutate live links/header
};
//4d8b600: audio-thread calls set dirty; other callers immediately walk all current subscribers.
void InvalidateParameters(ParameterInvalidationState&,ParameterInvalidationEnv&);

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

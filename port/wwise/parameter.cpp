#include "msm2/wwise_parameter.h"

#include <limits>
#include <cstring>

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

ParameterMasks* EnsureParameterMasks(ParameterMasks*& masks,ParameterMaskEnv& env) {
  if(masks)return masks;
  auto* allocated=env.Allocate();
  if(allocated) {
    //Native initialization preserves the allocator's surrounding bytes, including unaligned stores at+21/+25.
    auto* bytes=reinterpret_cast<uint8_t*>(allocated);
    constexpr uint32_t zero32=0;constexpr uint16_t zero16=0;
    std::memcpy(bytes+0x21,&zero32,4);std::memcpy(bytes+0x25,&zero16,2);bytes[0x27]=0;
    allocated->properties=allocated->subscriptions=allocated->reserved10=allocated->reserved18=0;
    bytes[0x20]=0;
  }
  masks=allocated;
  return allocated;
}
bool AddParameterMask(ParameterMasks*& masks,bool subscription,uint32_t property,void* subscriber,
                      ParameterMaskEnv& env) {
  if(!EnsureParameterMasks(masks,env))return false;
  auto& word=subscription?masks->subscriptions:masks->properties;
  const uint64_t bit=uint64_t{1}<<(property&63);
  if(!(word&bit)) {
    word|=bit;
    if(subscriber)env.Invalidate();
  }
  return true;
}
void AddParameterMaskBits(ParameterMasks*& masks,uint64_t bits,ParameterMaskEnv& env) {
  if(EnsureParameterMasks(masks,env))masks->properties|=bits;
}

void InvalidateParameters(ParameterInvalidationState& state,ParameterInvalidationEnv& env) {
  if(env.CurrentThread()==state.audioThread) { state.dirty=1;return; }
  auto buckets=state.buckets;
  uint32_t index=0;
  while(index<buckets.size()) {
    auto* entry=buckets[index];
    while(entry) {
      if(auto* subscriber=entry->subscribers) {
        do {
          env.Invalidate(*subscriber);
          subscriber=subscriber->next;
        } while(subscriber);
        //Native reloads the bucket pointer/count after a nonempty subscriber chain; no reload for empty chains.
        buckets=state.buckets;
      }
      entry=entry->next;
    }
    ++index;
  }
}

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

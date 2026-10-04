// Native28f3a60 tag fingerprint and complete28d2b60 binding-refresh
// orchestration.
#include <array>
#include <cstring>
#include <stdexcept>

#include "msm2/animgraph.h"
#include "msm2/actor.h"
#include "msm2/qsort.h"
#include "tse/simd.h"

namespace msm2::animgraph {
namespace {
template <class T> T read(const void *source, size_t offset) {
  T value;
  std::memcpy(&value, static_cast<const uint8_t *>(source) + offset,
              sizeof value);
  return value;
}
template <class T> void write(void *target, size_t offset, T value) {
  std::memcpy(static_cast<uint8_t *>(target) + offset, &value, sizeof value);
}
uint32_t tagCrc(const uint8_t *bytes, uint32_t size) {
  // 307b020 / table83783d0: uncomplemented reflected CRC, native seed edb88320.
  uint32_t value = 0xedb88320;
  for (uint32_t j = 0; j != size; ++j) {
    value ^= bytes[j];
    for (uint32_t bit = 0; bit != 8; ++bit)
      value = (value >> 1) ^ ((value & 1) ? 0xedb88320 : 0);
  }
  return value;
}
BlendState blendState(const void *instance) {
  return {read<uint32_t>(instance, 4), read<float>(instance, 0x40c),
          read<float>(instance, 0x410), read<float>(instance, 0x414),
          read<float>(instance, 0x418)};
}
void storeBlend(void *instance, const BlendState &state) {
  write(instance, 0x40c, state.elapsed);
  write(instance, 0x414, state.seconds);
  write(instance, 4, state.flags);
  write(instance, 8, read<uint32_t>(instance, 8) | 1);
  write(instance, 0x418, state.inverse);
}
} // namespace

void StartBlendIn(BlendState &state, float seconds) {
  const auto comparison = simd::comi_ss(simd::set_ss(seconds), simd::set_ss(1e-4f));
  state.elapsed = 0.0f;
  state.seconds = comparison.cf && !comparison.pf ? 0.0f : seconds;
  state.flags = (state.flags & ~kBlendOut) | kBlendIn;
  state.inverse = !comparison.cf ? simd::div_ss(1.0f, seconds) : 0.0f;
}

void StartBlendOut(BlendState &state, float seconds, bool restart) {
  float elapsed = seconds;
  if (!(state.flags & kBlendIn)) {
    if (state.flags & kBlendOut)
      elapsed = simd::mul_ss(seconds, state.weight);
  } else if (restart) {
    //Native minss chooses its second operand when unordered.
    elapsed = simd::cvtss_f32(simd::min_ss(simd::set_ss(state.elapsed), simd::set_ss(seconds)));
  }
  state.elapsed = elapsed;
  const auto comparison = simd::comi_ss(simd::set_ss(seconds), simd::set_ss(1e-4f));
  state.seconds = comparison.cf && !comparison.pf ? 0.0f : seconds;
  state.flags = (state.flags & ~kBlendIn) | kBlendOut;
  state.inverse = !comparison.cf ? simd::div_ss(1.0f, seconds) : 0.0f;
}

void AdvanceBlend(BlendState &state, float delta) {
  if (state.flags & kBlendIn) {
    const float elapsed = simd::add_ss(state.elapsed, delta);
    const auto forward = simd::comi_ss(simd::set_ss(elapsed), simd::set_ss(state.seconds));
    state.weight = forward.cf ? simd::mul_ss(elapsed, state.inverse) : 1.0f;
    const auto reverse = simd::comi_ss(simd::set_ss(state.seconds), simd::set_ss(elapsed));
    state.elapsed = simd::cvtss_f32(simd::min_ss(simd::set_ss(state.seconds), simd::set_ss(elapsed)));
    if (reverse.cf || reverse.zf)
      state.flags &= ~kBlendIn;
    return;
  }
  if (state.flags & kBlendOut) {
    const float elapsed = simd::sub_ss(state.elapsed, delta);
    const auto comparison = simd::comi_ss(simd::set_ss(elapsed), simd::set_ss(0.0f));
    if (!comparison.cf && !comparison.zf) {
      state.weight = simd::mul_ss(elapsed, state.inverse);
      state.elapsed = elapsed;
      return;
    }
    state.elapsed = 0.0f;
    state.flags &= ~(kBlendOut | kActive);
  }
  state.weight = 0.0f;
}

void BindingEnv::BlendIn(void *instance, float seconds) {
  auto state = blendState(instance);
  StartBlendIn(state, seconds);
  storeBlend(instance, state);
}

void BindingEnv::BlendOut(void *instance, float seconds, bool restart) {
  auto state = blendState(instance);
  StartBlendOut(state, seconds, restart);
  storeBlend(instance, state);
}

void *LookupNativeInstance(const void *registry, uint32_t handle) {
  if (!handle || (handle & 0x80000000))
    return nullptr;
  const auto *table = read<const uint8_t *>(registry, 0x2a0);
  const auto *slot = table + size_t(handle & 0x3fff) * 16;
  return read<uint16_t>(slot, 0xa) == uint16_t(handle >> 14)
      ? read<void *>(slot, 0) : nullptr;
}

double InsertionEnv::Time(void *value) {
  return actor::Time(*static_cast<const actor::Actor *>(value), FallbackTime());
}

bool InsertionEnv::Admit(void *runtime, void *instance) {
  //28d1060/28d8c20: sorted 12-byte instance bindings admitted into the 16-byte runtime cache.
  const uint16_t count = read<uint16_t>(instance, 0x16);
  if (!count)
    return true;
  auto *graph = static_cast<uint8_t *>(runtime);
  auto *entry = read<uint8_t *>(instance, 0x28);
  auto *end = entry + size_t(count) * 12;
  auto *existing = read<uint8_t *>(graph, 0x20);
  auto *oldEnd = existing + size_t(read<uint16_t>(graph, 0x28)) * 16;
  auto *append = oldEnd;
  while (entry != end) {
    if (existing != oldEnd) {
      const uint32_t key = read<uint32_t>(existing, 0);
      if (key == read<uint32_t>(entry, 0)) {
        do {
          ++existing[6];
          entry += 12;
        } while (entry != end && read<uint32_t>(entry, 0) == key);
        existing += 16;
        continue;
      }
      if (key < read<uint32_t>(entry, 0)) {
        existing += 16;
        continue;
      }
    }
    const auto base = read<uint8_t *>(graph, 0x20);
    const uint32_t index = uint32_t((reinterpret_cast<uintptr_t>(append) -
                                    reinterpret_cast<uintptr_t>(base)) >> 4);
    if (index >= read<uint16_t>(graph, 0x2a))
      return false; //Native retains partial refcount/cache writes, without sorting or publishing the count.
    const uint8_t kind = entry[9];
    const auto *blob = read<const uint8_t *>(instance, 0x20);
    const auto *target = entry + 6;
    if (entry[8] & 1)
      target = blob + size_t(read<uint16_t>(target, 0)) * 4;
    const auto *value = blob + size_t(read<uint16_t>(target, 0) & 0x7fff) * 4;
    const uint32_t key = read<uint32_t>(entry, 0);
    write(append, 0, key);
    append[4] = kind;
    write(append, 5, uint16_t(0x100));
    if (kind <= 2) {
      write(append, 8, read<uint32_t>(value, 0));
      if (kind == 2)
        write(append, 0xc, read<uint32_t>(value, 4));
    }
    entry += 12;
    while (entry != end && read<uint32_t>(entry, 0) == key) {
      ++append[6];
      entry += 12;
    }
    append += 16;
  }
  auto *base = read<uint8_t *>(graph, 0x20);
  const uint32_t size = uint32_t((reinterpret_cast<uintptr_t>(append) -
                                 reinterpret_cast<uintptr_t>(base)) >> 4);
  Qsort(base, size, 16, [](const void *a, const void *b) {
    const uint32_t x = read<uint32_t>(a, 0), y = read<uint32_t>(b, 0);
    return (x > y) - (x < y);
  });
  write(graph, 0x28, uint16_t(size));
  return true;
}

bool WriteNativeVariable(void *instance, const void *entry, const void *value,
                         uint8_t kind) {
  if ((read<uint32_t>(instance, 4) & kFrozen) ||
      (read<uint8_t>(entry, 8) & 0x80))
    return false;
  auto *blob = read<uint8_t *>(instance, 0x20);
  auto *ramps = read<uint8_t *>(instance, 0x38);
  const bool list = read<uint8_t>(entry, 8) & 1;
  const auto *targets = static_cast<const uint8_t *>(entry) + 6;
  if (list)
    targets = blob + size_t(read<uint16_t>(targets, 0)) * 4;
  const uint8_t bytes = kind <= 1 ? 4 : kind == 2 ? 8 : 0;
  bool changed = false;
  for (uint16_t word = read<uint16_t>(targets, 0); word;
       word = read<uint16_t>(targets, 0)) {
    targets += 2;
    auto *out = (word & 0x8000 ? ramps : blob) + size_t(word & 0x7fff) * 4;
    if (bytes) {
      const uint32_t first = read<uint32_t>(value, 0);
      changed |= read<uint32_t>(out, 0) != first;
      write(out, 0, first);
      if (bytes == 8) {
        const uint32_t second = read<uint32_t>(value, 4);
        changed |= read<uint32_t>(out, 4) != second;
        write(out, 4, second);
      }
    }
    if (!list)
      break;
  }
  if (changed)
    write(instance, 8, read<uint32_t>(instance, 8) | 1);
  return changed;
}

void InsertionEnv::Prepare(void *runtime, void *instance) {
  //28d4ac0 holds update count and table extents; variable writes may alias later table fields.
  auto *entry = read<uint8_t *>(instance, 0x28);
  auto *end = entry + size_t(read<uint16_t>(instance, 0x16)) * 12;
  auto *variable = read<uint8_t *>(runtime, 0x20);
  auto *last = variable + size_t(read<uint16_t>(runtime, 0x28)) * 16;
  const uint32_t updates = read<uint32_t>(instance, 0x3e4);
  while (entry != end) {
    if (variable != last) {
      const uint32_t key = read<uint32_t>(variable, 0), wanted = read<uint32_t>(entry, 0);
      if (key == wanted) {
        const uint8_t flags = variable[5];
        if (!updates || (flags & 6) == 2 || (flags & 1))
          WriteNativeVariable(instance, entry, variable + 8, variable[4]);
        entry += 12;
        variable += 16;
        continue;
      }
      if (key < wanted) {
        variable += 16;
        continue;
      }
    }
    entry += 12;
  }
}

void InsertionEnv::ReturnSlot(void *runtime, void *value) {
  auto *graph = static_cast<uint8_t *>(runtime);
  auto *slot = static_cast<uint8_t *>(value);
  auto *previous = read<uint8_t *>(graph, 0x50);
  if (previous == slot) {
    write(graph, 0x50, read<uint8_t *>(slot, 0x38));
  } else {
    while (previous && read<uint8_t *>(previous, 0x38) != slot)
      previous = read<uint8_t *>(previous, 0x38);
    if (!previous)
      throw std::runtime_error("native returned slot is not live");
    write(previous, 0x38, read<uint8_t *>(slot, 0x38));
  }
  write(slot, 0x38, read<uint8_t *>(graph, 0x58));
  write(graph, 0x58, slot);
  const uint8_t layer = slot[0];
  const uint64_t presence = read<uint64_t>(graph, 0x30) &
                            ~(uint64_t(1) << (layer & 63));
  write(graph, 0x30, presence);
  if (!presence)
    write(graph, 4, read<uint32_t>(graph, 4) & ~uint32_t(0x40));
  graph[0x60 + layer] = 0xff;
  write(read<uint32_t *>(graph, 0xe0), size_t(layer) * 4, uint32_t(0x80000001));
}

const void *InsertionEnv::Transition(void *predecessor, uint32_t cls) {
  //28d7da0/308def0: unsigned binary search; duplicate keys retain the native midpoint choice.
  uint32_t count = read<uint16_t>(predecessor, 0x1c), begin = 0;
  const auto *table = read<const uint8_t *>(predecessor, 0x40);
  while (count) {
    const uint32_t middle = count >> 1;
    const auto *record = table + size_t(begin + middle) * 8;
    const uint32_t key = read<uint32_t>(record, 0);
    if (key == cls)
      return record;
    if (key > cls)
      count = middle;
    else {
      begin += middle + 1;
      count = (count - 1) >> 1;
    }
  }
  return nullptr;
}

bool InsertionEnv::AllActiveLooping(void *runtime, BindingEnv &binding) {
  //28d1d20 holds each slot count across lookups, then reads the live next link.
  uint32_t active = 0, marked = 0;
  auto *slot = read<uint8_t *>(runtime, 0x50);
  while (slot) {
    const uint8_t count = slot[1];
    for (uint32_t j = 0; j != count; ++j) {
      const void *instance = binding.Lookup(read<uint32_t>(slot, 4 + j * 4));
      if (!instance)
        continue;
      const uint32_t flags = read<uint32_t>(instance, 4);
      if (flags & kActive) {
        ++active;
        marked += (flags >> 2) & 1;
      }
    }
    slot = read<uint8_t *>(slot, 0x38);
  }
  return active && active == marked;
}

void FingerprintTags(void *tags) {
  uint16_t flags = read<uint16_t>(tags, 0);
  if (flags & 1)
    return;
  const uint16_t count = read<uint16_t>(tags, 2);
  if (!count) {
    flags |= 2;
    write(tags, 0, flags);
  }
  uint32_t hash = 0xdeaddead;
  if (!(flags & 2)) {
    write(tags, 0xc + size_t(count) * 8, uint64_t(-1));
    hash =
        tagCrc(static_cast<const uint8_t *>(tags) + 0xc, uint32_t(count) * 8);
  }
  write(tags, 4, hash);
  write(tags, 0, uint16_t(read<uint16_t>(tags, 0) | 1));
  write(tags, 8, uint32_t(0));
}

void MergeNativePinnedTags(void *out, const void *inherited, const void *pins) {
  if (read<uint32_t>(out, 8) == read<uint32_t>(inherited, 4))
    return;
  auto *tags = static_cast<const uint8_t *>(inherited) + 0xc;
  auto *pin = static_cast<const uint8_t *>(pins);
  size_t count = 0;
  for (;;) {
    const uint32_t key = read<uint32_t>(tags, 0),
                   overrideKey = read<uint32_t>(pin, 0);
    if (key == overrideKey) {
      if (key == uint32_t(-1) || count == 96)
        break;
      write(out, 0xc + count++ * 8, read<uint64_t>(pin, 0));
      tags += 8;
      pin += 8;
    } else if (key > overrideKey) {
      pin += 8;
    } else {
      if (count == 96)
        break;
      write(out, 0xc + count++ * 8, read<uint64_t>(tags, 0));
      tags += 8;
    }
  }
  write(out, 0xc + count * 8, uint64_t(-1));
  write(out, 0, uint16_t(read<uint16_t>(out, 0) & ~uint16_t(1)));
  write(out, 2, uint16_t(count));
  FingerprintTags(out);
  write(out, 8, read<uint32_t>(inherited, 4));
}

void BindingEnv::FreezePins(void *instance) {
  if (!read<uint8_t>(instance, 0x36c))
    return;
  auto *out = static_cast<uint8_t *>(instance) + 0x58;
  const void *inherited = read<void *>(instance, 0x50);
  write(out, 8, uint32_t(0));
  MergeNativePinnedTags(out, inherited,
                        static_cast<uint8_t *>(instance) + 0x370);
}

void CopyNativeClock(void *out, const void *source) {
  write(out, 0xc, read<uint16_t>(source, 0xc));
  write(out, 0x3c8, read<uint32_t>(source, 0x3c8));
  write(out, 0x3cc, read<uint16_t>(source, 0x3cc));
  // 28daeb2..daf28: ref phase3f8 is copied before phase3f4; overlapping inputs
  // preserve this order.
  for (size_t offset : {0x3e4u, 0x3e8u, 0x3ecu, 0x3f0u, 0x3f8u, 0x3f4u})
    write(out, offset, read<uint32_t>(source, offset));
  write(out, 0x3fc, read<uint16_t>(source, 0x3fc));
  write(out, 0x3fe, read<uint16_t>(source, 0x3fe));
  write(out, 0x400, read<uint32_t>(source, 0x400));
  write(out, 0x404, read<uint32_t>(source, 0x404));
  const uint32_t rate = read<uint32_t>(source, 0x408);
  write(out, 8, read<uint32_t>(out, 8) | 1);
  write(out, 0x408, rate);
}

void BindingEnv::CopyClock(void *out, void *source) {
  CopyNativeClock(out, source);
}

bool CloneNativeInstance(void *out, void *blob, const void *source,
                         BindingEnv &env) {
  std::memset(out, 0, 0x470);
  const uintptr_t base = read<uintptr_t>(source, 0x20);
  const int32_t varOffset = int32_t(read<uintptr_t>(source, 0x28) - base),
                nodeOffset = int32_t(read<uintptr_t>(source, 0x30) - base),
                eventOffset = int32_t(read<uintptr_t>(source, 0x40) - base);
  for (size_t offset : {0u, 0x43cu, 0x440u})
    write(out, offset, read<uint32_t>(source, offset));
  write(out, 0x448, read<uint64_t>(source, 0x448));
  write(out, 4, read<uint32_t>(source, 4));
  for (size_t offset = 0xe; offset <= 0x1c; offset += 2)
    write(out, offset, read<uint16_t>(source, offset));
  write(out, 0x1e, read<uint8_t>(source, 0x1e));
  const uintptr_t placed = reinterpret_cast<uintptr_t>(blob);
  write(out, 0x20, placed);
  write(out, 0x28, placed + intptr_t(varOffset));
  write(out, 0x30, placed + intptr_t(nodeOffset));
  write(out, 0x40, placed + intptr_t(eventOffset));
  write(out, 0x48, read<uint64_t>(source, 0x48));
  write(out, 0x50, read<uint64_t>(source, 0x50));
  //28d9390..9405: inline tag set, six 128-byte blocks then 20 bytes.
  std::memcpy(static_cast<uint8_t *>(out) + 0x58,
              static_cast<const uint8_t *>(source) + 0x58, 0x314);
  const uint8_t pins = read<uint8_t>(source, 0x36c);
  write(out, 0x36c, pins);
  write(out, 0x3b8, read<uint64_t>(source, 0x3b8));
  for (size_t offset : {0x3e4u, 0x404u, 0x408u, 0x41cu, 0x420u, 0x424u,
                        0x428u, 0x3c8u})
    write(out, offset, read<uint32_t>(source, offset));
  write(out, 0x3cc, read<uint16_t>(source, 0x3cc));
  std::memcpy(static_cast<uint8_t *>(out) + 0x3d0,
              static_cast<const uint8_t *>(source) + 0x3d0, 0x14);
  //28d94bc copies pins plus the terminator entry; even an empty set copies 8 bytes.
  std::memcpy(static_cast<uint8_t *>(out) + 0x370,
              static_cast<const uint8_t *>(source) + 0x370,
              size_t(pins) * 8 + 8);
  if (!(read<uint32_t>(out, 4) & 0x10)) {
    //3133720 is an ordered 16-byte loop: native leaves size%16 trailing bytes untouched.
    const size_t bytes = read<uint16_t>(out, 0xe) & ~size_t(15);
    auto *from = read<const uint8_t *>(source, 0x20);
    auto *to = read<uint8_t *>(out, 0x20);
    for (size_t j = 0; j != bytes; j += 16) {
      std::array<uint8_t, 16> value;
      std::memcpy(value.data(), from + j, value.size());
      std::memcpy(to + j, value.data(), value.size());
    }
    if (!(read<uint32_t>(out, 4) & 0x4000000)) {
      int32_t offset = 0;
      for (uint32_t j = 0; j < read<uint16_t>(out, 0x14); ++j) {
        const uint8_t type = read<uint8_t>(to, offset + 4);
        if (type >= NodeSizes.size())
          throw std::out_of_range("native clone node type");
        if (type == 1)
          env.RetainClip(read<void *>(to, offset + 0x40));
        offset += NodeSizes[type];
      }
    }
  }
  write(out, 0x438, uint32_t(0));
  return true;
}

void BindingEnv::Clone(void *out, void *blob, void *source) {
  CloneNativeInstance(out, blob, source, *this);
}

void RefreshNativeBindings(void *runtime, BindingEnv &env) {
  auto *graph = static_cast<uint8_t *>(runtime);
  FingerprintTags(graph + 0xe8);
  const uint32_t oldHash = read<uint32_t>(graph, 0x3fc),
                 hash = read<uint32_t>(graph, 0xec);
  if (oldHash && hash != oldHash) {
    auto *slot = read<uint8_t *>(graph, 0x50);
    while (slot) {
      // 28d2bf0..c01 holds the initial count; callbacks may append
      // handles/change the live next slot.
      const uint8_t count = read<uint8_t>(slot, 1);
      for (uint32_t j = 0; j != count; ++j) {
        auto *in = static_cast<uint8_t *>(
            env.Lookup(read<uint32_t>(slot, 4 + size_t(j) * 4)));
        if (!in || (read<uint32_t>(in, 4) & 0x280000) != 0x80000 ||
            !read<uint32_t>(in, 0x3e4))
          continue;
        const uint32_t oldIdentity = read<uint32_t>(in, 0x3c8);
        if (env.Ready(in, true) == oldIdentity)
          continue;
        auto *clone = static_cast<uint8_t *>(
            env.Allocate(size_t(read<uint16_t>(in, 0xe)) + 0x470));
        if (!clone)
          continue;
        env.Clone(clone, clone + 0x470, in);
        env.CopyClock(clone, in);
        const float seconds = read<float>(in, 0x428);
        write(clone, 4, read<uint32_t>(clone, 4) | 0x2000000);
        uint32_t result = 0;
        std::array<uint8_t, 0x28> options{};
        write(options.data(), 0, uint16_t(1));
        write(options.data(), 8, uint32_t(-1));
        env.Insert(graph, &result, clone, 1.0f, options);
        env.BlendOut(clone, seconds, false);
        write(clone, 4, read<uint32_t>(clone, 4) | 0x80000000);
        env.BlendIn(in, seconds);
        env.FreezePins(in);
        auto *current = read<uint32_t *>(graph, 0xe0);
        write(current, size_t(read<uint8_t>(in, 0x1e)) * 4,
              read<uint32_t>(in, 0x42c));
      }
      slot = read<uint8_t *>(slot, 0x38);
    }
  }
  write(graph, 0x3fc, hash);
}

bool InsertNativeInstance(void *runtime, uint32_t *result, void *instance,
                          float blend, const void *options, BindingEnv &binding,
                          InsertionEnv &env) {
  auto *graph = static_cast<uint8_t *>(runtime);
  auto *in = static_cast<uint8_t *>(instance);
  uint32_t flags = read<uint32_t>(graph, 4) & ~uint32_t(0x1000);
  write(graph, 4, flags);
  uint32_t instanceFlags = (~(flags << 20)) & 0x20000000;
  uint16_t optionFlags = 0;
  const void *sync = nullptr;
  if (options) {
    instanceFlags |= read<uint32_t>(options, 4);
    optionFlags = read<uint16_t>(options, 0);
    if (optionFlags & 8)
      instanceFlags |= kNoSync;
    if (const auto value = read<uint64_t>(options, 0x18))
      write(in, 0x430, value);
    if (optionFlags & 0x10) {
      write(in, 8, read<uint32_t>(in, 8) | 8);
      const uint8_t layer = read<uint8_t>(in, 0x1e);
      if (layer < 23)
        write(in, 0x1e, uint8_t(layer + 23));
    }
    sync = read<const void *>(options, 0x20);
  }
  write(in, 4, read<uint32_t>(in, 4) | instanceFlags);
  auto fail = [&](uint32_t code) {
    write(result, 0, code);
    write(in, 0x42c, code);
  };
  if (!binding.Ready(in, false)) {
    fail(0x80000006);
    return false;
  }
  void *actor = env.Actor(graph);
  const double time = actor ? env.Time(actor) : env.FallbackTime();
  const float seconds = simd::cvtsd_ss(simd::sub_sd(time, read<double>(graph, 0x420)));
  env.UpdateBlends(graph, seconds);
  const uint8_t layer = read<uint8_t>(in, 0x1e);
  const uint64_t bit = uint64_t(1) << (layer & 63);
  auto *slot = read<uint8_t *>(graph, 0x50);
  bool allocated = false;
  if (read<uint64_t>(graph, 0x30) & bit) {
    while (slot && slot[0] != layer)
      slot = read<uint8_t *>(slot, 0x38);
  } else {
    slot = read<uint8_t *>(graph, 0x58);
    if (!slot) {
      fail(0x80000005);
      return false;
    }
    write(graph, 0x58, read<uint8_t *>(slot, 0x38));
    slot[0] = layer;
    slot[1] = 0;
    write(slot, 0x30, uint32_t(0));
    write(slot, 0x1c, -1.0f);
    auto *head = read<uint8_t *>(graph, 0x50);
    if (head && layer >= head[0]) {
      auto *next = read<uint8_t *>(head, 0x38);
      while (next && next[0] < layer) {
        head = next;
        next = read<uint8_t *>(head, 0x38);
      }
      write(slot, 0x38, read<uint8_t *>(head, 0x38));
      write(head, 0x38, slot);
    } else {
      write(slot, 0x38, head);
      write(graph, 0x50, slot);
    }
    allocated = true;
    const uint32_t index = uint32_t(reinterpret_cast<uintptr_t>(slot)) -
                           uint32_t(read<uintptr_t>(graph, 0x48));
    graph[0x60 + layer] = uint8_t(index >> 6);
    write(graph, 0x30, read<uint64_t>(graph, 0x30) | bit);
  }
  //Native presence and live slot list agree; a missing claimed slot is not a fallback allocation.
  if (!slot)
    throw std::runtime_error("native insertion presence has no live slot");
  uint32_t count = slot[1];
  if (count == 6) {
    float lowest = 1e30f;
    int32_t selected = -1;
    for (uint32_t j = 0; j != count; ++j) {
      const void *old = binding.Lookup(read<uint32_t>(slot, 4 + j * 4));
      if (!old || (read<uint32_t>(old, 4) & 0x280000) != 0x280000)
        continue;
      const float weight = read<float>(old, 0x410);
      //VCOMISS/JAE: an unordered candidate is selected, just as a smaller weight is.
      if (simd::comi_ss(simd::set_ss(weight), simd::set_ss(lowest)).cf) {
        selected = int32_t(j);
        lowest = weight;
      }
    }
    if (selected >= 0) {
      std::memmove(slot + 4 + size_t(selected) * 4,
                   slot + 8 + size_t(selected) * 4,
                   size_t(5 - selected) * 4);
      --slot[1];
    }
    count = slot[1];
  }
  auto releaseNewSlot = [&] {
    if (allocated)
      env.ReturnSlot(graph, slot);
  };
  if (!env.Admit(graph, in)) {
    fail(0x80000008);
    releaseNewSlot();
    return false;
  }
  const auto *current = read<const uint32_t *>(graph, 0xe0);
  const void *old = binding.Lookup(current[layer]);
  float duration;
  if (!old)
    duration = read<float>(in, 0x420);
  else if (read<uint32_t>(old, 0) == read<uint32_t>(in, 0))
    duration = read<float>(in, 0x428);
  else if (const void *transition = env.Transition(const_cast<void *>(old), read<uint32_t>(in, 0)))
    duration = read<float>(transition, 4);
  else
    duration = read<float>(in, 0x41c);
  duration = simd::mul_ss(duration, blend);
  binding.BlendIn(in, duration);
  for (uint32_t j = 0; j != count; ++j) {
    void *other = binding.Lookup(read<uint32_t>(slot, 4 + j * 4));
    if (other && (read<uint32_t>(other, 4) & kActive))
      binding.BlendOut(other, duration, true);
  }
  const uint32_t handle = env.Register(in);
  write(result, 0, handle);
  write(in, 0x42c, handle);
  uint32_t first = 0;
  if (read<uint64_t>(graph, 0x30)) {
    const auto *head = read<const uint8_t *>(graph, 0x50);
    first = read<const uint32_t *>(graph, 0xe0)[head[0]];
  }
  old = binding.Lookup(first);
  write(in, 0x3f8, old ? read<float>(old, 0x3f4) : 0.0f);
  if (!handle || int32_t(handle) < 0) {
    releaseNewSlot();
    return false;
  }
  write(slot, 4 + count * 4, handle);
  slot[1] = uint8_t(count + 1);
  write(read<uint32_t *>(graph, 0xe0), size_t(layer) * 4, handle);
  write(graph, 0x38, read<uint64_t>(graph, 0x38) & ~bit);
  write(graph, 0x40, read<uint64_t>(graph, 0x40) & ~bit);
  if (sync) {
    const auto comparison = simd::comi_ss(simd::set_ss(0.0f), simd::set_ss(read<float>(sync, 0)));
    if (!comparison.cf && !comparison.zf)
      write(slot, 0x1c, -1.0f);
    else
      std::memcpy(slot + 0x1c, sync, 0x14);
  }
  if (!(optionFlags & 1)) {
    auto *source = slot + 0x1c;
    flags = read<uint32_t>(in, 4);
    if (layer && (flags & 0xc00)) {
      auto *candidate = read<uint8_t *>(graph, 0x50);
      if (flags & 0x400)
        while (candidate && read<uint8_t *>(candidate, 0x38) != slot)
          candidate = read<uint8_t *>(candidate, 0x38);
      if (candidate) {
        old = binding.Lookup(read<const uint32_t *>(graph, 0xe0)[candidate[0]]);
        if (old) {
          const uint32_t rate = read<uint32_t>(old, 0x404);
          source = candidate + 0x1c;
          if ((rate & 0x7f800000) != 0x7f800000) {
            auto value = simd::max_ss(simd::set_ss(read<float>(old, 0x404)), simd::set_ss(-20.0f));
            value = simd::min_ss(value, simd::set_ss(20.0f));
            write(in, 8, read<uint32_t>(in, 8) | 1);
            write(in, 0x404, simd::cvtss_f32(value));
          }
        }
      }
    }
    env.Prepare(graph, in);
    flags = read<uint32_t>(in, 4);
    const auto comparison = simd::comi_ss(simd::set_ss(0.0f), simd::set_ss(read<float>(source, 0)));
    const bool validSource = comparison.cf || comparison.zf;
    const uint8_t synchronize = uint8_t((!allocated || (flags & 0xc00)) && validSource &&
                                        (read<uint32_t>(graph, 4) & 0x100) && !(flags & kNoSync));
    env.Clock(in, reinterpret_cast<const SyncRecord *>(source), synchronize ^ 1);
  }
  //The native query may mutate runtime flags; read them after the callback.
  const bool hasLayers = env.AllActiveLooping(graph, binding);
  flags = read<uint32_t>(graph, 4);
  write(graph, 4, ((hasLayers ? flags | 0x40 : flags & ~uint32_t(0x40)) | 0x24));
  write(graph, 0xc, read<uint32_t>(graph, 0xc) | read<uint32_t>(in, 8));
  return allocated;
}
} // namespace msm2::animgraph

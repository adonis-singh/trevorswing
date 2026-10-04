// Native28f3a60 tag fingerprint and complete28d2b60 binding-refresh
// orchestration.
#include <array>
#include <cstring>
#include <stdexcept>

#include "msm2/animgraph.h"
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
} // namespace msm2::animgraph

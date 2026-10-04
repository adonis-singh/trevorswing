// Native28f3a60 tag fingerprint and complete28d2b60 binding-refresh
// orchestration.
#include <array>
#include <cstring>

#include "msm2/animgraph.h"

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
} // namespace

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

#include "msm2/animclip.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/assets.h"
#include "msm2/math.h"

namespace msm2::assets {

namespace {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 animclip: %s\n", what);
  std::abort();
}

template <class T>
T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

template <class T>
std::span<const T> As(std::span<const uint8_t> s, size_t n) {
  if (s.size() < n * sizeof(T)) Fail("section shorter than its count");
  return {reinterpret_cast<const T*>(s.data()), n};
}

// The 64-bit load of 0x28c4100 at a 32-bit word of the frame, cut at the stream's end (the bits a channel reads end
// inside its frame).
uint64_t Load64(std::span<const uint8_t> stream, size_t at) {
  uint64_t v = 0;
  std::memcpy(&v, stream.data() + at, std::min<size_t>(8, stream.size() - at));
  return v;
}

void AddAt(std::vector<int32_t>& pose, uint32_t byteOffset, uint32_t v) {
  uint32_t x;
  std::memcpy(&x, reinterpret_cast<uint8_t*>(pose.data()) + byteOffset, 4);
  x += v;
  std::memcpy(reinterpret_cast<uint8_t*>(pose.data()) + byteOffset, &x, 4);
}

// .data 0x149efc190: 2^-k, 17 entries.
float TransScale(int32_t k) {
  if (k < 0 || k > 16) Fail("translation exponent outside 0x149efc190's 17 entries");
  return __builtin_bit_cast(float, uint32_t(127 - k) << 23);
}

}  // namespace

// Built header 0x9DF23F77 as 0x28b6a50 reads it for the bit-packed codec: +8 flags, +0xc fps, +0x10 duration,
// u16 +0x20 joints, +0x22 frames, +0x24 channels, +0x28 frame bytes, u16 +0x2c overrides, +0x2e masks, +0x3e resident
// frames, f32 +0x40 resident fps, +0x44 second-pass channels.
AnimClip::AnimClip(std::vector<uint8_t> asset) : asset_(std::move(asset)) {
  if (Get<uint32_t>(asset_.data()) != 0x41DFFB44) Fail("not an animclip");
  const Dat1 d(asset_);
  const uint8_t* h = d.Section(0x9DF23F77).data();
  flags = Get<uint32_t>(h + 8);
  fps = Get<float>(h + 12);
  duration = Get<float>(h + 16);
  joints = Get<uint16_t>(h + 0x20);
  frames = Get<uint16_t>(h + 0x22);
  const uint32_t channels = Get<uint32_t>(h + 0x24);
  frameBytes_ = Get<uint32_t>(h + 0x28);
  overrides_ = Get<uint16_t>(h + 0x2c);
  masks_ = Get<uint16_t>(h + 0x2e);
  if (!(flags & 1) || flags & 0x8000 || flags & 0x80000) Fail("codec other than 0x28c5340's");
  if (flags & 0x10000) Fail("frame remap table not ported");
  if (Get<uint32_t>(h + 0x44) != 0) Fail("second channel pass 0x28c4290 not ported");
  if (joints == 0) return;

  hashes_ = As<uint32_t>(d.Section(0xA3B26640), joints);
  base_ = d.Section(0x2BB5BC8F);
  if (base_.size() < joints * 16u + overrides_ * 32u + masks_ * 4u) Fail("base section shorter than its records");
  const uint32_t poseBytes = joints * 48u;
  for (uint32_t o = 0; o < overrides_; ++o) {
    const uint8_t* r = base_.data() + joints * 16 + o * 32;
    for (int k : {6, 7, 14, 15})
      if (Get<uint16_t>(r + 2 * k) + 12u > poseBytes) Fail("override outside the pose");
  }
  for (uint32_t m = 0; m < masks_; ++m)
    if (Get<uint16_t>(base_.data() + joints * 16 + overrides_ * 32 + 4 * m) >= ((joints + 3u) & ~3u))
      Fail("mask record outside the mask");
  if (channels == 0) return;

  const auto elements = d.Section(0xD070D358);
  offsets_ = As<uint32_t>(elements, channels);
  widths_ = As<uint8_t>(elements.subspan(4 * channels), channels);
  uint32_t bits = 0;
  for (uint32_t c = 0; c < channels; ++c) {
    if (offsets_[c] + 4 > poseBytes) Fail("channel outside the pose");
    bits += (widths_[c] & 15) + 1;
  }
  if (bits > frameBytes_ * 8) Fail("channels longer than a frame");
  const uint8_t* end = d.base + d.size;
  if (end < asset_.data() + asset_.size()) {
    stream_ = Dat1(std::span<const uint8_t>(end, asset_.data() + asset_.size())).Section(0x02EA708A);
    streamFrames_ = frames;
    streamFps_ = fps;
  } else {
    stream_ = d.Section(0x8A9598E1);
    streamFrames_ = Get<uint16_t>(h + 0x3e);
    streamFps_ = Get<float>(h + 0x40);
  }
  if (stream_.size() % frameBytes_ != 0) Fail("stream not a whole number of frames");
}

void AnimClip::Sample(float t, std::vector<JointPose>& out, std::vector<uint8_t>& mask) const {
  const uint32_t n = joints, padded = (n + 3) & ~3u;
  if (n == 0) {
    out.clear();
    mask.clear();
    return;
  }

  // 0x28b8c60 mode 0: frame pair and fraction.
  const sf x = sf(t) * sf(streamFps_);
  const sf fl = simd::cvtss_f32(simd::round_ss<simd::kRoundFloor>(simd::setzero_ps(), simd::set_ss(x.v)));
  const sf alpha = x - fl;
  const int32_t i = simd::cvttss_si32(simd::set_ss(fl.v));
  int32_t f0, f1;
  if (flags & 0x20) {
    f0 = i % int32_t(streamFrames_);
    f1 = f0 + 1;
  } else {
    const int32_t hi = int32_t(streamFrames_) - 1;
    f0 = std::min(std::max(i, 0), hi);
    f1 = std::min(f0 + 1, hi);
  }

  // 0x28c5e70: integer pose from the base records and overrides, joint mask.
  std::vector<int32_t> a(n * 12);
  for (uint32_t j = 0; j < n; ++j) {
    const uint8_t* r = base_.data() + 16 * j;
    int32_t* p = a.data() + 12 * j;
    p[0] = p[1] = p[2] = p[3] = int32_t(1u << (r[14] & 31));
    for (int k = 0; k < 7; ++k) p[4 + k] = Get<int16_t>(r + 2 * k);
    p[11] = r[15];
  }
  for (uint32_t o = 0; o < overrides_; ++o) {
    const uint8_t* r = base_.data() + n * 16 + o * 32;
    auto u = [r](int k) { return uint32_t(Get<uint16_t>(r + 2 * k)); };
    auto put = [&](int at, int v0, int v1, int v2) {
      const uint32_t v[3] = {u(v0), u(v1), u(v2)};
      std::memcpy(reinterpret_cast<uint8_t*>(a.data()) + u(at), v, 12);
    };
    put(6, 0, 2, 4);
    put(7, 1, 3, 5);
    put(14, 8, 10, 12);
    put(15, 9, 11, 13);
  }
  mask.assign(padded, 0);
  std::fill_n(mask.begin(), n, uint8_t(0xff));
  for (uint32_t m = 0; m < masks_; ++m) {
    const uint8_t* r = base_.data() + n * 16 + overrides_ * 32 + 4 * m;
    mask[Get<uint16_t>(r)] = uint8_t(Get<uint16_t>(r + 2));
  }
  std::fill(mask.begin() + n, mask.end(), uint8_t(0));

  // 0x28c4100: the channels of frames f0 (into a) and f1 (into b).
  std::vector<int32_t> b = a;
  if (!offsets_.empty()) {
    const int32_t stored = int32_t(stream_.size() / frameBytes_);
    if (f0 < 0 || f1 >= stored) Fail("frame outside the stream");
    const size_t at0 = size_t(f0) * frameBytes_, at1 = size_t(f1) * frameBytes_;
    uint32_t pos = 0;
    for (size_t c = 0; c < offsets_.size(); ++c) {
      const uint32_t bits = (widths_[c] & 15) + 1, shift = widths_[c] >> 4, s = pos & 31;
      const size_t word = (pos >> 5) * 4;
      pos += bits;
      const uint64_t m = (uint64_t(1) << bits) - 1;
      AddAt(a, offsets_[c], uint32_t((Load64(stream_, at0 + word) >> s & m) << shift));
      AddAt(b, offsets_[c], uint32_t((Load64(stream_, at1 + word) >> s & m) << shift));
    }
  }

  // 0x28c5340's joint loop: scale and translation lerped, both rotations normalized, lerped and normalized again.
  // Frame f0's denominator and exponent scale both frames.
  out.resize(padded);
  auto lerp = [alpha](sf from, sf to) { return (to - from) * alpha + from; };
  auto norm = [](sf x, sf y, sf z, sf w) {
    return sf(1.0f) / sqrt_ss(fmax_sse((w * w + z * z) + (y * y + x * x), sf(0.0f)));
  };
  for (uint32_t j = 0; j < n; ++j) {
    const int32_t* p = a.data() + 12 * j;
    const int32_t* q = b.data() + 12 * j;
    auto fa = [p](int k) { return sf(float(p[k])); };
    auto fb = [q](int k) { return sf(float(q[k])); };
    JointPose& o = out[j];
    const sf inv = sf(1.0f) / fa(3);
    const sf k = TransScale(p[11]);
    for (int c = 0; c < 3; ++c) o.scale[c] = float(lerp(fa(c) * inv, fb(c) * inv));
    std::memcpy(&o.denominator, &p[3], 4);
    const sf na = norm(fa(4), fa(5), fa(6), fa(7));
    const sf nb = norm(fb(4), fb(5), fb(6), fb(7));
    sf r[4];
    for (int c = 0; c < 4; ++c) r[c] = lerp(na * fa(4 + c), nb * fb(4 + c));
    const sf n2 = norm(r[0], r[1], r[2], r[3]);
    for (int c = 0; c < 4; ++c) o.rot[c] = float(r[c] * n2);
    for (int c = 0; c < 3; ++c) o.trans[c] = float(lerp(k * fa(8 + c), k * fb(8 + c)));
    std::memcpy(&o.exponent, &p[11], 4);
  }
  for (uint32_t j = n; j < padded; ++j) out[j] = {{1.0f, 1.0f, 1.0f}, 0x3f800000u, {0, 0, 0, 1.0f}, {0, 0, 0}, 0};
}

}  // namespace msm2::assets

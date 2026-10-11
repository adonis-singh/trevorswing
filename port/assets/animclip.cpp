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

const JointPose kPadding{{1.0f, 1.0f, 1.0f}, 0x3f800000u, {0, 0, 0, 1.0f}, {0, 0, 0}, 0};

}  // namespace

// Built header 0x9DF23F77 as 0x28b6a50 reads it for the bit-packed codec: +8 flags, +0xc fps, +0x10 duration,
// u16 +0x20 joints, +0x22 frames, +0x24 channels, +0x28 frame bytes, u16 +0x2c overrides, +0x2e masks, +0x3e resident
// frames, f32 +0x40 resident fps, +0x44 second-pass channels.
AnimClip::AnimClip(std::vector<uint8_t> asset, Frames part) : asset_(std::move(asset)) {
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
  header_ = d.Section(0x9DF23F77);
  base_ = d.Find(0x2BB5BC8F);
  motion_ = d.Find(0xE08AA35F);
  const uint8_t* end = d.base + d.size;
  hasBulk_ = end < asset_.data() + asset_.size();
  {  // 0x28b6a50's variable records: 40 bytes each, the key data pointer is the key section's base plus the record's offset
    const auto records = d.Find(0x14014cb6), keys = d.Find(0x116eb684);
    for (size_t o = 0; o + 40 <= records.size(); o += 40) {
      const uint8_t* r = records.data() + o;
      const uint32_t at = Get<uint32_t>(r + 0x10);
      if (at > keys.size()) Fail("variable keys outside their section");
      variables_.push_back({Get<uint32_t>(r), r[0x15], r[0x14], Get<uint16_t>(r + 0x20), reinterpret_cast<const float*>(keys.data() + at)});
    }
  }
  if (joints == 0) return;

  hashes_ = As<uint32_t>(d.Section(0xA3B26640), joints);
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
  // 0x28b8c60's frame count and rate: the bulk frames' while the bulk part is in, otherwise the resident ones'.
  const bool bulk = hasBulk_ && part == Frames::kBulk;
  streamFrames_ = bulk ? frames : Get<uint16_t>(h + 0x3e);
  streamFps_ = bulk ? fps : Get<float>(h + 0x40);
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
  stream_ = bulk ? Dat1(std::span<const uint8_t>(end, asset_.data() + asset_.size())).Section(0x02EA708A)
                 : d.Section(0x8A9598E1);
  if (stream_.size() % frameBytes_ != 0) Fail("stream not a whole number of frames");
}

void SampleClipVariable(float out[4], uint32_t clipFlags, float fps, float duration, const ClipVariable& v, float t) {
  out[0] = out[1] = out[2] = out[3] = 0.0f;
  if (v.flags & 1) {
    if (v.components > 4) Fail("variable with more than 4 components");
  } else if (v.flags & 2) {
    Fail("timed-key variable 0x28bbcd0 not ported");
  } else {
    return;
  }
  // 0x28bc1a0: t = min(max(t, 0), duration) * fps, i = floor(t), f = t - i
  const sf x = fmin_sse(fmax_sse(sf(t), sf(0.0f)), sf(duration)) * sf(fps);
  const sf fl = simd::cvtss_f32(simd::round_ss<simd::kRoundFloor>(simd::setzero_ps(), simd::set_ss(x.v)));
  const sf f = x - fl;
  const int32_t i = simd::cvttss_si32(simd::set_ss(fl.v));
  const int32_t n = v.keys, c = v.components;
  if (n < 2) {
    if (n == 1)
      for (int k = 0; k < c; ++k) out[k] = v.data[k];
    return;
  }
  int32_t i1, i0, i2, i3;
  if (!(clipFlags & 0x20)) {
    i1 = std::min(std::max(i, 0), n - 1);
    i0 = std::max(i1 - 1, 0);
    i2 = std::min(i1 + 1, n - 1);
    i3 = std::min(i1 + 2, n - 1);
  } else {
    i1 = i % n;
    i2 = n - 1 <= i1 ? 0 : i1 + 1;
    i0 = (i1 < 1 ? n : i1) - 1;
    i3 = n - 1 <= i2 ? 0 : i2 + 1;
  }
  const sf f2 = f * f, f3 = f2 * f;
  const sf w0 = (((f2 + f2) - f3) - f) * sf(0.5f);
  const sf w1 = (f3 * sf(3.0f) - f2 * sf(5.0f)) * sf(0.5f) + sf(1.0f);
  const sf w2 = ((f2 + f2) - f3 * sf(3.0f) * sf(0.5f)) + f * sf(0.5f);
  const sf w3 = (f3 - f2) * sf(0.5f);
  if (c == 4) {  // the original sums four-component keys in vector registers (operand order matters only for NaN payloads)
    const auto row = [&](int index) { return simd::loadu_ps(v.data + index * 4); };
    simd::f32x4 s = simd::setzero_ps();
    s = simd::add_ps(simd::mul_ps(simd::set1_ps(w0.v), row(i0)), s);
    s = simd::add_ps(s, simd::mul_ps(simd::set1_ps(w1.v), row(i1)));
    s = simd::add_ps(s, simd::mul_ps(simd::set1_ps(w2.v), row(i2)));
    s = simd::add_ps(s, simd::mul_ps(simd::set1_ps(w3.v), row(i3)));
    simd::storeu_ps(out, s);
    return;
  }
  for (int k = 0; k < c; ++k) {
    sf s = sf(0.0f);
    s = w0 * sf(v.data[i0 * c + k]) + s;
    s = w1 * sf(v.data[i1 * c + k]) + s;
    s = w2 * sf(v.data[i2 * c + k]) + s;
    s = w3 * sf(v.data[i3 * c + k]) + s;
    out[k] = float(s);
  }
}

bool AnimClip::Variable(uint32_t hash, float t, float out[4]) const {
  const size_t n = std::min<size_t>(variables_.size(), 0x40);
  for (size_t k = 0; k < n; ++k)
    if (variables_[k].hash == hash) {
      SampleClipVariable(out, flags, fps, duration, variables_[k], t);
      return true;
    }
  return false;
}

sf AnimClip::IntegerPose(float t, bool vector, std::vector<int32_t>& a, std::vector<int32_t>& b, std::vector<uint8_t>& mask) const {
  const uint32_t n = joints, padded = (n + 3) & ~3u;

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

  // Integer pose from the base records and overrides, joint mask.
  a.assign(padded * 12, 0);
  for (uint32_t j = 0; j < n; ++j) {
    const uint8_t* r = base_.data() + 16 * j;
    int32_t* p = a.data() + 12 * j;
    p[0] = p[1] = p[2] = p[3] = vector ? (r[14] < 32 ? int32_t(1u << r[14]) : 0) : int32_t(1u << (r[14] & 31));
    for (int k = 0; k < 7; ++k) p[4 + k] = Get<int16_t>(r + 2 * k);
    p[11] = vector ? int8_t(r[15]) : r[15];
  }
  for (uint32_t o = 0; o < overrides_; ++o) {
    const uint8_t* r = base_.data() + n * 16 + o * 32;
    auto u = [r](int k) { return uint32_t(Get<uint16_t>(r + 2 * k)); };
    auto put = [&](int at, int v0, int v1, int v2) {
      auto word = [&](int k) { return vector ? uint32_t(int32_t(Get<int16_t>(r + 2 * k))) : u(k); };
      const uint32_t v[3] = {word(v0), word(v1), word(v2)};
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
  b = a;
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
  return alpha;
}

void AnimClip::Sample(float t, std::vector<JointPose>& out, std::vector<uint8_t>& mask) const {
  const uint32_t n = joints, padded = (n + 3) & ~3u;
  if (n == 0) {
    out.clear();
    mask.clear();
    return;
  }
  std::vector<int32_t> a, b;
  const sf alpha = IntegerPose(t, false, a, b, mask);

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
  for (uint32_t j = n; j < padded; ++j) out[j] = kPadding;
}

void AnimClip::SampleSimd(float t, std::vector<JointPose>& out, std::vector<uint8_t>& mask) const {
  const uint32_t n = joints, padded = (n + 3) & ~3u;
  if (n == 0) {
    out.clear();
    mask.clear();
    return;
  }
  std::vector<int32_t> a, b;
  const simd::f32x4 alpha = simd::set1_ps(float(IntegerPose(t, true, a, b, mask)));
  const simd::f32x4 two = simd::set1_ps(2.0f), half = simd::set1_ps(0.5f), threeHalves = simd::set1_ps(1.5f);
  auto load = [](const int32_t* p) { return simd::cvtepi32_ps(simd::castps_si128(simd::loadu_ps(reinterpret_cast<const float*>(p)))); };
  // Lerp of the integer words, scaled by the reciprocal of d (rcpps and one Newton step).
  auto scaled = [&](simd::f32x4 from, simd::f32x4 to, simd::f32x4 d, bool rFirst) {
    const simd::f32x4 r = simd::rcp_ps(d);
    const simd::f32x4 r2 = simd::mul_ps(simd::sub_ps(two, rFirst ? simd::mul_ps(r, d) : simd::mul_ps(d, r)), r);
    return simd::mul_ps(r2, simd::fmadd_ps(simd::sub_ps(to, from), alpha, from));
  };
  auto dot = [](simd::f32x4 x, simd::f32x4 y, simd::f32x4 z, simd::f32x4 w) {
    return simd::fmadd_ps(w, w, simd::fmadd_ps(z, z, simd::fmadd_ps(y, y, simd::mul_ps(x, x))));
  };
  out.resize(padded);
  float* o = reinterpret_cast<float*>(out.data());
  for (uint32_t j0 = 0; j0 < padded; j0 += 4) {
    simd::f32x4 qa[4], qb[4];
    for (uint32_t i = 0; i < 4; ++i) {
      const int32_t* p = a.data() + 12 * (j0 + i);
      const int32_t* q = b.data() + 12 * (j0 + i);
      const simd::f32x4 sa = load(p);
      simd::storeu_ps(o + 12 * (j0 + i), scaled(sa, load(q), simd::shuffle_ps<0xff>(sa, sa), false));
      qa[i] = load(p + 4);
      qb[i] = load(q + 4);
    }
    // Rotations four joints to a register: both normalized with rsqrtps, lerped, normalized with rsqrtps and one
    // Newton step.
    auto soa = [](const simd::f32x4* v, simd::f32x4* c) {
      const simd::f32x4 lo01 = simd::shuffle_ps<0x44>(v[0], v[1]), hi01 = simd::shuffle_ps<0xee>(v[0], v[1]);
      const simd::f32x4 lo23 = simd::shuffle_ps<0x44>(v[2], v[3]), hi23 = simd::shuffle_ps<0xee>(v[2], v[3]);
      c[0] = simd::shuffle_ps<0x88>(lo01, lo23);
      c[1] = simd::shuffle_ps<0xdd>(lo01, lo23);
      c[2] = simd::shuffle_ps<0x88>(hi01, hi23);
      c[3] = simd::shuffle_ps<0xdd>(hi01, hi23);
    };
    simd::f32x4 ca[4], cb[4];
    soa(qa, ca);
    soa(qb, cb);
    const simd::f32x4 ra = simd::rsqrt_ps(dot(ca[0], ca[1], ca[2], ca[3]));
    const simd::f32x4 rb = simd::rsqrt_ps(dot(cb[0], cb[1], cb[2], cb[3]));
    simd::f32x4 c[4];
    for (int k = 0; k < 4; ++k) {
      c[k] = simd::mul_ps(ra, ca[k]);
      c[k] = simd::fmadd_ps(simd::sub_ps(simd::mul_ps(rb, cb[k]), c[k]), alpha, c[k]);
    }
    const simd::f32x4 n2 = dot(c[0], c[1], c[2], c[3]);
    const simd::f32x4 r = simd::rsqrt_ps(n2);
    const simd::f32x4 k = simd::mul_ps(simd::sub_ps(threeHalves, simd::mul_ps(simd::mul_ps(simd::mul_ps(r, r), n2), half)), r);
    for (int i = 0; i < 4; ++i) c[i] = simd::mul_ps(k, c[i]);
    soa(c, qa);
    for (uint32_t i = 0; i < 4; ++i) {
      simd::storeu_ps(o + 12 * (j0 + i) + 4, qa[i]);
      const int32_t* p = a.data() + 12 * (j0 + i);
      const int32_t* q = b.data() + 12 * (j0 + i);
      const uint32_t e = uint32_t(p[11]);
      const simd::f32x4 d = simd::cvtepi32_ps(simd::set1_epi32(e < 32 ? int32_t(1u << e) : 0));
      simd::storeu_ps(o + 12 * (j0 + i) + 8, scaled(load(p + 8), load(q + 8), d, true));
    }
  }
  for (uint32_t j = n; j < padded; ++j) out[j] = kPadding;
}

}  // namespace msm2::assets

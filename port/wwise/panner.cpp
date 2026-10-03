#include "msm2/wwise_panner.h"
#include <bit>
#include <stdexcept>
#include <vector>

#include "tse/simd.h"
#include "msm2/math.h"

namespace msm2::wwise {
namespace {
using simd::add_ss;
using simd::sub_ss;
using simd::mul_ss;
using simd::div_ss;
float Neg(float x) { return std::bit_cast<float>(std::bit_cast<uint32_t>(x) ^ 0x80000000u); }
bool Below(float a, float b) { return simd::comi_ss(simd::set_ss(a), simd::set_ss(b)).cf; }
bool Above(float a, float b) {
  const auto f = simd::comi_ss(simd::set_ss(a), simd::set_ss(b));
  return !f.cf && !f.zf;
}
constexpr float epsilon = 0x1p-23f;  // native0x52fd0f4
}
PanBasis DirectionBasis(const std::array<float, 3>& direction) {
  const auto [x, y, z] = direction;
  const float square = add_ss(add_ss(mul_ss(y, y), mul_ss(x, x)), mul_ss(z, z));
  if (!Above(square, 0)) return {1, 0, 0, 0, 1, 0, 0, 0, 1};
  const float inv = div_ss(1, simd::sqrt_ss(square));
  float u = mul_ss(inv, x), v = Neg(mul_ss(inv, y)), w = mul_ss(inv, z);
  const float radial = add_ss(mul_ss(u, u), mul_ss(v, v));
  if (!Above(radial, epsilon)) {
    w = Below(w, 0) ? -1 : 1;
    return {1, 0, 0, 0, w, 0, 0, 0, w};
  }
  const float sine = simd::sqrt_ss(radial), invSine = div_ss(1, sine), om = sub_ss(1, w);
  u = mul_ss(u, invSine); v = mul_ss(v, invSine);
  const float uv = mul_ss(mul_ss(u, v), om);
  const float us = mul_ss(u, sine), vs = mul_ss(v, sine);
  return {add_ss(mul_ss(mul_ss(v, v), om), w), uv, Neg(us),
          uv, add_ss(mul_ss(mul_ss(u, u), om), w), vs, us, Neg(vs), w};
}
void TransformDirections(std::span<const PanVector> input, const std::array<float, 3>& direction,
                         std::span<PanVector> output) {
  if (output.size() < input.size()) throw std::invalid_argument("direction output too short");
  const auto m = DirectionBasis(direction);
  const size_t unrolled = input.size() & ~size_t(3);
  for (size_t i = 0; i < input.size(); ++i) {
    const auto p = input[i];
    // 4dca6f4 starts each unrolled group X+Y; the other lanes and scalar tail use Y+X.
    for (unsigned j = 0; j < 3; ++j) {
      const float x = mul_ss(p[0], m[j]), y = mul_ss(p[1], m[j + 3]);
      const float xy = i < unrolled && i % 4 == 0 ? add_ss(x, y) : add_ss(y, x);
      output[i][j] = add_ss(xy, mul_ss(p[2], m[j + 6]));
    }
  }
}
void ZeroSpreadDirections(const std::array<float, 3>& direction, std::span<PanVector> output) {
  const std::vector<PanVector> input(output.size(), PanVector{0, 0, 1, 1});
  TransformDirections(input, direction, output);
}
void BuildHorizontalPairs(uint32_t channels, const std::array<float, 3>& angles,
                          std::span<std::array<float, 4>> output) {
  const uint32_t pairs = channels < 4 ? channels + 2 : channels;
  if (channels < 2 || channels > 7 || output.size() < pairs)
    throw std::invalid_argument("invalid horizontal speaker layout");
  const auto sincos = [](float angle) {
    // Packed5067ac3 adds {0,pi/2} then evaluates both sine lanes, including signed-zero/NaN handling.
    return std::array{Vsinf(add_ss(angle, 0)), Vsinf(add_ss(angle, 0x1.921fb6p+0f))};
  };
  const auto [sa, ca] = sincos(angles[0]);
  const auto [sb, cb] = sincos(angles[1]);
  const auto [sc, cc] = sincos(angles[2]);
  const auto [sm, cm] = sincos(add_ss(mul_ss(sub_ss(angles[2], angles[1]), 0.5f), angles[1]));
  using V = std::array<float, 2>;
  const V a{Neg(sa), ca}, ar{sa, ca}, b{Neg(sb), cb}, br{sb, cb};
  const V c{Neg(sc), cc}, cr{sc, cc}, m{Neg(sm), cm}, mr{sm, cm}, center{0, 1};
  std::array<V, 8> ring{};
  switch (channels) {
    case 2: ring = {a, ar, cr, c, a}; break;
    case 3: ring = {a, center, ar, cr, c, a}; break;
    case 4: ring = {m, a, ar, mr, m}; break;
    case 5: ring = {m, a, center, ar, mr, m}; break;
    case 6: ring = {c, b, a, ar, br, cr, c}; break;
    case 7: ring = {c, b, a, center, ar, br, cr, c}; break;
  }
  for (uint32_t i = 0; i < pairs; ++i) {
    const auto [x, z] = ring[i];
    const auto [nx, nz] = ring[i + 1];
    const float inv = div_ss(1, sub_ss(mul_ss(x, nz), mul_ss(z, nx)));
    output[i] = {mul_ss(nz, inv), Neg(mul_ss(nx, inv)), Neg(mul_ss(z, inv)), mul_ss(x, inv)};
  }
}
void PanDirection(std::span<const std::array<float, 4>> inversePairs,
                  std::span<const SpeakerEdge> edges, const std::array<float, 3>& direction,
                  float gain, std::span<float> output) {
  if (inversePairs.empty() || edges.size() <= inversePairs.size())
    throw std::invalid_argument("invalid speaker pair ring");
  size_t i = 0;
  float a, b, c, d;
  for (;;) {
    const auto& p = inversePairs[i];
    a = mul_ss(direction[0], p[0]); b = mul_ss(direction[2], p[1]);
    c = mul_ss(direction[0], p[2]); d = mul_ss(direction[2], p[3]);
    if ((!Below(a, Neg(b)) && !Below(c, Neg(d))) || i + 1 == inversePairs.size()) break;
    ++i;
  }
  const auto left = edges[i].channel, right = edges[i + 1].channel;
  if (left >= output.size() || right >= output.size()) throw std::invalid_argument("speaker index out of range");
  float r = add_ss(add_ss(c, d), epsilon), l = add_ss(add_ss(b, a), epsilon);
  r = mul_ss(r, r); l = mul_ss(l, l);
  const float scale = div_ss(gain, add_ss(r, l));
  output[left] = add_ss(mul_ss(scale, l), output[left]);
  output[right] = add_ss(mul_ss(scale, r), output[right]);
}
}  // namespace msm2::wwise

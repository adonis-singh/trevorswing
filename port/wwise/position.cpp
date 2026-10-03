#include "msm2/wwise_position.h"

#include <bit>
#include <cstring>

#include "tse/simd.h"

namespace msm2::wwise {
namespace {
using simd::add_ss;
using simd::sub_ss;
using simd::mul_ss;
using simd::div_ss;
constexpr float F(uint32_t bits) { return std::bit_cast<float>(bits); }
float Abs(float x) { return F(std::bit_cast<uint32_t>(x) & 0x7fffffffu); }
float Neg(float x) { return F(std::bit_cast<uint32_t>(x) ^ 0x80000000u); }
bool Below(float x, float y) { return simd::comi_ss(simd::set_ss(x), simd::set_ss(y)).cf; }
bool Equal(float x, float y) { return simd::comi_ss(simd::set_ss(x), simd::set_ss(y)).zf; }
float Min(float x, float y) { return simd::cvtss_f32(simd::min_ss(simd::set_ss(x), simd::set_ss(y))); }
float Max(float x, float y) { return simd::cvtss_f32(simd::max_ss(simd::set_ss(x), simd::set_ss(y))); }
SoundPosition Position(const AttenuationRay& ray) {
  SoundPosition out;
  std::memcpy(&out, ray.geometry, sizeof out);
  return out;
}
std::array<float, 3> Delta(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  std::array<float, 3> out;
  for (unsigned i = 0; i < 3; ++i)
    out[i] = simd::cvtss_f32(simd::cvtpd_ps(simd::set_sd(simd::sub_sd(a[i], b[i]))));
  return out;
}
float Dot(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return add_ss(add_ss(mul_ss(a[1], b[1]), mul_ss(a[0], b[0])), mul_ss(a[2], b[2]));
}
float Length(const std::array<float, 3>& a) { return simd::sqrt_ss(Dot(a, a)); }
// Native shared polynomial constants 0x8c1b1c4..1dc; operation order is significant near |x|=1.
float AnglePolynomial(float x) {
  float p = sub_ss(mul_ss(x, F(0x42a8a11b)), F(0x4372b84f));
  p = add_ss(mul_ss(p, x), F(0x43836812));
  p = sub_ss(mul_ss(p, x), F(0x43031cc3));
  p = add_ss(mul_ss(p, x), F(0x41ed4ad5));
  p = sub_ss(mul_ss(p, x), F(0x3fb9d5d7));
  return mul_ss(p, x);
}
float ConeAngle(float x) {
  x = Max(Min(x, 1), -1);
  float a = sub_ss(F(0x3fc4dba2), AnglePolynomial(Abs(x)));
  return Below(x, 0) ? sub_ss(F(0x40490fdb), a) : a;
}
}  // namespace

void SetListenerPosition(AudioListener& listener, const SoundPosition& position) {
  listener.position = position.position;
  listener.front = listener.basis[2] = position.front;
  listener.basis[1] = position.up;
  const auto& f = position.front;
  const auto& u = position.up;
  listener.basis[0] = {sub_ss(mul_ss(f[2], u[1]), mul_ss(f[1], u[2])),
                       sub_ss(mul_ss(f[0], u[2]), mul_ss(u[0], f[2])),
                       sub_ss(mul_ss(u[0], f[1]), mul_ss(f[0], u[1]))};
}

float PositionRay(const AudioListener& listener, float emitterScaling, bool sameObject, AttenuationRay& ray) {
  const auto emitter = Position(ray);
  const auto delta = Delta(emitter.position, listener.position);
  const float length = Length(delta);
  float distance = length;
  if (listener.distanceProbe)
    distance = Length(Delta(emitter.position, listener.probePosition.value_or(listener.position)));
  if (length > 0) {
    ray.angle = ConeAngle(Neg(div_ss(Dot(delta, emitter.front), length)));
    ray.listenerAngle = ConeAngle(div_ss(Dot(delta, listener.front), length));
  } else ray.angle = ray.listenerAngle = 0;
  float scale = listener.scaling;
  if (!sameObject) scale = mul_ss(scale, emitterScaling);
  std::memcpy(ray.filters + 8, &scale, sizeof scale);  // ray +0x60
  return ray.distance = div_ss(distance, scale);
}

std::array<float, 2> ListenerAngles(const AudioListener& listener, const AttenuationRay& ray) {
  const auto delta = Delta(Position(ray).position, listener.position);
  const float distance = listener.distanceProbe ? Length(delta) : ray.distance;
  if (!(distance > 0)) return {0, 0};
  const float x = Dot(delta, listener.basis[0]);
  float y = Dot(delta, listener.basis[1]);
  const float z = Dot(delta, listener.basis[2]);
  float azimuth;
  if (Equal(z, 0)) {
    if (Equal(x, 0)) {
      if (Equal(y, 0)) return {0, 0};
      return {0, y > 0 ? F(0x3fc90fdb) : F(0xbfc90fdb)};
    }
    azimuth = x > 0 ? F(0x3fc90fdb) : F(0xbfc90fdb);
  } else {
    const float ratio = div_ss(x, z);
    if (Below(Abs(ratio), 1)) {
      azimuth = div_ss(ratio, add_ss(mul_ss(mul_ss(ratio, F(0x3e8f5c29)), ratio), 1));
      if (Below(z, 0)) azimuth = Below(x, 0) ? sub_ss(azimuth, F(0x40490fdb))
                                                          : add_ss(azimuth, F(0x40490fdb));
    } else {
      azimuth = sub_ss(F(0x3fc90fdb), div_ss(ratio, add_ss(mul_ss(ratio, ratio), F(0x3e8f5c29))));
      if (Below(x, 0)) azimuth = sub_ss(azimuth, F(0x40490fdb));
    }
  }
  y = div_ss(y, distance);
  y = Below(y, -1) ? -1 : Min(y, 1);
  float elevation = add_ss(AnglePolynomial(Abs(y)), F(0x3d06871e));
  if (Below(y, 0)) elevation = Neg(elevation);
  return {azimuth, elevation};
}

RaySelection SelectListenerRays(std::span<const AttenuationRay> rays, uint64_t listener,
                               uint32_t route, float referenceGain, float minimumGain) {
  RaySelection out;
  const float normalizer = referenceGain > minimumGain ? div_ss(1, referenceGain) : 1;
  for (const AttenuationRay& ray : rays) {
    uint64_t key;
    float value;
    std::memcpy(&key, reinterpret_cast<const uint8_t*>(&ray) + 0x80, sizeof key);
    if (key != listener) continue;
    std::memcpy(&value, reinterpret_cast<const uint8_t*>(&ray) + 0x64, sizeof value);
    if (!Below(value, 0) && (out.minimumIndex == UINT32_MAX || Below(value, out.minimum))) {
      out.minimum = value;
      out.minimumIndex = uint32_t(out.rays.size());
    }
    const float gain = route == 0 ? ray.dry : route == 1 ? ray.gameAux : route == 2 ? ray.userAux : 1;
    out.rays.push_back({&ray, mul_ss(gain, normalizer)});
  }
  return out;
}

void NormalizeRaySpread(float spread, float focus, std::span<RayMix> rays) {
  // Native0x8c1b1a4..1c0 polynomials, percentages clamped with COMISS/MINSS semantics.
  const auto clamp = [](float x) { return Below(x, 0) ? 0 : Min(x, 100); };
  const auto spreadGain = [&](float x) {
    x = clamp(x);
    float p = sub_ss(mul_ss(x, F(0x3579b7d2)), F(0x3937fd25));
    p = sub_ss(mul_ss(p, x), F(0x3a96f69f));
    return add_ss(mul_ss(p, x), F(0x3f7bfb6d));
  };
  const auto focusGain = [&](float x) {
    x = clamp(x);
    const float p = sub_ss(F(0x3b4f9bd8), mul_ss(mul_ss(x, F(0x2f110a24)), x));
    return Min(add_ss(mul_ss(p, x), F(0x3f7b749a)), 1);
  };
  const float invSpread = div_ss(1, spreadGain(spread));
  const float invFocus = div_ss(1, focusGain(focus));
  for (RayMix& mix : rays) {
    float raySpread, rayFocus;
    std::memcpy(&raySpread, mix.ray->tail, sizeof raySpread);
    std::memcpy(&rayFocus, mix.ray->tail + 4, sizeof rayFocus);
    const float gain = mul_ss(mul_ss(spreadGain(raySpread), invSpread), mix.gain);
    mix.gain = mul_ss(mul_ss(focusGain(rayFocus), invFocus), gain);
  }
}

void PositionParameters(uint64_t object, uint16_t mask, const AudioListener& listener,
                        const AttenuationRay& ray, float speed, float extra, BuiltinParameterEnv& env) {
  constexpr float degrees = F(0x42652ee0);  // 0x530c2a0
  if (mask & 1) env.Set(object, 1, ray.distance);
  if (mask & 8) env.Set(object, 4, mul_ss(ray.angle, degrees));
  if (mask & 64) env.Set(object, 7, mul_ss(ray.listenerAngle, degrees));
  if (mask & 6) {
    const auto angles = ListenerAngles(listener, ray);
    if (mask & 2) env.Set(object, 2, mul_ss(angles[0], degrees));
    if (mask & 4) env.Set(object, 3, mul_ss(angles[1], degrees));
  }
  if (mask & 16) env.Set(object, 5, ray.obstruction);
  if (mask & 32) env.Set(object, 6, ray.occlusion);
  if (mask & 128) env.Set(object, 8, speed);
  if (mask & 256) env.Set(object, 9, extra);
}
}  // namespace msm2::wwise

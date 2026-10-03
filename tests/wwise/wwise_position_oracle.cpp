// Entire native ray bytes, spherical angles and ordered built-in subscriptions vs 4db82a0/4dba790/4df7d60.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "msm2/wwise_position.h"
#include "oracle.h"
#include "tse/simd.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
template<class T> void Put(void* p, size_t at, T value) {
  std::memcpy(static_cast<uint8_t*>(p) + at, &value, sizeof value);
}
template<class T> T Get(const void* p, size_t at) {
  T out; std::memcpy(&out, static_cast<const uint8_t*>(p) + at, sizeof out); return out;
}
struct Query {
  uint64_t object;
  uint32_t id, bits;
  bool operator==(const Query&) const = default;
};
struct Env : BuiltinParameterEnv {
  std::vector<Query> calls;
  void Set(uint64_t object, uint32_t id, float value) override {
    calls.push_back({object, id, std::bit_cast<uint32_t>(value)});
  }
} nativeEnv;
MSABI void SetBuiltin(void*, uint32_t id, const void* key, float value) {
  // Native initialized key fields; padding/high bits of sentinel slots remain unspecified.
  if (Get<uint32_t>(key, 8) || Get<uint32_t>(key, 16) || Get<uint64_t>(key, 40) ||
      Get<uint8_t>(key, 24) != 255 || Get<uint8_t>(key, 32) != 255) std::abort();
  nativeEnv.Set(Get<uint64_t>(key, 0), id, value);
}
}
int main() {
  auto& o = ts::Oracle::get();
  const auto setListener = o.fn<MSABI void (*)(void*, const SoundPosition*)>(0x4dbbbf0);
  const auto position = o.fn<MSABI float (*)(const void*, const void*, void*)>(0x4db82a0);
  const auto angles = o.fn<MSABI void (*)(const void*, const void*, float*, float*)>(0x4dba790);
  const auto prepare = o.fn<MSABI void (*)(const SpatialFrame*, uint32_t, const AttenuationRay* const*, bool,
                                           uint8_t, const void*, void*, void*, SpatialFrame*)>(0x4db7870);
  const auto buildCurve = o.fn<MSABI void (*)(void*, const GraphPoint*, uint32_t, uint32_t)>(0x4cf39e0);
  const auto select = o.fn<MSABI uint32_t (*)(const void*, const void*, const AttenuationRay**, float*, float*, uint32_t*)>(0x4dbaa70);
  const auto spread = o.fn<MSABI void (*)(uint32_t, float, float, const AttenuationRay**, float*)>(0x4db85c0);
  const auto parameters = o.fn<MSABI void (*)(const void*, const void*, const void*, float, float)>(0x4df7d60);
  o.exe.patch_jump(0x4da2e40, (const void*)&SetBuiltin);
  std::mt19937_64 rng(0x82a0);
  const auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
  size_t checks = 0, bad = 0;
  const auto check = [&](const void* a, const void* b, size_t bytes, unsigned n, const char* what) {
    ++checks;
    if (std::memcmp(a, b, bytes)) {
      if (bad++ < 12) {
        std::printf("case %u %s", n, what);
        for (size_t i = 0; i + 4 <= bytes; i += 4)
          if (Get<uint32_t>(a, i) != Get<uint32_t>(b, i))
            std::printf(" +%zx:%08x/%08x", i, Get<uint32_t>(a, i), Get<uint32_t>(b, i));
        std::puts("");
      }
    }
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 200000; ++n) {
      AudioListener l;
      SoundPosition p;
      for (unsigned i = 0; i < 3; ++i) {
        l.position[i] = double(real(-1e6f, 1e6f));
        p.position[i] = l.position[i] + double(real(-1e3f, 1e3f));
        l.front[i] = real(-1.1f, 1.1f);
        p.front[i] = real(-1.1f, 1.1f);
        p.up[i] = real(-1, 1);
        for (unsigned j = 0; j < 3; ++j) l.basis[i][j] = real(-1, 1);
      }
      // Coincident, axes, signed zero/subnormals, nonorthogonal matrices and clamping endpoints.
      if (n % 8 < 4) {
        l.basis = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        p.position = l.position;
        if (n % 8) p.position[n % 8 - 1] += (n & 16) ? 10.0 : -10.0;
      }
      if (n % 17 == 0) {
        l.position = {};
        for (unsigned i = 0; i < 3; ++i)
          p.position[i] = double(std::bit_cast<float>(uint32_t(rng() & 0x807fffff)));
      }
      if (n % 19 == 0) p.front[n % 3] = std::bit_cast<float>(0x7fc12345u);
      l.scaling = n % 7 == 0 ? 0 : real(0.01f, 100);
      const float emitterScaling = real(0.01f, 100);
      const bool same = rng() & 1;
      l.distanceProbe = rng() & 1;
      if (rng() & 1) l.probePosition = std::array<double, 3>{real(-100, 100), real(-100, 100), real(-100, 100)};
      std::array<uint8_t, 0xa0> listener{};
      std::array<uint8_t, 0x80> emitter{}, owner{}, emitterOwner{}, probeOwner{};
      std::array<uint8_t, 0x20> probe{};
      SoundPosition probePos{};
      Put(listener.data(), 8, owner.data());
      Put(owner.data(), 0x58, uint64_t(123));
      Put(emitter.data(), 8, emitterOwner.data());
      Put(emitterOwner.data(), 0x58, uint64_t(same ? 123 : 456));
      Put(emitter.data(), 0x78, emitterScaling);
      std::memcpy(listener.data() + 0x78, l.position.data(), 24);
      std::memcpy(listener.data() + 0x60, l.front.data(), 12);
      std::memcpy(listener.data() + 0x3c, l.basis.data(), 36);
      Put(listener.data(), 0x90, l.scaling);
      if (l.distanceProbe) {
        Put(listener.data(), 0x98, probe.data());
        Put(probe.data(), 8, probeOwner.data());
        Put(probeOwner.data(), 0x38, uint16_t(l.probePosition.has_value()));
        probePos.position = l.probePosition.value_or(l.position);
        Put(probeOwner.data(), 0x20, &probePos);
      }
      if (n % 2 == 0) {
        SoundPosition transform;
        transform.position = l.position;
        transform.front = l.front;
        transform.up = l.basis[1];
        setListener(listener.data(), &transform);
        SetListenerPosition(l, transform);
        check(listener.data() + 0x3c, l.basis.data(), 36, n, "listener basis");
        check(listener.data() + 0x60, l.front.data(), 12, n, "listener front");
        check(listener.data() + 0x78, l.position.data(), 24, n, "listener position");
      }
      AttenuationRay a, b;
      auto* bytes = reinterpret_cast<uint8_t*>(&a);
      for (unsigned i = 0; i < sizeof a; ++i) bytes[i] = uint8_t(rng());
      std::memcpy(a.geometry, &p, sizeof p);
      b = a;
      const float want = position(listener.data(), emitter.data(), &a);
      const float got = PositionRay(l, emitterScaling, same, b);
      check(&want, &got, 4, n, "distance");
      check(&a, &b, sizeof a, n, "ray");
      std::array<float, 2> aa{};
      angles(listener.data(), &a, &aa[0], &aa[1]);
      const auto bb = ListenerAngles(l, b);
      check(aa.data(), bb.data(), 8, n, "angles");
      std::array<uint8_t, 0x50> obj{};
      const uint64_t id = rng();
      const uint16_t mask = uint16_t(n % 1024);
      Put(obj.data(), 8, id);
      Put(obj.data(), 0x48, mask);
      const float speed = real(-100, 100), extra = real(-1, 1);
      nativeEnv.calls.clear();
      parameters(obj.data(), &a, listener.data(), speed, extra);
      Env portEnv;
      PositionParameters(id, mask, l, b, speed, extra, portEnv);
      ++checks;
      if (nativeEnv.calls != portEnv.calls) {
        if (bad++ < 12) std::printf("case %u dispatch differs\n", n);
      }
    }
    Put(reinterpret_cast<void*>(o.exe.base + 0xaaaf1c8), 0, std::bit_cast<float>(0x37800000u));
    for (unsigned n = 0; n < 100000; ++n) {
      const uint32_t count = uint32_t(rng() % 17);
      const uint64_t key = rng() % 4;
      const uint32_t route = rng() % 5;
      const float reference = n % 3 ? real(-0.01f, 2) : std::bit_cast<float>(uint32_t(rng()));
      std::vector<AttenuationRay> rays(count);
      for (auto& ray : rays) {
        auto* bytes = reinterpret_cast<uint8_t*>(&ray);
        for (unsigned i = 0; i < sizeof ray; ++i) bytes[i] = uint8_t(rng());
        Put(&ray, 0x80, uint64_t(rng() % 4));
        if (n % 3) {
          ray.dry = real(-1, 2); ray.gameAux = real(-1, 2); ray.userAux = real(-1, 2);
          Put(&ray, 0x64, real(-1, 1));
          Put(&ray, 0x8c, real(-100, 200)); Put(&ray, 0x90, real(-100, 200));
        }
      }
      std::array<uint8_t, 0x1b0> context{};
      std::array<uint8_t, 0x10> array{};
      Put(context.data(), 0x14, reference); Put(context.data(), 0x180, key);
      Put(context.data(), 0x1a4, route);
      Put(array.data(), 0, rays.data()); Put(array.data(), 8, count);
      std::array<const AttenuationRay*, 17> selected{};
      std::array<float, 17> gains{};
      float minimum = 9;
      uint32_t minimumIndex = 50;
      const uint32_t size = select(context.data(), array.data(), selected.data(), gains.data(), &minimum, &minimumIndex);
      auto got = SelectListenerRays(rays, key, route, reference, std::bit_cast<float>(0x37800000u));
      const uint32_t portSize = uint32_t(got.rays.size());
      check(&size, &portSize, 4, n, "selected count");
      check(&minimum, &got.minimum, 4, n, "selected minimum");
      check(&minimumIndex, &got.minimumIndex, 4, n, "selected minimum index");
      for (unsigned i = 0; i < std::min(size, portSize); ++i) {
        check(&selected[i], &got.rays[i].ray, sizeof(void*), n, "selected ray");
        check(&gains[i], &got.rays[i].gain, 4, n, "selected gain");
      }
      const float baseSpread = n % 3 ? real(-100, 200) : std::bit_cast<float>(uint32_t(rng()));
      const float baseFocus = n % 3 ? real(-100, 200) : std::bit_cast<float>(uint32_t(rng()));
      spread(size, baseSpread, baseFocus, selected.data(), gains.data());
      NormalizeRaySpread(baseSpread, baseFocus, got.rays);
      for (unsigned i = 0; i < std::min(size, portSize); ++i)
        check(&gains[i], &got.rays[i].gain, 4, n, "spread gain");
    }
    for (unsigned n = 0; n < 50000; ++n) {
      AudioListener l;
      SoundPosition listenerPos;
      for (unsigned j = 0; j < 3; ++j) {
        listenerPos.front[j] = real(-1, 1); listenerPos.up[j] = real(-1, 1);
        listenerPos.position[j] = real(-1e6f, 1e6f);
      }
      l.spatialized = (n % 7) != 0;
      SetListenerPosition(l, listenerPos);
      std::array<uint8_t, 0xa0> listener{};
      setListener(listener.data(), &listenerPos);
      listener[0x94] = l.spatialized;
      SpatialFrame base;
      for (unsigned j = 0; j < 3; ++j) {
        base.front[j] = real(-1, 1); base.up[j] = real(-1, 1); base.position[j] = real(-10, 10);
      }
      base.spread = real(-2, 2); base.focus = real(-2, 2); base.minimum = real(-2, 2); base.channelMask = rng();
      if (n % 13 == 0) {
        base.front[n % 3] = std::bit_cast<float>(uint32_t(0x80000000u & rng()));
        base.up[n % 3] = std::bit_cast<float>(uint32_t(rng() & 0x807fffff));
      }
      const unsigned count = 1 + rng() % 8;
      std::vector<AttenuationRay> rays(count);
      std::vector<const AttenuationRay*> ptrs;
      for (auto& ray : rays) {
        SoundPosition pos;
        for (unsigned j = 0; j < 3; ++j) {
          pos.front[j] = real(-1, 1); pos.up[j] = real(-1, 1);
          pos.position[j] = listenerPos.position[j] + real(-1000, 1000);
        }
        std::memcpy(ray.geometry, &pos, sizeof pos);
        Put(&ray, 0x58, real(-10, 110)); Put(&ray, 0x5c, real(-10, 110));
        Put(&ray, 0x60, real(0.01f, 10)); Put(&ray, 0x64, real(-10, 110));
        Put(&ray, 0x70, real(-10, 110)); Put(&ray, 0x78, uint32_t(rng()));
        ptrs.push_back(&ray);
      }
      Curve c;
      c.scaling = 0;
      c.points = {{0, real(-20, 120), uint32_t(rng() % 10)}, {500, real(-20, 120), 4},
                  {5000, real(-20, 120), 4}};
      RayCurve portSpread(c), portFocus(c);
      std::array<uint8_t, 24> nativeSpread{}, nativeFocus{};
      std::array<uint8_t, 100> spreadPoints{}, focusPoints{};
      Put(nativeSpread.data(), 0, spreadPoints.data()); Put(nativeSpread.data(), 8, uint32_t(5));
      Put(nativeFocus.data(), 0, focusPoints.data()); Put(nativeFocus.data(), 8, uint32_t(5));
      buildCurve(nativeSpread.data(), c.points.data(), 3, 0);
      buildCurve(nativeFocus.data(), c.points.data(), 3, 0);
      const unsigned which = n % 5;
      auto* spreadPtr = which & 1 ? &portSpread : nullptr;
      auto* focusPtr = which & 2 ? &portFocus : nullptr;
      void* nativeSpreadPtr = which & 1 ? nativeSpread.data() : nullptr;
      void* nativeFocusPtr = which & 2 ? nativeFocus.data() : nullptr;
      if (which == 4) {
        spreadPtr = focusPtr = &portSpread;
        nativeSpreadPtr = nativeFocusPtr = nativeSpread.data();
      }
      portSpread.segment = portFocus.segment = 1;
      Put(nativeSpread.data(), 0x10, 1u); Put(nativeFocus.data(), 0x10, 1u);
      if (n % 31 == 0) {
        base.front[n % 3] = std::bit_cast<float>(0x7fc12345u);
        base.up[(n + 1) % 3] = std::bit_cast<float>(0xffc98765u);
      }
      const bool transform = rng() & 1;
      const uint8_t type = rng() % 4;
      std::vector<SpatialFrame> want(count), got(count);
      prepare(&base, count, ptrs.data(), transform, type, listener.data(), nativeSpreadPtr, nativeFocusPtr, want.data());
      PrepareRayFrames(base, ptrs, transform, type, l, spreadPtr, focusPtr, got);
      check(want.data(), got.data(), count * sizeof(SpatialFrame), n, "spatial frames");
      check(nativeSpread.data() + 0x10, &portSpread.segment, 4, n, "spread cursor");
      check(nativeFocus.data() + 0x10, &portFocus.segment, 4, n, "focus cursor");
    }
  }
  simd::setcsr(oldCsr);
  std::printf("wwise position: 400000 geometry + 200000 selection + 100000 spatial cases, %zu checks, %zu mismatches\n", checks, bad);
  return bad ? 1 : 0;
}

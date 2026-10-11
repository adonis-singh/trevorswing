// A random but coherent scene for the ranged-target oracles (port/rangedtarget): one processor image per side (original / port, byte
// identical), the native-layout selection config both point at, and a few fake actors. The processor is first filled with random words, then
// the fields the pick machinery reads get plausible values: candidates and queries that refer to each other, the hero and camera frame, the
// stick directions, the config's per-action / instance-type / angle-region arrays (in both pointer forms) and the score constants.
#pragma once
#include "rt_oracle.h"

namespace rtest {

using msm2::Vec3;

struct Scene {
  static constexpr int kCandidates = 8, kActors = 4;
  alignas(16) uint8_t proc[2][msm2::rt::kProcessorSize];
  alignas(16) uint8_t cfg[0x8c8];
  alignas(16) uint8_t instance[8][0x50];
  alignas(16) uint8_t entries[8][0x20];
  alignas(16) uint8_t confidence[8][0x10];
  alignas(16) uint8_t regions[8][0x18];
  alignas(16) uint8_t actor[kActors][0x100];  // +8 / +0xc handle fields, +0x80 position, +0x90 flag words (0x108 / 0x10c at +0x98 / +0x9c)
  int actorOf[0x40];                          // handle & 0x3f -> actor index + 1

  // Both sides' processors identical; `queries` entries in the query list (0 .. 0xc0).
  void Randomize(Rng& r, int queries);

 private:
  void Array(Rng& r, size_t at, void* data, uint32_t count) {
    put<uint32_t>(cfg + at + 8, count);
    if (r.chance(50))
      put<uint64_t>(cfg + at, uint64_t(data));
    else
      put<uint64_t>(cfg + at, 0x8000000000000000ull | uint32_t(int32_t(uint64_t(data) - uint64_t(cfg + at))));
  }
  static float RegionAngle(Rng& r) {
    static const float k[] = {0, 45, 90, 135, 180, 30, 60, 120};
    return r.chance(50) ? k[r.u(8)] : r.f(0, 180, 4);
  }
  public:
  static Vec3 DirectionOf(Rng& r) { return Direction(r); }
 private:
  static Vec3 Direction(Rng& r) {
    const int mode = r.u(10);
    if (mode == 0) return {0, 0, 0};
    if (mode == 1) return {r.f(-1, 1), r.f(-1, 1), 0.0f};
    if (mode == 2) return {0.0f, r.f(-1, 1), 0.0f};
    if (mode == 3) return {r.f(-1, 1, 15), r.f(-1, 1, 15), r.f(-1, 1, 15)};
    return {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)};
  }
};

inline void Scene::Randomize(Rng& r, int nq) {
  using namespace msm2;
  uint8_t* p = proc[0];
  for (size_t b = 0; b < sizeof proc[0]; b += 8) put<uint64_t>(p + b, r.next());
  put64(p + rt::off::kSelection, cfg);

  // ---- the config
  for (size_t b = 0; b < sizeof cfg; b += 8) put<uint64_t>(cfg + b, r.next());
  const uint32_t actions = r.chance(10) ? 0 : r.u(6);
  for (auto& e : entries) {
    for (int b = 0; b < 0x20; ++b) e[b] = uint8_t(r.next());
    put<uint32_t>(e + 8, r.chance(30) ? 0 : uint32_t(1) << r.u(13));
    if (r.chance(30)) put<uint32_t>(e + 8, get<uint32_t>(e + 8) | uint32_t(r.next()));
    e[0xc] = r.chance(50);
    e[0xd] = r.chance(50);
    e[0x14] = r.chance(50);
    put<uint32_t>(e + 0x10, r.u(6));
    put<uint32_t>(e + 0x18, r.u(6));
  }
  put<uint32_t>(cfg + 0x4c0, r.u(5));
  Array(r, 0x4c8, entries, actions);
  put<uint32_t>(cfg + 0x4d0, actions);
  for (auto& e : instance) {
    for (int b = 0; b < 0x50; ++b) e[b] = uint8_t(r.next());
    e[0x44] = uint8_t(r.u(2));
    put<float>(e + 0x18, r.f(0, 5));
    put<float>(e + 0x1c, r.chance(10) ? get<float>(e + 0x18) : r.f(0, 10));
    put<float>(e + 0x20, r.f(0, 3));
    put<float>(e + 0x24, r.f(0, 10));
    put<float>(e + 0x28, r.chance(15) ? get<float>(e + 0x24) : r.f(0, 20));
    for (size_t o : {0x2c, 0x30}) put<float>(e + o, r.f(0, 3));
    put<float>(e + 0x34, r.f(0, 90));
    put<float>(e + 0x38, r.f(0, 2));
    put<float>(e + 0x3c, r.f(0, 2));
    put<float>(e + 0x40, r.chance(15) ? 1.0f : r.f(0.5f, 2.5f));
  }
  Array(r, 0x4b8, instance, 4);
  for (int k = 0; k < 8; ++k) {
    put<float>(confidence[k] + 8, RegionAngle(r));
    put<float>(confidence[k] + 0xc, r.f(0, 1.5f));
    put<float>(regions[k] + 0x10, RegionAngle(r));
    put<float>(regions[k] + 8, r.f(0, 90));
    put<float>(regions[k] + 0xc, r.f(0, 90));
  }
  Array(r, 0xf0, confidence, r.chance(10) ? 0 : r.u(7));
  Array(r, 0xe0, regions, r.chance(10) ? 0 : r.u(7));
  for (size_t o : {0x104, 0x108}) put<float>(cfg + o, r.f(0, 3));
  put<float>(cfg + 0x10c, r.f(0, 5));
  put<float>(cfg + 0x154, r.f(0.5f, 2));
  put<float>(cfg + 0x158, r.f(0, 12));
  put<float>(cfg + 0x498, r.f(0, 3));
  put<float>(cfg + 0x49c, r.f(0, 6));
  put<float>(cfg + 0x4a0, r.f(0, 3));
  for (size_t o : {0x4b0, 0x4b4}) put<float>(cfg + o, r.f(0, 2));
  for (size_t o : {0x4e8, 0x4ec, 0x4f0, 0x4f4}) put<float>(cfg + o, r.f(0, 120));
  for (size_t o = 0x5b0; o <= 0x5d4; o += 4) put<float>(cfg + o, r.f(0, 3));
  for (size_t base : {0x588, 0x598}) {  // occlusion thresholds {+8 relax, +0xc reject}
    put<float>(cfg + base + 8, r.f(0, 1));
    put<float>(cfg + base + 0xc, r.chance(80) ? r.f(0.8f, 1.6f) : r.f(0, 1));
  }

  // ---- the processor: hero, camera, stick, ranges
  const float s = r.chance(70) ? 6.0f : 30.0f;
  put<Vec3>(p + rt::off::kHeroPosition, {r.f(-s, s), r.f(-5, 5), r.f(-s, s)});
  put<Vec3>(p + 0x9f54, {r.f(-1, 1), 0.0f, r.f(-1, 1)});
  put<float>(p + 0x9f14, r.chance(20) ? 0.0f : r.f(0, 1.2f));
  put<Vec3>(p + 0xa034, Direction(r));
  for (size_t o : {0xa028, 0xa040, 0xa04c, 0xa058, 0xa1e4}) put<Vec3>(p + o, Direction(r));
  for (int t = 0; t < 13; ++t) {
    put<float>(p + 0xa0f8 + 8 * t, r.chance(25) ? 0.0f : r.f(-1, 20, 6));
    put<float>(p + 0xa0fc + 8 * t, r.chance(25) ? 0.0f : r.f(-1, 20, 6));
    put<float>(p + 0xa160 + 4 * t, r.f(0, 4));
  }
  p[0x9fe0] = r.chance(60) ? 0 : uint8_t(r.u(3));
  put<float>(p + 0x9fec, r.chance(25) ? 0.0f : r.f(0, 1, 6));
  put<uint32_t>(p + 0x9fa0, r.u(6));
  put<uint32_t>(p + 0x9fa4, r.u(6));
  put<uint32_t>(p + 0x9fa8, r.u(6));
  // the view frame the aim-view line reads (0x10e34c0)
  for (size_t off : {0x9f30, 0x9f34, 0x9f38}) put<float>(p + off, r.f(-s, s));
  for (size_t off : {0x9f00, 0x9f04, 0x9f08, 0x9f10, 0x9f14, 0x9f18, 0x9f20, 0x9f24, 0x9f28}) put<float>(p + off, r.f(-1, 1));
  put<Quat>(p + 0x9f40, {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)});
  for (size_t off : {0xa074, 0xa078, 0xa07c, 0xa08c, 0xa090, 0xa094}) put<float>(p + off, r.f(-3, 3));
  put<float>(p + 0xa098, r.f(0, 30));
  put<float>(p + 0x9f14, r.chance(20) ? 0.0f : r.f(0, 1.2f));  // the camera matrix element that is also the stick magnitude
  put<float>(p + 0xa070, r.chance(10) ? 0.2f : r.f(0, 0.5f));
  for (size_t off : {0x9f70, 0x9f74, 0x9f78}) put<float>(p + off, r.f(-s, s));
  put<Vec3>(p + 0xe54c, {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)});
  put<float>(p + 0xe578, r.chance(70) ? r.f(120, 180) : r.f(0, 180, 6));
  put<float>(p + 0xe588, r.chance(20) ? 0.0f : r.f(0, 90, 6));
  for (size_t o = 0x10010; o <= 0x1003c; o += 4) put<float>(p + o, r.chance(70) ? 1e30f * float(1 + ((o >> 2) & 15)) : r.f(-5, 5, 10));
  for (int t = 0; t < 13; ++t) put<uint32_t>(p + 0xffc0 + 4 * t, r.chance(50));
  for (size_t o = 0xcc00; o < 0xcc00 + 0x80 * 0x18; o += 4) put<float>(p + o, r.f(-1, 3));  // stage 8's per-candidate bias records

  // ---- candidates and the query list
  put<uint8_t>(p + rt::off::kCandidateCount, kCandidates);
  for (int k = 0; k < kCandidates; ++k) {
    uint8_t* c = p + rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
    put<uint32_t>(c + 0x24, r.u(6));
    put<uint16_t>(c + 0x2e, uint16_t(r.chance(85) ? r.next() & ~8u : r.next()));
    put<uint32_t>(c + 0x30, r.chance(20) ? 0 : uint32_t(r.next()));
    for (int t = 0; t < 13; ++t)
      for (int f = 0; f < 4; ++f) {
        float v = f == 0 ? r.f(-60, 10) : f == 1 ? r.f(-120, 20) : r.f(-1, 3);
        if (r.chance(25)) v = f < 2 ? 0.0f : 1.0f;
        put<float>(p + 0x22b0 + size_t(k) * 0xd0 + size_t(t) * 0x10 + 4 * f, v);
      }
    for (int o = 0; o < 2; ++o) put<float>(p + rt::off::kOcclusionAmounts + (size_t(k) * 2 + o) * 4, r.chance(60) ? 0.0f : r.f(0, 1.2f));
  }
  put<uint32_t>(p + rt::off::kTargetMask, r.chance(15) ? 0 : uint32_t(r.next()));
  p[rt::off::kQueryCount] = uint8_t(nq > 0x80 ? 0x80 : nq);  // stage 8's bias records cover 0x80 queries
  for (int j = 0; j < 0xc0; ++j) {
    uint8_t* q = p + rt::off::kQueries + size_t(j) * rt::kQueryStride;
    q[0] = uint8_t(r.chance(80) ? j & 0x7f : r.u(0x80));  // the query's own index: it addresses the bias records filled above
    q[1] = uint8_t(r.u(kCandidates));
    put<int16_t>(q + 2, int16_t(r.chance(70) ? r.u(3) : r.next()));
    put<uint16_t>(q + 4, uint16_t(r.chance(40) ? r.next() : r.chance(50) ? 0x1fffu : 1u << r.u(13)));
    put<uint16_t>(q + 6, uint16_t(r.next()));
    for (size_t o : {8, 0x14}) {
      put<float>(q + o, r.f(-s, s));
      put<float>(q + o + 4, r.f(-s / 2, s / 2));
      put<float>(q + o + 8, r.f(-s, s));
    }
    put<float>(q + 0x20, r.f(-1.5f, 1.5f));
    put<float>(q + 0x24, r.f(-1.5f, 1.5f));
    put<float>(q + 0x28, r.chance(25) ? 0.0f : r.f(-1, 3));
    put<float>(q + 0x30, r.f(-2, 2));
  }

  // ---- fake actors
  for (int a = 0; a < kActors; ++a) {
    for (int b = 0; b < 0x100; ++b) actor[a][b] = uint8_t(r.next());
    const Vec3 hero = get<Vec3>(p + rt::off::kHeroPosition);
    const int mode = int(r.u(12));
    Vec3 pos = {r.f(-s, s), r.f(-5, 5), r.f(-s, s)};
    if (mode == 0) pos = hero;  // zero direction
    else if (mode == 1) pos = {hero.x + std::ldexp(1.0f, int(r.u(6)) - 2), hero.y, hero.z};
    else if (mode == 2) pos = {hero.x, hero.y, hero.z + r.f(-9, 9)};
    else if (mode == 3) pos = {r.f(-1, 1, 20), r.f(-1, 1, 20), r.f(-1, 1, 20)};
    put<Vec3>(actor[a] + 0x80, pos);
  }
  for (int h = 0; h < 0x40; ++h) actorOf[h] = r.chance(70) ? 1 + int(r.u(kActors)) : 0;
  std::memcpy(proc[1], proc[0], sizeof proc[0]);
}

}  // namespace rtest

// The lifted deferred lighting programs (engine/shaders/msm2_CS_ApplyGBufferLighting_*.comp) against MSM2's own
// DXIL on the GPU (msm2_programs.h). A case lights a 128 x 64 G-buffer of random pixels in MSM2's encoding (normal,
// roughness, specular, albedo, flags, material, the model's T4 word) under a camera, a key light with shadow
// cascades into a depth atlas, cloud shadow and gobo, local lights and light volumes in the tiled light lookup, env
// probes, the sparse light grid, proxy lights, SSR, SSGI, AO and ray-traced shadow inputs, filled by their RDEF
// names. Every output word must be equal. A coverage copy of the lifted program (msm2_coverage.py) records which of
// its blocks the cases reach.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "msm2_programs.h"
#include "vk_oracle.h"

namespace {

using msm2test::Fail;

const std::vector<uint32_t> kLifted = {
#include "msm2_CS_ApplyGBufferLighting_DualAniso.comp.inc"
};
const std::vector<uint32_t> kCoverage = {
#include "msm2_CS_ApplyGBufferLighting_DualAniso.coverage.comp.inc"
};
#include "msm2_CS_ApplyGBufferLighting_DualAniso.coverage.h"

constexpr uint32_t kW = 128, kH = 64, kTilesX = kW / 8, kTilesY = kH / 8;
constexpr uint32_t kLights = 40, kProbes = 12, kVolumes = 8, kWords = 2, kShadow = 256, kCube = 16, kCubeMips = 5;

uint32_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

uint16_t Half(float f) {  // round to nearest, normal range only
  const uint32_t u = Bits(f), e = (u >> 23 & 255);
  if (e < 113) return uint16_t(u >> 16 & 0x8000);
  return uint16_t((u >> 16 & 0x8000) | ((e - 112) << 10) | ((u >> 13) & 0x3ff));
}

// A constant buffer or structured record written by byte offset (RDEF).
struct Words {
  std::vector<uint32_t> w;
  explicit Words(size_t bytes) : w(bytes / 4) {}
  void f(size_t at, std::initializer_list<float> v) {
    for (float x : v) w[at / 4] = Bits(x), at += 4;
  }
  void u(size_t at, uint32_t v) { w[at / 4] = v; }
};

struct Case {
  const char* name;
  uint32_t seed;
  float keyShadow;      // fraction of the atlas texels that shadow the receivers
  uint32_t rtFlags, featureFlags, performanceMode;
  bool farPixels;       // half the pixels beyond the light grid's fine range
  float keyTaps = 1, normalTaps = 1;  // m_KeyLightTapScale, m_NormalLightTapScale: -1, -3, -5, -32 pick tap patterns
  uint32_t lightWords = kWords, probeWords = kWords;
  uint32_t miscFlags = 0;  // viewport m_MiscFlags (2048: SSGI)
  bool keyExtras = true;   // key light disc, cloud shadow and gobo
};

struct Scene {
  Words viewport{608}, world{1184};
  std::vector<uint32_t> work, depth, gb0, gb1, gb2, materials, lights, volumes, probes, gridLookup, gridData, proxyLookup,
      proxyArrays, lightLookup, probeLookup, rtShadows;
  std::vector<uint8_t> depthTex, gb0Tex, gb1Tex, gb2Tex, aoSsr, ssr, ssgi, noise, atlas, cloud, gobo, probeDefault, probeArray,
      lightLookupTex, probeLookupTex, rtShadowsTex;
};

template <typename T>
std::vector<uint8_t> Bytes(const std::vector<T>& v) {
  std::vector<uint8_t> b(v.size() * sizeof(T));
  std::memcpy(b.data(), v.data(), b.size());
  return b;
}

std::vector<uint8_t> Halves(std::mt19937& rng, size_t n, float lo, float hi) {
  std::uniform_real_distribution<float> d(lo, hi);
  std::vector<uint16_t> h(n);
  for (uint16_t& x : h) x = Half(d(rng));
  return Bytes(h);
}

std::vector<uint8_t> Random8(std::mt19937& rng, size_t n) {
  std::vector<uint8_t> b(n);
  for (uint8_t& x : b) x = uint8_t(rng());
  return b;
}

Scene Build(const Case& c) {
  std::mt19937 rng(c.seed);
  std::uniform_real_distribution<float> u01(0, 1), u11(-1, 1);
  Scene s;
  const float cam[3] = {2, 1.5f, 6};
  // View space: x right, y up, z = depth forward; world = x r0 + y r1 + z r2 + r3.
  Words& vp = s.viewport;
  vp.f(0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, cam[0], cam[1], cam[2], 1});
  vp.f(64, {1.2f, 0, 0, 0, 0, 2.4f, 0, 0, 0, 0, 0, -1, 0, 0, 0.1f, 0});
  vp.f(128, {1.2f, 0, 0, 0.01f, 0, 2.4f, 0, 0, 0, 0, 0, -1, 0, 0, 0.1f, 0});
  vp.f(192, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, cam[0] - 0.01f, cam[1], cam[2], 1});
  vp.f(464, {0.8333f, -1.6667f, 0.5f, 0.5f});
  vp.f(496, {1.6667f, -0.8333f, -0.8333f, 0.4167f});
  vp.f(512, {1, 0});
  vp.f(520, {0.1f, 1.0f / 0.1f});
  vp.f(528, {float(kW), float(kH), 1});
  vp.f(544, {1.0f / kW, 1.0f / kH});
  vp.f(560, {0.1f, 4000, 0.37f, 0.61f, 1});
  vp.u(456, 3);
  vp.u(460, c.miscFlags);
  vp.u(540, Bits(5));

  Words& w = s.world;
  w.f(4, {12.5f, 1.0f / 60, 0.45f, 0.3f, 0, 0.1f});
  w.u(28, 77);
  w.f(32, {1.0f / 8, 1.0f / 8, 0.05f});
  w.u(44, c.lightWords);
  w.f(240, {0.7f, 1.0f, 0.8f, 0.6f, 1});
  w.f(268, {1.1f, 3.0f, 2.8f, 2.5f, 0.02f});
  const float kl[3] = {0.36f, 0.8f, 0.48f};
  w.f(288, {kl[0], kl[1], kl[2], 1.3f});
  // Key light cascades: light = sum of p_k WorldToLight_k.xyz (p from the camera); cascade i: atlas uv = light xy *
  // LodScale.xy + LodBias.xy, depth reference = light z * LodScale.z + LodBias.z (0.4-1 here, compared >= the texel).
  w.f(304, {1.0f, 1.0f, 0.0f, 4.0f});
  w.f(320, {cam[0], cam[1], cam[2], 0.002f});
  // Cascade fit: plane j = 0.03 (x, y, -z)_j + offset_j, clamped; 1 where the position is outside the near cascades.
  w.f(336, {0.03f, 0, 0, 0, 0, 0.03f, 0, 0, 0, 0, -0.03f, 0, 0.3f, 0.3f, 0.2f, 0.1f});
  w.f(400, {0.8f, 0, -0.6f, 0.1f, -0.29f, 0.88f, -0.38f, -0.2f, 0.53f, 0.48f, 0.7f, 0.5f});
  for (int i = 0; i < 8; ++i) {
    const float k = 0.25f / float(1 << i), x = 0.25f + 0.5f * float(i & 1), y = 0.25f + 0.5f * float(i >> 1 & 1);
    w.f(448 + 16 * i, {k, -k, -0.02f, (i & 1) ? 1.25f : 0.0005f});
    w.f(576 + 16 * i, {x, y, 0.5f, 0});
    w.f(704 + 16 * i, {x - 0.249f, y - 0.249f, x + 0.249f, y + 0.249f});
  }
  w.f(832, {0.1f, 0.1f, 0.5f, c.keyExtras ? 0.5f : 0});
  w.f(848, {c.keyExtras ? 0.01f : 0, 0.01f, 0.3f, 0.7f});
  w.f(864, {cam[0], cam[1], cam[2], 0.15f, 1, 0.95f, 0.9f, 0.5f, cam[0], cam[1], cam[2], 0.2f});
  w.f(912, {0.05f});
  w.u(916, 1);
  w.f(920, {0.5f, 1.0f});
  w.u(928, 4);
  w.u(932, c.performanceMode);
  w.f(936, {1, 0.3f, 1, 0.95f, 0.9f, 2.0f, 0.8f, 0.5f, 0.05f});
  w.u(972, c.probeWords);
  w.f(976, {0.2f, 0.5f, 0.1f, 0.2f, 0.3f, 0.1f, 0, 1});
  w.f(1008, {cam[0], cam[1], cam[2], 0.4f});
  w.u(1024, 0xffffffffu);
  w.f(1028, {0.18f, 0.5f, 1.0f});
  w.f(1068, {1.0f});
  w.u(1084, c.rtFlags);
  w.f(1136, {5, 0.1f, 0.5f, c.keyExtras ? 0.0047f : 0, c.keyTaps, c.normalTaps});
  w.u(1164, c.featureFlags);
  w.f(1172, {1.5f});

  // G-buffer.
  s.depth.resize(kW * kH);
  s.gb0.resize(2 * kW * kH);
  s.gb1.resize(2 * kW * kH);
  s.gb2.resize(kW * kH);
  for (uint32_t p = 0; p < kW * kH; ++p) {
    const bool far = c.farPixels && (rng() & 1);
    s.depth[p] = Bits(far ? 300 + 4000 * u01(rng) : 0.5f + 30 * u01(rng));
    s.gb0[2 * p] = rng();
    const uint32_t kind = rng() % 16;
    s.gb0[2 * p + 1] = (rng() & 0x1fffffffu) | (kind < 13 ? 0x80000000u : rng() & 0xe0000000u);
    s.gb1[2 * p] = rng();
    const uint32_t m = rng() % 6;
    s.gb1[2 * p + 1] = (m < 4 ? m : 0xffffu) << 16 | (rng() & 0xffff);
    s.gb2[p] = rng();
  }
  s.depthTex = Bytes(s.depth);
  s.gb0Tex = Bytes(s.gb0);
  s.gb1Tex = Bytes(s.gb1);
  s.gb2Tex = Bytes(s.gb2);
  for (uint32_t t = 0; t < kTilesX * kTilesY; ++t) {
    const uint32_t e = (t / kTilesX) << 12 | (t % kTilesX) | (rng() & 0x3ffu) << 22;
    s.work.push_back(e);
    s.work.push_back(e | 2048);
  }
  s.materials.resize(4 * 24);
  for (uint32_t& x : s.materials) x = rng();
  for (uint32_t m = 0; m < 4; ++m) s.materials[m * 24 + 1] = uint32_t(Half(0.2f + 0.2f * float(m))) | uint32_t(Half(0.9f)) << 16;

  // Local lights near the visible surfaces, a bit per light in every tile's words.
  s.lights.resize(kLights * 32);
  for (uint32_t i = 0; i < kLights; ++i) {
    Words r(128);
    const float ax = u11(rng), ay = u11(rng), az = 0.5f + u01(rng), n = std::sqrt(ax * ax + ay * ay + az * az);
    const float bulb = (rng() & 3) ? 0.05f * u01(rng) : -0.05f * u01(rng), length = (rng() % 3) ? 0.3f * u01(rng) : 0;
    r.f(0, {1, 0, 0, bulb, 0, 1, 0, length, ax / n, ay / n, -az / n, 0.1f * u01(rng)});
    r.f(48, {cam[0] + 8 * u11(rng), cam[1] + 4 * u11(rng), cam[2] - 3 - 20 * u01(rng), 1.0f / (2 + 20 * u01(rng))});
    r.f(64, {5 * u01(rng), 5 * u01(rng), 5 * u01(rng), u01(rng), 0.2f + 0.7f * u01(rng), 1.5f + 3 * u01(rng), 0.1f,
             40 + 40 * u01(rng)});
    r.u(96, rng() & 0x00ff00ffu);
    r.u(100, rng());
    r.u(104, (rng() & 3) ? rng() & 0x00070007u : 0xffff0000u | (rng() & 7));
    // clip, shadow map and shadow volume ranges of light volumes: count << 16 | first
    for (size_t at : {108, 112, 116}) r.u(at, (rng() & 1) ? 0 : (1 + rng() % 3) << 16 | rng() % (kVolumes - 3));
    r.f(120, {1.0f + u01(rng)});
    std::copy(r.w.begin(), r.w.end(), s.lights.begin() + 32 * i);
  }
  s.volumes.resize(kVolumes * 32);
  for (uint32_t i = 0; i < kVolumes; ++i) {
    Words r(128);
    // As clip volumes the rows and (FalloffNeg, ShadowTexelScale) are planes on (world, 1), inside where all are
    // positive: odd volumes hold the scene.
    if (i & 1)
      r.f(0, {0.02f, 0, 0, 1, -0.02f, 0, 0, 1, 0, 0.02f, 0, 1, 0, -0.02f, 0, 1});
    else
      r.f(0, {0.2f, 0, 0, -cam[0] * 0.2f, 0, 0.2f, 0, -cam[1] * 0.2f, 0, 0, 0.2f, 0.5f, 0, 0, 0, 1});
    const float x = 0.25f * float(i % 4), y = 0.5f * float(i / 4 % 2);
    const bool fades = i % 3 != 0;
    const float neg = (i & 1) ? 0 : 0.3f, texel = (i & 1) ? 1 : 0.001f;
    r.f(64, {x, y, x + 0.25f, y + 0.5f, 1, 1, 1, fades ? 0.5f + 0.5f * u01(rng) : 0, neg, neg, neg, texel, 0.2f, 0.2f, 0.2f,
             fades ? 0.1f : 0});
    std::copy(r.w.begin(), r.w.end(), s.volumes.begin() + 32 * i);
  }
  s.lightLookup.resize(kTilesX * kTilesY * kWords);
  for (uint32_t& x : s.lightLookup) x = rng() & rng() & rng();
  s.lightLookupTex = Bytes(s.lightLookup);

  // Env probes: boxes around the camera's view, cube array layers per probe.
  s.probes.resize(kProbes * 32);
  for (uint32_t i = 0; i < kProbes; ++i) {
    Words r(128);
    const float ext = 4 + 20 * u01(rng);
    r.f(0, {1, 0, 0, 0.5f + 0.5f * u01(rng), 0, 1, 0, (rng() & 1) ? 1.0f : -1.0f, 0, 0, 1});
    r.f(32, {-cam[0] - 4 * u11(rng), -cam[1], -cam[2] + 10 * u01(rng)});
    r.u(44, rng() & 0xff);
    r.f(48, {1 / ext, 1 / ext, 1 / ext, float(i % 4), 2, 2, 2, ext * u01(rng), 2, 2, 2, ext * u01(rng), ext, ext, ext,
             ext * u01(rng), u11(rng), u11(rng), u11(rng)});
    r.u(124, rng() & 0x00ff00ffu);
    std::copy(r.w.begin(), r.w.end(), s.probes.begin() + 32 * i);
  }
  s.probeLookup.resize(kTilesX * kTilesY * kWords);
  for (uint32_t& x : s.probeLookup) x = rng() & ((1u << kProbes) - 1) & rng();
  s.probeLookupTex = Bytes(s.probeLookup);

  // Light grid: a level per lookup cell (low 3 bits) and a brick base (bits 12+); bricks of 16 B radiance records.
  s.gridLookup.resize(1u << 21);
  for (uint32_t& x : s.gridLookup) x = (rng() % 64) << 12 | (rng() % 6);
  s.gridData.resize(64u * 4096 * 4);
  for (uint32_t i = 0; i < s.gridData.size(); i += 4) {
    s.gridData[i] = Half(u01(rng)) | Half(u01(rng)) << 16;
    s.gridData[i + 1] = Half(u01(rng)) | Half(u01(rng)) << 16;
    s.gridData[i + 2] = Half(u01(rng)) | Half(u01(rng)) << 16;
    s.gridData[i + 3] = rng();
  }
  s.proxyLookup.resize(1u << 16);
  for (uint32_t& x : s.proxyLookup) x = (rng() & 7) ? 0 : (rng() % 64) | (1 + rng() % 4) << 16;
  s.proxyArrays.resize(4 * 128);
  for (uint32_t i = 0; i < s.proxyArrays.size(); i += 4) {
    s.proxyArrays[i] = Half(4 * u11(rng)) | Half(4 * u11(rng)) << 16;
    s.proxyArrays[i + 1] = Half(4 * u11(rng)) | Half(3 * u01(rng)) << 16;
    s.proxyArrays[i + 2] = Half(2 * u01(rng)) | Half(2 * u01(rng)) << 16;
    s.proxyArrays[i + 3] = rng();
  }

  // Screen inputs and textures.
  s.aoSsr = Random8(rng, kW * kH * 4);
  s.ssr = Halves(rng, kW * kH * 4, 0, 2);
  s.ssgi = Halves(rng, kW * kH * 4, 0, 1);
  s.noise = Random8(rng, 128 * 128 * 64 * 4);
  std::vector<float> atlas(kShadow * kShadow);
  for (float& d : atlas) d = u01(rng) < c.keyShadow ? 1.0f : 0.3f * u01(rng);
  s.atlas = Bytes(atlas);
  s.cloud = Halves(rng, 64 * 64 * 4, 0, 1);
  s.gobo = Random8(rng, 64 * 64 * 4);
  size_t cubeTexels = 0;
  for (uint32_t m = 0; m < kCubeMips; ++m) cubeTexels += size_t(kCube >> m) * (kCube >> m);
  s.probeDefault = Halves(rng, 6 * cubeTexels * 4, 0, 1.5f);
  s.probeArray = Halves(rng, 4 * 6 * cubeTexels * 4, 0, 1.5f);
  s.rtShadows.resize(kW * kH);
  for (uint32_t& x : s.rtShadows) x = rng();
  s.rtShadowsTex = Bytes(s.rtShadows);
  return s;
}

VkOracle::Resources Bind(Scene& s, std::vector<uint32_t>* out, std::vector<uint32_t>* coverage) {
  using K = VkOracle::BufferKind;
  VkOracle::Resources r;
  r.buffers = {{{0, 0}, K::Uniform, &s.viewport.w},
               {{0, 6}, K::Uniform, &s.world.w},
               {{1, 56}, K::UniformTexel, &s.work},
               {{1, 102}, K::UniformTexel, &s.materials},
               {{1, 73}, K::UniformTexel, &s.lights},
               {{1, 74}, K::UniformTexel, &s.volumes},
               {{1, 61}, K::UniformTexel, &s.probes},
               {{1, 75}, K::UniformTexel, &s.gridLookup},
               {{1, 76}, K::UniformTexel, &s.gridData},
               {{1, 80}, K::UniformTexel, &s.proxyLookup},
               {{1, 105}, K::UniformTexel, &s.proxyArrays, VK_FORMAT_R32G32B32A32_UINT}};
  if (coverage) r.buffers.push_back({{6, 0}, K::StorageTexel, coverage});
  const auto im = [](uint32_t b, VkFormat f, VkImageViewType v, uint32_t w, uint32_t h, uint32_t layers, uint32_t mips,
                     const std::vector<uint8_t>* d) { return VkOracle::Image{{1, b}, f, v, w, h, 1, layers, mips, d}; };
  r.images = {im(116, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.depthTex),
              im(118, VK_FORMAT_R32G32_UINT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.gb0Tex),
              im(119, VK_FORMAT_R32G32_UINT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.gb1Tex),
              im(120, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.gb2Tex),
              im(66, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.aoSsr),
              im(115, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.ssr),
              im(86, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.ssgi),
              im(107, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 128, 128, 64, 1, &s.noise),
              im(64, VK_FORMAT_D32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kShadow, kShadow, 1, 1, &s.atlas),
              im(65, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, 64, 64, 1, 1, &s.cloud),
              im(69, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_VIEW_TYPE_2D, 64, 64, 1, 1, &s.gobo),
              im(58, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_CUBE, kCube, kCube, 6, kCubeMips, &s.probeDefault),
              im(60, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_CUBE_ARRAY, kCube, kCube, 24, kCubeMips, &s.probeArray),
              im(71, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, kTilesX, kTilesY, kWords, 1, &s.lightLookupTex),
              im(59, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, kTilesX, kTilesY, kWords, 1, &s.probeLookupTex),
              im(99, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.rtShadowsTex)};
  r.samplers = {{{3, 0}, VK_FILTER_NEAREST, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_COMPARE_OP_NEVER, 1},
                {{3, 2}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_COMPARE_OP_NEVER, 1},
                {{3, 4}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                 VK_COMPARE_OP_GREATER_OR_EQUAL, 1}};
  r.storageImages = {{{5, 0}, VK_FORMAT_R32G32B32A32_SFLOAT, kW, kH, out}};
  return r;
}

}  // namespace

int main() {
  const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
  const std::vector<uint32_t> ref = msm2test::Precise(msm2test::Translate(msm2test::ExeProgram(install, "CS_ApplyGBufferLighting_DualAniso")));
  const std::vector<uint32_t> lifted = msm2test::Precise(kLifted), coverage = msm2test::Precise(kCoverage);
  VkOracle gpu;
  const Case cases[] = {
      {"base", 1, 0.3f, 0, 0, 0, false},
      {"far", 2, 0.3f, 0, 0, 0, true},
      {"lit", 3, 0.0f, 0, 0, 0, false},
      {"shadowed", 4, 1.0f, 0, 0, 0, false},
      {"rt flags", 5, 0.3f, 0xffffffffu, 0, 0, false},
      {"features", 6, 0.3f, 0, 0xffffffffu, 1, false},
      {"all flags", 7, 0.5f, 0xffffffffu, 0xffffffffu, 2, true},
      {"taps 1", 8, 0.3f, 0, 0, 0, false, -1, -1},
      {"taps 3", 9, 0.3f, 0, 64, 0, false, -3, -3},
      {"taps 5", 10, 0.3f, 0, 0, 0, false, -5, -5},
      {"taps 32", 11, 0.3f, 0, 64, 0, false, -32, -32},
      {"no lists", 12, 0.3f, 0, 0, 0, false, 1, 1, 0, 0},
      {"ssgi", 13, 0.3f, 0, 64, 0, false, 0.1f, 0.1f, kWords, kWords, 2048},
      {"few taps", 14, 0.0f, 0, 64, 0, false, 0.5f, 0.5f, kWords, kWords, 0, false},
  };
  int failures = 0;
  std::vector<uint32_t> reached(kBlocks);
  std::vector<uint64_t> hashes;
  for (const Case& c : cases) {
    Scene s = Build(c);
    const uint32_t groups = uint32_t(s.work.size());
    std::vector<uint32_t> out[2], cov(kBlocks), covOut;
    gpu.compute(ref, groups, Bind(s, &out[0], nullptr));
    gpu.compute(lifted, groups, Bind(s, &out[1], nullptr));
    gpu.compute(coverage, groups, Bind(s, &covOut, &cov));
    size_t differ = 0, written = 0, finite = 0;
    uint64_t hash = 1469598103934665603ull;
    for (size_t i = 0; i < out[0].size(); ++i) {
      differ += out[0][i] != out[1][i] || out[0][i] != covOut[i];
      written += out[0][i] != 0;
      finite += std::isfinite(std::bit_cast<float>(out[0][i]));
      hash = (hash ^ out[0][i]) * 1099511628211ull;
    }
    size_t blocks = 0;
    for (uint32_t k = 0; k < kBlocks; ++k) blocks += cov[k] != 0, reached[k] |= cov[k];
    std::printf("%-10s %zu words, %zu non-zero, %zu finite, %zu differ, %zu of %u blocks\n", c.name, out[0].size(), written, finite,
                differ, blocks, kBlocks);
    failures += differ != 0 || written < out[0].size() / 2;
    if (std::find(hashes.begin(), hashes.end(), hash) != hashes.end()) std::printf("%s gives an earlier case's output\n", c.name), ++failures;
    hashes.push_back(hash);
  }
  size_t total = 0;
  for (uint32_t k = 0; k < kBlocks; ++k) total += reached[k] != 0;
  std::printf("blocks reached by all cases: %zu of %u; not reached at lifted lines:", total, kBlocks);
  for (uint32_t k = 0; k < kBlocks; ++k)
    if (!reached[k]) std::printf(" %u", kBlockLines[k]);
  std::printf("\n");
  std::printf(failures ? "FAIL\n" : "PASS\n");
  return failures;
}

// The lifted deferred lighting programs (engine/shaders/msm2_CS_ApplyGBufferLighting_*.comp and the skin blur
// msm2_CS_SkinSSSBlur.comp after them) against MSM2's own
// DXIL on the GPU (msm2/programs.h). A case lights a 128 x 64 G-buffer of random pixels in MSM2's encoding (normal,
// roughness, specular, albedo, flags, material, the model's T4 word) under a camera, a key light with shadow
// cascades into a depth atlas, cloud shadow and gobo, local lights and light volumes in the tiled light lookup, env
// probes, the sparse light grid, proxy lights, SSR, SSGI (and its history), AO, BRDF lookup, skin profile, shadow
// prepass, ray-traced shadow and SSS blur inputs, filled by their RDEF names; the scene binds the union of the programs'
// resources. Every word of every output must be equal. A coverage copy of each lifted program (msm2_coverage.py)
// records which of its blocks the cases reach.
// With arguments, each is a dispatch dumped from an MSM2 frame capture (tests/render/capture): the game's own compiled
// program, MSM2's DXIL and the lifted program run on the game's inputs (CaptureMode).
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "msm2/programs.h"
#include "msm2_test.h"
#include "vk_programs.h"
#include "vk_msm2_lighting.h"
#include "vk_msm2_hero.h"
#include "msm2_hero.h"
#include "tse/renderer.h"
#include "stb_image_write.h"
using VkOracle = tse::vk::Programs;

namespace {

using msm2test::Fail;

namespace dualaniso {
const std::vector<uint32_t> kLifted = {
#include "msm2_CS_ApplyGBufferLighting_DualAniso.comp.inc"
};
const std::vector<uint32_t> kCoverage = {
#include "msm2_CS_ApplyGBufferLighting_DualAniso.coverage.comp.inc"
};
#include "msm2_CS_ApplyGBufferLighting_DualAniso.coverage.h"
}  // namespace dualaniso
namespace skin {
const std::vector<uint32_t> kLifted = {
#include "msm2_CS_ApplyGBufferLighting_Skin.comp.inc"
};
const std::vector<uint32_t> kCoverage = {
#include "msm2_CS_ApplyGBufferLighting_Skin.coverage.comp.inc"
};
#include "msm2_CS_ApplyGBufferLighting_Skin.coverage.h"
}  // namespace skin
namespace hair {
const std::vector<uint32_t> kLifted = {
#include "msm2_CS_ApplyGBufferLighting_Hair.comp.inc"
};
const std::vector<uint32_t> kCoverage = {
#include "msm2_CS_ApplyGBufferLighting_Hair.coverage.comp.inc"
};
#include "msm2_CS_ApplyGBufferLighting_Hair.coverage.h"
}  // namespace hair
namespace std_model {
const std::vector<uint32_t> kLifted = {
#include "msm2_CS_ApplyGBufferLighting_Std.comp.inc"
};
const std::vector<uint32_t> kCoverage = {
#include "msm2_CS_ApplyGBufferLighting_Std.coverage.comp.inc"
};
#include "msm2_CS_ApplyGBufferLighting_Std.coverage.h"
}  // namespace std_model
namespace sss {
const std::vector<uint32_t> kLifted = {
#include "msm2_CS_SkinSSSBlur.comp.inc"
};
const std::vector<uint32_t> kCoverage = {
#include "msm2_CS_SkinSSSBlur.coverage.comp.inc"
};
#include "msm2_CS_SkinSSSBlur.coverage.h"
}  // namespace sss

struct Program {
  const char* name;  // in Spider-Man2.exe's program table
  const std::vector<uint32_t>& lifted;
  const std::vector<uint32_t>& coverage;
  uint32_t blocks;
  const uint32_t* blockLines;
  uint32_t kind;  // GBuffer0.y >> 29 of the pixels it lights
};
const Program kPrograms[] = {
    {"CS_ApplyGBufferLighting_DualAniso", dualaniso::kLifted, dualaniso::kCoverage, dualaniso::kBlocks, dualaniso::kBlockLines, 4},
    {"CS_ApplyGBufferLighting_Skin", skin::kLifted, skin::kCoverage, skin::kBlocks, skin::kBlockLines, 1},
    {"CS_ApplyGBufferLighting_Hair", hair::kLifted, hair::kCoverage, hair::kBlocks, hair::kBlockLines, 3},
    {"CS_ApplyGBufferLighting_Std", std_model::kLifted, std_model::kCoverage, std_model::kBlocks, std_model::kBlockLines, 0},
    {"CS_SkinSSSBlur", sss::kLifted, sss::kCoverage, sss::kBlocks, sss::kBlockLines, 1},
};

constexpr uint32_t kW = 128, kH = 64, kTilesX = kW / 8, kTilesY = kH / 8;
constexpr uint32_t kOutputs = 6;  // u0-u5: Skin writes all, Hair u0 and u2, the others u0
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
  uint32_t miscFlags = 0;  // viewport m_MiscFlags (2048: SSGI, 32: Std's other key-light path)
  bool keyExtras = true;   // key light disc, cloud shadow and gobo
  float keyBias = 0.5f;    // m_KeyLightLodBias[c].z: below 0 Skin's shadow reference falls under -bias (thick skin)
  bool holes = false;      // half the depth texels 0 (Hair's history taps all miss)
};

struct Scene {
  Words viewport{608}, world{1184}, sssKernel{16};
  std::vector<uint32_t> work, depth, gb0, gb1, gb2, materials, lights, volumes, probes, gridLookup, gridData, proxyLookup,
      proxyArrays, lightLookup, probeLookup, rtShadows;
  std::vector<uint8_t> depthTex, gb0Tex, gb1Tex, gb2Tex, aoSsr, ssr, ssgi, noise, atlas, cloud, gobo, probeDefault, probeArray,
      lightLookupTex, probeLookupTex, rtShadowsTex, brdf, skinProfiles, historyDepth, history, velocity, shadowPrepass,
      sssColor, sssDepth, sssScale, sssSpecular, sssEighth;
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

// kind: the material kind (GBuffer0.y >> 29) of 13/16 of the pixels, the one the program lights.
Scene Build(const Case& c, uint32_t kind) {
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
    w.f(576 + 16 * i, {x, y, c.keyBias, 0});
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
    if (c.holes && (rng() & 1)) s.depth[p] = 0;
    s.gb0[2 * p] = rng();
    const uint32_t pick = rng() % 16;
    s.gb0[2 * p + 1] = (rng() & 0x1fffffffu) | (pick < 13 ? kind << 29 : rng() & 0xe0000000u);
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
  // Words 8/9 hold the field widths of the 64-bit material stream in G-buffer words 0/1 (word 8 bits 0-4, 5-9,
  // 10-14, 15-18, 19-23, 28-31, word 9 bits 0-2, 3-5, 6-9); CS_SkinSSSBlur indexes a two-word array with their
  // running sum, so it stays within 64.
  constexpr uint32_t kFields = 9, word[kFields] = {8, 8, 8, 8, 8, 8, 9, 9, 9},
                     shift[kFields] = {0, 5, 10, 15, 19, 28, 0, 3, 6}, bits[kFields] = {5, 5, 5, 4, 5, 4, 3, 3, 4};
  for (uint32_t m = 0; m < 4; ++m) {
    uint32_t left = 64;
    for (uint32_t f = 0; f < kFields; ++f) {
      const uint32_t mask = (1u << bits[f]) - 1, w = rng() % (std::min({mask, left, left / (kFields - f) * 2}) + 1);
      uint32_t& x = s.materials[m * 24 + word[f]];
      x = (x & ~(mask << shift[f])) | w << shift[f];
      left -= w;
    }
  }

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
  s.noise = Random8(rng, 128 * 128 * 128);  // the programs read layers 64-127
  std::vector<float> atlas(kShadow * kShadow);
  for (float& d : atlas) d = u01(rng) < c.keyShadow ? 0.0f : 1.0f - 0.3f * u01(rng);  // conventional Z (compare LESS)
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
  s.brdf = Halves(rng, 32 * 32 * 4, 0, 1);
  s.skinProfiles = Halves(rng, 256 * 4, 0, 1);
  std::vector<float> historyDepth(kW / 2 * kH / 2);
  for (float& d : historyDepth) d = 0.5f + 30 * u01(rng);
  s.historyDepth = Bytes(historyDepth);
  s.history = Halves(rng, kW / 2 * kH / 2 * 4, 0, 1);
  s.velocity = Halves(rng, kW / 2 * kH / 2 * 2, -0.02f, 0.02f);
  std::vector<float> prepass(kW * kH);
  for (float& d : prepass) d = u01(rng);
  s.shadowPrepass = Bytes(prepass);
  // SSS blur: the lit skin colour (u1-u5 of Skin in the game) at full and 1/8 size, view depth and blur scale.
  s.sssKernel.f(0, {1, 1, 0.04f, 0.08f});
  s.sssColor = Halves(rng, kW * kH * 4, 0, 1);
  s.sssSpecular = Halves(rng, kW * kH * 4, 0, 1);
  s.sssEighth = Halves(rng, kW / 8 * kH / 8 * 4, 0, 1);
  std::vector<float> sssDepth(kW * kH), sssScale(kW * kH);
  for (float& d : sssDepth) d = 0.5f + 30 * u01(rng);
  for (float& x : sssScale) {
    const float r = u01(rng);
    x = r < 0.1f ? 0 : r < 0.2f ? 0.5f * u01(rng) : 0.5f + 0.5f * u01(rng);
  }
  s.sssDepth = Bytes(sssDepth);
  s.sssScale = Bytes(sssScale);
  return s;
}

// The programs' static samplers as vkd3d-proton creates them (frame 14555): s0 point clamp, s2 anisotropic (maximum 1)
// clamp, s4 the shadow comparison, linear with point mips, LESS.
std::vector<VkOracle::Sampler> Samplers() {
  return {{{3, 0}, VK_FILTER_NEAREST, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_COMPARE_OP_NEVER, 0},
          {{3, 2}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_COMPARE_OP_NEVER, 1},
          {{3, 4}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
           VK_COMPARE_OP_LESS, 0}};
}

VkOracle::Resources Bind(Scene& s, std::vector<uint32_t> (&out)[kOutputs], std::vector<uint32_t>* coverage) {
  using K = VkOracle::BufferKind;
  VkOracle::Resources r;
  r.buffers = {{{0, 0}, K::Uniform, &s.viewport.w},
               {{0, 6}, K::Uniform, &s.world.w},
               {{0, 2}, K::Uniform, &s.sssKernel.w},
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
              im(53, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.shadowPrepass),
              im(86, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.ssgi),
              im(107, VK_FORMAT_R8_UNORM, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 128, 128, 128, 1, &s.noise),
              im(64, VK_FORMAT_D32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kShadow, kShadow, 1, 1, &s.atlas),
              im(65, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, 64, 64, 1, 1, &s.cloud),
              im(69, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_VIEW_TYPE_2D, 64, 64, 1, 1, &s.gobo),
              im(58, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_CUBE, kCube, kCube, 6, kCubeMips, &s.probeDefault),
              im(60, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_CUBE_ARRAY, kCube, kCube, 24, kCubeMips, &s.probeArray),
              im(71, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, kTilesX, kTilesY, kWords, 1, &s.lightLookupTex),
              im(59, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, kTilesX, kTilesY, kWords, 1, &s.probeLookupTex),
              im(99, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.rtShadowsTex),
              im(63, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 32, 32, 1, 1, &s.brdf),
              im(88, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_1D, 256, 1, 1, 1, &s.skinProfiles),
              im(49, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW / 2, kH / 2, 1, 1, &s.historyDepth),
              im(50, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW / 2, kH / 2, 1, 1, &s.history),
              im(51, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW / 2, kH / 2, 1, 1, &s.velocity),
              im(87, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.shadowPrepass),
              im(0, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.sssColor),
              im(1, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.sssDepth),
              im(3, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.sssScale),
              im(4, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW, kH, 1, 1, &s.sssSpecular),
              im(52, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_VIEW_TYPE_2D, kW / 8, kH / 8, 1, 1, &s.sssEighth)};
  r.samplers = Samplers();
  for (uint32_t k = 0; k < kOutputs; ++k) r.storageImages.push_back({{5, k}, VK_FORMAT_R32G32B32A32_SFLOAT, kW, kH, &out[k]});
  return r;
}

template <typename T>
std::vector<T> ReadFile(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) Fail(("open " + path).c_str());
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  std::vector<T> v(size_t(n) / sizeof(T));
  if (std::fread(v.data(), sizeof(T), v.size(), f) != v.size()) Fail(("read " + path).c_str());
  std::fclose(f);
  return v;
}

VkFormat FormatNamed(const std::string& n) {
  static const std::pair<const char*, VkFormat> kNames[] = {
      {"R32G32_UINT", VK_FORMAT_R32G32_UINT}, {"R32_UINT", VK_FORMAT_R32_UINT}, {"R8_UNORM", VK_FORMAT_R8_UNORM},
      {"R8G8_UNORM", VK_FORMAT_R8G8_UNORM}, {"B10G11R11_UFLOAT_PACK32", VK_FORMAT_B10G11R11_UFLOAT_PACK32},
      {"R32_SFLOAT", VK_FORMAT_R32_SFLOAT}, {"R16_SFLOAT", VK_FORMAT_R16_SFLOAT}, {"R16G16_SFLOAT", VK_FORMAT_R16G16_SFLOAT},
      {"R16G16B16A16_SFLOAT", VK_FORMAT_R16G16B16A16_SFLOAT}, {"D16_UNORM", VK_FORMAT_D16_UNORM},
      {"D32_SFLOAT", VK_FORMAT_D32_SFLOAT}, {"BC6H_UFLOAT_BLOCK", VK_FORMAT_BC6H_UFLOAT_BLOCK},
      {"R8G8B8A8_SRGB", VK_FORMAT_R8G8B8A8_SRGB}, {"R8G8B8A8_UNORM", VK_FORMAT_R8G8B8A8_UNORM},
      {"R32G32B32A32_UINT", VK_FORMAT_R32G32B32A32_UINT}};
  for (const auto& [name, f] : kNames)
    if (n == name) return f;
  Fail(("format " + n).c_str());
}

VkImageViewType ViewNamed(const std::string& n) {
  if (n == "1D" || n == "texture1D") return VK_IMAGE_VIEW_TYPE_1D;
  if (n == "2D" || n == "texture2D" || n == "utexture2D") return VK_IMAGE_VIEW_TYPE_2D;
  if (n == "2D_ARRAY" || n == "texture2DArray" || n == "utexture2DArray") return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
  if (n == "CUBE" || n == "textureCube") return VK_IMAGE_VIEW_TYPE_CUBE;
  if (n == "CUBE_ARRAY" || n == "textureCubeArray") return VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
  Fail(("view " + n).c_str());
}

VkFilter FilterNamed(const std::string& n) {
  if (n == "NEAREST") return VK_FILTER_NEAREST;
  if (n == "LINEAR") return VK_FILTER_LINEAR;
  Fail(("filter " + n).c_str());
}

VkSamplerAddressMode AddressNamed(const std::string& n) {
  if (n == "CLAMP_TO_EDGE") return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  if (n == "REPEAT") return VK_SAMPLER_ADDRESS_MODE_REPEAT;
  if (n == "MIRRORED_REPEAT") return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
  if (n == "CLAMP_TO_BORDER") return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
  Fail(("address mode " + n).c_str());
}

// One letter per channel, RenderDoc's order: R G B A 0 1.
VkComponentMapping SwizzleNamed(const std::string& n) {
  if (n.size() != 4) Fail(("swizzle " + n).c_str());
  VkComponentSwizzle c[4];
  for (int i = 0; i < 4; ++i) {
    const char* letters = "RGBA01";
    const char* at = std::strchr(letters, n[size_t(i)]);
    if (!at) Fail(("swizzle " + n).c_str());
    const VkComponentSwizzle kinds[] = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B,
                                        VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE};
    c[i] = kinds[at - letters];
  }
  return {c[0], c[1], c[2], c[3]};
}

VkCompareOp CompareNamed(const std::string& n) {
  static const std::pair<const char*, VkCompareOp> kNames[] = {
      {"NEVER", VK_COMPARE_OP_NEVER}, {"LESS", VK_COMPARE_OP_LESS}, {"EQUAL", VK_COMPARE_OP_EQUAL},
      {"LESS_OR_EQUAL", VK_COMPARE_OP_LESS_OR_EQUAL}, {"GREATER", VK_COMPARE_OP_GREATER},
      {"NOT_EQUAL", VK_COMPARE_OP_NOT_EQUAL}, {"GREATER_OR_EQUAL", VK_COMPARE_OP_GREATER_OR_EQUAL},
      {"ALWAYS", VK_COMPARE_OP_ALWAYS}};
  for (const auto& [name, op] : kNames)
    if (n == name) return op;
  Fail(("compare op " + n).c_str());
}

// One dispatch of an MSM2 frame capture (tests/render/capture: dump_dispatch.py, capture_bindings.py): its inputs as
// the game bound them, its read-write images as they were before it. The game's images after it are the expectation.
// `ours` binds them for the lifted program and MSM2's DXIL, `game` in vkd3d-proton's heap layout for the game's own
// compiled program.
struct Bindings {
  VkOracle::Resources resources;
  std::vector<uint32_t> module;
  std::vector<std::string> outputNames;
  std::vector<const std::vector<uint32_t>*> expected;
};
struct CaptureDispatch {
  std::string program;
  uint32_t groups = 0;
  std::deque<std::vector<uint32_t>> words;
  std::deque<std::vector<uint8_t>> bytes;
  Bindings ours, game;
};

void LoadBindings(const std::string& dir, const char* file, CaptureDispatch& c, Bindings& out) {
  using K = VkOracle::BufferKind;
  FILE* f = std::fopen((dir + "/" + file).c_str(), "r");
  if (!f) Fail(("open " + dir + "/" + file).c_str());
  char line[512];
  while (std::fgets(line, sizeof line, f)) {
    char a[64] = {}, b[64] = {}, kind[32] = {}, s1[64] = {}, s2[160] = {}, s3[160] = {};
    uint32_t set, binding, element, w, h, d, layers, mips, gy, gz;
    float aniso, minLod;
    VkOracle::Resources& r = out.resources;
    if (std::sscanf(line, "program %63s", a) == 1) {
      c.program = a;
    } else if (std::sscanf(line, "groups %u %u %u", &c.groups, &gy, &gz) == 3) {
      if (gy != 1 || gz != 1) Fail("capture groups are one-dimensional");
    } else if (std::sscanf(line, "module %159s", s2) == 1) {
      out.module = ReadFile<uint32_t>(dir + "/" + s2);
    } else if (std::sscanf(line, "push %159s", s2) == 1) {
      r.pushConstants = ReadFile<uint32_t>(dir + "/" + s2);
    } else if (std::sscanf(line, "%u %u %u %31s", &set, &binding, &element, kind) == 4) {
      const VkOracle::At at{set, binding, element};
      const std::string k = kind;
      if (k == "uniform" && std::sscanf(line, "%*u %*u %*u %*s %159s", s2) == 1) {
        r.buffers.push_back({at, K::Uniform, &c.words.emplace_back(ReadFile<uint32_t>(dir + "/" + s2))});
      } else if (k == "ssbo" && std::sscanf(line, "%*u %*u %*u %*s %159s", s2) == 1) {
        r.buffers.push_back({at, K::Storage, &c.words.emplace_back(ReadFile<uint32_t>(dir + "/" + s2))});
      } else if (k == "texel" && std::sscanf(line, "%*u %*u %*u %*s %63s %159s", s1, s2) == 2) {
        r.buffers.push_back({at, K::UniformTexel, &c.words.emplace_back(ReadFile<uint32_t>(dir + "/" + s2)), FormatNamed(s1)});
      } else if (k == "image") {
        const int fields=std::sscanf(line, "%*u %*u %*u %*s %63s %63s %u %u %u %u %u %f %63s %159s", a, b, &w, &h, &d, &layers,
                                    &mips, &minLod, s1, s2);
        if(fields!=10) {
          // Frame14555 predates explicit view min-Lod/swizzle; those views had min-Lod0 and RGBA components.
          if(std::sscanf(line,"%*u %*u %*u %*s %63s %63s %u %u %u %u %u %159s",a,b,&w,&h,&d,&layers,&mips,s2)!=8)
            Fail("invalid captured image binding");
          minLod=0;std::strcpy(s1,"RGBA");
        }
        r.images.push_back({at, FormatNamed(b), ViewNamed(a), w, h, d, layers, mips, &c.bytes.emplace_back(ReadFile<uint8_t>(dir + "/" + s2)),
                            minLod, SwizzleNamed(s1)});
      } else if (k == "storage" && std::sscanf(line, "%*u %*u %*u %*s %63s %u %u %159s %159s", a, &w, &h, s2, s3) == 5) {
        const std::vector<uint32_t>& before = c.words.emplace_back(ReadFile<uint32_t>(dir + "/" + s2));
        out.expected.push_back(&c.words.emplace_back(ReadFile<uint32_t>(dir + "/" + s3)));
        r.storageImages.push_back({at, FormatNamed(a), w, h, nullptr, &before});
        out.outputNames.push_back(s2);
      } else if (k == "sampler" && std::sscanf(line, "%*u %*u %*u %*s %63s %63s %63s %159s %f", a, b, s1, s2, &aniso) == 5) {
        const VkSamplerMipmapMode mip = FilterNamed(b) == VK_FILTER_LINEAR ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        r.samplers.push_back({at, FilterNamed(a), mip, AddressNamed(s1), CompareNamed(s2), aniso});
      } else if (k == "zero" && std::sscanf(line, "%*u %*u %*u %*s %63s", a) == 1) {
        const std::string glsl = a;
        if (set == 0) {
          r.buffers.push_back({at, K::Uniform, &c.words.emplace_back(16384)});
        } else if (glsl == "usamplerBuffer") {
          r.buffers.push_back({at, K::UniformTexel, &c.words.emplace_back(4)});
        } else if (glsl == "image2D") {
          r.storageImages.push_back({at, VK_FORMAT_R32G32B32A32_SFLOAT, 1, 1, &c.words.emplace_back()});
        } else {
          const VkImageViewType v = ViewNamed(glsl);
          const uint32_t n = v == VK_IMAGE_VIEW_TYPE_CUBE || v == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY ? 6 : 1;
          const VkFormat zf = glsl[0] == 'u' ? VK_FORMAT_R32_UINT : VK_FORMAT_R32_SFLOAT;
          r.images.push_back({at, zf, v, 1, 1, 1, n, 1, &c.bytes.emplace_back(4 * n)});
        }
      } else {
        Fail(("bindings line: " + std::string(line)).c_str());
      }
    }
  }
  std::fclose(f);
}

// Each captured dispatch runs three programs on the game's inputs: the game's own compiled program (in vkd3d-proton's
// layout), MSM2's DXIL through dxil-spirv and the lifted program. The first must give the game's output images, which
// shows the inputs, samplers and heap are reproduced; the other two are compared with the game word by word.
int CaptureMode(VkOracle& gpu, const std::string& install, int n, char** dirs) {
  int failures = 0;
  const msm2::assets::Archives archives(install);
  const tse::Msm2LightingLookups lookups(archives,install);
  uint64_t lookupBytes=0;
  for (int i = 0; i < n; ++i) {
    CaptureDispatch c;
    LoadBindings(dirs[i], "bindings.txt", c, c.ours);
    LoadBindings(dirs[i], "game.txt", c, c.game);
    for(auto& image:c.ours.resources.images) if(image.at.set==1 && image.data) {
      const msm2::assets::Texture* asset=nullptr;
      VkFormat format=VK_FORMAT_UNDEFINED;
      switch(image.at.binding) {
        case 63:asset=&lookups.brdf;format=VK_FORMAT_R16G16B16A16_SFLOAT;break;
        case 88:asset=&lookups.skinProfiles;format=VK_FORMAT_R8G8B8A8_SRGB;break;
        case 107:asset=&lookups.noise;format=VK_FORMAT_R8_UNORM;break;
      }
      if(!asset)continue;
      if(image.format!=format || image.width!=asset->width || image.height!=asset->height ||
         image.layers!=asset->layers || image.mips!=asset->mips || *image.data!=asset->data)
        Fail("installed native lighting lookup differs from captured binding");
      lookupBytes+=asset->data.size();
      image.data=&asset->data;
    }
    std::printf("native lookup bindings: %llu captured bytes equal; replay uses installed tables\n",(unsigned long long)lookupBytes);
    const Program* p = nullptr;
    for (const Program& q : kPrograms)
      if (c.program == q.name) p = &q;
    if (!p) Fail(("capture program " + c.program).c_str());
    // As the game and the engine run them: no NoContraction pass, the driver contracts as it does for the game.
    const std::vector<uint32_t> ref = msm2::programs::Translate(msm2::programs::ExeProgram(install, p->name));
    c.ours.resources.samplers = Samplers();
    // The work list holds each 8x8 tile twice, a 32-thread group per half (bit 11); both halves store the tile's
    // texel in the lower-resolution outputs, so there the game keeps whichever group ran last. The last two runs give
    // each half's value alone.
    VkOracle::Buffer* work = nullptr;
    for (VkOracle::Buffer& b : c.ours.resources.buffers)
      if (b.at.set == 1 && b.at.binding == 56) work = &b;
    if (!work) Fail("capture without a work list");
    const std::vector<uint32_t> fullWork(work->data->begin(), work->data->begin() + c.groups);
    std::vector<uint32_t> halfWork[2];
    for (uint32_t x : fullWork) halfWork[x >> 11 & 1].push_back(x);
    enum { kGame, kDxil, kLifted, kHalfA, kHalfB, kRuns };
    std::vector<std::vector<uint32_t>> out[kRuns];
    for (int run = 0; run < kRuns; ++run) {
      Bindings& b = run == kGame ? c.game : c.ours;
      out[run].resize(b.resources.storageImages.size());
      for (size_t k = 0; k < out[run].size(); ++k) b.resources.storageImages[k].data = &out[run][k];
      if (run != kGame) work->data = run <= kLifted ? &c.words.emplace_back(fullWork) : &halfWork[run - kHalfA];
      const std::vector<uint32_t>& program = run == kGame ? c.game.module : run == kDxil ? ref : p->lifted;
      gpu.compute(program, run == kGame ? c.groups : uint32_t(work->data->size()), b.resources);
    }
    size_t writtenWords=0;
    for (size_t k = 0, gk = 0, e = 0; k < c.ours.resources.storageImages.size(); ++k) {
      const std::vector<uint32_t>* before = c.ours.resources.storageImages[k].initial;
      if (!before) continue;
      while (c.game.outputNames[gk] != c.ours.outputNames[e]) ++gk;
      const std::vector<uint32_t>& game = *c.ours.expected[e];
      const bool packed = c.ours.resources.storageImages[k].format == VK_FORMAT_B10G11R11_UFLOAT_PACK32;
      const std::vector<uint32_t> fields = packed ? std::vector<uint32_t>{0, 11, 11, 11, 22, 10} : std::vector<uint32_t>{0, 8, 8, 8, 16, 8, 24, 8};
      size_t changed = 0;
      for (size_t w = 0; w < game.size(); ++w) changed += game[w] != (*before)[w];
      // Words of a run that differ from the game, those the other half-tile's group wrote (both halves write the word
      // and the game holds one of them), and of the rest the largest channel difference in format steps.
      struct Diff {
        size_t differ = 0, raced = 0, steps[4] = {};  // 1, 2, 3-15, 16+ steps
      };
      auto compare = [&](const std::vector<uint32_t>& got) {
        Diff d;
        for (size_t w = 0; w < game.size(); ++w) {
          const uint32_t g = game[w], l = got[w], a = out[kHalfA][k][w], b = out[kHalfB][k][w];
          if (l == g) continue;
          if (a != (*before)[w] && b != (*before)[w] && (g == a || g == b)) {
            ++d.raced;
            continue;
          }
          ++d.differ;
          uint32_t most = 0;
          for (size_t f = 0; f < fields.size(); f += 2) {
            const uint32_t mask = (1u << fields[f + 1]) - 1, x = l >> fields[f] & mask, y = g >> fields[f] & mask;
            most = std::max(most, x > y ? x - y : y - x);
          }
          ++d.steps[most <= 1 ? 0 : most == 2 ? 1 : most < 16 ? 2 : 3];
        }
        return d;
      };
      const Diff dg = compare(out[kGame][gk]), dd = compare(out[kDxil][k]), dl = compare(out[kLifted][k]);
      std::printf("%-33s %s u%u: %zu words, %zu written by the game; differ from the game (other half-tile's value): "
                  "game's program %zu (%zu), DXIL %zu (%zu), lifted %zu (%zu; channel steps 1: %zu, 2: %zu, 3-15: %zu, 16+: %zu)\n",
                  p->name, dirs[i], c.ours.resources.storageImages[k].at.binding, game.size(), changed, dg.differ, dg.raced,
                  dd.differ, dd.raced, dl.differ, dl.raced, dl.steps[0], dl.steps[1], dl.steps[2], dl.steps[3]);
      failures += dg.differ != 0 || dl.differ != 0;
      writtenWords+=changed;
      ++e;
    }
    // A capture may leave an optional output unchanged (Skin u1 in frame14555); every output still compares
    // against the game. Require work at dispatch level rather than incorrectly requiring each UAV to change.
    failures+=writtenWords==0;
  }
  std::printf(failures ? "FAIL\n" : "PASS\n");
  return failures;
}

}  // namespace

// The runtime queue/lighting adapter on resident inputs and outputs versus direct dispatches of the same original
// program with every tile. Flags come from a separate original classification pass: queue packing/reduction has
// its independent CPU oracle in msm2_queue_test; this checks lighting bindings and GPU dependencies end to end.
int ResidentMode(VkOracle& gpu, const std::string& install, std::span<const Case> cases) {
  using namespace tse::vk;
  const LightingPrograms programs(install, "data/engine/cache/msm2_programs");
  LightingQueue queue(gpu, kW, kH);
  const std::array<VkFormat, kOutputs> formats{VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT,
      VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT};
  auto targets = gpu.createTargets(kW, kH, formats);
  constexpr const char* names[] = {"Std", "Skin", "Cloth", "Hair", "DualAniso", "Foliage", "Subsurface"};
  size_t differences = 0, words = 0, tested = 0;
  for (uint32_t variant = 0; variant < programs.apply.size()+1; ++variant) for (const Case& c : cases) {
    const bool subsurface=variant==programs.apply.size();
    const uint32_t kind=subsurface?1:variant;
    Scene scene = Build(c, kind);
    std::vector<uint32_t> expected[kOutputs];
    Programs::Resources direct = Bind(scene, expected, nullptr);
    // Classification needs only these four inputs; bindings have no conflicting per-pass b2 or UAVs.
    Programs::Resources classify;
    for (auto buffer : direct.buffers)
      if ((buffer.at.set == 0 && buffer.at.binding == 6) || (buffer.at.set == 1 && buffer.at.binding == 102))
        classify.buffers.push_back(buffer);
    for (auto image : direct.images) if (image.at.binding == 118 || image.at.binding == 119) classify.images.push_back(image);
    classifyLighting(gpu, programs, queue, classify);
    std::array<std::vector<uint32_t>,1> tiles;
    std::vector<uint32_t> depth;
    gpu.readTargets(*queue.tileFlags, tiles, depth);
    scene.work.clear();
    for (uint32_t y = 0; y < queue.tilesY; ++y) for (uint32_t x = 0; x < queue.tilesX; ++x) {
      const uint32_t entry = x | y << 12 | tiles[0][size_t(y)*queue.tilesX+x] << 22;
      scene.work.push_back(entry), scene.work.push_back(entry | 2048u);
    }
    gpu.compute(subsurface?programs.subsurface:programs.apply[kind], uint32_t(scene.work.size()), direct);
    // Persist every scene texture/buffer; only the queue counter update remains dynamic in the batch.
    Programs::Resources resident = direct;
    resident.storageImages.clear();
    std::erase_if(resident.buffers, [](const auto& b) { return b.at.set == 1 && b.at.binding == 56; });
    std::vector<std::unique_ptr<Programs::DeviceBuffer>> buffers;
    std::vector<std::unique_ptr<Programs::Texture>> textures;
    for (auto& buffer : resident.buffers) { buffers.push_back(gpu.createBuffer(*buffer.data)); buffer.resident = buffers.back().get(); }
    for (auto& image : resident.images) { textures.push_back(gpu.createTexture(image)); image.resident = textures.back().get(); }
    for (uint32_t k = 0; k < kOutputs; ++k)
      resident.residentImages.push_back({{5,k}, &targets->colour[k], VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
    Programs::Resources residentFlags;
    for (auto buffer : resident.buffers)
      if ((buffer.at.set == 0 && buffer.at.binding == 6) || (buffer.at.set == 1 && buffer.at.binding == 102))
        residentFlags.buffers.push_back(buffer);
    for (auto image : resident.images) if (image.at.binding == 118 || image.at.binding == 119) residentFlags.images.push_back(image);
    const auto before = gpu.stats();
    gpu.beginBatch();
    classifyLighting(gpu, programs, queue, residentFlags);
    gpu.clearTargets(*targets);
    applyLighting(gpu, programs, queue, kind, resident, subsurface);
    gpu.endBatch();
    if (gpu.stats().bufferReadbacks != before.bufferReadbacks || gpu.stats().imageReadbacks != before.imageReadbacks ||
        gpu.stats().imageUploads != before.imageUploads || gpu.stats().submissions != before.submissions+1)
      Fail("resident lighting batch performed CPU round trip");
    std::array<std::vector<uint32_t>, kOutputs> actual;
    gpu.readTargets(*targets, actual, depth);
    size_t different = 0;
    for (uint32_t k = 0; k < kOutputs; ++k) for (size_t word = 0; word < expected[k].size(); ++word)
      ++words, different += actual[k][word] != expected[k][word];
    differences += different; ++tested;
    std::printf("resident %-10s %-10s %zu differing words\n", names[variant], c.name, different);
  }
  std::printf("resident lighting: %zu cases / %zu words / %zu differences\n%s\n", tested, words, differences, differences ? "FAIL" : "PASS");
  return differences ? 1 : 0;
}

// Full resident deferred+SSS order against separate original dispatches with CPU outputs carried between them.
// The reference binds each native SSS input independently; the runtime retains its targets/queues on the GPU.
int FrameMode(VkOracle& gpu,const std::string& install,std::span<const Case> cases) {
  using namespace tse::vk;
  const LightingPrograms programs(install,"data/engine/cache/msm2_programs");
  HeroLighting lighting(gpu,kW,kH,VK_FORMAT_R32G32B32A32_SFLOAT);
  auto gbuffer=createHeroTargets(gpu,kW,kH);
  const msm2::assets::Archives archives(install);
  const auto graph=msm2::programs::CachedTranslate("data/engine/cache/msm2_programs",
      msm2::programs::GraphLightingProgram(archives,
      "materialgraph/visualeffects/global/equipment/gbl_webline_spline_core/gbl_webline_spline_core.materialgraph"));
  const std::vector<uint32_t> generic;
  const std::array<std::array<uint32_t,24>,2> authored{
      tse::msm2MaterialGpu(msm2::assets::LoadMaterial(archives,
          "material/visualeffects/global/equipment/gbl_webline_spline_core/prop_web_cone_reduced_threads.material"),tse::Msm2MaterialSettings::Defaults()),
      tse::msm2MaterialGpu(msm2::assets::LoadMaterial(archives,
          "material/visualeffects/global/equipment/gbl_webline_spline_core/prop_webcone_reduced_goo.material"),tse::Msm2MaterialSettings::Defaults())};
  size_t checks=0,differences=0,tested=0;
  for(uint32_t uberMode:{0u,1u,2u})for(bool subsurface:{false,true})for(const Case& c:cases) {
    std::printf("begin Uber%u %s %s\n",uberMode,subsurface?"Subsurface":"Skin",c.name);std::fflush(stdout);
    Scene scene=Build(c,1);
    // Uber's full decoder needs the authored complete bit-field layout, not Build's Skin-only random widths.
    if(uberMode)for(size_t i=0;i<4;++i)std::copy(authored[i%2].begin(),authored[i%2].end(),scene.materials.begin()+i*24);
    std::vector<const std::vector<uint32_t>*> materialPrograms;
    if(uberMode==1)materialPrograms={&generic,&generic,&generic,&generic};
    if(uberMode==2)materialPrograms={&generic,&graph,nullptr,&graph};
    std::vector<uint32_t> expected[kOutputs];
    std::vector<uint32_t> expectedHair;
    auto direct=Bind(scene,expected,nullptr);
    Programs::Resources classify;
    for(const auto& buffer:direct.buffers)
      if((buffer.at.set==0&&buffer.at.binding==6)||(buffer.at.set==1&&buffer.at.binding==102))classify.buffers.push_back(buffer);
    for(const auto& image:direct.images)
      if(image.at.binding==118||image.at.binding==119)classify.images.push_back(image);
    classifyLighting(gpu,programs,lighting.queue,classify);
    std::array<std::vector<uint32_t>,1> flags;std::vector<uint32_t> ignoredDepth;
    gpu.readTargets(*lighting.queue.tileFlags,flags,ignoredDepth);
    scene.work.clear();
    for(uint32_t y=0;y<kTilesY;++y)for(uint32_t x=0;x<kTilesX;++x) {
      const auto entry=x|y<<12|flags[0][size_t(y)*kTilesX+x]<<22;
      scene.work.push_back(entry),scene.work.push_back(entry|2048u);
    }
    const auto allWork=scene.work;
    auto selectTiles=[&](uint32_t mask) {
      scene.work.clear();
      for(uint32_t entry:allWork)if((entry>>22)&mask)scene.work.push_back(entry);
    };
    // Native classification omits tiles without a lightable pixel of this kind. The direct reference filters
    // the independently read flags on the CPU, never consuming the runtime's append buffer or counter.
    // Native pass order from 2ab5430. Subsurface is an alternate kind1 program, never a kind6 pass.
    for(uint32_t kind:{0u,3u,4u,5u,2u,1u}) {
      selectTiles(1u<<kind);
      direct=Bind(scene,expected,nullptr);
      for(size_t i=0;i<direct.storageImages.size();++i) {
        auto& output=direct.storageImages[i];
        const uint32_t shift=i>=3?uint32_t(i-2):0;
        output.width=kW>>shift;output.height=kH>>shift;
        output.initial=expected[i].empty()?nullptr:&expected[i];
      }
      if(kind==3) {
        direct.storageImages[2].data=&expectedHair;
        direct.storageImages[2].initial=expectedHair.empty()?nullptr:&expectedHair;
      }
      if(uberMode&&tested==34) {std::printf("reference kind%u groups%zu\n",kind,scene.work.size());std::fflush(stdout);}
      gpu.compute(kind==1&&subsurface?programs.subsurface:programs.apply[kind],uint32_t(scene.work.size()),direct);
    }
    auto finalColour=expected[0];
    if(uberMode) {
      std::vector<uint32_t> lookup{uberMode==1?0u:0x01ff0100u};
      for(uint32_t shader=0;shader<(uberMode==1?1u:2u);++shader) {
        scene.work.clear();
        for(uint32_t y=0;y<kTilesY;++y)for(uint32_t x=0;x<kTilesX;++x) {
          bool any=false;
          for(uint32_t dy=0;dy<8;++dy)for(uint32_t dx=0;dx<8;++dx) {
            const size_t pixel=size_t(y*8+dy)*kW+x*8+dx;
            const uint32_t kind=scene.gb0[pixel*2+1]>>29,material=scene.gb1[pixel*2+1]>>16;
            any|=kind==6&&(scene.gb0[pixel*2+1]&0x1c00000)&&material<4&&
                 ((lookup[0]>>((material&3)*8))&255)==shader;
          }
          if(any) {const uint32_t entry=x|y<<12;scene.work.push_back(entry);scene.work.push_back(entry|2048);}
        }
        direct=Bind(scene,expected,nullptr);
        std::erase_if(direct.images,[](const auto& image){return image.at.set==1&&image.at.binding==52;});
        std::vector<uint32_t> batch{uberMode==1?1u:2u,shader,0,uberMode==1?1u:2u,0,0,0,0,0,0,kTilesX,kTilesY};
        for(auto& buffer:direct.buffers)if(buffer.at.set==0&&buffer.at.binding==2)buffer.data=&batch;
        direct.buffers.push_back({{1,52},Programs::BufferKind::UniformTexel,&lookup});
        for(size_t i=0;i<direct.storageImages.size();++i) {
          auto& output=direct.storageImages[i];const uint32_t shift=i>=3?uint32_t(i-2):0;
          output.width=kW>>shift;output.height=kH>>shift;output.initial=&expected[i];
        }
        direct.storageImages.push_back({{5,6},VK_FORMAT_R32G32B32A32_SFLOAT,kW,kH,&finalColour,&finalColour});
        if(tested==34) {std::printf("reference Uber shader%u groups%zu\n",shader,scene.work.size());std::fflush(stdout);}
        gpu.compute(shader?graph:programs.uber,uint32_t(scene.work.size()),direct);
      }
    }
    // Original blur gets the actual preceding pass outputs, not independent random SSS fixtures.
    selectTiles(0x42);
    auto blur=Bind(scene,expected,nullptr);
    std::erase_if(blur.images,[](const auto& image) {
      return image.at.binding==0||image.at.binding==1||image.at.binding==3||image.at.binding==4||
             image.at.binding==50||image.at.binding==51||image.at.binding==52;
    });
    std::array<std::vector<uint8_t>,kOutputs> outputBytes;
    constexpr uint32_t sssBindings[]{0,4,3,50,51,52};
    for(size_t i=0;i<outputBytes.size();++i) {
      outputBytes[i]=Bytes(expected[i]);
      const uint32_t shift=i>=3?uint32_t(i-2):0;
      blur.images.push_back({{1,sssBindings[i]},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,
                            kW>>shift,kH>>shift,1,1,1,&outputBytes[i]});
    }
    blur.images.push_back({{1,1},VK_FORMAT_R32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,kW,kH,1,1,1,&scene.depthTex});
    blur.storageImages.resize(1);blur.storageImages[0].data=&finalColour;blur.storageImages[0].initial=&finalColour;
    gpu.compute(programs.skinBlur,uint32_t(scene.work.size()),blur);
    expected[0]=std::move(finalColour);
    // Resident scene input textures/buffers remain allocated outside the frame's command buffer.
    auto resident=Bind(scene,expected,nullptr);resident.storageImages.clear();
    std::vector<std::unique_ptr<Programs::DeviceBuffer>> buffers;
    std::vector<std::unique_ptr<Programs::Texture>> textures;
    for(auto& buffer:resident.buffers) {
      buffers.push_back(gpu.createBuffer(*buffer.data));buffer.resident=buffers.back().get();
    }
    for(auto& image:resident.images) {
      textures.push_back(gpu.createTexture(image));image.resident=textures.back().get();
    }
    gpu.clearTargets(*gbuffer);
    for(auto& image:resident.images) {
      int target=-1;
      if(image.at.binding==116)target=0;
      if(image.at.binding==118)target=2;
      if(image.at.binding==119)target=3;
      if(image.at.binding==120)target=4;
      if(target<0)continue;
      Programs::Surface source{image.resident->image,image.resident->view,VK_NULL_HANDLE,image.format,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,image.width,image.height};
      gpu.copySurface(source,gbuffer->colour[size_t(target)]);
    }
    const auto before=gpu.stats();
    gpu.beginBatch();lightHeroFrame(gpu,programs,lighting,*gbuffer,resident,subsurface,materialPrograms);gpu.endBatch();
    if(gpu.stats().imageReadbacks!=before.imageReadbacks || gpu.stats().bufferReadbacks!=before.bufferReadbacks ||
       gpu.stats().imageUploads!=before.imageUploads || gpu.stats().submissions!=before.submissions+1)
      Fail("native full-frame lighting performed CPU round trip");
    size_t different=0;
    for(size_t i=0;i<lighting.outputs.size();++i) {
      std::array<std::vector<uint32_t>,1> actual;std::vector<uint32_t> depth;
      gpu.readTargets(*lighting.outputs[i],actual,depth);
      if(actual[0].size()!=expected[i].size())Fail("native full-frame output size differs");
      size_t targetDifferences=0;
      for(size_t word=0;word<expected[i].size();++word) {
        ++checks;
        if(actual[0][word]==expected[i][word])continue;
        if(tested==0&&targetDifferences<3)
          std::printf("  output%zu word%zu: %08x/%08x (%g/%g)\n",i,word,actual[0][word],expected[i][word],
                      std::bit_cast<float>(actual[0][word]),std::bit_cast<float>(expected[i][word]));
        ++targetDifferences;
      }
      different+=targetDifferences;
      if(targetDifferences)std::printf("  output%zu: %zu differences\n",i,targetDifferences);
    }
    std::array<std::vector<uint32_t>,1> hair;std::vector<uint32_t> ignored;
    gpu.readTargets(*lighting.hairMask,hair,ignored);
    for(size_t word=0;word<expectedHair.size();++word)++checks,different+=hair[0][word]!=expectedHair[word];
    ++tested;differences+=different;
    std::printf("native deferred+SSS Uber%u %-10s %-10s: %zu differences\n",uberMode,subsurface?"Subsurface":"Skin",c.name,different);
  }
  std::printf("native full-frame: %zu cases/%zu words/%zu differences\n%s\n",tested,checks,differences,differences?"FAIL":"PASS");
  return differences?1:0;
}

// Real installed suit/native current+prior poses through the complete external frame operation. Independent
// nonresident graph draws check geometry/occlusion; CPU composition checks original world pixels and native HDR.
int HeroFrameMode(tse::vk::Context& context,VkOracle& gpu,const std::string& install,const Case& fixture,const char* output) {
  using namespace tse;
  using namespace tse::vk;
  const msm2::assets::Archives archives(install);
  const Msm2LightingLookups lookups(archives,install);
  msm2::SuitLook look;
  look.parts.push_back({"kTypeBareTorsoAndArms","characters/hero/hero_spiderman/hero_spiderman_body.model"});
  Msm2Hero hero(archives,look,"data/engine/cache/msm2_programs");
  const msm2::pose::Rig rig(archives.Extract(hero.parts[0].path));
  const msm2::assets::AnimClip animation(archives.Extract("characters/hero/hero_spiderman/animations/stand_chargejump_idle_spiderman.animclip"));
  const msm2::pose::Clip clip(animation);
  HeroFrameGpu resident(gpu,hero,kW,kH,install,"data/engine/cache/msm2_programs");
  const VkFormat hdrFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
  auto world=gpu.createTargets(kW,kH,{&hdrFormat,1});
  const auto dither=msm2ObjectDither(install);
  const Msm2Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  const Camera camera{{0,-4,1.1f},{0,0,1.1f},35,int(kW),int(kH)};
  const auto viewport=msm2Viewport(camera,camera,{.25f,1000});
  const auto kernel=msm2SkinKernel(kW,kH,{std::bit_cast<float>(viewport[116]),std::bit_cast<float>(viewport[117])});
  auto scene=Build(fixture,1);
  scene.viewport.w.assign(viewport.begin(),viewport.end());scene.sssKernel.w.assign(kernel.begin(),kernel.end());
  scene.world.u(1084,1u<<8);scene.world.f(1172,{1});
  std::vector<uint32_t> volumes(1024);
  std::vector<uint8_t> weather(16*16*4);
  std::vector<uint32_t> unused[kOutputs];
  auto globals=Bind(scene,unused,nullptr);globals.storageImages.clear();
  globals.buffers.push_back({{0,7},Programs::BufferKind::Uniform,&volumes});
  globals.images.push_back({{1,81},VK_FORMAT_R32_UINT,VK_IMAGE_VIEW_TYPE_2D_ARRAY,16,16,1,1,1,&weather});
  for(auto& image:globals.images) {
    const msm2::assets::Texture* asset=nullptr;
    if(image.at.binding==107)asset=&lookups.noise;
    if(image.at.binding==63)asset=&lookups.brdf;
    if(image.at.binding==88)asset=&lookups.skinProfiles,image.format=VK_FORMAT_R8G8B8A8_SRGB;
    if(asset)image.width=asset->width,image.height=asset->height,image.layers=asset->layers,image.mips=asset->mips,image.data=&asset->data;
  }
  std::vector<std::unique_ptr<Programs::DeviceBuffer>> buffers;
  std::vector<std::unique_ptr<Programs::Texture>> textures;
  for(auto& b:globals.buffers)buffers.push_back(gpu.createBuffer(*b.data)),b.resident=buffers.back().get();
  for(auto& image:globals.images)textures.push_back(gpu.createTexture(image)),image.resident=textures.back().get();
  auto borrowed=[](const auto& image) {
    return Programs::Surface{image.resident->image,image.resident->view,VK_NULL_HANDLE,image.format,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,image.width,image.height};
  };
  Programs::Surface atlas,cloud;
  for(const auto& image:globals.images) {
    if(image.at.binding==64)atlas=borrowed(image);
    if(image.at.binding==65)cloud=borrowed(image);
  }
  const float ty=std::tan(camera.vfovDeg*float(M_PI)/360),tx=ty*kW/kH;
  HeroShadowFrame shadow{};
  shadow.eye={camera.eye.x,camera.eye.y,camera.eye.z,1};shadow.right={tx,0,0,0};
  shadow.up={0,0,ty,0};shadow.forward={0,1,0,0};shadow.projection={.25f,0,0,0};
  // Test GTA receiver matrices/cloud/fog at these six poses; scene fixture is explicitly synthetic, no GTA claim.
  for(auto& m:shadow.cascades)m={.1f,0,0,0,0,.1f,0,0,0,0,.1f,0,0,0,.5f,1};
  shadow.shadowParams={1.f/kShadow,1.5f,150,500};shadow.cloudParams={.12f,.68f,.15f,0};
  size_t checks=0,differences=0;
  if(output)std::filesystem::create_directories(output);
  for(size_t f=0;f<6;++f) {
    auto pose=[&](float time) {
      msm2::pose::Commands commands(0x2000,0x32,0);
      commands.Clip(clip,0,time,time,time,0,0);commands.Finish();
      msm2::pose::Matrix parent{};for(size_t i=0;i<4;++i)parent.m[i][i]=1;
      return msm2::pose::Run(commands,rig,parent);
    };
    const float time=animation.duration*(.1f+.12f*float(f));
    const auto current=pose(time),prior=pose(std::max(0.f,time-1/60.f));
    HeroFrame frame{kW,kH,globals,{},{},{},{}};frame.reversedDepth=true;
    setHeroPose(frame,hero,current,&prior);
    Msm2HeroObject placed{{},identity};msm2InitSceneObject(placed.placed,identity);placed.placed[0xa0]=1;
    placed.previousWorld[12]=-.02f;
    auto records=msm2HeroScene(hero,{&placed,1},Msm2MaterialSettings::Defaults(),dither);
    frame.materials=std::move(records.materials),frame.objects=std::move(records.objects),frame.dynamics=std::move(records.dynamics);
    std::vector<uint32_t> initialDepth(kW*kH);
    for(uint32_t y=0;y<kH;++y)for(uint32_t x=0;x<kW;++x) {
      const bool hide=f==2||(f==1&&x<kW/2)||(f==4&&x>=kW/2)||(f==5&&(x+y)%9<3);
      initialDepth[size_t(y)*kW+x]=Bits(hide?.25f:0.f);
    }
    const auto depthBytes=Bytes(initialDepth);
    auto depthTexture=gpu.createTexture({{1,0},VK_FORMAT_D32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,kW,kH,1,1,1,&depthBytes});
    Programs::Surface initial{depthTexture->image,depthTexture->view,VK_NULL_HANDLE,VK_FORMAT_D32_SFLOAT,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,kW,kH};
    gpu.clearTargets(*world);gpu.copySurface(initial,world->depth);
    HeroTargets expected{{},initialDepth,nullptr,true};
    const auto referenceDrawn=drawHero(gpu,resident.skinProgram,hero,frame,expected);
    const auto before=gpu.stats();
    const auto cb=context.begin();gpu.beginBatch(cb);
    const auto drawn=recordHeroFrame(gpu,hero,frame,resident,shadow,atlas,cloud,world->colour[0],world->depth,f>=3);
    auto recorded=gpu.endBatch();
    if(!recorded||drawn!=referenceDrawn||gpu.stats().imageReadbacks!=before.imageReadbacks||
       gpu.stats().bufferReadbacks!=before.bufferReadbacks||gpu.stats().imageUploads!=before.imageUploads||
       gpu.stats().submissions!=before.submissions)Fail("complete hero frame performed a CPU round trip or lost resources");
    context.submitWait(cb);recorded.reset();
    HeroTargets actual;gpu.readTargets(*resident.gbuffer,actual.colour,actual.depth);
    size_t different=0,visible=0;
    std::array<size_t,8> groups{};
    for(size_t i=0;i<actual.colour.size();++i)for(size_t word=0;word<expected.colour[i].size();++word)
      ++checks,different+=actual.colour[i][word]!=expected.colour[i][word],groups[i]+=actual.colour[i][word]!=expected.colour[i][word];
    std::array<std::vector<uint32_t>,1> lit,composite;std::vector<uint32_t> ignored,compositeDepth;
    gpu.readTargets(*resident.lighting.outputs[0],lit,ignored);gpu.readTargets(*world,composite,compositeDepth);
    for(size_t p=0;p<actual.depth.size();++p) {
      ++checks;different+=actual.depth[p]!=expected.depth[p];groups[5]+=actual.depth[p]!=expected.depth[p];
      ++checks;different+=compositeDepth[p]!=expected.depth[p];groups[6]+=compositeDepth[p]!=expected.depth[p];
      const bool covered=std::bit_cast<float>(actual.depth[p])>std::bit_cast<float>(initialDepth[p]);
      visible+=covered;
      for(size_t word=0;word<2;++word) {
        ++checks;
        // Composition preserves world alpha (zero in this fixture); native lighting alpha is not copied.
        const uint32_t reference=covered?(lit[0][2*p+word]&(word?0xffffu:UINT32_MAX)):0;
        if(composite[0][2*p+word]!=reference) {
          if(f==0&&groups[7]<4)std::printf("compose pixel%zu word%zu: %08x/%08x depth%08x initial%08x\n",p,word,composite[0][2*p+word],reference,actual.depth[p],initialDepth[p]);
          ++different;++groups[7];
        }
      }
    }
    if((f==2&&visible)||(f!=2&&!visible))Fail("complete hero frame has incorrect world occlusion");
    if(output) {
      std::vector<uint8_t> rgb(kW*kH*3);
      const auto* half=reinterpret_cast<const uint16_t*>(composite[0].data());
      for(size_t p=0;p<kW*kH;++p)for(size_t ch=0;ch<3;++ch) {
        const auto h=half[4*p+ch];
        if((h&0x7c00)==0x7c00)Fail("complete hero frame produced nonfinite HDR");
        const float value=(h&0x8000?-1.f:1.f)*std::ldexp(float(h&1023)+((h>>10&31)?1024.f:0.f),int(h>>10&31)-((h>>10&31)?25:24));
        rgb[3*p+ch]=uint8_t(std::lround(255*std::pow(std::max(0.f,value)/(1+std::max(0.f,value)),1/2.2f)));
      }
      const auto file=std::string(output)+"/"+std::to_string(f)+".png";
      if(!stbi_write_png(file.c_str(),kW,kH,3,rgb.data(),kW*3))Fail("hero frame PNG write");
    }
    differences+=different;
    if(different)for(size_t i=0;i<groups.size();++i)if(groups[i])std::printf("  group%zu: %zu differences\n",i,groups[i]);
    std::printf("resident suit frame%zu %u draws/%zu visible/%zu differing words\n",f,drawn,visible,different);
  }
  std::printf("complete native hero:6 external frames/%zu geometry-composition words/%zu differences\n%s\n",checks,differences,differences?"FAIL":"PASS");
  return differences?1:0;
}

int main(int argc, char** argv) {
  const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
  tse::vk::Context context({},true);
  VkOracle gpu(context);
  if (argc > 1 && std::strcmp(argv[1], "--resident") != 0 && std::strcmp(argv[1],"--frame") != 0 && std::strcmp(argv[1],"--hero-frame") != 0)
    return CaptureMode(gpu, install, argc - 1, argv + 1);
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
      {"misc 32", 15, 0.3f, 0, 64, 0, true, 1, 1, kWords, kWords, 32 | 2048},
      {"thick", 16, 0.3f, 0, 64, 0, false, 1, 1, kWords, kWords, 0, true, -0.2f},
      {"holes", 17, 0.3f, 0, 0, 0, false, 1, 1, kWords, kWords, 0, true, 0.5f, true},
  };
  if (argc > 1 && std::strcmp(argv[1],"--hero-frame")==0) return HeroFrameMode(context,gpu,install,cases[0],argc>2?argv[2]:nullptr);
  if (argc > 1) return std::strcmp(argv[1],"--frame")==0?FrameMode(gpu,install,cases):ResidentMode(gpu, install, cases);
  int failures = 0;
  for (const Program& p : kPrograms) {
    const std::vector<uint32_t> ref = msm2test::Precise(msm2::programs::Translate(msm2::programs::ExeProgram(install, p.name)));
    const std::vector<uint32_t> lifted = msm2test::Precise(p.lifted), coverage = msm2test::Precise(p.coverage);
    std::vector<uint32_t> reached(p.blocks);
    std::vector<uint64_t> hashes;
    for (const Case& c : cases) {
      Scene s = Build(c, p.kind);
      const uint32_t groups = uint32_t(s.work.size());
      std::vector<uint32_t> out[kOutputs], liftedOut[kOutputs], covOut[kOutputs], cov(p.blocks);
      gpu.compute(ref, groups, Bind(s, out, nullptr));
      gpu.compute(lifted, groups, Bind(s, liftedOut, nullptr));
      gpu.compute(coverage, groups, Bind(s, covOut, &cov));
      size_t differ = 0, written = 0, finite = 0, words = 0;
      float maxError = 0;  // largest difference over the pixel's largest channel; infinite for a bit difference
      uint64_t hash = 1469598103934665603ull;
      for (uint32_t k = 0; k < kOutputs; ++k)
        for (size_t i = 0; i < out[k].size(); ++i) {
          const float a = std::bit_cast<float>(out[k][i]);
          float scale = 0;
          for (size_t c = i & ~size_t(3); c < (i | 3) + 1; ++c) scale = std::max(scale, std::fabs(std::bit_cast<float>(out[k][c])));
          for (const uint32_t other : {liftedOut[k][i], covOut[k][i]}) {
            if (out[k][i] == other) continue;
            const float d = std::fabs(a - std::bit_cast<float>(other)) / scale;
            maxError = std::max(maxError, std::isfinite(d) ? d : INFINITY);
          }
          differ += out[k][i] != liftedOut[k][i] || out[k][i] != covOut[k][i];
          hash = (hash ^ out[k][i]) * 1099511628211ull;
        }
      for (uint32_t x : out[0]) written += x != 0, finite += std::isfinite(std::bit_cast<float>(x)), ++words;
      size_t blocks = 0;
      for (uint32_t k = 0; k < p.blocks; ++k) blocks += cov[k] != 0, reached[k] |= cov[k];
      std::printf("%-33s %-10s %zu words, %zu non-zero, %zu finite, %zu differ (max %.2g of the pixel), %zu of %u blocks\n", p.name,
                  c.name, words, written, finite, differ, maxError, blocks, p.blocks);
      failures += differ != 0 || written < words / 2;
      if (std::find(hashes.begin(), hashes.end(), hash) != hashes.end()) std::printf("%s gives an earlier case's output\n", c.name), ++failures;
      hashes.push_back(hash);
    }
    size_t total = 0;
    for (uint32_t k = 0; k < p.blocks; ++k) total += reached[k] != 0;
    std::printf("%s: blocks reached by all cases: %zu of %u; not reached at lifted lines:", p.name, total, p.blocks);
    for (uint32_t k = 0; k < p.blocks; ++k)
      if (!reached[k]) std::printf(" %u", p.blockLines[k]);
    std::printf("\n");
  }
  std::printf(failures ? "FAIL\n" : "PASS\n");
  return failures;
}

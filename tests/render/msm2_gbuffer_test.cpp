// engine/shaders/msm2_suit_aniso_gbuffer.{vert,frag} against MSM2's own G-buffer programs of
// hero_spiderman_suit_aniso (the material graph's SM5 VS 8 and PS 4, their DXIL twins 9 and 5, read from the install
// and translated with dxil-spirv) on the GPU. A case draws one mesh of Peter's body (LOD 0, bind pose) as MSM2
// draws a subset: the mesh's vertices in the managed buffer, a subset, material, scene object and previous-transform
// record, the material's constants and textures. It is drawn twice per program pair: into the five G-buffer targets
// (MSM2's VS + PS against the ported VS + PS), and through msm2_gbuffer_test_varyings.frag, which writes every VS
// output (MSM2's VS against the port). Every word must be equal. The cases cover each suit_aniso material and VS 8's
// branches: skinned and main vertex streams, uv1/uv2, previous positions, position offsets, displacement, morph,
// pushed and overridden draws, and the viewport's depth, previous-transform and z-bias flags.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "dxil_spirv_c.h"
#include "msm2/assets.h"
#include "vk_oracle.h"

namespace {

const std::vector<uint32_t> kPortVs = {
#include "msm2_suit_aniso_gbuffer.vert.inc"
};
const std::vector<uint32_t> kPortPs = {
#include "msm2_suit_aniso_gbuffer.frag.inc"
};
const std::vector<uint32_t> kVaryings = {
#include "msm2_gbuffer_test_varyings.frag.inc"
};

const char* kGraph = "materialgraph/characters/hero/hero_spiderman/suit/hero_spiderman_suit_aniso.materialgraph";
constexpr uint32_t kW = 512, kH = 768;
// Record indices of the draw: subset, material, scene object (non-zero so the indexing is exercised).
constexpr uint32_t kSubset = 3, kMaterial = 5, kObject = 2;

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2_gbuffer_test: %s\n", what);
  std::abort();
}

// DXBC container `index` of the graph's programs (section 0xBBFC8900).
std::vector<uint8_t> Program(const msm2::assets::Archives& a, uint32_t index) {
  const std::vector<uint8_t> g = a.Extract(kGraph);
  const std::span<const uint8_t> s = msm2::assets::Dat1(g).Section(0xBBFC8900);
  uint32_t n = 0;
  for (size_t i = 0; i + 32 < s.size(); ++i) {
    if (std::memcmp(&s[i], "DXBC", 4) != 0) continue;
    uint32_t size;
    std::memcpy(&size, &s[i + 24], 4);
    if (n++ == index) return {s.begin() + long(i), s.begin() + long(i + size)};
    i += size - 1;
  }
  Fail("program not in the material graph");
}

// Constant buffers at (set 0, binding = register), SRVs at (set 1, binding = register), the SM6.6 resource heap at
// set 2 binding 0 and the sampler heap at set 4 binding 0, other samplers at (set 3, binding = register).
bool Heap(const dxil_spv_d3d_binding* d) { return d->register_index == UINT32_MAX && d->register_space == UINT32_MAX; }
dxil_spv_bool RemapSrv(void*, const dxil_spv_d3d_binding* d, dxil_spv_srv_vulkan_binding* v) {
  *v = {};
  v->buffer_binding.bindless.use_heap = Heap(d);
  v->buffer_binding.set = Heap(d) ? 2 : 1;
  v->buffer_binding.binding = Heap(d) ? 0 : d->register_index;
  return DXIL_SPV_TRUE;
}
dxil_spv_bool RemapSampler(void*, const dxil_spv_d3d_binding* d, dxil_spv_vulkan_binding* v) {
  *v = {};
  v->bindless.use_heap = Heap(d);
  v->set = Heap(d) ? 4 : 3;
  v->binding = Heap(d) ? 0 : d->register_index;
  return DXIL_SPV_TRUE;
}
dxil_spv_bool RemapCbv(void*, const dxil_spv_d3d_binding* d, dxil_spv_cbv_vulkan_binding* v) {
  *v = {};
  v->vulkan.uniform_binding.set = 0;
  v->vulkan.uniform_binding.binding = d->register_index;
  return DXIL_SPV_TRUE;
}

std::vector<uint32_t> Translate(const std::vector<uint8_t>& dxbc) {
  dxil_spv_parsed_blob blob;
  if (dxil_spv_parse_dxil_blob(dxbc.data(), dxbc.size(), &blob) != DXIL_SPV_SUCCESS) Fail("dxil-spirv cannot parse");
  dxil_spv_converter conv;
  if (dxil_spv_create_converter(blob, &conv) != DXIL_SPV_SUCCESS) Fail("dxil-spirv converter");
  dxil_spv_converter_set_srv_remapper(conv, RemapSrv, nullptr);
  dxil_spv_converter_set_sampler_remapper(conv, RemapSampler, nullptr);
  dxil_spv_converter_set_cbv_remapper(conv, RemapCbv, nullptr);
  if (dxil_spv_converter_run(conv) != DXIL_SPV_SUCCESS) Fail("dxil-spirv cannot translate");
  dxil_spv_compiled_spirv spv;
  dxil_spv_converter_get_compiled_spirv(conv, &spv);
  std::vector<uint32_t> out(spv.size / 4);
  std::memcpy(out.data(), spv.data, spv.size);
  dxil_spv_converter_free(conv);
  dxil_spv_parsed_blob_free(blob);
  return out;
}

// Every float add, subtract, multiply, divide and dot product decorated NoContraction, so the driver evaluates both
// programs operation by operation instead of fusing different multiply-add pairs in the two code shapes.
std::vector<uint32_t> Precise(std::vector<uint32_t> m) {
  std::vector<uint32_t> ids;
  size_t annotations = 0;
  for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
    const uint32_t op = m[i] & 0xffff;
    if (op == 71 || op == 72) annotations = i + (m[i] >> 16);                    // OpDecorate, OpMemberDecorate
    if (op == 129 || op == 131 || op == 133 || op == 136 || op == 142 || op == 148) ids.push_back(m[i + 2]);
  }
  if (annotations == 0) Fail("SPIR-V module without decorations");
  std::vector<uint32_t> d;
  for (uint32_t id : ids) d.insert(d.end(), {3u << 16 | 71u, id, 42u});      // OpDecorate id NoContraction
  m.insert(m.begin() + long(annotations), d.begin(), d.end());
  return m;
}

VkFormat FormatOf(uint32_t dxgi) {
  switch (dxgi) {
    case 16: return VK_FORMAT_R32G32_SFLOAT;
    case 28: return VK_FORMAT_R8G8B8A8_UNORM;
    case 29: return VK_FORMAT_R8G8B8A8_SRGB;
    case 71: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case 72: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
    case 80: return VK_FORMAT_BC4_UNORM_BLOCK;
    case 83: return VK_FORMAT_BC5_UNORM_BLOCK;
    case 98: return VK_FORMAT_BC7_UNORM_BLOCK;
    case 99: return VK_FORMAT_BC7_SRGB_BLOCK;
  }
  Fail("texture format");
}

uint32_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

struct Case {
  const char* name;
  uint32_t material;  // body material index; its largest mesh is drawn
  uint32_t streams;   // subset word 7: 1 skinned stream, 2 uv1 + uv2, 8 displacement, 16 position offsets, 32 no depth offset
  uint32_t flags;     // draw word 0: 1024 morph, 2048 pushed, 4096 bitangent flip, 1 << 18 w as T9.y, 1 << 28 no previous main VB
  uint32_t alpha;     // draw word 3
  uint32_t misc;      // m_MiscFlags: 4096 depth from z, 8192 previous = current transform, 1 << 20 no z bias
  bool uv1, previous, morph;
  float rain;  // m_WeatherParticleDensity (with m_WetCharacterWetness 0.8)
  bool blocker, back;
};

struct Uploads {
  std::vector<uint32_t> viewport, world, volumes, matDraw, material, heapIndex, raw, vb, subsets, materials, objects, dynamics;
  std::vector<uint32_t> volumeBits;
  std::vector<std::vector<uint8_t>> textures;
  std::vector<uint8_t> noise;
};

// One clip matrix (rows by input component, MSM2's m_CamWorldToClipMat) for a camera with view rows v0-v2, Vulkan
// clip space (y down, depth 0-1).
void Clip(const float v[3][3], float tanX, float tanY, float near, float far, float jitter, float* out) {
  for (int i = 0; i < 3; ++i) {
    out[4 * i] = v[0][i] / tanX;
    out[4 * i + 1] = -v[1][i] / tanY;
    out[4 * i + 2] = v[2][i] * far / (far - near);
    out[4 * i + 3] = v[2][i];
  }
  out[12] = jitter, out[13] = 0, out[14] = -near * far / (far - near), out[15] = 0;
}

// Draws the case with both program pairs; false if any word differs or under 1000 pixels are covered. `hash`
// receives an FNV-1a hash of MSM2's targets in both passes.
bool RunCase(VkOracle& gpu, const std::vector<uint32_t> (&ref)[2], const std::vector<uint32_t> (&port)[2], const std::vector<uint32_t>& varyings,
             const msm2::assets::Archives& a, const msm2::assets::Model& body, const Case& c, uint64_t* hash) {
  using K = VkOracle::BufferKind;
  Uploads u;
  const msm2::assets::ModelMesh* mesh = nullptr;
  for (const msm2::assets::ModelMesh& me : body.meshes)
    if (me.material == c.material && (!mesh || me.idx.size() > mesh->idx.size())) mesh = &me;
  const msm2::assets::Material mat = msm2::assets::LoadMaterial(a, body.materials[c.material]);
  if (mat.graph != kGraph) Fail("case material is not suit_aniso");

  // The mesh's triangle list as vertices (16 B each) followed by last frame's (positions moved by a few steps).
  const uint32_t n = uint32_t(mesh->idx.size());
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  u.vb.resize(8 * size_t(n));
  for (uint32_t i = 0; i < n; ++i) {
    std::memcpy(&u.vb[4 * size_t(i)], &mesh->verts[16 * size_t(mesh->idx[i])], 16);
    int16_t s[4];
    std::memcpy(s, &u.vb[4 * size_t(i)], 8);
    for (int k = 0; k < 3; ++k) {
      lo[k] = std::min(lo[k], s[k] * mesh->positionScale), hi[k] = std::max(hi[k], s[k] * mesh->positionScale);
      s[k] = int16_t(s[k] + 3 - 2 * k);
    }
    std::memcpy(&u.vb[4 * (size_t(n) + i)], &u.vb[4 * size_t(i)], 16);
    std::memcpy(&u.vb[4 * (size_t(n) + i)], s, 6);
  }
  // Managed buffer: the vertices, the uv1 (+ uv2) words, the morph u16s.
  u.raw = u.vb;
  const uint32_t uvWords = c.streams & 2 ? 2 : 1, uv1Base = uint32_t(u.raw.size());
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t w = u.vb[4 * size_t(i) + 3];
    u.raw.push_back(w);
    if (uvWords == 2) u.raw.push_back(w >> 16 | w << 16);
  }
  const uint32_t morphBase = 2 * uint32_t(u.raw.size());
  std::mt19937 rng(7);
  for (uint32_t i = 0; i < n; i += 2) u.raw.push_back((1000 + rng() % 60000) | (1000 + rng() % 60000) << 16);

  // Model subset record (16 words).
  u.subsets.assign(16 * (kSubset + 1), 0);
  uint32_t* sub = &u.subsets[16 * kSubset];
  sub[0] = 0;
  sub[2] = c.uv1 ? uv1Base : UINT32_MAX;
  sub[4] = c.previous ? n : UINT32_MAX;
  sub[7] = c.streams | 0x251fu << 16;                         // displacement amount: half 0.02
  sub[8] = 0x0003fffb, sub[9] = 0xfffe0004, sub[10] = 0x00010002;  // position offsets (low: now, high: previous)
  sub[12] = 0x210;                                             // uv shifts: uv0 0, uv1 1, uv2 2
  sub[13] = 0x3800;                                            // z bias: half 0.5
  sub[15] = Bits(mesh->positionScale);
  // Material record (24 words): fade 1, alpha clip 0, depth offset 100.
  u.materials.assign(24 * (kMaterial + 1), 0);
  u.materials[24 * kMaterial] = 0x3c00;
  u.materials[24 * kMaterial + 3] = 100;

  // Scene object: rotated 30 degrees about y, at (3, 1, -2); last frame 1-2 cm away.
  const float cy = std::cos(0.5236f), sy = std::sin(0.5236f), t[3] = {3, 1, -2};
  const float rows[3][4] = {{cy, 0, sy, t[0]}, {0, 1, 0, t[1]}, {-sy, 0, cy, t[2]}};
  u.objects.assign(32 * (kObject + 1), 0);
  uint32_t* obj = &u.objects[32 * kObject];
  for (int r = 0; r < 3; ++r)
    for (int k = 0; k < 4; ++k) obj[4 * r + k] = Bits(rows[r][k]);
  obj[12] = obj[13] = obj[14] = Bits(1);                      // normal scale
  obj[16] = 0x3c00 | 64u << 16;                               // fade half 1, depth offset 64
  obj[17] = 0x3400;                                           // z bias: half 0.25
  obj[18] = c.morph ? morphBase : 0;
  obj[19] = Bits(5);                                          // LoD timer
  obj[22] = 0x34cd | 0x38cdu << 16;                           // halves 0.3, 0.6
  obj[23] = 0x211f | 0x3266u << 16;                           // halves 0.01 (morph scale, wetness), 0.2
  obj[27] = 2u << 2;                                          // character
  u.dynamics.assign(12 * (kObject + 1), 0);
  for (int r = 0; r < 3; ++r)
    for (int k = 0; k < 4; ++k) u.dynamics[12 * kObject + 4 * r + k] = Bits(rows[r][k] - (k == 3 ? 0.01f * (r + 1) : 0));

  // World bounds of the mesh (its box's corners) and a camera on the z axis framing them, from the front (looking
  // down -z) or the back.
  float wlo[3] = {1e9f, 1e9f, 1e9f}, whi[3] = {-1e9f, -1e9f, -1e9f};
  for (int corner = 0; corner < 8; ++corner) {
    const float p[3] = {corner & 1 ? hi[0] : lo[0], corner & 2 ? hi[1] : lo[1], corner & 4 ? hi[2] : lo[2]};
    for (int r = 0; r < 3; ++r) {
      const float w = rows[r][0] * p[0] + rows[r][1] * p[1] + rows[r][2] * p[2] + rows[r][3];
      wlo[r] = std::min(wlo[r], w), whi[r] = std::max(whi[r], w);
    }
  }
  const float centre[3] = {(wlo[0] + whi[0]) / 2, (wlo[1] + whi[1]) / 2, (wlo[2] + whi[2]) / 2};
  const float halfY = std::max(whi[1] - wlo[1], (whi[0] - wlo[0]) * kH / kW) / 2 + 0.1f;
  const float tanY = halfY / 2.5f, tanX = tanY * kW / kH, dist = 2.5f + (whi[2] - wlo[2]) / 2;
  const float dir = c.back ? -1.f : 1.f, cam[3] = {centre[0], centre[1], centre[2] + dir * dist};
  const float near = 0.05f, far = 1000;
  const float view[3][3] = {{dir, 0, 0}, {0, 1, 0}, {0, 0, -dir}};

  // GlobalViewportCBuffer (608 B; member offsets in the msm2_decompile.py headers).
  std::vector<float> vp(152);
  for (int r = 0; r < 3; ++r) std::copy(view[r], view[r] + 3, vp.begin() + 4 * r);
  std::copy(cam, cam + 3, vp.begin() + 12), vp[15] = 1;                     // m_ViewToWorldMat
  Clip(view, tanX, tanY, near, far, 0, &vp[16]);                            // m_CamWorldToClipMat
  Clip(view, tanX, tanY, near, far, 0.002f, &vp[32]);                       // m_PrevCamWorldToClipMat
  std::copy(vp.begin(), vp.begin() + 16, vp.begin() + 48);                  // m_PrevViewToWorldMat
  vp[60] += 0.005f;
  vp[75] = 0.125f;                                                          // m_LayerZBias
  vp[108 + 3] = 1e6f;                                                       // m_CustomClipPlane: nothing clipped
  const float s2v[6] = {2 * tanX, -2 * tanY, -tanX, tanY, 1, 0};
  std::copy(s2v, s2v + 6, vp.begin() + 124);                                // m_ScreenToViewA, m_ScreenToViewB
  vp[132] = kW, vp[133] = kH, vp[136] = 1.f / kW, vp[137] = 1.f / kH;      // m_Dimensions, m_InvDimensions
  vp[140] = near, vp[141] = far, vp[142] = 0.37f;                           // m_NearClip, m_FarClip, m_FrameRandom
  for (float f : vp) u.viewport.push_back(Bits(f));
  u.viewport[115] = c.misc;                                                 // m_MiscFlags

  // GlobalWorldCBuffer (1184 B).
  std::vector<float> w(296);
  w[1] = 12.5f;                                                             // m_ShaderTimer
  w[8] = 16, w[9] = 16;                                                     // m_ScreenToLightLookup (tiles)
  w[64] = 0.01f;                                                            // m_ZBiasScale
  w[230] = 0.1f;                                                            // m_LoDTransitionRate
  w[235] = 0.8f, w[244] = 0.3f, w[255] = c.rain;                            // character / surface wetness, rain
  w[257] = 0.18f;                                                           // m_ToneMapAnchor
  for (float f : w) u.world.push_back(Bits(f));
  u.world[7] = 5;                                                           // m_RealTimeFrameIndex: noise layer

  // GlobalVolumeFlagBuffer: volume 0, a box of half size 0.3 m around the mesh's centre; flagged in every tile.
  u.volumes.assign(1024, 0);
  const float box[16] = {1 / 0.3f, 0, 0, 0, 0, 1 / 0.3f, 0, 0, 0, 0, 1 / 0.3f, 0, -centre[0] / 0.3f, -centre[1] / 0.3f, -centre[2] / 0.3f, 0};
  for (int k = 0; k < 16; ++k) u.volumes[size_t(k)] = Bits(box[k]);
  u.volumeBits.assign(16 * 16, c.blocker ? 1u : 0u);

  // Draw entry 0 (MatDrawCB).
  u.matDraw = {c.flags, kObject, kMaterial << 18 | kSubset, c.alpha, 0, 0, 0, 0};
  u.material.assign(516, 0);
  if (mat.constants.size() > u.material.size()) Fail("material constants larger than MultiCustomMaterialCB");
  std::memcpy(u.material.data(), mat.constants.data(), mat.constants.size() * 4);
  // Heap indices (b15): texture slot n and sampler slot n are heap element n.
  u.heapIndex.assign(24, 0);
  for (uint32_t k = 0; k < 32; ++k) u.heapIndex[k / 2] |= k << (16 * (k % 2));
  for (uint32_t k = 0; k < 16; ++k) u.heapIndex[16 + k / 2] |= k << (16 * (k % 2));

  std::uniform_real_distribution<float> uni(0, 1);
  u.noise.resize(128 * 128 * 64 * 4);
  for (size_t i = 0; i < u.noise.size(); i += 4) {
    const float f = uni(rng);
    std::memcpy(&u.noise[i], &f, 4);
  }
  std::vector<uint8_t> volumeBitBytes(u.volumeBits.size() * 4);
  std::memcpy(volumeBitBytes.data(), u.volumeBits.data(), volumeBitBytes.size());

  VkOracle::Resources r;
  r.buffers = {{{0, 0}, K::Uniform, &u.viewport},
               {{0, 1}, K::Uniform, &u.matDraw},
               {{0, 6}, K::Uniform, &u.world},
               {{0, 7}, K::Uniform, &u.volumes},
               {{0, 13}, K::Uniform, &u.material},
               {{0, 15}, K::Uniform, &u.heapIndex},
               {{1, 78}, K::UniformTexel, &u.vb, VK_FORMAT_A2B10G10R10_UNORM_PACK32},
               {{1, 79}, K::UniformTexel, &u.vb, VK_FORMAT_R16G16B16A16_SINT},
               {{1, 94}, K::UniformTexel, &u.vb, VK_FORMAT_R16G16B16A16_SINT},
               {{1, 97}, K::UniformTexel, &u.raw},
               {{1, 101}, K::UniformTexel, &u.subsets},
               {{1, 102}, K::UniformTexel, &u.materials},
               {{1, 103}, K::UniformTexel, &u.objects},
               {{1, 104}, K::UniformTexel, &u.dynamics}};
  r.images.push_back({{1, 107}, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 128, 128, 1, 64, 1, &u.noise});
  r.images.push_back({{1, 81}, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 16, 16, 1, 1, 1, &volumeBitBytes});
  u.textures.reserve(mat.slots.size());
  for (const msm2::assets::Material::Slot& s : mat.slots) {
    msm2::assets::Texture tex = msm2::assets::LoadTexture(a, s.texture);
    u.textures.push_back(std::move(tex.data));
    r.images.push_back({{2, 0, s.unit}, FormatOf(tex.dxgiFormat), VK_IMAGE_VIEW_TYPE_2D_ARRAY, tex.width, tex.height, 1, tex.layers, tex.mips,
                        &u.textures.back()});
  }
  // Sampler register n at (3, n) and, as SM6.6 reads every sampler, heap element n; s0, s2 and s3 are the globals.
  const VkSamplerAddressMode wrap = VK_SAMPLER_ADDRESS_MODE_REPEAT, clamp = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  for (uint32_t k = 0; k < 16; ++k) {
    VkOracle::Sampler s{{3, k}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR, wrap, VK_COMPARE_OP_NEVER, k % 2 ? 8.f : 1.f};
    if (k == 0) s.filter = VK_FILTER_NEAREST, s.mipmap = VK_SAMPLER_MIPMAP_MODE_NEAREST, s.address = clamp, s.anisotropy = 1;
    if (k == 2) s.address = clamp, s.anisotropy = 1;
    if (k == 3) s.anisotropy = 1;
    r.samplers.push_back(s);
    s.at = {4, 0, k};
    r.samplers.push_back(s);
  }

  // Pass 0: G-buffer (R32F depth, RG32F velocity, RG32UI, RG32UI, R32UI); pass 1: the VS outputs (6 x RGBA32F).
  bool ok = true;
  *hash = 1469598103934665603ull;
  for (int pass = 0; pass < 2; ++pass) {
    std::vector<VkFormat> formats;
    std::vector<uint32_t> words;
    if (pass == 0) {
      formats = {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32_UINT};
      words = {1, 2, 2, 2, 1};
    } else {
      formats.assign(6, VK_FORMAT_R32G32B32A32_SFLOAT);
      words.assign(6, 4);
    }
    const size_t nt = formats.size();
    std::vector<std::vector<uint32_t>> out[2];
    for (int s = 0; s < 2; ++s) {
      out[s].resize(nt);
      const std::vector<uint32_t>(&prog)[2] = s == 0 ? ref : port;
      VkOracle::Draw d{&prog[0], pass == 0 ? &prog[1] : &varyings, n, kW, kH, {}};
      for (size_t k = 0; k < nt; ++k) d.targets.push_back({formats[k], &out[s][k]});
      gpu.draw(d, r);
    }
    size_t covered = 0;
    std::vector<size_t> differ(nt);
    long first = -1;
    for (uint32_t p = 0; p < kW * kH; ++p) {
      covered += pass == 0 ? out[0][2][p * 2 + 1] != 0 : out[0][5][p * 4 + 1] != 0;
      for (size_t k = 0; k < nt; ++k) {
        bool dif = false;
        for (uint32_t j = 0; j < words[k]; ++j) dif |= out[0][k][p * words[k] + j] != out[1][k][p * words[k] + j];
        differ[k] += dif;
        if (dif && first < 0) first = p;
      }
    }
    std::printf("%-14s %s: %zu pixels, differ", c.name, pass == 0 ? "gbuffer " : "varyings", covered);
    for (size_t k = 0; k < nt; ++k) std::printf(" %zu", differ[k]);
    std::printf("\n");
    if (first >= 0) {
      const uint32_t p = uint32_t(first);
      std::printf("  first at (%u, %u):", p % kW, p / kW);
      for (size_t k = 0; k < nt; ++k)
        for (uint32_t j = 0; j < words[k]; ++j) std::printf(" %08x/%08x", out[0][k][p * words[k] + j], out[1][k][p * words[k] + j]);
      std::printf("\n");
    }
    ok &= covered >= 1000 && std::all_of(differ.begin(), differ.end(), [](size_t x) { return x == 0; });
    for (const std::vector<uint32_t>& tg : out[0])
      for (uint32_t x : tg) *hash = (*hash ^ x) * 1099511628211ull;
  }
  return ok;
}

}  // namespace

int main() {
  const msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const msm2::assets::Model body = msm2::assets::LoadModel(a, "characters/hero/hero_spiderman/hero_spiderman_body.model");
  const std::vector<uint32_t> ref[2] = {Precise(Translate(Program(a, 9))), Precise(Translate(Program(a, 5)))};
  const std::vector<uint32_t> port[2] = {Precise(kPortVs), Precise(kPortPs)};
  const std::vector<uint32_t> varyings = Precise(kVaryings);
  VkOracle gpu;
  std::vector<Case> cases;
  uint32_t suit = 0;
  size_t most = 0;
  for (uint32_t m = 0; m < body.materials.size(); ++m) {
    if (msm2::assets::LoadMaterial(a, body.materials[m]).graph != kGraph) continue;
    const std::string& name = body.materials[m];
    cases.push_back({name.c_str() + name.rfind('/') + 1, m, 0, 0, 0, 0, false, false, false, 0, false, false});
    size_t idx = 0;
    for (const msm2::assets::ModelMesh& me : body.meshes) idx += me.material == m ? me.idx.size() : 0;
    if (idx > most) most = idx, suit = m;
  }
  cases.push_back({"skinned", suit, 1, 0, 0, 0, false, true, false, 0, false, false});
  cases.push_back({"streams", suit, 2 | 8 | 16, 0, 0, 0, true, true, false, 0, false, false});
  cases.push_back({"morph", suit, 0, 1024 | 4096 | 1u << 18, 0x08000800, 0, true, false, true, 0, false, false});
  cases.push_back({"pushed", suit, 1 | 16, 2048 | 1u << 28, Bits(0.5f), 0, false, true, false, 0, false, false});
  cases.push_back({"main no prev", suit, 16, 1u << 28, 0, 0, false, true, false, 0, false, false});
  cases.push_back({"depth from z", suit, 0, 0, 0, 4096 | 8192, false, true, false, 0, false, false});
  cases.push_back({"no z bias", suit, 0, 0, 0, 1u << 20, false, false, false, 0, false, false});
  cases.push_back({"no z bias 32", suit, 32, 0, 0, 1u << 20 | 4096, false, false, false, 0, false, false});
  cases.push_back({"back", suit, 0, 0, 0, 0, false, false, false, 0, false, true});
  cases.push_back({"rain", suit, 0, 0, 0, 0, false, false, false, 1, false, false});
  cases.push_back({"rain blocked", suit, 0, 0, 0, 0, false, false, false, 1, true, false});
  int failures = 0;
  std::vector<uint64_t> hashes(cases.size());
  for (size_t k = 0; k < cases.size(); ++k) failures += !RunCase(gpu, ref, port, varyings, a, body, cases[k], &hashes[k]);
  // Each case must reach MSM2's output: no two cases give the same targets.
  for (size_t k = 0; k < cases.size(); ++k)
    for (size_t j = 0; j < k; ++j)
      if (hashes[k] == hashes[j]) std::printf("%s gives the same targets as %s\n", cases[k].name, cases[j].name), ++failures;
  std::printf(failures ? "FAIL\n" : "PASS\n");
  return failures;
}

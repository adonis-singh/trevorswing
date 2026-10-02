// engine/shaders/msm2_suit_aniso_gbuffer.frag against MSM2's own G-buffer program of hero_spiderman_suit_aniso (the
// material graph's SM5 program 4, its DXIL twin 5, read from the install and translated with dxil-spirv) on the GPU.
// Both draw Peter's body (LOD 0, bind pose) through msm2_gbuffer_test.vert: each suit_aniso mesh with its material's
// constants and textures, dry, in rain and in rain under a blocker volume, from the front and the back. Every word
// of the five G-buffer targets must be equal.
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

const std::vector<uint32_t> kPort = {
#include "msm2_suit_aniso_gbuffer.frag.inc"
};
const std::vector<uint32_t> kVertex = {
#include "msm2_gbuffer_test.vert.inc"
};

const char* kGraph = "materialgraph/characters/hero/hero_spiderman/suit/hero_spiderman_suit_aniso.materialgraph";
constexpr uint32_t kW = 512, kH = 768;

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

// Equal-area decode of a 10+10-bit direction code with the z sign (docs/re/webline-render.md, vertex decode).
void Direction(uint32_t cx, uint32_t cy, bool positive, float* out) {
  const float fx = float(cx) * 0.0027648f - 1.4142f, fy = float(cy) * 0.0027648f - 1.4142f, q = fx * fx + fy * fy;
  const float s = std::sqrt(std::max(0.f, 1 - q / 4));
  out[0] = fx * s;
  out[1] = fy * s;
  out[2] = std::abs(1 - q / 2) * (positive ? 1.f : -1.f);
}

// The meshes of one material as the test VS reads them: 14 floats per triangle-list vertex.
std::vector<uint32_t> Vertices(const msm2::assets::Model& body, uint32_t material, float* lo, float* hi) {
  std::vector<uint32_t> out;
  for (const msm2::assets::ModelMesh& me : body.meshes) {
    if (me.material != material) continue;
    for (uint16_t i : me.idx) {
      const uint8_t* v = &me.verts[16 * size_t(i)];
      int16_t s[4], uv[2];
      uint32_t n;
      std::memcpy(s, v, 8);
      std::memcpy(&n, v + 8, 4);
      std::memcpy(uv, v + 12, 4);
      float f[14];
      for (int k = 0; k < 3; ++k) {
        f[k] = s[k] * me.positionScale;
        lo[k] = std::min(lo[k], f[k]);
        hi[k] = std::max(hi[k], f[k]);
      }
      Direction(n & 0x3ff, n >> 10 & 0x3ff, n >> 31, f + 3);
      Direction(n >> 20 & 0x3ff, uint16_t(s[3]) & 0x3ff, n >> 30 & 1, f + 6);
      f[9] = s[3] < 0 ? -1.f : 1.f;
      f[10] = f[12] = uv[0] / 16384.f;
      f[11] = f[13] = uv[1] / 16384.f;
      for (float x : f) out.push_back(Bits(x));
    }
  }
  return out;
}

struct Case {
  uint32_t material;
  float rain;  // m_WeatherParticleDensity (with m_WetCharacterWetness 0.8)
  bool blocker, back;
};

struct Uploads {
  std::vector<uint32_t> viewport, world, volumes, matDraw, material, heapIndex, camera, verts, sceneObjects, volumeBits;
  std::vector<std::vector<uint8_t>> textures;
  std::vector<uint8_t> noise;
};

// Draws the case with both programs; false if any target word differs or under 1000 pixels are covered. `hash`
// receives an FNV-1a hash of MSM2's targets.
bool RunCase(VkOracle& gpu, const std::vector<uint32_t>& ref, const std::vector<uint32_t>& port, const msm2::assets::Archives& a,
             const msm2::assets::Model& body, const Case& c, uint64_t* hash) {
  using K = VkOracle::BufferKind;
  Uploads u;
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  u.verts = Vertices(body, c.material, lo, hi);
  const msm2::assets::Material mat = msm2::assets::LoadMaterial(a, body.materials[c.material]);
  if (mat.graph != kGraph) Fail("case material is not suit_aniso");

  // Camera on the z axis framing the meshes (y up), from the front (looking down -z) or the back.
  const float centre[3] = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2};
  const float halfY = std::max(hi[1] - lo[1], (hi[0] - lo[0]) * kH / kW) / 2 + 0.1f;
  const float tanY = halfY / 2.5f, tanX = tanY * kW / kH, dist = 2.5f + (hi[2] - lo[2]) / 2;
  const float dir = c.back ? -1.f : 1.f, cam[3] = {centre[0], centre[1], centre[2] + dir * dist};
  const float near = 0.05f, far = 1000;
  const float camera[20] = {dir, 0, 0, -dir * cam[0], 0, 1, 0, -cam[1], 0, 0, -dir, dir * cam[2], 1 / tanX, 1 / tanY, near, far,
                            0.002f, -0.001f, 0, 0};
  for (float f : camera) u.camera.push_back(Bits(f));

  // GlobalViewportCBuffer (608 B; offsets in docs/re/webline-render.md / msm2_decompile.py headers).
  std::vector<float> vp(152);
  const float v2w[16] = {dir, 0, 0, 0, 0, 1, 0, 0, 0, 0, -dir, 0, cam[0], cam[1], cam[2], 1};
  std::copy(v2w, v2w + 16, vp.begin());                                     // m_ViewToWorldMat
  vp[108 + 3] = 1e6f;                                                       // m_CustomClipPlane: nothing clipped
  const float s2v[6] = {2 * tanX, -2 * tanY, -tanX, tanY, 1, 0};
  std::copy(s2v, s2v + 6, vp.begin() + 124);                                // m_ScreenToViewA, m_ScreenToViewB
  vp[132] = kW, vp[133] = kH, vp[136] = 1.f / kW, vp[137] = 1.f / kH;      // m_Dimensions, m_InvDimensions
  vp[140] = near, vp[141] = far, vp[142] = 0.37f;                           // m_NearClip, m_FarClip, m_FrameRandom
  for (float f : vp) u.viewport.push_back(Bits(f));

  // GlobalWorldCBuffer (1184 B).
  std::vector<float> w(296);
  w[1] = 12.5f;                                                             // m_ShaderTimer
  w[8] = 16, w[9] = 16;                                                     // m_ScreenToLightLookup (tiles)
  w[235] = 0.8f, w[244] = 0.3f, w[255] = c.rain;                            // character / surface wetness, rain
  w[257] = 0.18f;                                                           // m_ToneMapAnchor
  for (float f : w) u.world.push_back(Bits(f));
  u.world[7] = 5;                                                           // m_RealTimeFrameIndex: noise layer

  // GlobalVolumeFlagBuffer: volume 0, a box of half size 0.3 m around the meshes' centre; flagged in every tile.
  u.volumes.assign(1024, 0);
  const float box[16] = {1 / 0.3f, 0, 0, 0, 0, 1 / 0.3f, 0, 0, 0, 0, 1 / 0.3f, 0, -centre[0] / 0.3f, -centre[1] / 0.3f, -centre[2] / 0.3f, 0};
  for (int k = 0; k < 16; ++k) u.volumes[size_t(k)] = Bits(box[k]);
  u.volumeBits.assign(16 * 16, c.blocker ? 1u : 0u);

  // Draw entry 0: render flags, scene object 0, subset material bits; scene object word 27 = character (2 << 2).
  u.matDraw = {0x10, 0, 5u << 18, 0, 0, 0, 0, 0};
  u.sceneObjects.assign(32, 0);
  u.sceneObjects[27] = 2u << 2;
  u.material.assign(516, 0);
  if (mat.constants.size() > u.material.size()) Fail("material constants larger than MultiCustomMaterialCB");
  std::memcpy(u.material.data(), mat.constants.data(), mat.constants.size() * 4);
  // Heap indices (b15): texture slot n and sampler slot n are heap element n.
  u.heapIndex.assign(24, 0);
  for (uint32_t n = 0; n < 32; ++n) u.heapIndex[n / 2] |= n << (16 * (n % 2));
  for (uint32_t n = 0; n < 16; ++n) u.heapIndex[16 + n / 2] |= n << (16 * (n % 2));

  std::mt19937 rng(7);
  std::uniform_real_distribution<float> uni(0, 1);
  u.noise.resize(128 * 128 * 64 * 4);
  for (size_t i = 0; i < u.noise.size(); i += 4) {
    const float f = uni(rng);
    std::memcpy(&u.noise[i], &f, 4);
  }
  std::vector<uint8_t> volumeBitBytes(u.volumeBits.size() * 4);
  std::memcpy(volumeBitBytes.data(), u.volumeBits.data(), volumeBitBytes.size());

  VkOracle::Resources r;
  r.buffers = {{{0, 0}, K::Uniform, &u.viewport}, {{0, 1}, K::Uniform, &u.matDraw},    {{0, 6}, K::Uniform, &u.world},
               {{0, 7}, K::Uniform, &u.volumes},  {{0, 13}, K::Uniform, &u.material}, {{0, 15}, K::Uniform, &u.heapIndex},
               {{1, 103}, K::UniformTexel, &u.sceneObjects}, {{5, 0}, K::UniformTexel, &u.verts}, {{5, 1}, K::Uniform, &u.camera}};
  r.images.push_back({{1, 107}, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 128, 128, 1, 64, 1, &u.noise});
  r.images.push_back({{1, 81}, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 16, 16, 1, 1, 1, &volumeBitBytes});
  u.textures.reserve(mat.slots.size());
  for (const msm2::assets::Material::Slot& s : mat.slots) {
    msm2::assets::Texture t = msm2::assets::LoadTexture(a, s.texture);
    u.textures.push_back(std::move(t.data));
    r.images.push_back({{2, 0, s.unit}, FormatOf(t.dxgiFormat), VK_IMAGE_VIEW_TYPE_2D_ARRAY, t.width, t.height, 1, t.layers, t.mips,
                        &u.textures.back()});
  }
  // Sampler register n at (3, n) and, as SM6.6 reads every sampler, heap element n; s0, s2 and s3 are the globals.
  const VkSamplerAddressMode wrap = VK_SAMPLER_ADDRESS_MODE_REPEAT, clamp = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  for (uint32_t n = 0; n < 16; ++n) {
    VkOracle::Sampler s{{3, n}, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR, wrap, VK_COMPARE_OP_NEVER, n % 2 ? 8.f : 1.f};
    if (n == 0) s.filter = VK_FILTER_NEAREST, s.mipmap = VK_SAMPLER_MIPMAP_MODE_NEAREST, s.address = clamp, s.anisotropy = 1;
    if (n == 2) s.address = clamp, s.anisotropy = 1;
    if (n == 3) s.anisotropy = 1;
    r.samplers.push_back(s);
    s.at = {4, 0, n};
    r.samplers.push_back(s);
  }

  const VkFormat formats[5] = {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32_UINT};
  const uint32_t words[5] = {1, 2, 2, 2, 1};
  std::vector<uint32_t> out[2][5];
  for (int s = 0; s < 2; ++s) {
    VkOracle::Draw d{&kVertex, s == 0 ? &ref : &port, uint32_t(u.verts.size() / 14), kW, kH, {}};
    for (int t = 0; t < 5; ++t) d.targets.push_back({formats[t], &out[s][t]});
    gpu.draw(d, r);
  }
  size_t covered = 0, differ[5] = {};
  long first = -1;
  for (uint32_t p = 0; p < kW * kH; ++p) {
    covered += out[0][2][p * 2 + 1] != 0;
    for (int t = 0; t < 5; ++t) {
      bool d = false;
      for (uint32_t k = 0; k < words[t]; ++k) d |= out[0][t][p * words[t] + k] != out[1][t][p * words[t] + k];
      differ[t] += d;
      if (d && first < 0) first = p;
    }
  }
  std::printf("%s rain %.1f blocker %d %s: %zu pixels, differ %zu %zu %zu %zu %zu\n", body.materials[c.material].c_str(), c.rain,
              c.blocker, c.back ? "back" : "front", covered, differ[0], differ[1], differ[2], differ[3], differ[4]);
  if (first >= 0) {
    const uint32_t p = uint32_t(first);
    std::printf("  first at (%u, %u):", p % kW, p / kW);
    for (int t = 0; t < 5; ++t)
      for (uint32_t k = 0; k < words[t]; ++k) std::printf(" %08x/%08x", out[0][t][p * words[t] + k], out[1][t][p * words[t] + k]);
    std::printf("\n");
  }
  *hash = 1469598103934665603ull;
  for (const std::vector<uint32_t>& t : out[0])
    for (uint32_t x : t) *hash = (*hash ^ x) * 1099511628211ull;
  return covered >= 1000 && std::none_of(differ, differ + 5, [](size_t n) { return n != 0; });
}

}  // namespace

int main() {
  const msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const msm2::assets::Model body = msm2::assets::LoadModel(a, "characters/hero/hero_spiderman/hero_spiderman_body.model");
  const std::vector<uint32_t> ref = Precise(Translate(Program(a, 5))), port = Precise(kPort);
  VkOracle gpu;
  std::vector<Case> cases;
  uint32_t suit = 0;
  size_t most = 0;
  for (uint32_t m = 0; m < body.materials.size(); ++m) {
    if (msm2::assets::LoadMaterial(a, body.materials[m]).graph != kGraph) continue;
    cases.push_back({m, 0, false, false});
    size_t n = 0;
    for (const msm2::assets::ModelMesh& me : body.meshes) n += me.material == m ? me.idx.size() : 0;
    if (n > most) most = n, suit = m;
  }
  const size_t dry = cases.size();
  for (uint32_t k = 0; k < dry; ++k)
    if (cases[k].material == suit) std::swap(cases[k], cases[dry - 1]);
  cases.push_back({suit, 0, false, true});
  cases.push_back({suit, 1, false, false});
  cases.push_back({suit, 1, true, false});
  int failures = 0;
  std::vector<uint64_t> hashes(cases.size());
  for (size_t k = 0; k < cases.size(); ++k) failures += !RunCase(gpu, ref, port, a, body, cases[k], &hashes[k]);
  // Rain must change MSM2's targets, and the blocker volume must change them in rain.
  if (hashes[dry + 1] == hashes[dry - 1]) std::printf("rain does not change the targets\n"), ++failures;
  if (hashes[dry + 2] == hashes[dry + 1]) std::printf("the blocker volume does not change the targets\n"), ++failures;
  std::printf(failures ? "FAIL\n" : "PASS\n");
  return failures;
}

// engine/shaders/msm2_skin.comp against MSM2's own skinning program on the GPU: the DXIL container (digest kSkinDigest)
// is read from the install's Spider-Man2.exe and translated to SPIR-V with dxil-spirv, as vkd3d-proton runs it. Both
// skin Peter's LOD 0 meshes with random joint matrices in the three modes (from the main vertices, in place, in place
// positions only), with and without position offsets and a joint remap table; every output word must be equal. The
// positions MSM2 writes are also checked against a CPU blend of the same joints and weights (within half a step).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "dxil_spirv_c.h"
#include "msm2/assets.h"
#include "vk_oracle.h"

namespace {

const std::vector<uint32_t> kPortSkin = {
#include "msm2_skin.comp.inc"
};

// DXBC container digest of Spider-Man2.exe v1.131's skinning program (DXIL twin of SM5 container #770).
const uint8_t kSkinDigest[16] = {0xb4, 0x08, 0x29, 0x2b, 0xbd, 0x15, 0xdd, 0x12, 0x88, 0x71, 0xe4, 0xe1, 0xd8, 0xfe, 0x51, 0xea};

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2_skin_test: %s\n", what);
  std::abort();
}

std::vector<uint8_t> FindContainer(const std::string& exe) {
  std::ifstream f(exe, std::ios::binary);
  if (!f) Fail("cannot open Spider-Man2.exe");
  const std::vector<uint8_t> b{std::istreambuf_iterator<char>(f), {}};
  for (size_t i = 0; i + 32 < b.size(); ++i) {
    if (std::memcmp(&b[i], "DXBC", 4) != 0 || std::memcmp(&b[i + 4], kSkinDigest, 16) != 0) continue;
    uint32_t size;
    std::memcpy(&size, &b[i + 24], 4);
    return {b.begin() + long(i), b.begin() + long(i + size)};
  }
  Fail("skinning program not found in Spider-Man2.exe");
}

// SRVs at (set = space, binding = register), UAVs at (set 2, binding = register), as the port declares them.
dxil_spv_bool RemapSrv(void*, const dxil_spv_d3d_binding* d, dxil_spv_srv_vulkan_binding* v) {
  *v = {};
  v->buffer_binding.set = d->register_space;
  v->buffer_binding.binding = d->register_index;
  return DXIL_SPV_TRUE;
}
dxil_spv_bool RemapUav(void*, const dxil_spv_uav_d3d_binding* d, dxil_spv_uav_vulkan_binding* v) {
  *v = {};
  v->buffer_binding.set = 2;
  v->buffer_binding.binding = d->d3d_binding.register_index;
  return DXIL_SPV_TRUE;
}

std::vector<uint32_t> Translate(const std::vector<uint8_t>& dxbc) {
  dxil_spv_parsed_blob blob;
  if (dxil_spv_parse_dxil_blob(dxbc.data(), dxbc.size(), &blob) != DXIL_SPV_SUCCESS) Fail("dxil-spirv cannot parse");
  dxil_spv_converter conv;
  if (dxil_spv_create_converter(blob, &conv) != DXIL_SPV_SUCCESS) Fail("dxil-spirv converter");
  dxil_spv_converter_set_srv_remapper(conv, RemapSrv, nullptr);
  dxil_spv_converter_set_uav_remapper(conv, RemapUav, nullptr);
  const dxil_spv_option_typed_uav_read_without_format typed{{DXIL_SPV_OPTION_TYPED_UAV_READ_WITHOUT_FORMAT}, DXIL_SPV_TRUE};
  dxil_spv_converter_add_option(conv, &typed.base);
  if (dxil_spv_converter_run(conv) != DXIL_SPV_SUCCESS) Fail("dxil-spirv cannot translate");
  dxil_spv_compiled_spirv spv;
  dxil_spv_converter_get_compiled_spirv(conv, &spv);
  std::vector<uint32_t> out(spv.size / 4);
  std::memcpy(out.data(), spv.data, spv.size);
  dxil_spv_converter_free(conv);
  dxil_spv_parsed_blob_free(blob);
  return out;
}

uint32_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

int16_t I16(uint32_t w, int hi) { return int16_t(hi ? w >> 16 : w & 0xffff); }

enum class Mode { Main, InPlace, Positions };

struct Case {
  uint32_t seed;
  Mode mode;
  bool offsets, remap;
};

int RunCase(VkOracle& gpu, const std::vector<uint32_t>& ref, const msm2::assets::Model& body, const Case& c) {
  std::mt19937 rng(c.seed);
  std::uniform_real_distribution<float> uni(-1, 1);
  std::vector<uint32_t> raw(1 << 20), skin, recs, subsets, verts;
  const uint32_t remapAt = 1 << 20;  // u16 index of the remap table in raw
  uint32_t nvert = 0;
  for (size_t m = 0; m < body.meshes.size(); ++m) {
    const msm2::assets::ModelMesh& me = body.meshes[m];
    const uint32_t nv = uint32_t(me.verts.size() / 16), cbase = uint32_t(skin.size());
    subsets.resize(subsets.size() + 16);
    uint32_t* sub = &subsets[subsets.size() - 16];
    if (c.offsets) {
      sub[7] = 16;
      for (int k = 0; k < 3; ++k) sub[8 + k] = uint32_t(int(uni(rng) * 60)) & 0xffff;
    }
    sub[15] = Bits(me.positionScale);
    skin.insert(skin.end(), me.skin.begin(), me.skin.end());
    const uint32_t flag = c.mode == Mode::Main ? 0 : c.mode == Mode::InPlace ? 1u << 30 : 1u << 31;
    for (uint32_t c0 = 0; c0 < nv; c0 += 4064) {
      const uint32_t n = std::min(4064u, nv - c0);
      recs.insert(recs.end(), {nvert + c0, nvert + c0, (cbase + c0 / 32) | flag, cbase + me.skinClusters, 0,
                               c.remap ? remapAt : 0xffffffffu, n | uint32_t(m) << 12, uint32_t(m)});
    }
    const size_t at = verts.size();
    verts.resize(at + nv * 4);
    std::memcpy(&verts[at], me.verts.data(), me.verts.size());
    nvert += nv;
  }
  std::copy(verts.begin(), verts.end(), raw.begin());
  raw.resize(raw.size() + 128);
  std::vector<uint16_t> perm(256);
  for (int i = 0; i < 256; ++i) perm[size_t(i)] = uint16_t(i);
  std::shuffle(perm.begin(), perm.end(), rng);
  std::memcpy(&raw[remapAt / 2], perm.data(), 512);
  std::vector<float> mats(256 * 16);
  for (int j = 0; j < 256; ++j) {
    float q[4], len = 0;
    for (float& x : q) {
      x = uni(rng);
      len += x * x;
    }
    for (float& x : q) x /= std::sqrt(len);
    const float w = q[0], x = q[1], y = q[2], z = q[3], s = 1 + 0.1f * uni(rng);
    const float R[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                           {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                           {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
    for (int r = 0; r < 3; ++r)
      for (int k = 0; k < 3; ++k) mats[size_t(j * 16 + r * 4 + k)] = R[r][k] * s;
    for (int k = 0; k < 3; ++k) mats[size_t(j * 16 + 12 + k)] = 0.5f * uni(rng);
  }
  std::vector<uint32_t> matWords(mats.size());
  std::memcpy(matWords.data(), mats.data(), mats.size() * 4);

  std::vector<uint32_t> out[2];
  for (int s = 0; s < 2; ++s) {
    out[s] = c.mode == Mode::Main ? std::vector<uint32_t>(verts.size()) : verts;
    using K = VkOracle::BufferKind;
    gpu.compute(s == 0 ? ref : kPortSkin, uint32_t(recs.size() / 8),
                {{{{1, 97}, K::UniformTexel, &raw}, {{1, 101}, K::UniformTexel, &subsets}, {{0, 0}, K::UniformTexel, &matWords},
                  {{0, 1}, K::UniformTexel, &skin}, {{0, 2}, K::UniformTexel, &recs}, {{2, 0}, K::StorageTexel, &out[s], VK_FORMAT_R32G32B32A32_UINT}}});
  }
  size_t differ = 0, written = 0;
  const std::vector<uint32_t> before = c.mode == Mode::Main ? std::vector<uint32_t>(verts.size()) : verts;
  for (uint32_t v = 0; v < nvert; ++v) {
    bool d = false, w = false;
    for (int k = 0; k < 4; ++k) {
      d |= out[0][v * 4 + k] != out[1][v * 4 + k];
      w |= out[0][v * 4 + k] != before[v * 4 + k];
    }
    differ += d;
    written += w;
  }
  double worst = 0;
  if (c.mode == Mode::Main && !c.offsets && !c.remap) {
    uint32_t vbase = 0;
    for (const msm2::assets::ModelMesh& me : body.meshes) {
      const auto* bytes = reinterpret_cast<const uint8_t*>(me.skin.data());
      const uint32_t nv = uint32_t(me.verts.size() / 16);
      for (uint32_t v = 0; v < nv; v += 7) {
        const uint32_t cw = me.skin[v / 32], n = ((cw >> 21) & 15) + 1, lane = v % 32;
        const uint8_t* data = bytes + 4 * ((cw & 0xfffff) + me.skinClusters);
        double M[4][3] = {};
        uint32_t j = (cw >> 17) & 0xf00;
        for (uint32_t i = 0; i < n; ++i) {
          const double wt = n == 1 ? 1.0 : data[lane * 2 * n + 2 * i + 1] / 256.0;
          j = n == 1 ? (data[lane] | j) : j + data[lane * 2 * n + 2 * i];
          for (int r = 0; r < 4; ++r)
            for (int k = 0; k < 3; ++k) M[r][k] += mats[j * 16 + uint32_t(r) * 4 + uint32_t(k)] * wt;
        }
        const uint32_t* in = &verts[(vbase + v) * 4];
        const uint32_t* got = &out[0][(vbase + v) * 4];
        const double p[3] = {I16(in[0], 0) * double(me.positionScale), I16(in[0], 1) * double(me.positionScale),
                             I16(in[1], 0) * double(me.positionScale)};
        const double g[3] = {I16(got[0], 0) * double(me.positionScale), I16(got[0], 1) * double(me.positionScale),
                             I16(got[1], 0) * double(me.positionScale)};
        for (int k = 0; k < 3; ++k)
          worst = std::max(worst, std::abs(p[0] * M[0][k] + p[1] * M[1][k] + p[2] * M[2][k] + M[3][k] - g[k]) / me.positionScale);
      }
      vbase += nv;
    }
  }
  const char* modes[] = {"main", "in place", "positions"};
  std::printf("seed %u %s offsets %d remap %d: %u vertices, %zu written by MSM2, %zu differ", c.seed, modes[int(c.mode)], c.offsets,
              c.remap, nvert, written, differ);
  if (worst > 0) std::printf(", CPU blend worst %.3f steps", worst);
  std::printf("\n");
  return (differ != 0 || written != nvert || worst > 0.51) ? 1 : 0;
}

}  // namespace

int main() {
  const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
  msm2::assets::Archives a(install);
  const msm2::assets::Model body = msm2::assets::LoadModel(a, "characters/hero/hero_spiderman/hero_spiderman_body.model");
  const std::vector<uint32_t> ref = Translate(FindContainer(install + "/Spider-Man2.exe"));
  VkOracle gpu;
  int failures = 0;
  for (const Case& c : {Case{1, Mode::Main, false, false}, Case{2, Mode::Main, true, true}, Case{3, Mode::InPlace, true, false},
                        Case{4, Mode::InPlace, false, true}, Case{5, Mode::Positions, true, true}, Case{6, Mode::Positions, false, false}})
    failures += RunCase(gpu, ref, body, c);
  std::printf(failures ? "FAIL\n" : "PASS\n");
  return failures;
}

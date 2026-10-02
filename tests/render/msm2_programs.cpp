#include "msm2_programs.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <span>

#include "dxil_spirv_c.h"

namespace msm2test {

void Fail(const char* what) {
  std::fprintf(stderr, "%s\n", what);
  std::abort();
}

namespace {

template <typename T>
T At(const std::vector<uint8_t>& b, size_t o) {
  T v;
  std::memcpy(&v, &b[o], sizeof v);
  return v;
}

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
dxil_spv_bool RemapUav(void*, const dxil_spv_uav_d3d_binding* d, dxil_spv_uav_vulkan_binding* v) {
  *v = {};
  v->buffer_binding.set = 5;
  v->buffer_binding.binding = d->d3d_binding.register_index;
  return DXIL_SPV_TRUE;
}

}  // namespace

std::vector<uint8_t> ExeProgram(const std::string& install, const char* name) {
  std::ifstream f(install + "/Spider-Man2.exe", std::ios::binary);
  if (!f) Fail("cannot open Spider-Man2.exe");
  const std::vector<uint8_t> b{std::istreambuf_iterator<char>(f), {}};
  const uint32_t pe = At<uint32_t>(b, 0x3c);
  const uint16_t nsec = At<uint16_t>(b, pe + 6), optSize = At<uint16_t>(b, pe + 20);
  const uint64_t base = At<uint64_t>(b, pe + 24 + 24);
  struct Section {
    uint32_t va, rawSize, raw;
    char name[9];
  };
  std::vector<Section> sections(nsec);
  for (uint16_t i = 0; i < nsec; ++i) {
    const size_t s = pe + 24 + optSize + 40 * i;
    sections[i] = {At<uint32_t>(b, s + 12), At<uint32_t>(b, s + 16), At<uint32_t>(b, s + 20), {}};
    std::memcpy(sections[i].name, &b[s], 8);
  }
  auto offset = [&](uint64_t va) -> size_t {
    for (const Section& s : sections)
      if (va >= base + s.va && va < base + s.va + s.rawSize) return s.raw + size_t(va - base - s.va);
    return 0;
  };
  // .data entries {u64 hash, IGSH record pointer, u32 size, u32 hash, name pointer}; the IGSH record is {"IGSH",
  // u32 SM5 size, u32 DXIL size}, then the SM5 container and the DXIL container.
  const std::string want = std::string("/") + name;
  for (const Section& s : sections) {
    if (std::strcmp(s.name, ".data") != 0) continue;
    for (size_t q = s.raw; q + 32 <= s.raw + s.rawSize; q += 8) {
      const size_t record = offset(At<uint64_t>(b, q + 8)), str = offset(At<uint64_t>(b, q + 24));
      if (!record || !str || std::memcmp(&b[record], "IGSH", 4) != 0) continue;
      const std::string n(reinterpret_cast<const char*>(&b[str]));
      if (n.size() < want.size() || n.compare(n.size() - want.size(), want.size(), want) != 0) continue;
      const size_t dxil = record + 12 + At<uint32_t>(b, record + 4);
      return {b.begin() + long(dxil), b.begin() + long(dxil + At<uint32_t>(b, record + 8))};
    }
  }
  Fail("program not in Spider-Man2.exe's program table");
}

std::vector<uint8_t> GraphProgram(const msm2::assets::Archives& a, const char* graph, uint32_t index) {
  const std::vector<uint8_t> g = a.Extract(graph);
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

std::vector<uint32_t> Translate(const std::vector<uint8_t>& dxil) {
  dxil_spv_parsed_blob blob;
  if (dxil_spv_parse_dxil_blob(dxil.data(), dxil.size(), &blob) != DXIL_SPV_SUCCESS) Fail("dxil-spirv cannot parse");
  dxil_spv_converter conv;
  if (dxil_spv_create_converter(blob, &conv) != DXIL_SPV_SUCCESS) Fail("dxil-spirv converter");
  dxil_spv_converter_set_srv_remapper(conv, RemapSrv, nullptr);
  dxil_spv_converter_set_sampler_remapper(conv, RemapSampler, nullptr);
  dxil_spv_converter_set_cbv_remapper(conv, RemapCbv, nullptr);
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

}  // namespace msm2test

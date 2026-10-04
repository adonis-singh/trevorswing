#include "msm2/programs.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <limits>
#include <span>
#include <algorithm>

#include "dxil_spirv_c.h"

namespace msm2::programs {

namespace {

[[noreturn]] void Fail(const char* what, std::string_view detail = {}) {
  std::fprintf(stderr, "msm2 programs: %s %.*s\n", what, int(detail.size()), detail.data());
  std::abort();
}

template <typename T>
T At(std::span<const uint8_t> b, size_t o) {
  if(o>b.size()||sizeof(T)>b.size()-o)Fail("field past shader image");
  T v;
  std::memcpy(&v, &b[o], sizeof v);
  return v;
}

// An IGSH record: {"IGSH", u32 SM5 size, u32 DXIL size}, the SM5 container, the DXIL container.
std::vector<uint8_t> IgshDxil(std::span<const uint8_t> b, size_t record) {
  if (record + 12 > b.size() || std::memcmp(&b[record], "IGSH", 4) != 0) Fail("no IGSH record");
  const size_t dxil = record + 12 + At<uint32_t>(b, record + 4), size = At<uint32_t>(b, record + 8);
  if (dxil + size > b.size()) Fail("IGSH record past its section");
  return {b.begin() + long(dxil), b.begin() + long(dxil + size)};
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
  // Append/consume counters are a separate texel UAV, matching dxil-spirv's set-7 counter layout.
  if (d->has_counter) {
    v->counter_binding.set = 7;
    v->counter_binding.binding = d->d3d_binding.register_index;
    v->counter_binding.descriptor_type = DXIL_SPV_VULKAN_DESCRIPTOR_TYPE_TEXEL_BUFFER;
  }
  return DXIL_SPV_TRUE;
}

bool Filled(std::span<const uint8_t> slots, Slot slot) {
  const size_t s = 24 * size_t(slot);
  // Native constructors test descriptor+12, not the low hash word at+8.
  return s + 24 <= slots.size() && At<uint32_t>(slots, s + 12) != 0;
}
uint32_t PassCount(const assets::Dat1& data) {
  const auto passes=data.Find(0xbc93fb5e);
  if(passes.size()%0x120||passes.size()/0x120>255)Fail("invalid graph pass records");
  return uint32_t(passes.size()/0x120);
}
// dxil-spirv emits the combined pre-1.5 viewport/layer capability. Promote
// only those modules to core SPIR-V declarations; all shader operations stay
// unchanged. SPIR-V1.4+ entry interfaces include every global storage class.
std::vector<uint32_t> CoreLayerOutput(const std::vector<uint32_t>& source) {
  bool legacy=false,layer=false,viewport=false;
  std::vector<uint32_t> globals;
  for(size_t i=5;i<source.size();) {
    const uint32_t count=source[i]>>16,op=source[i]&0xffff;
    if(!count||count>source.size()-i)Fail("invalid translated SPIR-V instruction");
    legacy|=op==17&&count==2&&source[i+1]==5254;
    const size_t builtin=op==71&&count==4&&source[i+2]==11?i+3:
                         op==72&&count==5&&source[i+3]==11?i+4:0;
    if(builtin){layer|=source[builtin]==9;viewport|=source[builtin]==10;}
    if(op==59&&count>=4&&source[i+3]!=7)globals.push_back(source[i+2]);
    i+=count;
  }
  if(!legacy)return source;
  if(!layer&&!viewport)Fail("legacy layer capability without a built-in");
  std::vector<uint32_t> out(source.begin(),source.begin()+5);
  out[1]=std::max(out[1],0x10500u);
  for(size_t i=5;i<source.size();) {
    const uint32_t count=source[i]>>16,op=source[i]&0xffff;
    if(op==17&&count==2&&source[i+1]==5254) {
      if(layer)out.insert(out.end(),{(2u<<16)|17u,69});
      if(viewport)out.insert(out.end(),{(2u<<16)|17u,70});
    }else if(op==10&&count>1&&[&] {
      const std::string_view name(reinterpret_cast<const char*>(&source[i+1]),(count-1)*4);
      return name.substr(0,name.find('\0'))=="SPV_EXT_shader_viewport_index_layer";
    }()) {
      // The corresponding capability is core above; no legacy extension remains.
    }else if(op==15) {
      if(count<4)Fail("invalid SPIR-V entry declaration");
      size_t first=i+3;bool terminated=false;
      while(first<i+count) {
        const uint32_t word=source[first++];
        if(!(word&0xff)||!(word&0xff00)||!(word&0xff0000)||!(word&0xff000000)){terminated=true;break;}
      }
      if(!terminated)Fail("unterminated SPIR-V entry name");
      const size_t start=out.size();out.insert(out.end(),source.begin()+i,source.begin()+i+count);
      for(uint32_t id:globals)if(std::find(source.begin()+first,source.begin()+i+count,id)==source.begin()+i+count)
        out.push_back(id);
      if(out.size()-start>0xffff)Fail("SPIR-V entry interface too large");
      out[start]=uint32_t(out.size()-start)<<16|15u;
    }else out.insert(out.end(),source.begin()+i,source.begin()+i+count);
    i+=count;
  }
  return out;
}
std::span<const uint8_t> PassSlots(const assets::Dat1& data,uint32_t index) {
  const uint32_t count=PassCount(data);
  if(!count)return {};
  const auto slots=data.Section(0x8c049cca);
  if(slots.size()!=size_t(count)*18*24)Fail("graph program/pass counts differ");
  return slots.subspan(size_t(std::min(index,count-1))*18*24,18*24);
}

}  // namespace

uint32_t GraphPassCount(const assets::Archives& a,std::string_view graph) {
  const auto bytes=a.Extract(graph);return PassCount(assets::Dat1(bytes));
}
GraphPass GraphPassSource(const assets::Archives& a,std::string_view graph,uint32_t index) {
  const auto bytes=a.Extract(graph);const assets::Dat1 data(bytes);
  const uint32_t count=PassCount(data);
  if(!count)Fail("no graph pass records",graph);
  const auto pass=data.Section(0xbc93fb5e).subspan(size_t(std::min(index,count-1))*0x120,0x120);
  const auto slots=PassSlots(data,index);
  return {At<uint64_t>(pass,0x108),At<uint32_t>(pass,0x114),uint32_t(
      (At<uint64_t>(slots,11*24)|At<uint64_t>(slots,12*24)|At<uint64_t>(slots,13*24))>>32)&3};
}
std::string_view GraphHullProgramName(uint64_t flags) {
  if(!(flags&0xc0))return {};
  if(flags&0x100)return flags&0x40?"HS_CustomMaterialCurvedFade":"HS_CustomMaterialFlatFade";
  return flags&0x40?"HS_CustomMaterialCurved":"HS_CustomMaterialFlat";
}
bool HasProgram(const assets::Archives& a, std::string_view graph, Slot slot,uint32_t index) {
  const std::vector<uint8_t> g = a.Extract(graph);
  return Filled(PassSlots(assets::Dat1(g),index), slot);
}

std::vector<uint8_t> GraphProgram(const assets::Archives& a, std::string_view graph, Slot slot,uint32_t index) {
  const std::vector<uint8_t> g = a.Extract(graph);
  const assets::Dat1 d(g);
  const std::span<const uint8_t> slots = PassSlots(d,index);
  if (!Filled(slots, slot)) Fail("no program in that pass slot of", graph);
  return IgshDxil(d.Section(0xBBFC8900), At<uint32_t>(slots, 24 * size_t(slot) + 20));
}

std::vector<uint8_t> GraphLightingProgram(const assets::Archives& a, std::string_view graph) {
  const auto bytes=a.Extract(graph);
  const assets::Dat1 data(bytes);
  for(uint32_t tag:{0x2427efc4u,0x6b98165fu,0x3974047du}) {
    const auto descriptor=data.Find(tag);
    if(descriptor.empty())continue;
    if(descriptor.size()!=24)Fail("graph lighting descriptor size",graph);
    if(!At<uint32_t>(descriptor,12))return {};
    // The native optional precompiled table is an optimization of this embedded program.
    // Consume the installed graph's own DXIL, including hashes absent from that table (e.g. webline 1733eef1).
    return IgshDxil(data.Section(0xbbfc8900),At<uint32_t>(descriptor,20));
  }
  return {};
}

namespace {
struct ExeTable {
  uintmax_t bytes=0;
  std::filesystem::file_time_type modified{};
  std::vector<std::pair<std::string,std::vector<uint8_t>>> records;
};
ExeTable ReadExeTable(const std::filesystem::path& source,uintmax_t bytes,std::filesystem::file_time_type modified) {
  std::ifstream f(source,std::ios::binary);
  if(!f)Fail("cannot open shader source",source.string());
  if(bytes>SIZE_MAX||bytes>uintmax_t(std::numeric_limits<std::streamsize>::max()))Fail("shader source too large");
  std::vector<uint8_t> b(size_t(bytes),0);
  if(!f.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size())))Fail("short shader source read");
  const uint32_t pe = At<uint32_t>(b, 0x3c);
  if(At<uint32_t>(b,pe)!=0x00004550||At<uint16_t>(b,size_t(pe)+24)!=0x20b)Fail("invalid PE32+ shader source");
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
    if(sections[i].raw>b.size()||sections[i].rawSize>b.size()-sections[i].raw)Fail("shader section past file");
    std::memcpy(sections[i].name, &b[s], 8);
  }
  auto offset = [&](uint64_t va) -> size_t {
    for (const Section& s : sections)
      if (va >= base + s.va && va < base + s.va + s.rawSize) return s.raw + size_t(va - base - s.va);
    return 0;
  };
  // .data entries {u64 hash, IGSH record pointer, u32 size, u32 hash, name pointer ("ComputeShaders/CS_...")}.
  ExeTable table{bytes,modified,{}};
  for (const Section& s : sections) {
    if (std::strcmp(s.name, ".data") != 0) continue;
    for (size_t q = s.raw; q + 32 <= s.raw + s.rawSize; q += 8) {
      const size_t record = offset(At<uint64_t>(b, q + 8)), str = offset(At<uint64_t>(b, q + 24));
      if (!record || !str || record>b.size()-4 || std::memcmp(&b[record], "IGSH", 4) != 0) continue;
      const auto* first=reinterpret_cast<const char*>(b.data()+str);
      const auto* end=static_cast<const char*>(std::memchr(first,0,b.size()-str));
      if(!end)Fail("program name past shader source");
      table.records.emplace_back(std::string(first,end),IgshDxil(b,record));
    }
  }
  return table; // Retain only named DXIL, never the whole installed executable image.
}
} // namespace

std::vector<uint8_t> ExeProgram(const std::string& install, std::string_view name) {
  const auto source=std::filesystem::weakly_canonical(std::filesystem::path(install)/"Spider-Man2.exe");
  const auto bytes=std::filesystem::file_size(source);
  const auto modified=std::filesystem::last_write_time(source);
  static std::mutex mutex;
  static std::map<std::filesystem::path,ExeTable> sources;
  const std::lock_guard lock(mutex);
  auto& table=sources[source];
  if(table.bytes!=bytes||table.modified!=modified)table=ReadExeTable(source,bytes,modified);
  const std::string want="/"+std::string(name);
  for(const auto& [path,dxil]:table.records)if(path.ends_with(want))return dxil;
  Fail("not in Spider-Man2.exe's program table:", name);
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
  return CoreLayerOutput(out);
}

std::vector<uint32_t> CachedTranslate(const std::string& dir, const std::vector<uint8_t>& dxil) {
  // Bump when the remappers or options in Translate change.
  constexpr uint32_t kLayout = 3;
  unsigned version[3];
  dxil_spv_get_version(&version[0], &version[1], &version[2]);
  uint64_t h = 0xCBF29CE484222325ull;
  auto mix = [&h](const void* p, size_t n) {
    for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 0x100000001B3ull;
  };
  mix(dxil.data(), dxil.size());
  mix(version, sizeof version);
  mix(&kLayout, sizeof kLayout);
  char name[32];
  std::snprintf(name, sizeof name, "/%016llx.spv", static_cast<unsigned long long>(h));
  const std::filesystem::path path = dir + name;
  if (std::ifstream f{path, std::ios::binary}) {
    std::vector<uint32_t> spv(std::filesystem::file_size(path) / 4);
    f.read(reinterpret_cast<char*>(spv.data()), std::streamsize(spv.size() * 4));
    return spv;
  }
  std::vector<uint32_t> spv = Translate(dxil);
  std::filesystem::create_directories(dir);
  std::filesystem::path tmp = path;
  tmp += ".tmp";
  std::ofstream(tmp, std::ios::binary).write(reinterpret_cast<const char*>(spv.data()), std::streamsize(spv.size() * 4));
  std::filesystem::rename(tmp, path);
  return spv;
}

}  // namespace msm2::programs

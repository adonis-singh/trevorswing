// tse::d3d12::Recorder: object tables, value printers, IUnknown, the handwritten methods and the recording exports.
// The per-method code is generated (engine/tools/d3d12/gen_recorder.py -> recorder_gen.cpp).
#include "recorder_gen.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_set>

namespace tse::d3d12::rec {
namespace {

struct Heap {
  const Wrapper* heap;
  SIZE_T cpuStart;
  UINT64 gpuStart;
  UINT count, increment;
};
struct Buffer {
  UINT64 begin, end;
  const Wrapper* resource;
};
struct Mapping {
  unsigned char* base;
  UINT64 size;
  int count;
};

struct State {
  State(const Api& realApi, const VtableSet* vtableSet) : real(realApi), vtables(vtableSet) {}
  Api real;
  const VtableSet* vtables;
  std::mutex mutex;
  std::vector<std::string> lines;
  std::map<std::pair<IUnknown*, const Family*>, Wrapper*> byReal;
  std::unordered_set<const void*> wrappers;
  uint32_t nextObject = 1;
  std::map<const void*, uint32_t> handles, windows, monitors;
  std::map<std::thread::id, uint32_t> threads;
  std::vector<Heap> heaps;
  std::vector<Buffer> buffers;
  std::map<std::pair<const Wrapper*, UINT>, Mapping> maps;
};

State* g_state = nullptr;

State& S() {
  if (!g_state) Unsupported("D3D12/DXGI call through a recording object without a Recorder");
  return *g_state;
}

std::string Name(const Wrapper* w) { return std::string(w->family->kind) + "#" + std::to_string(w->id); }

void PutNumbered(std::string& o, std::map<const void*, uint32_t>& table, const char* prefix, const void* v) {
  if (!v) {
    o += "null";
    return;
  }
  auto [it, added] = table.emplace(v, uint32_t(table.size() + 1));
  o += prefix;
  o += std::to_string(it->second);
}

void RegisterResource(State& s, const Wrapper* w) {
  auto* resource = static_cast<ID3D12Resource*>(w->real);
  D3D12_RESOURCE_DESC desc;
  resource->GetDesc(&desc);
  if (desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) return;
  const D3D12_GPU_VIRTUAL_ADDRESS va = resource->GetGPUVirtualAddress();
  if (va) s.buffers.push_back({va, va + desc.Width, w});
}

void RegisterHeap(State& s, const Wrapper* w) {
  auto* heap = static_cast<ID3D12DescriptorHeap*>(w->real);
  D3D12_DESCRIPTOR_HEAP_DESC desc;
  heap->GetDesc(&desc);
  D3D12_CPU_DESCRIPTOR_HANDLE cpu;
  heap->GetCPUDescriptorHandleForHeapStart(&cpu);
  D3D12_GPU_DESCRIPTOR_HANDLE gpu{0};
  if (desc.Flags & D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE) heap->GetGPUDescriptorHandleForHeapStart(&gpu);
  ID3D12Device* device;
  if (FAILED(heap->GetDevice(IID_ID3D12Device, reinterpret_cast<void**>(&device)))) Unsupported("descriptor heap without a device");
  const UINT increment = device->GetDescriptorHandleIncrementSize(desc.Type);
  device->Release();
  s.heaps.push_back({w, cpu.ptr, gpu.ptr, desc.NumDescriptors, increment});
}

void Forget(State& s, const Wrapper* w) {
  s.byReal.erase({w->real, w->family});
  s.wrappers.erase(w);
  std::erase_if(s.buffers, [w](const Buffer& b) { return b.resource == w; });
  std::erase_if(s.heaps, [w](const Heap& h) { return h.heap == w; });
  std::erase_if(s.maps, [w](const auto& m) { return m.first.first == w; });
}

const char* kHex = "0123456789abcdef";

}  // namespace

[[noreturn]] void Unsupported(const std::string& what) {
  std::fprintf(stderr, "tse::d3d12::Recorder: %s is not recorded\n", what.c_str());
  std::abort();
}

Call::Call(Wrapper* self, const char* method) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  auto [it, added] = s.threads.emplace(std::this_thread::get_id(), uint32_t(s.threads.size() + 1));
  o = "t" + std::to_string(it->second) + " " + Name(self) + "." + method + "(";
}

Call::Call(const char* function) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  auto [it, added] = s.threads.emplace(std::this_thread::get_id(), uint32_t(s.threads.size() + 1));
  o = "t" + std::to_string(it->second) + " " + function + "(";
}

void Call::arg(const char* name) {
  if (hasArgs) o += ", ";
  hasArgs = true;
  o += name;
  o += "=";
}

void Call::out(const char* name) {
  if (!closed) {
    o += ")";
    closed = true;
  }
  o += hasOutputs ? ", " : " -> ";
  hasOutputs = true;
  o += name;
  o += "=";
}

void Call::ret() {
  if (!closed) {
    o += ")";
    closed = true;
  }
  o += " = ";
}

void Call::done() {
  if (!closed) o += ")";
  State& s = S();
  std::lock_guard lock(s.mutex);
  s.lines.push_back(std::move(o));
}

void Put(std::string& o, signed char v) { o += std::to_string(v); }
void Put(std::string& o, unsigned char v) { o += std::to_string(v); }
void Put(std::string& o, char v) { o += std::to_string(int(v)); }
void Put(std::string& o, short v) { o += std::to_string(v); }
void Put(std::string& o, unsigned short v) { o += std::to_string(v); }
void Put(std::string& o, int v) { o += std::to_string(v); }
void Put(std::string& o, unsigned int v) { o += std::to_string(v); }
void Put(std::string& o, long v) { o += std::to_string(v); }
void Put(std::string& o, unsigned long v) { o += std::to_string(v); }
void Put(std::string& o, long long v) { o += std::to_string(v); }
void Put(std::string& o, unsigned long long v) { o += std::to_string(v); }
void Put(std::string& o, bool v) { o += v ? "1" : "0"; }
void Put(std::string& o, char16_t v) { o += std::to_string(unsigned(v)); }

void Put(std::string& o, float v) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.9g", double(v));  // 9 digits: every float reads back to itself
  o += text;
}

void Put(std::string& o, double v) {
  char text[40];
  std::snprintf(text, sizeof(text), "%.17g", v);
  o += text;
}

void PutHex(std::string& o, unsigned long long v) {
  char text[24];
  std::snprintf(text, sizeof(text), "0x%llx", v);
  o += text;
}

void PutHresult(std::string& o, HRESULT v) {
  char text[16];
  std::snprintf(text, sizeof(text), "0x%08x", unsigned(v));
  o += text;
}

void PutGuid(std::string& o, const GUID& v) {
  if (const char* name = InterfaceName(v)) {
    o += name;
    return;
  }
  char text[48];
  std::snprintf(text, sizeof(text), "{%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}", unsigned(v.Data1), v.Data2, v.Data3,
                v.Data4[0], v.Data4[1], v.Data4[2], v.Data4[3], v.Data4[4], v.Data4[5], v.Data4[6], v.Data4[7]);
  o += text;
}

void PutLuid(std::string& o, const LUID& v) {
  char text[32];
  std::snprintf(text, sizeof(text), "%08x:%08x", unsigned(v.HighPart), unsigned(v.LowPart));
  o += text;
}

void PutLargeInteger(std::string& o, const LARGE_INTEGER& v) { o += std::to_string(v.QuadPart); }

void PutObject(std::string& o, const void* iface) {
  if (!iface) {
    o += "null";
    return;
  }
  State& s = S();
  std::lock_guard lock(s.mutex);
  if (!s.wrappers.count(iface)) Unsupported("an object that was not created through the recorder");
  o += Name(static_cast<const Wrapper*>(iface));
}

void PutGpuVa(std::string& o, D3D12_GPU_VIRTUAL_ADDRESS v) {
  if (!v) {
    o += "0";
    return;
  }
  State& s = S();
  std::lock_guard lock(s.mutex);
  for (auto it = s.buffers.rbegin(); it != s.buffers.rend(); ++it) {
    if (v >= it->begin && v < it->end) {
      o += Name(it->resource) + "+" + std::to_string(v - it->begin);
      return;
    }
  }
  Unsupported("a GPU virtual address outside every recorded buffer");
}

void PutCpuHandle(std::string& o, D3D12_CPU_DESCRIPTOR_HANDLE v) {
  if (!v.ptr) {
    o += "0";
    return;
  }
  State& s = S();
  std::lock_guard lock(s.mutex);
  for (const Heap& h : s.heaps) {
    if (v.ptr >= h.cpuStart && v.ptr < h.cpuStart + SIZE_T(h.count) * h.increment && (v.ptr - h.cpuStart) % h.increment == 0) {
      o += Name(h.heap) + "[" + std::to_string((v.ptr - h.cpuStart) / h.increment) + "]";
      return;
    }
  }
  Unsupported("a CPU descriptor handle outside every recorded descriptor heap");
}

void PutGpuHandle(std::string& o, D3D12_GPU_DESCRIPTOR_HANDLE v) {
  if (!v.ptr) {
    o += "0";
    return;
  }
  State& s = S();
  std::lock_guard lock(s.mutex);
  for (const Heap& h : s.heaps) {
    if (h.gpuStart && v.ptr >= h.gpuStart && v.ptr < h.gpuStart + UINT64(h.count) * h.increment &&
        (v.ptr - h.gpuStart) % h.increment == 0) {
      o += Name(h.heap) + "[" + std::to_string((v.ptr - h.gpuStart) / h.increment) + "]";
      return;
    }
  }
  Unsupported("a GPU descriptor handle outside every recorded shader-visible heap");
}

void PutHandle(std::string& o, const void* v) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  PutNumbered(o, s.handles, "handle#", v);
}

void PutWindow(std::string& o, const void* v) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  PutNumbered(o, s.windows, "hwnd#", v);
}

void PutMonitor(std::string& o, const void* v) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  PutNumbered(o, s.monitors, "hmonitor#", v);
}

void PutWString(std::string& o, const WCHAR* s, size_t max) {
  if (!s) {
    o += "null";
    return;
  }
  o += '"';
  for (size_t i = 0; i < max && s[i]; ++i) {
    uint32_t c = s[i];
    if (c >= 0xd800 && c < 0xdc00 && i + 1 < max && s[i + 1] >= 0xdc00 && s[i + 1] < 0xe000) {
      c = 0x10000 + ((c - 0xd800) << 10) + (s[i + 1] - 0xdc00);
      ++i;
    }
    if (c == '"' || c == '\\') {
      o += '\\';
      o += char(c);
    } else if (c < 0x20) {
      char text[8];
      std::snprintf(text, sizeof(text), "\\x%02x", c);
      o += text;
    } else if (c < 0x80) {
      o += char(c);
    } else if (c < 0x800) {
      o += char(0xc0 | (c >> 6));
      o += char(0x80 | (c & 0x3f));
    } else if (c < 0x10000) {
      o += char(0xe0 | (c >> 12));
      o += char(0x80 | ((c >> 6) & 0x3f));
      o += char(0x80 | (c & 0x3f));
    } else {
      o += char(0xf0 | (c >> 18));
      o += char(0x80 | ((c >> 12) & 0x3f));
      o += char(0x80 | ((c >> 6) & 0x3f));
      o += char(0x80 | (c & 0x3f));
    }
  }
  o += '"';
}

void PutString(std::string& o, const char* s, size_t max) {
  if (!s) {
    o += "null";
    return;
  }
  o += '"';
  for (size_t i = 0; i < max && s[i]; ++i) {
    const unsigned char c = s[i];
    if (c == '"' || c == '\\') {
      o += '\\';
      o += char(c);
    } else if (c < 0x20 || c >= 0x7f) {
      char text[8];
      std::snprintf(text, sizeof(text), "\\x%02x", c);
      o += text;
    } else {
      o += char(c);
    }
  }
  o += '"';
}

void PutBytes(std::string& o, const void* p, size_t n) {
  if (!p) {
    o += "null";
    return;
  }
  const auto* b = static_cast<const unsigned char*>(p);
  if (n <= 64) {
    o += "x\"";
    for (size_t i = 0; i < n; ++i) {
      o += kHex[b[i] >> 4];
      o += kHex[b[i] & 15];
    }
    o += '"';
    return;
  }
  uint64_t h = 0xcbf29ce484222325ull;
  for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 0x100000001b3ull;
  char text[64];
  std::snprintf(text, sizeof(text), "<%zu bytes fnv1a64 %016" PRIx64 ">", n, h);
  o += text;
}

bool IsDepthStencilFormat(DXGI_FORMAT f) {
  return f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || f == DXGI_FORMAT_D32_FLOAT || f == DXGI_FORMAT_D24_UNORM_S8_UINT ||
         f == DXGI_FORMAT_D16_UNORM;
}

IUnknown* Unwrap(const void* iface) {
  if (!iface) return nullptr;
  State& s = S();
  std::lock_guard lock(s.mutex);
  if (!s.wrappers.count(iface)) Unsupported("an object that was not created through the recorder");
  return static_cast<const Wrapper*>(iface)->real;
}

void* WrapOut(void* realObject, const Family* family) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  auto* real = static_cast<IUnknown*>(realObject);
  auto found = s.byReal.find({real, family});
  if (found != s.byReal.end()) {
    found->second->references += 1;
    return found->second;
  }
  uint32_t id = 0;
  for (const auto& [key, w] : s.byReal) {
    if (key.first == real) id = w->id;
  }
  auto* w = new Wrapper{s.vtables->tables[family->index], real, family, id ? id : s.nextObject++, 1};
  s.byReal[{real, family}] = w;
  s.wrappers.insert(w);
  if (!std::strcmp(family->kind, "ID3D12Resource")) RegisterResource(s, w);
  if (!std::strcmp(family->kind, "ID3D12DescriptorHeap")) RegisterHeap(s, w);
  return w;
}

void* WrapOutIid(void* real, REFIID iid, const char* what) {
  const Family* family = FamilyOf(iid);
  if (!family) {
    std::string name;
    PutGuid(name, iid);
    Unsupported(std::string(what) + " returning " + name);
  }
  return WrapOut(real, family);
}

HRESULT QueryInterface(Wrapper* self, REFIID iid, void** out) {
  Call c(self, "QueryInterface");
  std::string& o = c.o;
  c.arg("riid");
  PutGuid(o, iid);
  const HRESULT r = self->real->QueryInterface(iid, out);
  if (SUCCEEDED(r) && out && *out) {
    bool sameFamily = false;
    for (const IID* const* p = self->family->iids; *p; ++p) sameFamily |= **p == iid;
    if (sameFamily) {
      // The real object took a reference through the interface asked for; its recording object stands for it.
      *out = WrapOut(self->real, self->family);
    } else if (const Family* family = FamilyOf(iid)) {
      *out = WrapOut(*out, family);
    } else {
      std::string name;
      PutGuid(name, iid);
      Unsupported(Name(self) + ".QueryInterface(" + name + ")");
    }
  }
  c.out("object");
  PutObject(o, out ? *out : nullptr);
  c.ret();
  PutHresult(o, r);
  c.done();
  return r;
}

ULONG AddRef(Wrapper* self) {
  Call c(self, "AddRef");
  const ULONG r = self->real->AddRef();
  {
    State& s = S();
    std::lock_guard lock(s.mutex);
    self->references += 1;
  }
  c.ret();
  Put(c.o, r);
  c.done();
  return r;
}

ULONG Release(Wrapper* self) {
  Call c(self, "Release");
  const ULONG r = self->real->Release();
  c.ret();
  Put(c.o, r);
  c.done();
  State& s = S();
  std::lock_guard lock(s.mutex);
  if (--self->references == 0) {
    Forget(s, self);
    delete self;
  }
  return r;
}

HRESULT Special_ID3D12Resource_Map(Wrapper* self, UINT sub_resource, const D3D12_RANGE* read_range, void** data) {
  Call c(self, "Map");
  std::string& o = c.o;
  c.arg("sub_resource");
  Put(o, sub_resource);
  c.arg("read_range");
  if (read_range) P_D3D12_RANGE(o, *read_range); else o += "null";
  const HRESULT r = static_cast<ID3D12Resource*>(self->real)->Map(sub_resource, read_range, data);
  if (SUCCEEDED(r) && data && *data) {
    D3D12_RESOURCE_DESC desc;
    static_cast<ID3D12Resource*>(self->real)->GetDesc(&desc);
    State& s = S();
    std::lock_guard lock(s.mutex);
    Mapping& m = s.maps[{self, sub_resource}];
    m.base = static_cast<unsigned char*>(*data);
    m.size = desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? desc.Width : 0;
    m.count += 1;
  }
  c.out("data");
  if (!data) o += "null"; else o += "mapped(" + Name(self) + "," + std::to_string(sub_resource) + ")";
  c.ret();
  PutHresult(o, r);
  c.done();
  return r;
}

void Special_ID3D12Resource_Unmap(Wrapper* self, UINT sub_resource, const D3D12_RANGE* written_range) {
  Call c(self, "Unmap");
  std::string& o = c.o;
  c.arg("sub_resource");
  Put(o, sub_resource);
  c.arg("written_range");
  if (written_range) P_D3D12_RANGE(o, *written_range); else o += "null";
  Mapping m{};
  {
    State& s = S();
    std::lock_guard lock(s.mutex);
    auto it = s.maps.find({self, sub_resource});
    if (it == s.maps.end()) Unsupported(Name(self) + ".Unmap of a subresource the recorder did not see mapped");
    m = it->second;
    if (--it->second.count == 0) s.maps.erase(it);
  }
  c.arg("written");
  if (written_range) {
    if (written_range->End > written_range->Begin) PutBytes(o, m.base + written_range->Begin, written_range->End - written_range->Begin);
    else o += "none";
  } else {
    if (!m.size) Unsupported(Name(self) + ".Unmap of a mapped texture without a written range");
    PutBytes(o, m.base, m.size);
  }
  static_cast<ID3D12Resource*>(self->real)->Unmap(sub_resource, written_range);
  c.done();
}

void* Special_ID3D10Blob_GetBufferPointer(Wrapper* self) {
  Call c(self, "GetBufferPointer");
  auto* blob = static_cast<ID3D10Blob*>(self->real);
  void* r = blob->GetBufferPointer();
  c.ret();
  PutBytes(c.o, r, blob->GetBufferSize());
  c.done();
  return r;
}

namespace {

// D3D12_RT_FORMAT_ARRAY (Microsoft's d3d12.h; mingw-w64 14 lacks it).
struct RtFormatArray {
  DXGI_FORMAT RTFormats[8];
  UINT NumRenderTargets;
};

template <class V> size_t PutSubobject(std::string& o, const unsigned char* at, void (*put)(std::string&, const V&)) {
  const size_t offset = (sizeof(D3D12_PIPELINE_STATE_SUBOBJECT_TYPE) + alignof(V) - 1) & ~(alignof(V) - 1);
  put(o, *reinterpret_cast<const V*>(at + offset));
  return (offset + sizeof(V) + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
}

void PutUint(std::string& o, const UINT& v) { Put(o, v); }
void PutRtFormats(std::string& o, const RtFormatArray& v) {
  o += "{RTFormats=[";
  for (int i = 0; i < 8; ++i) {
    if (i) o += ",";
    E_DXGI_FORMAT(o, v.RTFormats[i]);
  }
  o += "],NumRenderTargets=";
  Put(o, v.NumRenderTargets);
  o += "}";
}
void PutStripCut(std::string& o, const D3D12_INDEX_BUFFER_STRIP_CUT_VALUE& v) { E_D3D12_INDEX_BUFFER_STRIP_CUT_VALUE(o, v); }
void PutTopology(std::string& o, const D3D12_PRIMITIVE_TOPOLOGY_TYPE& v) { E_D3D12_PRIMITIVE_TOPOLOGY_TYPE(o, v); }
void PutFormat(std::string& o, const DXGI_FORMAT& v) { E_DXGI_FORMAT(o, v); }
void PutPsoFlags(std::string& o, const D3D12_PIPELINE_STATE_FLAGS& v) { E_D3D12_PIPELINE_STATE_FLAGS(o, v); }

}  // namespace

HRESULT Special_ID3D12Device2_CreatePipelineState(Wrapper* self, const D3D12_PIPELINE_STATE_STREAM_DESC* desc, REFIID riid,
                                                   void** pipeline_state) {
  Call c(self, "CreatePipelineState");
  std::string& o = c.o;
  c.arg("desc");
  std::vector<unsigned char> stream;
  D3D12_PIPELINE_STATE_STREAM_DESC real{};
  if (!desc) {
    o += "null";
  } else {
    const auto* base = static_cast<const unsigned char*>(desc->pPipelineStateSubobjectStream);
    stream.assign(base, base + desc->SizeInBytes);
    real = {desc->SizeInBytes, stream.data()};
    o += "{";
    for (size_t at = 0; at < desc->SizeInBytes;) {
      const auto type = *reinterpret_cast<const D3D12_PIPELINE_STATE_SUBOBJECT_TYPE*>(base + at);
      if (at) o += ",";
      E_D3D12_PIPELINE_STATE_SUBOBJECT_TYPE(o, type);
      o += "=";
      size_t size;
      switch (type) {
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE: {
          const size_t offset = sizeof(void*);
          auto* slot = reinterpret_cast<IUnknown**>(stream.data() + at + offset);
          PutObject(o, *slot);
          *slot = Unwrap(*slot);
          size = 2 * sizeof(void*);
          break;
        }
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_HS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_GS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_AS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS: size = PutSubobject(o, base + at, &P_D3D12_SHADER_BYTECODE); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_STREAM_OUTPUT: size = PutSubobject(o, base + at, &P_D3D12_STREAM_OUTPUT_DESC); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND: size = PutSubobject(o, base + at, &P_D3D12_BLEND_DESC); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_NODE_MASK: size = PutSubobject(o, base + at, &PutUint); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER: size = PutSubobject(o, base + at, &P_D3D12_RASTERIZER_DESC); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL: size = PutSubobject(o, base + at, &P_D3D12_DEPTH_STENCIL_DESC); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT: size = PutSubobject(o, base + at, &P_D3D12_INPUT_LAYOUT_DESC); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_IB_STRIP_CUT_VALUE: size = PutSubobject(o, base + at, &PutStripCut); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY: size = PutSubobject(o, base + at, &PutTopology); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS: size = PutSubobject(o, base + at, &PutRtFormats); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT: size = PutSubobject(o, base + at, &PutFormat); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC: size = PutSubobject(o, base + at, &P_DXGI_SAMPLE_DESC); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO: size = PutSubobject(o, base + at, &P_D3D12_CACHED_PIPELINE_STATE); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_FLAGS: size = PutSubobject(o, base + at, &PutPsoFlags); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL1: size = PutSubobject(o, base + at, &P_D3D12_DEPTH_STENCIL_DESC1); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING: size = PutSubobject(o, base + at, &P_D3D12_VIEW_INSTANCING_DESC); break;
        default: Unsupported("pipeline state subobject type " + std::to_string(int(type)));
      }
      at += size;
    }
    o += "}";
  }
  c.arg("riid");
  PutGuid(o, riid);
  const HRESULT r = static_cast<ID3D12Device2*>(self->real)->CreatePipelineState(desc ? &real : nullptr, riid, pipeline_state);
  if (SUCCEEDED(r) && pipeline_state && *pipeline_state) *pipeline_state = WrapOutIid(*pipeline_state, riid, "ID3D12Device2::CreatePipelineState");
  c.out("pipeline_state");
  PutObject(o, pipeline_state ? *pipeline_state : nullptr);
  c.ret();
  PutHresult(o, r);
  c.done();
  return r;
}

// Exports ----------------------------------------------------------------------------------------------------------------
namespace {

HRESULT Finish(Call& c, HRESULT r, const char* name, void** out) {
  c.out(name);
  PutObject(c.o, out ? *out : nullptr);
  c.ret();
  PutHresult(c.o, r);
  c.done();
  return r;
}

HRESULT RecD3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID iid, void** device) {
  Call c("D3D12CreateDevice");
  c.arg("adapter");
  PutObject(c.o, adapter);
  c.arg("minimum_feature_level");
  E_D3D_FEATURE_LEVEL(c.o, level);
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.D3D12CreateDevice(Unwrap(adapter), level, iid, device);
  if (SUCCEEDED(r) && device && *device) *device = WrapOutIid(*device, iid, "D3D12CreateDevice");
  return Finish(c, r, "device", device);
}

HRESULT RecD3D12GetDebugInterface(REFIID iid, void** debug) {
  Call c("D3D12GetDebugInterface");
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.D3D12GetDebugInterface(iid, debug);
  if (SUCCEEDED(r) && debug && *debug) *debug = WrapOutIid(*debug, iid, "D3D12GetDebugInterface");
  return Finish(c, r, "debug", debug);
}

HRESULT RecD3D12GetInterface(REFCLSID clsid, REFIID iid, void** object) {
  Call c("D3D12GetInterface");
  c.arg("clsid");
  PutGuid(c.o, clsid);
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.D3D12GetInterface(clsid, iid, object);
  if (SUCCEEDED(r) && object && *object) *object = WrapOutIid(*object, iid, "D3D12GetInterface");
  return Finish(c, r, "object", object);
}

HRESULT WrapBlobs(Call& c, HRESULT r, ID3DBlob** blob, ID3DBlob** error) {
  const Family* family = FamilyOf(IID_ID3D10Blob);
  if (blob && *blob) *blob = static_cast<ID3DBlob*>(WrapOut(*blob, family));
  if (error && *error) *error = static_cast<ID3DBlob*>(WrapOut(*error, family));
  c.out("blob");
  PutObject(c.o, blob ? *blob : nullptr);
  c.out("error_blob");
  PutObject(c.o, error ? *error : nullptr);
  c.ret();
  PutHresult(c.o, r);
  c.done();
  return r;
}

HRESULT RecD3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* desc, D3D_ROOT_SIGNATURE_VERSION version, ID3DBlob** blob,
                                       ID3DBlob** error) {
  Call c("D3D12SerializeRootSignature");
  c.arg("desc");
  if (desc) P_D3D12_ROOT_SIGNATURE_DESC(c.o, *desc); else c.o += "null";
  c.arg("version");
  E_D3D_ROOT_SIGNATURE_VERSION(c.o, version);
  return WrapBlobs(c, S().real.D3D12SerializeRootSignature(desc, version, blob, error), blob, error);
}

HRESULT RecD3D12SerializeVersionedRootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* desc, ID3DBlob** blob, ID3DBlob** error) {
  Call c("D3D12SerializeVersionedRootSignature");
  c.arg("desc");
  if (desc) P_D3D12_VERSIONED_ROOT_SIGNATURE_DESC(c.o, *desc); else c.o += "null";
  return WrapBlobs(c, S().real.D3D12SerializeVersionedRootSignature(desc, blob, error), blob, error);
}

HRESULT RecD3D12CreateRootSignatureDeserializer(const void* data, SIZE_T size, REFIID iid, void** deserializer) {
  Call c("D3D12CreateRootSignatureDeserializer");
  c.arg("data");
  PutBytes(c.o, data, size);
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.D3D12CreateRootSignatureDeserializer(data, size, iid, deserializer);
  if (SUCCEEDED(r) && deserializer && *deserializer) *deserializer = WrapOutIid(*deserializer, iid, "D3D12CreateRootSignatureDeserializer");
  return Finish(c, r, "deserializer", deserializer);
}

HRESULT RecD3D12CreateVersionedRootSignatureDeserializer(const void* data, SIZE_T size, REFIID iid, void** deserializer) {
  Call c("D3D12CreateVersionedRootSignatureDeserializer");
  c.arg("data");
  PutBytes(c.o, data, size);
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.D3D12CreateVersionedRootSignatureDeserializer(data, size, iid, deserializer);
  if (SUCCEEDED(r) && deserializer && *deserializer)
    *deserializer = WrapOutIid(*deserializer, iid, "D3D12CreateVersionedRootSignatureDeserializer");
  return Finish(c, r, "deserializer", deserializer);
}

HRESULT RecD3D12EnableExperimentalFeatures(UINT count, const IID* iids, void* configurations, UINT* sizes) {
  Call c("D3D12EnableExperimentalFeatures");
  c.arg("iids");
  c.o += "[";
  for (UINT i = 0; i < count; ++i) {
    if (i) c.o += ",";
    PutGuid(c.o, iids[i]);
  }
  c.o += "]";
  if (configurations || sizes) Unsupported("D3D12EnableExperimentalFeatures with configuration structs");
  const HRESULT r = S().real.D3D12EnableExperimentalFeatures(count, iids, configurations, sizes);
  c.ret();
  PutHresult(c.o, r);
  c.done();
  return r;
}

HRESULT RecCreateDXGIFactory(REFIID iid, void** factory) {
  Call c("CreateDXGIFactory");
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.CreateDXGIFactory(iid, factory);
  if (SUCCEEDED(r) && factory && *factory) *factory = WrapOutIid(*factory, iid, "CreateDXGIFactory");
  return Finish(c, r, "factory", factory);
}

HRESULT RecCreateDXGIFactory1(REFIID iid, void** factory) {
  Call c("CreateDXGIFactory1");
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.CreateDXGIFactory1(iid, factory);
  if (SUCCEEDED(r) && factory && *factory) *factory = WrapOutIid(*factory, iid, "CreateDXGIFactory1");
  return Finish(c, r, "factory", factory);
}

HRESULT RecCreateDXGIFactory2(UINT flags, REFIID iid, void** factory) {
  Call c("CreateDXGIFactory2");
  c.arg("flags");
  Put(c.o, flags);
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.CreateDXGIFactory2(flags, iid, factory);
  if (SUCCEEDED(r) && factory && *factory) *factory = WrapOutIid(*factory, iid, "CreateDXGIFactory2");
  return Finish(c, r, "factory", factory);
}

HRESULT RecDXGIGetDebugInterface1(UINT flags, REFIID iid, void** debug) {
  Call c("DXGIGetDebugInterface1");
  c.arg("flags");
  Put(c.o, flags);
  c.arg("riid");
  PutGuid(c.o, iid);
  const HRESULT r = S().real.DXGIGetDebugInterface1(flags, iid, debug);
  if (SUCCEEDED(r) && debug && *debug) *debug = WrapOutIid(*debug, iid, "DXGIGetDebugInterface1");
  return Finish(c, r, "debug", debug);
}

HRESULT RecDXGIDeclareAdapterRemovalSupport() {
  Call c("DXGIDeclareAdapterRemovalSupport");
  const HRESULT r = S().real.DXGIDeclareAdapterRemovalSupport();
  c.ret();
  PutHresult(c.o, r);
  c.done();
  return r;
}

}  // namespace

const Api kRecordingApi = {
    RecD3D12CreateDevice, RecD3D12GetDebugInterface, RecD3D12GetInterface, RecD3D12SerializeRootSignature,
    RecD3D12SerializeVersionedRootSignature, RecD3D12CreateRootSignatureDeserializer,
    RecD3D12CreateVersionedRootSignatureDeserializer, RecD3D12EnableExperimentalFeatures, RecCreateDXGIFactory,
    RecCreateDXGIFactory1, RecCreateDXGIFactory2, RecDXGIGetDebugInterface1, RecDXGIDeclareAdapterRemovalSupport,
};

}  // namespace tse::d3d12::rec

namespace tse::d3d12 {

Recorder::Recorder(const Api& real, const VtableSet& vtables) {
  if (rec::g_state) rec::Unsupported("a second Recorder while one exists");
  rec::g_state = new rec::State(real, &vtables);
}

Recorder::~Recorder() {
  for (const void* w : rec::g_state->wrappers) delete static_cast<const rec::Wrapper*>(w);
  delete rec::g_state;
  rec::g_state = nullptr;
}

const Api& Recorder::api() const { return rec::kRecordingApi; }

std::vector<std::string> Recorder::lines() const {
  std::lock_guard lock(rec::g_state->mutex);
  return rec::g_state->lines;
}

}  // namespace tse::d3d12

// Internals of tse::d3d12::Recorder shared by the runtime (recorder.cpp) and the code engine/tools/d3d12/gen_recorder.py
// generates from the headers (recorder_gen.h/.cpp, recorder_msabi.cpp).
#pragma once
#include "tse/d3d12_recorder.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace tse::d3d12::rec {

// Recording objects of one interface family share a vtable laid out as its most derived interface.
struct Family {
  const char* kind;        // the interface objects of this family are named by
  const char* leaf;        // the most derived interface (vtable layout)
  const IID* const* iids;  // the chain IUnknown .. leaf, null-terminated
  size_t index;
};
extern const Family kFamilies[];
extern const size_t kFamilyCount;
const Family* FamilyOf(REFIID iid);     // the family of an interface that is not a shared base, else null
const char* InterfaceName(REFIID iid);  // a known interface's name, else null

struct Wrapper {
  const void* const* vtbl;
  IUnknown* real;
  const Family* family;
  uint32_t id;
  uint32_t references;  // the application's references to this recording object
};

// One log line under construction.
struct Call {
  Call(Wrapper* self, const char* method);
  explicit Call(const char* function);
  void arg(const char* name);
  void out(const char* name);
  void ret();
  void done();
  std::string o;
  bool hasArgs = false, closed = false, hasOutputs = false;
};

// Storage for unwrapped copies of a call's input structs.
struct Arena {
  std::deque<std::vector<unsigned char>> blocks;
  template <class T> T* alloc(size_t n) {
    blocks.emplace_back(n * sizeof(T) + alignof(T));
    void* p = blocks.back().data();
    size_t space = blocks.back().size();
    return static_cast<T*>(std::align(alignof(T), n * sizeof(T), p, space));
  }
};

[[noreturn]] void Unsupported(const std::string& what);

void Put(std::string& o, signed char v);
void Put(std::string& o, unsigned char v);
void Put(std::string& o, char v);
void Put(std::string& o, short v);
void Put(std::string& o, unsigned short v);
void Put(std::string& o, int v);
void Put(std::string& o, unsigned int v);
void Put(std::string& o, long v);
void Put(std::string& o, unsigned long v);
void Put(std::string& o, long long v);
void Put(std::string& o, unsigned long long v);
void Put(std::string& o, float v);
void Put(std::string& o, double v);
void Put(std::string& o, bool v);
void Put(std::string& o, char16_t v);
void PutHex(std::string& o, unsigned long long v);
void PutHresult(std::string& o, HRESULT v);
void PutGuid(std::string& o, const GUID& v);
void PutLuid(std::string& o, const LUID& v);
void PutLargeInteger(std::string& o, const LARGE_INTEGER& v);
void PutObject(std::string& o, const void* iface);
void PutGpuVa(std::string& o, D3D12_GPU_VIRTUAL_ADDRESS v);
void PutCpuHandle(std::string& o, D3D12_CPU_DESCRIPTOR_HANDLE v);
void PutGpuHandle(std::string& o, D3D12_GPU_DESCRIPTOR_HANDLE v);
void PutHandle(std::string& o, const void* v);
void PutWindow(std::string& o, const void* v);
void PutMonitor(std::string& o, const void* v);
void PutWString(std::string& o, const WCHAR* s, size_t max);
void PutString(std::string& o, const char* s, size_t max);
void PutBytes(std::string& o, const void* p, size_t n);
bool IsDepthStencilFormat(DXGI_FORMAT f);

// Recording object -> real object (null stays null); anything else stops.
IUnknown* Unwrap(const void* iface);
template <class I> I* const* UnwrapObjects(I* const* in, size_t n, Arena& a) {
  if (!in) return nullptr;
  I** out = a.alloc<I*>(n);
  for (size_t i = 0; i < n; ++i) out[i] = static_cast<I*>(Unwrap(in[i]));
  return out;
}
// A real object the implementation returned (one reference) -> its recording object.
void* WrapOut(void* real, const Family* family);
void* WrapOutIid(void* real, REFIID iid, const char* what);

HRESULT QueryInterface(Wrapper* self, REFIID iid, void** out);
ULONG AddRef(Wrapper* self);
ULONG Release(Wrapper* self);

// Handwritten methods (METHOD_RULES "special").
HRESULT Special_ID3D12Device2_CreatePipelineState(Wrapper* self, const D3D12_PIPELINE_STATE_STREAM_DESC* desc, REFIID riid,
                                                   void** pipeline_state);
HRESULT Special_ID3D12Resource_Map(Wrapper* self, UINT sub_resource, const D3D12_RANGE* read_range, void** data);
void Special_ID3D12Resource_Unmap(Wrapper* self, UINT sub_resource, const D3D12_RANGE* written_range);
void* Special_ID3D10Blob_GetBufferPointer(Wrapper* self);

// The recording exports (native calling convention).
extern const Api kRecordingApi;

}  // namespace tse::d3d12::rec

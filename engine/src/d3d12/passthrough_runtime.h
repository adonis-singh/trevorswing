// Internals of the D3D12/DXGI passthrough (include/tse/d3d12_msabi.h) shared by its runtime (passthrough.cpp) and the
// code engine/tools/d3d12/gen_recorder.py generates from the headers (passthrough_gen.cpp).
#pragma once
#include "tse/d3d12.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace tse::d3d12::pass {

// Passthrough objects of one interface family share a vtable laid out as its most derived interface.
struct Family {
  const char* leaf;
  const IID* const* iids;  // the chain IUnknown .. leaf, null-terminated
  size_t index;
};
extern const Family kFamilies[];
const Family* FamilyOf(REFIID iid);
extern const void* const* const kTables[];

constexpr uint64_t kMagic = 0x7373617065736d73ull;  // marks a passthrough object
struct Wrapper {
  const void* const* vtbl;
  IUnknown* real;
  const Family* family;
  uint64_t magic;
  std::atomic<uint32_t> references;  // the application's references to this object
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

// Passthrough object -> real object (null stays null); anything else stops.
IUnknown* Unwrap(const void* iface);
template <class I> I* const* UnwrapObjects(I* const* in, size_t n, Arena& a) {
  if (!in) return nullptr;
  I** out = a.alloc<I*>(n);
  for (size_t i = 0; i < n; ++i) out[i] = static_cast<I*>(Unwrap(in[i]));
  return out;
}
// A real object the implementation returned (one reference) -> its passthrough object.
void* WrapOut(void* real, const Family* family);
void* WrapOutIid(void* real, REFIID iid, const char* what);

HRESULT QueryInterface(Wrapper* self, REFIID iid, void** out);
ULONG AddRef(Wrapper* self);
ULONG Release(Wrapper* self);

// Handwritten methods (gen_recorder.py PASS_SPECIAL).
HRESULT Pass_ID3D12Device2_CreatePipelineState(Wrapper* self, const D3D12_PIPELINE_STATE_STREAM_DESC* desc, REFIID riid,
                                               void** pipeline_state);
HRESULT Pass_ID3D12Device5_CreateStateObject(Wrapper* self, const D3D12_STATE_OBJECT_DESC* desc, REFIID riid, void** state_object);
HRESULT Pass_ID3D12Device7_AddToStateObject(Wrapper* self, const D3D12_STATE_OBJECT_DESC* addition,
                                            ID3D12StateObject* state_object_to_grow_from, REFIID riid, void** new_state_object);
HRESULT Pass_ID3D12InfoQueue1_RegisterMessageCallback(Wrapper* self, D3D12MessageFunc callback_func,
                                                      D3D12_MESSAGE_CALLBACK_FLAGS callback_filter_flags, void* context,
                                                      DWORD* callback_cookie);
HRESULT Pass_ID3D12Fence_SetEventOnCompletion(Wrapper* self, UINT64 value, HANDLE event);
HRESULT Pass_ID3D12Device1_SetEventOnMultipleFenceCompletion(Wrapper* self, ID3D12Fence* const* fences, const UINT64* values,
                                                             UINT fence_count, D3D12_MULTIPLE_FENCE_WAIT_FLAGS flags, HANDLE event);
HANDLE Pass_IDXGISwapChain2_GetFrameLatencyWaitableObject(Wrapper* self);
HRESULT Pass_ID3D12Object_GetPrivateData(Wrapper* self, REFGUID guid, UINT* data_size, void* data);
HRESULT Pass_ID3D12Object_SetPrivateData(Wrapper* self, REFGUID guid, UINT data_size, const void* data);
HRESULT Pass_ID3D12Object_SetPrivateDataInterface(Wrapper* self, REFGUID guid, const IUnknown* data);
HRESULT Pass_IDXGIObject_GetPrivateData(Wrapper* self, REFGUID guid, UINT* data_size, void* data);
HRESULT Pass_IDXGIObject_SetPrivateData(Wrapper* self, REFGUID guid, UINT data_size, const void* data);
HRESULT Pass_IDXGIObject_SetPrivateDataInterface(Wrapper* self, REFGUID guid, const IUnknown* data);

}  // namespace tse::d3d12::pass

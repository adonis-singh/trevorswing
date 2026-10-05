// tse::d3d12::Recorder over this host's implementation: the same D3D12/DXGI session (factory, adapter, output, device,
// root signature, descriptor heaps and views, committed/placed resources, a mapped upload, a texture copy, a swapchain
// cleared and presented, fence wait) made once through native calls and once through the Microsoft x64 entry points as
// Spider-Man2.exe's code makes them in an oracle. Checks that both logs are identical line by line, that a repeat gives
// the same log, and that chosen lines read as expected. Then the same session through the passthrough
// (tse/d3d12_msabi.h, what the MSM2 program uses): its readback and fence event through the platform's events, a frame
// latency waitable object, and private data holding a passthrough object and one of the caller's own.
// Usage: d3d12_recorder_test <SDL video driver> [result file] (ctest: inside gamescope --backend headless,
// tests/gamescope_test.sh).
#include "tse/d3d12_msabi.h"
#include "tse/d3d12_recorder.h"

#include <SDL3/SDL.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

[[noreturn]] void Fail(const char* what, int line) {
  std::fprintf(stderr, "d3d12_recorder_test:%d: %s\n", line, what);
  std::exit(1);
}
#define CHECK(x) do { if (!(x)) Fail(#x, __LINE__); } while (0)
#define HR(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { std::fprintf(stderr, "hr %#x: ", unsigned(hr_)); Fail(#x, __LINE__); } } while (0)

// The vtable slot of a virtual method (Itanium ABI: 1 + its byte offset in the vtable).
template <class M> size_t Slot(M method) {
  uintptr_t raw;
  static_assert(sizeof(method) >= sizeof(raw));
  std::memcpy(&raw, &method, sizeof(raw));
  if (!(raw & 1)) Fail("not a virtual method", __LINE__);
  return (raw - 1) / sizeof(void*);
}

// Calls as the ported code does: C++ virtual calls and tse::d3d12::Api.
struct NativeCalls {
  const tse::d3d12::Api& api;
  template <class O, class I, class R, class... P, class... A> R operator()(O* object, R (I::*method)(P...), A&&... args) const {
    return (static_cast<I*>(object)->*method)(std::forward<A>(args)...);
  }
  HRESULT CreateDXGIFactory2(UINT flags, REFIID iid, void** out) const { return api.CreateDXGIFactory2(flags, iid, out); }
  HRESULT D3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID iid, void** out) const {
    return api.D3D12CreateDevice(adapter, level, iid, out);
  }
  HRESULT D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* desc, D3D_ROOT_SIGNATURE_VERSION v, ID3DBlob** blob,
                                      ID3DBlob** error) const {
    return api.D3D12SerializeRootSignature(desc, v, blob, error);
  }  template <class F> void WaitFence(F* fence, UINT64 value) const {
    const int event = eventfd(0, EFD_CLOEXEC);
    HR((*this)(fence, &ID3D12Fence::SetEventOnCompletion, value, (HANDLE)(intptr_t)event));
    uint64_t signalled;
    CHECK(read(event, &signalled, sizeof(signalled)) == sizeof(signalled));
    close(event);
  }
};

// Calls as Spider-Man2.exe's machine code does: vtable slots and exports with the Microsoft x64 convention.
struct MsCalls {
  template <class O, class I, class R, class... P, class... A> R operator()(O* object, R (I::*method)(P...), A&&... args) const {
    using F = R(__attribute__((ms_abi)) *)(I*, P...);
    I* self = static_cast<I*>(object);
    return reinterpret_cast<F>((*reinterpret_cast<void***>(self))[Slot(method)])(self, std::forward<A>(args)...);
  }
  HRESULT CreateDXGIFactory2(UINT flags, REFIID iid, void** out) const {
    using F = HRESULT(__attribute__((ms_abi)) *)(UINT, REFIID, void**);
    return reinterpret_cast<F>(const_cast<void*>(tse::d3d12::MsAbiExport("CreateDXGIFactory2")))(flags, iid, out);
  }
  HRESULT D3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID iid, void** out) const {
    using F = HRESULT(__attribute__((ms_abi)) *)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
    return reinterpret_cast<F>(const_cast<void*>(tse::d3d12::MsAbiExport("D3D12CreateDevice")))(adapter, level, iid, out);
  }
  HRESULT D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* desc, D3D_ROOT_SIGNATURE_VERSION v, ID3DBlob** blob,
                                      ID3DBlob** error) const {
    using F = HRESULT(__attribute__((ms_abi)) *)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    return reinterpret_cast<F>(const_cast<void*>(tse::d3d12::MsAbiExport("D3D12SerializeRootSignature")))(desc, v, blob, error);
  }  template <class F> void WaitFence(F* fence, UINT64 value) const {
    const int event = eventfd(0, EFD_CLOEXEC);
    HR((*this)(fence, &ID3D12Fence::SetEventOnCompletion, value, (HANDLE)(intptr_t)event));
    uint64_t signalled;
    CHECK(read(event, &signalled, sizeof(signalled)) == sizeof(signalled));
    close(event);
  }
};

// The caller's events for the passthrough: handles are tokens, set and released counts are kept.
class TestEvents final : public tse::d3d12::PlatformEvents {
public:
  void set(void* event) override {
    std::lock_guard lock(mutex_);
    ++signals_[event];
    changed_.notify_all();
  }
  void* createSemaphore(long maximum) override {
    std::lock_guard lock(mutex_);
    void* s = reinterpret_cast<void*>(uintptr_t(0x5e000 + 4 * maximums_.size()));
    maximums_[s] = maximum;
    return s;
  }
  void release(void* semaphore) override { set(semaphore); }
  long maximum(void* semaphore) {
    std::lock_guard lock(mutex_);
    return maximums_.at(semaphore);
  }
  void wait(void* handle, int count) {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [&] { return signals_[handle] >= count; });
  }

private:
  std::mutex mutex_;
  std::condition_variable changed_;
  std::map<void*, int> signals_;
  std::map<void*, long> maximums_;
};
TestEvents& Events() {
  static TestEvents e;
  return e;
}

// Calls as Spider-Man2.exe's code makes them on the MSM2 program: the passthrough's exports.
struct PassCalls : MsCalls {
  template <class F> static F Export(const char* name) {
    return reinterpret_cast<F>(const_cast<void*>(tse::d3d12::MsAbiPassthrough(name, Events())));
  }
  HRESULT CreateDXGIFactory2(UINT flags, REFIID iid, void** out) const {
    return Export<HRESULT(__attribute__((ms_abi)) *)(UINT, REFIID, void**)>("CreateDXGIFactory2")(flags, iid, out);
  }
  HRESULT D3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID iid, void** out) const {
    return Export<HRESULT(__attribute__((ms_abi)) *)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**)>("D3D12CreateDevice")(adapter, level, iid, out);
  }
  HRESULT D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* desc, D3D_ROOT_SIGNATURE_VERSION v, ID3DBlob** blob,
                                      ID3DBlob** error) const {
    return Export<HRESULT(__attribute__((ms_abi)) *)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**)>(
        "D3D12SerializeRootSignature")(desc, v, blob, error);
  }
  template <class F> void WaitFence(F* fence, UINT64 value) const {
    void* event = reinterpret_cast<void*>(uintptr_t(0xe7e0 + 4 * value));
    HR((*this)(fence, &ID3D12Fence::SetEventOnCompletion, value, (HANDLE)event));
    Events().wait(event, 1);
  }
};

// One of the caller's own objects: a Microsoft x64 IUnknown counting its references.
struct CallerObject {
  const void* const* vtbl;
  int references;
};
HRESULT __attribute__((ms_abi)) CallerQueryInterface(CallerObject*, REFIID, void** out) {
  *out = nullptr;
  return E_NOINTERFACE;
}
ULONG __attribute__((ms_abi)) CallerAddRef(CallerObject* o) { return ULONG(++o->references); }
ULONG __attribute__((ms_abi)) CallerRelease(CallerObject* o) { return ULONG(--o->references); }
const void* const kCallerVtable[] = {(const void*)&CallerQueryInterface, (const void*)&CallerAddRef, (const void*)&CallerRelease};

template <class T> void** Out(T** p) { return reinterpret_cast<void**>(p); }
// IUnknown::QueryInterface, not DXVK's template overload.
constexpr auto kQueryInterface = static_cast<HRESULT (IUnknown::*)(REFIID, void**)>(&IUnknown::QueryInterface);

D3D12_RESOURCE_DESC BufferDesc(UINT64 size) {
  D3D12_RESOURCE_DESC d{};
  d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  d.Width = size;
  d.Height = 1;
  d.DepthOrArraySize = 1;
  d.MipLevels = 1;
  d.SampleDesc.Count = 1;
  d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  return d;
}

template <class C> void Barrier(const C& call, ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES from,
                                D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER b{};
  b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition.pResource = r;
  b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  b.Transition.StateBefore = from;
  b.Transition.StateAfter = to;
  call(list, &ID3D12GraphicsCommandList::ResourceBarrier, 1u, &b);
}

// One D3D12/DXGI session through `call`.
template <class C> void Session(const C& call, SDL_Window* window) {
  using D = ID3D12Device;
  using L = ID3D12GraphicsCommandList;
  IDXGIFactory6* factory;
  HR(call.CreateDXGIFactory2(0, IID_IDXGIFactory6, Out(&factory)));
  IDXGIAdapter4* adapter;
  HR(call(factory, &IDXGIFactory6::EnumAdapterByGpuPreference, 0u, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_IDXGIAdapter4, Out(&adapter)));
  DXGI_ADAPTER_DESC3 ad;
  HR(call(adapter, &IDXGIAdapter4::GetDesc3, &ad));
  IDXGIOutput* output;
  HR(call(adapter, &IDXGIAdapter::EnumOutputs, 0u, &output));
  IDXGIOutput6* output6;
  HR(call(output, kQueryInterface, IID_IDXGIOutput6, Out(&output6)));
  DXGI_OUTPUT_DESC1 od;
  HR(call(output6, &IDXGIOutput6::GetDesc1, &od));
  UINT modes = 0;
  HR(call(output6, &IDXGIOutput::GetDisplayModeList, DXGI_FORMAT_R8G8B8A8_UNORM, 0u, &modes, (DXGI_MODE_DESC*)nullptr));
  std::vector<DXGI_MODE_DESC> modeList(modes);
  HR(call(output6, &IDXGIOutput::GetDisplayModeList, DXGI_FORMAT_R8G8B8A8_UNORM, 0u, &modes, modeList.data()));

  ID3D12Device* device;
  HR(call.D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_ID3D12Device, Out(&device)));
  ID3D12Device9* device9;
  HR(call(device, kQueryInterface, IID_ID3D12Device9, Out(&device9)));
  D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5{};
  HR(call(device9, &D::CheckFeatureSupport, D3D12_FEATURE_D3D12_OPTIONS5, (void*)&o5, UINT(sizeof(o5))));

  D3D12_COMMAND_QUEUE_DESC qd{};
  qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  ID3D12CommandQueue* queue;
  HR(call(device, &D::CreateCommandQueue, &qd, IID_ID3D12CommandQueue, Out(&queue)));
  ID3D12CommandAllocator* allocator;
  HR(call(device, &D::CreateCommandAllocator, D3D12_COMMAND_LIST_TYPE_DIRECT, IID_ID3D12CommandAllocator, Out(&allocator)));
  ID3D12GraphicsCommandList* list;
  HR(call(device, &D::CreateCommandList, 0u, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, (ID3D12PipelineState*)nullptr,
          IID_ID3D12GraphicsCommandList, Out(&list)));
  ID3D12Fence* fence;
  HR(call(device, &D::CreateFence, UINT64(0), D3D12_FENCE_FLAG_NONE, IID_ID3D12Fence, Out(&fence)));
  call(fence, &ID3D12Object::SetName, (LPCWSTR)u"frame fence");

  // Root signature: a root CBV and a table of 2 SRVs.
  D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND};
  D3D12_ROOT_PARAMETER params[2]{};
  params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[1].DescriptorTable = {1, &range};
  params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  D3D12_ROOT_SIGNATURE_DESC rsd{2, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
  ID3DBlob *blob, *error = nullptr;
  HR(call.D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1_0, &blob, &error));
  void* bytes = call(blob, &ID3D10Blob::GetBufferPointer);
  SIZE_T size = call(blob, &ID3D10Blob::GetBufferSize);
  ID3D12RootSignature* root;
  HR(call(device, &D::CreateRootSignature, 0u, (const void*)bytes, size, IID_ID3D12RootSignature, Out(&root)));
  call(blob, &IUnknown::Release);

  // Descriptor heaps; a constant buffer in an upload heap, written through Map, viewed through its GPU address.
  D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
  ID3D12DescriptorHeap* heap;
  HR(call(device, &D::CreateDescriptorHeap, &hd, IID_ID3D12DescriptorHeap, Out(&heap)));
  D3D12_CPU_DESCRIPTOR_HANDLE cpu;
  call(heap, static_cast<D3D12_CPU_DESCRIPTOR_HANDLE* (ID3D12DescriptorHeap::*)(D3D12_CPU_DESCRIPTOR_HANDLE*)>(
                 &ID3D12DescriptorHeap::GetCPUDescriptorHandleForHeapStart), &cpu);
  const UINT increment = call(device, &D::GetDescriptorHandleIncrementSize, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  D3D12_HEAP_PROPERTIES upload{}, defaults{}, readback{};
  upload.Type = D3D12_HEAP_TYPE_UPLOAD;
  defaults.Type = D3D12_HEAP_TYPE_DEFAULT;
  readback.Type = D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC cbDesc = BufferDesc(256);
  ID3D12Resource* cb;
  HR(call(device, &D::CreateCommittedResource, &upload, D3D12_HEAP_FLAG_NONE, &cbDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
          (const D3D12_CLEAR_VALUE*)nullptr, IID_ID3D12Resource, Out(&cb)));
  unsigned char* mapped;
  D3D12_RANGE none{0, 0};
  HR(call(cb, &ID3D12Resource::Map, 0u, &none, Out(&mapped)));
  for (int i = 0; i < 256; ++i) mapped[i] = uint8_t(i * 3);
  D3D12_RANGE written{16, 48};
  call(cb, &ID3D12Resource::Unmap, 0u, &written);
  const D3D12_GPU_VIRTUAL_ADDRESS va = call(cb, &ID3D12Resource::GetGPUVirtualAddress);
  D3D12_CONSTANT_BUFFER_VIEW_DESC cbv{va + 0, 256};
  call(device, &D::CreateConstantBufferView, &cbv, D3D12_CPU_DESCRIPTOR_HANDLE{cpu.ptr + increment});

  // A heap with a placed texture filled from an upload buffer, and its SRV.
  D3D12_HEAP_DESC heapDesc{4 << 20, defaults, D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT, D3D12_HEAP_FLAG_NONE};
  ID3D12Heap* memory;
  HR(call(device, &D::CreateHeap, &heapDesc, IID_ID3D12Heap, Out(&memory)));
  D3D12_RESOURCE_DESC td{};
  td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  td.Width = td.Height = 16;
  td.DepthOrArraySize = td.MipLevels = 1;
  td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  td.SampleDesc.Count = 1;
  ID3D12Resource* texture;
  HR(call(device, &D::CreatePlacedResource, memory, UINT64(65536), &td, D3D12_RESOURCE_STATE_COPY_DEST, (const D3D12_CLEAR_VALUE*)nullptr,
          IID_ID3D12Resource, Out(&texture)));
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
  UINT rows;
  UINT64 rowBytes, total;
  call(device, &D::GetCopyableFootprints, &td, 0u, 1u, UINT64(0), &footprint, &rows, &rowBytes, &total);
  D3D12_RESOURCE_DESC stagingDesc = BufferDesc(total);
  ID3D12Resource* staging;
  HR(call(device, &D::CreateCommittedResource, &upload, D3D12_HEAP_FLAG_NONE, &stagingDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
          (const D3D12_CLEAR_VALUE*)nullptr, IID_ID3D12Resource, Out(&staging)));
  HR(call(staging, &ID3D12Resource::Map, 0u, &none, Out(&mapped)));
  for (UINT64 i = 0; i < total; ++i) mapped[i] = uint8_t(i ^ (i >> 7));
  call(staging, &ID3D12Resource::Unmap, 0u, (const D3D12_RANGE*)nullptr);
  D3D12_TEXTURE_COPY_LOCATION dst{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
  D3D12_TEXTURE_COPY_LOCATION src{staging, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
  src.PlacedFootprint = footprint;
  call(list, &L::CopyTextureRegion, &dst, 0u, 0u, 0u, &src, (const D3D12_BOX*)nullptr);
  Barrier(call, list, texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  call(device, &D::CreateShaderResourceView, texture, (const D3D12_SHADER_RESOURCE_VIEW_DESC*)nullptr,
       D3D12_CPU_DESCRIPTOR_HANDLE{cpu.ptr + 2 * increment});
  D3D12_RESOURCE_DESC rbDesc = BufferDesc(256);
  ID3D12Resource* rb;
  HR(call(device, &D::CreateCommittedResource, &readback, D3D12_HEAP_FLAG_NONE, &rbDesc, D3D12_RESOURCE_STATE_COPY_DEST,
          (const D3D12_CLEAR_VALUE*)nullptr, IID_ID3D12Resource, Out(&rb)));
  call(list, &L::CopyBufferRegion, rb, UINT64(0), cb, UINT64(0), UINT64(256));
  call(list, &L::SetDescriptorHeaps, 1u, &heap);
  call(list, &L::SetGraphicsRootSignature, root);
  call(list, &L::SetGraphicsRootConstantBufferView, 0u, va);
  D3D12_GPU_DESCRIPTOR_HANDLE gpu;
  call(heap, static_cast<D3D12_GPU_DESCRIPTOR_HANDLE* (ID3D12DescriptorHeap::*)(D3D12_GPU_DESCRIPTOR_HANDLE*)>(
                 &ID3D12DescriptorHeap::GetGPUDescriptorHandleForHeapStart), &gpu);
  call(list, &L::SetGraphicsRootDescriptorTable, 1u, D3D12_GPU_DESCRIPTOR_HANDLE{gpu.ptr + 2 * increment});

  // Swapchain on the window: clear the back buffer, present, wait on the fence through an eventfd.
  DXGI_SWAP_CHAIN_DESC1 sd{};
  sd.Width = 320;
  sd.Height = 180;
  sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = 2;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  IDXGISwapChain1* swapchain1;
  HR(call(factory, &IDXGIFactory2::CreateSwapChainForHwnd, (IUnknown*)queue, (HWND)window, &sd,
          (const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*)nullptr, (IDXGIOutput*)nullptr, &swapchain1));
  IDXGISwapChain4* swapchain;
  HR(call(swapchain1, kQueryInterface, IID_IDXGISwapChain4, Out(&swapchain)));
  const UINT index = call(swapchain, &IDXGISwapChain3::GetCurrentBackBufferIndex);
  ID3D12Resource* back;
  HR(call(swapchain, &IDXGISwapChain::GetBuffer, index, IID_ID3D12Resource, Out(&back)));
  D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
  ID3D12DescriptorHeap* rtvHeap;
  HR(call(device, &D::CreateDescriptorHeap, &rtvDesc, IID_ID3D12DescriptorHeap, Out(&rtvHeap)));
  D3D12_CPU_DESCRIPTOR_HANDLE rtv;
  call(rtvHeap, static_cast<D3D12_CPU_DESCRIPTOR_HANDLE* (ID3D12DescriptorHeap::*)(D3D12_CPU_DESCRIPTOR_HANDLE*)>(
                    &ID3D12DescriptorHeap::GetCPUDescriptorHandleForHeapStart), &rtv);
  call(device, &D::CreateRenderTargetView, back, (const D3D12_RENDER_TARGET_VIEW_DESC*)nullptr, rtv);
  Barrier(call, list, back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
  const FLOAT colour[4] = {0.25f, 0.5f, 0.75f, 1.0f};
  call(list, &L::ClearRenderTargetView, rtv, colour, 0u, (const D3D12_RECT*)nullptr);
  call(list, &L::OMSetRenderTargets, 1u, &rtv, FALSE, (const D3D12_CPU_DESCRIPTOR_HANDLE*)nullptr);
  Barrier(call, list, back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
  HR(call(list, &L::Close));
  ID3D12CommandList* lists[] = {list};
  call(queue, &ID3D12CommandQueue::ExecuteCommandLists, 1u, lists);
  HR(call(swapchain, &IDXGISwapChain::Present, 1u, 0u));
  HR(call(queue, &ID3D12CommandQueue::Signal, fence, UINT64(1)));
  call.WaitFence(fence, UINT64(1));
  HR(call(rb, &ID3D12Resource::Map, 0u, (const D3D12_RANGE*)nullptr, Out(&mapped)));
  for (int i = 0; i < 256; ++i) CHECK(mapped[i] == uint8_t(i * 3));
  call(rb, &ID3D12Resource::Unmap, 0u, &none);

  for (IUnknown* o : std::initializer_list<IUnknown*>{back, rtvHeap, swapchain, swapchain1, rb, staging, texture, memory, cb, heap, root,
                                                      fence, list, allocator, queue, device9, device, output6, output, adapter, factory})
    call(o, &IUnknown::Release);
}

// Through the passthrough only: a frame latency waitable object and private data holding objects.
void PassExtras(SDL_Window* window) {
  const PassCalls call;
  IDXGIFactory6* factory;
  HR(call.CreateDXGIFactory2(0, IID_IDXGIFactory6, Out(&factory)));
  IDXGIAdapter4* adapter;
  HR(call(factory, &IDXGIFactory6::EnumAdapterByGpuPreference, 0u, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_IDXGIAdapter4, Out(&adapter)));
  ID3D12Device* device;
  HR(call.D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_ID3D12Device, Out(&device)));
  D3D12_COMMAND_QUEUE_DESC qd{};
  qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  ID3D12CommandQueue* queue;
  HR(call(device, &ID3D12Device::CreateCommandQueue, &qd, IID_ID3D12CommandQueue, Out(&queue)));

  DXGI_SWAP_CHAIN_DESC1 sd{};
  sd.Width = 320;
  sd.Height = 180;
  sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = 2;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
  IDXGISwapChain1* swapchain1;
  HR(call(factory, &IDXGIFactory2::CreateSwapChainForHwnd, (IUnknown*)queue, (HWND)window, &sd,
          (const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*)nullptr, (IDXGIOutput*)nullptr, &swapchain1));
  IDXGISwapChain2* swapchain;
  HR(call(swapchain1, kQueryInterface, IID_IDXGISwapChain2, Out(&swapchain)));
  // The semaphore starts at the frame latency, 1: one release reaches the caller's semaphore.
  void* waitable = call(swapchain, &IDXGISwapChain2::GetFrameLatencyWaitableObject);
  CHECK(waitable);
  CHECK(Events().maximum(waitable) == DXGI_MAX_SWAP_CHAIN_BUFFERS);
  Events().wait(waitable, 1);

  // Private data: a passthrough object comes back as itself, the caller's own object as itself with one reference
  // more; replacing the data drops the implementation's reference.
  static const GUID kQueueKey = {0x7e57da7a, 0x1, 0x2, {3, 4, 5, 6, 7, 8, 9, 10}};
  static const GUID kCallerKey = {0x7e57da7a, 0x1, 0x2, {3, 4, 5, 6, 7, 8, 9, 11}};
  HR(call(device, &ID3D12Object::SetPrivateDataInterface, kQueueKey, (const IUnknown*)queue));
  IUnknown* got = nullptr;
  UINT size = sizeof(got);
  HR(call(device, &ID3D12Object::GetPrivateData, kQueueKey, &size, (void*)&got));
  CHECK(size == sizeof(got) && got == static_cast<IUnknown*>(queue));
  call(got, &IUnknown::Release);
  CallerObject mine{kCallerVtable, 1};
  HR(call(device, &ID3D12Object::SetPrivateDataInterface, kCallerKey, (const IUnknown*)&mine));
  CHECK(mine.references == 2);
  got = nullptr;
  HR(call(device, &ID3D12Object::GetPrivateData, kCallerKey, &size, (void*)&got));
  CHECK(got == reinterpret_cast<IUnknown*>(&mine) && mine.references == 3);
  CallerRelease(&mine);
  HR(call(device, &ID3D12Object::SetPrivateDataInterface, kCallerKey, (const IUnknown*)nullptr));
  CHECK(mine.references == 1);
  HR(call(factory, &IDXGIObject::SetPrivateDataInterface, kCallerKey, (const IUnknown*)&mine));
  CHECK(mine.references == 2);
  const UINT64 plain = 0x1234;
  HR(call(factory, &IDXGIObject::SetPrivateData, kCallerKey, UINT(sizeof(plain)), (const void*)&plain));
  CHECK(mine.references == 1);
  HR(call(device, &ID3D12Object::SetPrivateDataInterface, kQueueKey, (const IUnknown*)nullptr));

  for (IUnknown* o : std::initializer_list<IUnknown*>{swapchain, swapchain1, queue, device, adapter, factory}) call(o, &IUnknown::Release);
}

std::vector<std::string> Record(const tse::d3d12::VtableSet& vtables, bool ms, SDL_Window* window) {
  tse::d3d12::Recorder recorder(tse::d3d12::Host(), vtables);
  if (ms) Session(MsCalls{}, window);
  else Session(NativeCalls{recorder.api()}, window);
  return recorder.lines();
}

}  // namespace

int main(int argc, char** argv) {
  CHECK(argc >= 2);
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, argv[1]);
  CHECK(SDL_Init(SDL_INIT_VIDEO));
  SDL_Window* window = SDL_CreateWindow("d3d12_recorder_test", 320, 180, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
  CHECK(window);

  const std::vector<std::string> native = Record(tse::d3d12::NativeVtables(), false, window);
  const std::vector<std::string> again = Record(tse::d3d12::NativeVtables(), false, window);
  const std::vector<std::string> ms = Record(tse::d3d12::MsAbiVtables(), true, window);
  for (const std::string& line : native) std::printf("%s\n", line.c_str());
  CHECK(native == again);
  for (size_t i = 0; i < std::min(native.size(), ms.size()); ++i) {
    if (native[i] != ms[i]) {
      std::fprintf(stderr, "native: %s\nms_abi: %s\n", native[i].c_str(), ms[i].c_str());
      Fail("native and ms_abi logs differ", __LINE__);
    }
  }
  CHECK(native.size() == ms.size());

  auto has = [&](const std::string& expected) {
    for (const std::string& line : native) {
      if (line == expected) return true;
    }
    std::fprintf(stderr, "missing: %s\n", expected.c_str());
    return false;
  };
  CHECK(has("t1 CreateDXGIFactory2(flags=0, riid=IDXGIFactory6) -> factory=IDXGIFactory#1 = 0x00000000"));
  CHECK(has("t1 ID3D12Resource#12.Unmap(sub_resource=0, written_range={Begin=16,End=48}, written=x\"30333639"
            "3c3f4245484b4e5154575a5d606366696c6f7275787b7e8184878a8d\")"));
  CHECK(has("t1 ID3D12Fence#8.SetName(name=\"frame fence\") = 0x00000000"));
  CHECK(has("t1 ID3D12Device#4.CreateConstantBufferView(desc={BufferLocation=ID3D12Resource#12+0,SizeInBytes=256}, "
            "descriptor=ID3D12DescriptorHeap#11[1])"));
  CHECK(has("t1 ID3D12CommandList#7.SetGraphicsRootDescriptorTable(root_parameter_index=1, base_descriptor=ID3D12DescriptorHeap#11[2])"));
  CHECK(has("t1 ID3D12Fence#8.SetEventOnCompletion(value=1, event=handle#1) = 0x00000000"));
  Session(PassCalls{}, window);
  PassExtras(window);
  std::printf("d3d12_recorder_test: %zu calls, native = repeat = ms_abi; passthrough session, waitable, private data: pass\n",
              native.size());
  SDL_DestroyWindow(window);
  SDL_Quit();
  if (argc >= 3) {
    FILE* result = std::fopen(argv[2], "w");
    CHECK(result && std::fputs("pass\n", result) >= 0 && !std::fclose(result));
  }
  return 0;
}

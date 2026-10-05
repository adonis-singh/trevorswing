// tse::d3d12::Host() end to end on this machine's GPU: DXGI factory/adapter/outputs answered from the host (checked against
// Vulkan's own physical device), a D3D12 device on that adapter, committed and placed resources, texture and buffer uploads
// read back, and a DXGI swapchain on a hidden SDL window whose cleared back buffers are read back and presented with vsync.
// Usage: d3d12_provider_test <SDL video driver> [result file]. ctest runs it headless inside gamescope --backend headless
// (tests/gamescope_test.sh), the compositor the harness runs the shipped game in: NVIDIA cannot present to a
// VK_EXT_headless_surface, so SDL's "offscreen" driver has no DXGI swapchain.
#include "tse/d3d12.h"

#include <SDL3/SDL.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

[[noreturn]] void Fail(const char* what, int line) {
  std::fprintf(stderr, "d3d12_provider_test:%d: %s\n", line, what);
  std::exit(1);
}
#define CHECK(x) do { if (!(x)) Fail(#x, __LINE__); } while (0)
#define HR(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { std::fprintf(stderr, "hr %#x: ", unsigned(hr_)); Fail(#x, __LINE__); } } while (0)

template <class T> struct Ref {
  T* p = nullptr;
  ~Ref() { if (p) p->Release(); }
  T* operator->() const { return p; }
  void** out() { return reinterpret_cast<void**>(&p); }
  T** typed() { return &p; }
};

std::string Narrow(const WCHAR* s) {
  std::string out;
  for (; *s; ++s) { CHECK(*s < 0x80); out += char(*s); }
  return out;
}

struct VulkanDevice { std::string name; bool luidValid; };

// The one Vulkan physical device with these PCI ids, as the host's Vulkan driver reports it. (DXGI matches by LUID where
// the driver reports one; NVIDIA's Linux driver does not, so DXVK numbers its adapters and vkd3d-proton matches PCI ids.)
VulkanDevice VulkanByPciId(UINT vendor, UINT device) {
  VkApplicationInfo app = {};
  app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici = {};
  ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  ici.pApplicationInfo = &app;
  VkInstance instance;
  CHECK(vkCreateInstance(&ici, nullptr, &instance) == VK_SUCCESS);
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance, &n, nullptr);
  std::vector<VkPhysicalDevice> devices(n);
  vkEnumeratePhysicalDevices(instance, &n, devices.data());
  VulkanDevice found{};
  int matches = 0;
  for (VkPhysicalDevice d : devices) {
    VkPhysicalDeviceIDProperties id = {};
    id.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES;
    VkPhysicalDeviceProperties2 p = {};
    p.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    p.pNext = &id;
    vkGetPhysicalDeviceProperties2(d, &p);
    if (p.properties.vendorID == vendor && p.properties.deviceID == device) {
      found = {p.properties.deviceName, bool(id.deviceLUIDValid)};
      ++matches;
    }
  }
  vkDestroyInstance(instance, nullptr);
  CHECK(matches == 1);
  return found;
}

struct Gpu {
  ID3D12Device9* device;
  ID3D12CommandQueue* queue;
  ID3D12CommandAllocator* allocator;
  ID3D12GraphicsCommandList* list;
  ID3D12Fence* fence;
  UINT64 value = 0;
  int event = eventfd(0, EFD_CLOEXEC);

  // Closes and runs the list, waits for the GPU through the fence's eventfd, reopens the list.
  void Run() {
    HR(list->Close());
    ID3D12CommandList* lists[] = {list};
    queue->ExecuteCommandLists(1, lists);
    HR(queue->Signal(fence, ++value));
    HR(fence->SetEventOnCompletion(value, reinterpret_cast<HANDLE>(intptr_t(event))));
    uint64_t signalled = 0;
    CHECK(read(event, &signalled, sizeof(signalled)) == sizeof(signalled));
    CHECK(fence->GetCompletedValue() >= value);
    HR(allocator->Reset());
    HR(list->Reset(allocator, nullptr));
  }
};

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

D3D12_RESOURCE_DESC TextureDesc(UINT width, UINT height) {
  D3D12_RESOURCE_DESC d{};
  d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  d.Width = width;
  d.Height = height;
  d.DepthOrArraySize = 1;
  d.MipLevels = 1;
  d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  d.SampleDesc.Count = 1;
  return d;
}

D3D12_HEAP_PROPERTIES HeapType(D3D12_HEAP_TYPE type) {
  D3D12_HEAP_PROPERTIES p{};
  p.Type = type;
  return p;
}

void Transition(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER b{};
  b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition.pResource = r;
  b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  b.Transition.StateBefore = from;
  b.Transition.StateAfter = to;
  list->ResourceBarrier(1, &b);
}

// Copies a 2D texture into a readback buffer and returns its rows tightly packed.
std::vector<uint8_t> ReadTexture(Gpu& gpu, ID3D12Resource* texture, D3D12_RESOURCE_STATES state) {
  D3D12_RESOURCE_DESC desc;
  texture->GetDesc(&desc);
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
  UINT rows;
  UINT64 rowBytes, total;
  gpu.device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &rows, &rowBytes, &total);
  D3D12_HEAP_PROPERTIES readbackHeap = HeapType(D3D12_HEAP_TYPE_READBACK);
  D3D12_RESOURCE_DESC readbackDesc = BufferDesc(total);
  Ref<ID3D12Resource> readback;
  HR(gpu.device->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE, &readbackDesc, D3D12_RESOURCE_STATE_COPY_DEST,
                                         nullptr, IID_ID3D12Resource, readback.out()));
  Transition(gpu.list, texture, state, D3D12_RESOURCE_STATE_COPY_SOURCE);
  D3D12_TEXTURE_COPY_LOCATION dst{readback.p, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
  dst.PlacedFootprint = footprint;
  D3D12_TEXTURE_COPY_LOCATION src{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
  src.SubresourceIndex = 0;
  gpu.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
  Transition(gpu.list, texture, D3D12_RESOURCE_STATE_COPY_SOURCE, state);
  gpu.Run();
  uint8_t* mapped;
  HR(readback->Map(0, nullptr, reinterpret_cast<void**>(&mapped)));
  std::vector<uint8_t> out;
  for (UINT y = 0; y < rows; ++y)
    out.insert(out.end(), mapped + y * footprint.Footprint.RowPitch, mapped + y * footprint.Footprint.RowPitch + rowBytes);
  D3D12_RANGE nothing{0, 0};
  readback->Unmap(0, &nothing);
  return out;
}

// Uploads `pixels` (64x64 RGBA8, tightly packed) into `texture` through an upload-heap buffer.
void UploadTexture(Gpu& gpu, ID3D12Resource* texture, const std::vector<uint8_t>& pixels) {
  D3D12_RESOURCE_DESC desc;
  texture->GetDesc(&desc);
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
  UINT rows;
  UINT64 rowBytes, total;
  gpu.device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &rows, &rowBytes, &total);
  D3D12_HEAP_PROPERTIES uploadHeap = HeapType(D3D12_HEAP_TYPE_UPLOAD);
  D3D12_RESOURCE_DESC uploadDesc = BufferDesc(total);
  Ref<ID3D12Resource> upload;
  HR(gpu.device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                         nullptr, IID_ID3D12Resource, upload.out()));
  uint8_t* mapped;
  D3D12_RANGE nothing{0, 0};
  HR(upload->Map(0, &nothing, reinterpret_cast<void**>(&mapped)));
  for (UINT y = 0; y < rows; ++y)
    std::memcpy(mapped + footprint.Offset + y * footprint.Footprint.RowPitch, pixels.data() + y * rowBytes, rowBytes);
  upload->Unmap(0, nullptr);
  D3D12_TEXTURE_COPY_LOCATION dst{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
  dst.SubresourceIndex = 0;
  D3D12_TEXTURE_COPY_LOCATION src{upload.p, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
  src.PlacedFootprint = footprint;
  gpu.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
  Transition(gpu.list, texture, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  gpu.Run();
}

std::vector<uint8_t> Pattern(uint32_t seed) {
  std::vector<uint8_t> p(64 * 64 * 4);
  for (size_t i = 0; i < p.size(); ++i) p[i] = uint8_t((i * 2654435761u + seed) >> 13);
  return p;
}

}  // namespace

int main(int argc, char** argv) {
  CHECK(argc >= 2);
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, argv[1]);
  CHECK(SDL_Init(SDL_INIT_VIDEO));
  SDL_Window* window = SDL_CreateWindow("d3d12_provider_test", 320, 180, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
  CHECK(window);
  const tse::d3d12::Api& api = tse::d3d12::Host();

  // DXGI: the adapter is the host's GPU as Vulkan reports it.
  Ref<IDXGIFactory6> factory;
  HR(api.CreateDXGIFactory2(0, IID_IDXGIFactory6, factory.out()));
  Ref<IDXGIAdapter4> adapter;
  HR(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_IDXGIAdapter4, adapter.out()));
  DXGI_ADAPTER_DESC3 ad;
  HR(adapter->GetDesc3(&ad));
  VulkanDevice vk = VulkanByPciId(ad.VendorId, ad.DeviceId);
  std::printf("adapter '%s' %04x/%04x dedicated %llu MB shared %llu MB luid %08x:%08x; Vulkan '%s' (LUID %s)\n",
              Narrow(ad.Description).c_str(), ad.VendorId, ad.DeviceId, (unsigned long long)(ad.DedicatedVideoMemory >> 20),
              (unsigned long long)(ad.SharedSystemMemory >> 20), unsigned(ad.AdapterLuid.HighPart), unsigned(ad.AdapterLuid.LowPart),
              vk.name.c_str(), vk.luidValid ? "valid" : "not reported");
  CHECK(Narrow(ad.Description) == vk.name);
  for (UINT i = 0;; ++i) {
    Ref<IDXGIAdapter1> other;
    if (factory->EnumAdapters1(i, other.typed()) == DXGI_ERROR_NOT_FOUND) break;
    DXGI_ADAPTER_DESC1 od;
    HR(other->GetDesc1(&od));
    std::printf("adapter %u '%s' %04x/%04x\n", i, Narrow(od.Description).c_str(), od.VendorId, od.DeviceId);
  }
  for (UINT i = 0;; ++i) {
    Ref<IDXGIOutput> output;
    if (adapter->EnumOutputs(i, output.typed()) == DXGI_ERROR_NOT_FOUND) break;
    Ref<IDXGIOutput6> output6;
    HR(output->QueryInterface(IID_IDXGIOutput6, output6.out()));
    DXGI_OUTPUT_DESC1 od;
    HR(output6->GetDesc1(&od));
    UINT modes = 0;
    HR(output6->GetDisplayModeList(DXGI_FORMAT_R8G8B8A8_UNORM, 0, &modes, nullptr));
    std::printf("output %u '%s' %ldx%ld modes %u colour space %u bits %u luminance %g..%g (full frame %g) primaries r %g,%g\n", i,
                Narrow(od.DeviceName).c_str(), long(od.DesktopCoordinates.right - od.DesktopCoordinates.left),
                long(od.DesktopCoordinates.bottom - od.DesktopCoordinates.top), modes, unsigned(od.ColorSpace), od.BitsPerColor,
                od.MinLuminance, od.MaxLuminance, od.MaxFullFrameLuminance, od.RedPrimary[0], od.RedPrimary[1]);
  }

  // D3D12 on that adapter.
  Gpu gpu{};
  HR(api.D3D12CreateDevice(adapter.p, D3D_FEATURE_LEVEL_12_0, IID_ID3D12Device9, reinterpret_cast<void**>(&gpu.device)));
  LUID deviceLuid;
  gpu.device->GetAdapterLuid(&deviceLuid);
  CHECK(!std::memcmp(&deviceLuid, &ad.AdapterLuid, sizeof(LUID)));
  D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5{};
  HR(gpu.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &o5, sizeof(o5)));
  D3D12_FEATURE_DATA_D3D12_OPTIONS1 o1{};
  HR(gpu.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &o1, sizeof(o1)));
  D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL(0x68)};  // 6.8 (newer than mingw-w64 14's enum)
  HR(gpu.device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm)));
  D3D12_FEATURE_DATA_D3D12_OPTIONS o0{};
  HR(gpu.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &o0, sizeof(o0)));
  std::printf("device: raytracing tier %#x, shader model %#x, wave ops %d lanes %u..%u, resource binding tier %d, heap tier %d\n",
              unsigned(o5.RaytracingTier), unsigned(sm.HighestShaderModel), o1.WaveOps, o1.WaveLaneCountMin, o1.WaveLaneCountMax,
              int(o0.ResourceBindingTier), int(o0.ResourceHeapTier));

  D3D12_COMMAND_QUEUE_DESC qd{};
  qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  HR(gpu.device->CreateCommandQueue(&qd, IID_ID3D12CommandQueue, reinterpret_cast<void**>(&gpu.queue)));
  HR(gpu.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_ID3D12CommandAllocator, reinterpret_cast<void**>(&gpu.allocator)));
  HR(gpu.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, gpu.allocator, nullptr, IID_ID3D12GraphicsCommandList,
                                   reinterpret_cast<void**>(&gpu.list)));
  HR(gpu.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_ID3D12Fence, reinterpret_cast<void**>(&gpu.fence)));

  // A committed texture: upload, read back.
  std::vector<uint8_t> pixels = Pattern(1);
  D3D12_HEAP_PROPERTIES defaultHeap = HeapType(D3D12_HEAP_TYPE_DEFAULT);
  D3D12_RESOURCE_DESC textureDesc = TextureDesc(64, 64);
  Ref<ID3D12Resource> committed;
  HR(gpu.device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                         IID_ID3D12Resource, committed.out()));
  UploadTexture(gpu, committed.p, pixels);
  CHECK(ReadTexture(gpu, committed.p, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) == pixels);

  // Placed resources in one heap: a texture and a buffer.
  D3D12_RESOURCE_ALLOCATION_INFO textureInfo;
  gpu.device->GetResourceAllocationInfo(&textureInfo, 0, 1, &textureDesc);
  D3D12_HEAP_DESC hd{};
  hd.SizeInBytes = 4 << 20;
  hd.Properties = defaultHeap;
  hd.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
  hd.Flags = D3D12_HEAP_FLAG_NONE;
  D3D12_FEATURE_DATA_D3D12_OPTIONS heapTier{};
  HR(gpu.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &heapTier, sizeof(heapTier)));
  CHECK(heapTier.ResourceHeapTier >= D3D12_RESOURCE_HEAP_TIER_2);  // buffers and textures share a heap
  Ref<ID3D12Heap> heap;
  HR(gpu.device->CreateHeap(&hd, IID_ID3D12Heap, heap.out()));
  Ref<ID3D12Resource> placedTexture;
  HR(gpu.device->CreatePlacedResource(heap.p, 0, &textureDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_ID3D12Resource,
                                      placedTexture.out()));
  std::vector<uint8_t> pixels2 = Pattern(2);
  UploadTexture(gpu, placedTexture.p, pixels2);
  CHECK(ReadTexture(gpu, placedTexture.p, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) == pixels2);

  const UINT64 bufferOffset = (textureInfo.SizeInBytes + 0xffff) & ~UINT64(0xffff);
  D3D12_RESOURCE_DESC bufferDesc = BufferDesc(1 << 16);
  Ref<ID3D12Resource> placedBuffer;
  HR(gpu.device->CreatePlacedResource(heap.p, bufferOffset, &bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                      IID_ID3D12Resource, placedBuffer.out()));
  D3D12_HEAP_PROPERTIES uploadHeap = HeapType(D3D12_HEAP_TYPE_UPLOAD), readbackHeap = HeapType(D3D12_HEAP_TYPE_READBACK);
  Ref<ID3D12Resource> upload, readback;
  HR(gpu.device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                         IID_ID3D12Resource, upload.out()));
  HR(gpu.device->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                         IID_ID3D12Resource, readback.out()));
  std::vector<uint8_t> bytes(1 << 16);
  for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(i * 7 + (i >> 8));
  void* mapped;
  HR(upload->Map(0, nullptr, &mapped));
  std::memcpy(mapped, bytes.data(), bytes.size());
  upload->Unmap(0, nullptr);
  gpu.list->CopyBufferRegion(placedBuffer.p, 0, upload.p, 0, bytes.size());
  Transition(gpu.list, placedBuffer.p, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
  gpu.list->CopyBufferRegion(readback.p, 0, placedBuffer.p, 0, bytes.size());
  gpu.Run();
  HR(readback->Map(0, nullptr, &mapped));
  CHECK(!std::memcmp(mapped, bytes.data(), bytes.size()));
  readback->Unmap(0, nullptr);

  // A DXGI swapchain on the window: clear each back buffer, read it back, present.
  {
  DXGI_SWAP_CHAIN_DESC1 sd{};
  sd.Width = 320;
  sd.Height = 180;
  sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = 3;
  sd.Scaling = DXGI_SCALING_STRETCH;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  Ref<IDXGISwapChain1> swapchain1;
  HR(factory->CreateSwapChainForHwnd(gpu.queue, reinterpret_cast<HWND>(window), &sd, nullptr, nullptr, swapchain1.typed()));
  Ref<IDXGISwapChain4> swapchain;
  HR(swapchain1->QueryInterface(IID_IDXGISwapChain4, swapchain.out()));
  D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
  Ref<ID3D12DescriptorHeap> rtvHeap;
  HR(gpu.device->CreateDescriptorHeap(&rtvHeapDesc, IID_ID3D12DescriptorHeap, rtvHeap.out()));
  D3D12_CPU_DESCRIPTOR_HANDLE rtv;
  rtvHeap->GetCPUDescriptorHandleForHeapStart(&rtv);
  for (UINT frame = 0; frame < 6; ++frame) {
    UINT index = swapchain->GetCurrentBackBufferIndex();
    CHECK(index == frame % 3);
    Ref<ID3D12Resource> back;
    HR(swapchain->GetBuffer(index, IID_ID3D12Resource, back.out()));
    gpu.device->CreateRenderTargetView(back.p, nullptr, rtv);
    const uint8_t rgba[4] = {uint8_t(40 * frame), 102, uint8_t(255 - 17 * frame), 255};
    const float colour[4] = {rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, rgba[3] / 255.0f};
    Transition(gpu.list, back.p, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    gpu.list->ClearRenderTargetView(rtv, colour, 0, nullptr);
    Transition(gpu.list, back.p, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    std::vector<uint8_t> read = ReadTexture(gpu, back.p, D3D12_RESOURCE_STATE_PRESENT);
    CHECK(read.size() == 320 * 180 * 4);
    for (size_t i = 0; i < read.size(); ++i) CHECK(read[i] == rgba[i % 4]);
    HR(swapchain->Present(1, 0));
  }
  std::printf("swapchain: 6 frames cleared, read back and presented on SDL '%s'\n", SDL_GetCurrentVideoDriver());
  }

  gpu.list->Release();
  gpu.allocator->Release();
  gpu.fence->Release();
  gpu.queue->Release();
  gpu.device->Release();
  close(gpu.event);
  SDL_DestroyWindow(window);
  SDL_Quit();
  std::printf("d3d12_provider_test: pass\n");
  if (argc >= 3) {
    FILE* result = std::fopen(argv[2], "w");
    CHECK(result && std::fputs("pass\n", result) >= 0 && !std::fclose(result));
  }
  return 0;
}

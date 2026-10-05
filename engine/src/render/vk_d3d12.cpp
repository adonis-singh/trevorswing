// tse::d3d12::Host: vkd3d-proton (D3D12) and DXVK (DXGI) built natively by engine/third_party/d3d12-native/build.sh.
#include "tse/d3d12.h"

#include <dlfcn.h>

#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace tse::d3d12 {
namespace {

void* Open(const char* path) {
  void* module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!module) throw std::runtime_error(std::string("D3D12 provider: ") + dlerror());
  return module;
}

template <class F> void Bind(F& slot, void* module, const char* name) {
  void* symbol = dlsym(module, name);
  if (!symbol) throw std::runtime_error(std::string("D3D12 provider: no ") + name);
  slot = reinterpret_cast<F>(symbol);
}

Api Load() {
  // DXVK: the SDL3 WSI; the adapter's own PCI vendor (DXVK hides an NVIDIA GPU as AMD unless NVAPI is enabled; the shipped
  // game under GE-Proton11-3 sees 10de).
  setenv("DXVK_WSI_DRIVER", "SDL3", 1);
  setenv("DXVK_CONFIG", "dxgi.hideNvidiaGpu = False", 1);
  // vkd3d-proton: its application profile and shader quirks (device.c "Spider-Man2.exe") and VkApplicationInfo.
  setenv("VKD3D_PROGRAM_NAME", "Spider-Man2.exe", 1);
  // vkd3d-proton's pipeline disk cache: the engine's cache directory instead of the working directory.
  const char* cacheHome = std::getenv("XDG_CACHE_HOME");
  const char* home = std::getenv("HOME");
  if (!(cacheHome && *cacheHome) && !home) throw std::runtime_error("D3D12 provider: neither XDG_CACHE_HOME nor HOME is set");
  std::filesystem::path cache = cacheHome && *cacheHome ? std::filesystem::path(cacheHome) : std::filesystem::path(home) / ".cache";
  cache /= "trevorswing/vkd3d-proton";
  std::filesystem::create_directories(cache);
  setenv("VKD3D_SHADER_CACHE_PATH", cache.c_str(), 1);
  Open(TSE_VKD3D_PROTON_CORE);  // d3d12 opens its core by soname: already loaded
  void* d3d12 = Open(TSE_VKD3D_PROTON_D3D12);
  void* dxgi = Open(TSE_DXVK_DXGI);
  Api api{};
  Bind(api.D3D12CreateDevice, d3d12, "D3D12CreateDevice");
  Bind(api.D3D12GetDebugInterface, d3d12, "D3D12GetDebugInterface");
  Bind(api.D3D12GetInterface, d3d12, "D3D12GetInterface");
  Bind(api.D3D12SerializeRootSignature, d3d12, "D3D12SerializeRootSignature");
  Bind(api.D3D12SerializeVersionedRootSignature, d3d12, "D3D12SerializeVersionedRootSignature");
  Bind(api.D3D12CreateRootSignatureDeserializer, d3d12, "D3D12CreateRootSignatureDeserializer");
  Bind(api.D3D12CreateVersionedRootSignatureDeserializer, d3d12, "D3D12CreateVersionedRootSignatureDeserializer");
  Bind(api.D3D12EnableExperimentalFeatures, d3d12, "D3D12EnableExperimentalFeatures");
  Bind(api.CreateDXGIFactory, dxgi, "CreateDXGIFactory");
  Bind(api.CreateDXGIFactory1, dxgi, "CreateDXGIFactory1");
  Bind(api.CreateDXGIFactory2, dxgi, "CreateDXGIFactory2");
  Bind(api.DXGIGetDebugInterface1, dxgi, "DXGIGetDebugInterface1");
  Bind(api.DXGIDeclareAdapterRemovalSupport, dxgi, "DXGIDeclareAdapterRemovalSupport");
  return api;
}

}  // namespace

const Api& Host() {
  static const Api api = Load();
  return api;
}

}  // namespace tse::d3d12

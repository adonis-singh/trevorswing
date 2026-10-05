// The D3D12/DXGI API: the platform boundary under MSM2's ported graphics code (docs/log/claude-d3d.md). The ported code
// calls Microsoft's COM interfaces exactly as Spider-Man2.exe does. Data layout is Windows x64 (WCHAR 16-bit UTF-16,
// LONG/BOOL 32-bit); a method returning a struct takes the result pointer explicitly after `this` and returns it
// (WIDL_EXPLICIT_AGGREGATE_RETURNS), which is how MSVC passes it. Headers: mingw-w64 14's d3d12.h over DXVK's native
// Windows shim and DXGI headers (engine target tse_d3d12).
#pragma once
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <d3d12.h>
#include <dxgi1_6.h>

namespace tse::d3d12 {

// The entry points MSM2 resolves from d3d12.dll and dxgi.dll.
struct Api {
  PFN_D3D12_CREATE_DEVICE D3D12CreateDevice;
  PFN_D3D12_GET_DEBUG_INTERFACE D3D12GetDebugInterface;
  PFN_D3D12_GET_INTERFACE D3D12GetInterface;
  PFN_D3D12_SERIALIZE_ROOT_SIGNATURE D3D12SerializeRootSignature;
  PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE D3D12SerializeVersionedRootSignature;
  PFN_D3D12_CREATE_ROOT_SIGNATURE_DESERIALIZER D3D12CreateRootSignatureDeserializer;
  PFN_D3D12_CREATE_VERSIONED_ROOT_SIGNATURE_DESERIALIZER D3D12CreateVersionedRootSignatureDeserializer;
  HRESULT (*D3D12EnableExperimentalFeatures)(UINT feature_count, const IID* iids, void* configurations, UINT* configuration_sizes);
  HRESULT (*CreateDXGIFactory)(REFIID iid, void** factory);
  HRESULT (*CreateDXGIFactory1)(REFIID iid, void** factory);
  HRESULT (*CreateDXGIFactory2)(UINT flags, REFIID iid, void** factory);
  HRESULT (*DXGIGetDebugInterface1)(UINT flags, REFIID iid, void** debug);
  HRESULT (*DXGIDeclareAdapterRemovalSupport)();
};

// This host's implementation, loaded on first use: vkd3d-proton's D3D12 and DXVK's DXGI on Vulkan, the commits
// GE-Proton11-3 runs the shipped game with. Platform values at this boundary: an HWND is an SDL_Window* created with
// SDL_WINDOW_VULKAN; a HANDLE given to ID3D12Fence::SetEventOnCompletion or ID3D12Device1::SetEventOnMultipleFenceCompletion
// is an eventfd (signalled by an 8-byte write, waited on by read/poll); vkd3d-proton sees the program as Spider-Man2.exe.
const Api& Host();

}  // namespace tse::d3d12

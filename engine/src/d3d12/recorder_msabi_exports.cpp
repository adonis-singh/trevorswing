// The recording exports with the Microsoft x64 calling convention (oracles hand them to Spider-Man2.exe's code).
#include "recorder_runtime.h"

#include <cstring>

namespace tse::d3d12 {
namespace {

#define MSABI __attribute__((ms_abi))
const Api& R() { return rec::kRecordingApi; }

HRESULT MSABI D3D12CreateDevice(IUnknown* a, D3D_FEATURE_LEVEL l, REFIID i, void** o) { return R().D3D12CreateDevice(a, l, i, o); }
HRESULT MSABI D3D12GetDebugInterface(REFIID i, void** o) { return R().D3D12GetDebugInterface(i, o); }
HRESULT MSABI D3D12GetInterface(REFCLSID c, REFIID i, void** o) { return R().D3D12GetInterface(c, i, o); }
HRESULT MSABI D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* d, D3D_ROOT_SIGNATURE_VERSION v, ID3DBlob** b, ID3DBlob** e) {
  return R().D3D12SerializeRootSignature(d, v, b, e);
}
HRESULT MSABI D3D12SerializeVersionedRootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* d, ID3DBlob** b, ID3DBlob** e) {
  return R().D3D12SerializeVersionedRootSignature(d, b, e);
}
HRESULT MSABI D3D12CreateRootSignatureDeserializer(const void* d, SIZE_T n, REFIID i, void** o) {
  return R().D3D12CreateRootSignatureDeserializer(d, n, i, o);
}
HRESULT MSABI D3D12CreateVersionedRootSignatureDeserializer(const void* d, SIZE_T n, REFIID i, void** o) {
  return R().D3D12CreateVersionedRootSignatureDeserializer(d, n, i, o);
}
HRESULT MSABI D3D12EnableExperimentalFeatures(UINT n, const IID* i, void* c, UINT* s) { return R().D3D12EnableExperimentalFeatures(n, i, c, s); }
HRESULT MSABI CreateDXGIFactory(REFIID i, void** o) { return R().CreateDXGIFactory(i, o); }
HRESULT MSABI CreateDXGIFactory1(REFIID i, void** o) { return R().CreateDXGIFactory1(i, o); }
HRESULT MSABI CreateDXGIFactory2(UINT f, REFIID i, void** o) { return R().CreateDXGIFactory2(f, i, o); }
HRESULT MSABI DXGIGetDebugInterface1(UINT f, REFIID i, void** o) { return R().DXGIGetDebugInterface1(f, i, o); }
HRESULT MSABI DXGIDeclareAdapterRemovalSupport() { return R().DXGIDeclareAdapterRemovalSupport(); }

struct Export {
  const char* name;
  const void* entry;
};
const Export kExports[] = {
    {"D3D12CreateDevice", (const void*)&D3D12CreateDevice},
    {"D3D12GetDebugInterface", (const void*)&D3D12GetDebugInterface},
    {"D3D12GetInterface", (const void*)&D3D12GetInterface},
    {"D3D12SerializeRootSignature", (const void*)&D3D12SerializeRootSignature},
    {"D3D12SerializeVersionedRootSignature", (const void*)&D3D12SerializeVersionedRootSignature},
    {"D3D12CreateRootSignatureDeserializer", (const void*)&D3D12CreateRootSignatureDeserializer},
    {"D3D12CreateVersionedRootSignatureDeserializer", (const void*)&D3D12CreateVersionedRootSignatureDeserializer},
    {"D3D12EnableExperimentalFeatures", (const void*)&D3D12EnableExperimentalFeatures},
    {"CreateDXGIFactory", (const void*)&CreateDXGIFactory},
    {"CreateDXGIFactory1", (const void*)&CreateDXGIFactory1},
    {"CreateDXGIFactory2", (const void*)&CreateDXGIFactory2},
    {"DXGIGetDebugInterface1", (const void*)&DXGIGetDebugInterface1},
    {"DXGIDeclareAdapterRemovalSupport", (const void*)&DXGIDeclareAdapterRemovalSupport},
};

}  // namespace

const void* MsAbiExport(const char* name) {
  for (const Export& e : kExports) {
    if (!std::strcmp(e.name, name)) return e.entry;
  }
  rec::Unsupported(std::string("export ") + name);
}

}  // namespace tse::d3d12

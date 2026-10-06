// d3d12.dll / dxgi.dll for code that uses the Microsoft x64 calling convention (Spider-Man2.exe's translated or native
// code on the MSM2 program platform): passthrough objects whose every COM method forwards by slot to tse::d3d12::Host()'s
// real object (vkd3d-proton / DXVK), the objects among a call's inputs (also inside structs) replaced by the real ones
// and returned objects wrapped. Nothing is recorded. The vtables and per-method code are generated from the same headers
// as tse::d3d12::Recorder's (engine/tools/d3d12/gen_recorder.py -> passthrough_gen.cpp); the Recorder is for oracles.
#pragma once

namespace tse::d3d12 {

// The caller's synchronization objects (its platform's handles) for the methods that take or return one. The
// implementation's are eventfds: a fence's completion event (ID3D12Fence::SetEventOnCompletion,
// ID3D12Device1::SetEventOnMultipleFenceCompletion) becomes a one-shot eventfd whose signal sets the caller's event; the
// swap chain's frame latency semaphore (IDXGISwapChain2::GetFrameLatencyWaitableObject) a caller semaphore that gets
// one release per release of the implementation's.
class PlatformEvents {
public:
  virtual void set(void* event) = 0;                         // SetEvent
  virtual void* createSemaphore(long maximum) = 0;           // CreateSemaphore(nullptr, 0, maximum, nullptr)
  virtual void release(void* semaphore) = 0;                 // ReleaseSemaphore(semaphore, 1, nullptr)

protected:
  ~PlatformEvents() = default;
};

// The passthrough entry point for an export of d3d12.dll or dxgi.dll by name ("D3D12CreateDevice", "CreateDXGIFactory2",
// ...), Microsoft x64 calling convention; null for a name neither DLL exports here. One process has one caller
// platform: every call passes the same events.
const void* MsAbiPassthrough(const char* name, PlatformEvents& events);

// The implementation's object behind a passthrough object (null stays null); anything else stops. For platform code
// that works on the caller's objects directly (the DirectStorage boundary's copies into a caller's texture).
void* MsAbiUnwrap(const void* passthroughObject);

}  // namespace tse::d3d12

# claude-d3d: the D3D12/DXGI implementation under MSM2's ported graphics code

Owner: claude-d3d (Claude), worktree data/worktrees/claude-d3d, branch claude-d3d. Consumer: claude-standalone (the MSM2/
Nixxes code above the API: graphics vf6 317ac50, NxStorage 2a6b910, 2c7fcf0, 2d9dca0, 2ade4f0, 2a46b20).

## Implementation: vkd3d-proton + DXVK, native, the commits the shipped game runs on

GE-Proton11-3 runs Spider-Man2.exe on vkd3d-proton 3dfc6f07 (D3D12) and DXVK 1a5919b7 (DXGI). Both build as native Linux
libraries; the engine loads those builds (`~/Games/tools/{dxvk/install-native,vkd3d-proton-native/install}`, rebuilt by
engine/third_party/d3d12-native/build.sh from the pinned commits plus two patches). Nothing is written from scratch:
upstream vkd3d's native libvkd3d has no DXGI and an older D3D12, and vkd3d-proton is the implementation the oracle's
reference (the shipped game) actually runs on. Patches:
- dxvk-native-abi.patch: DXVK native defined WCHAR as wchar_t (4 bytes). vkd3d-proton and Windows use 16-bit WCHAR, so
  DXGI_ADAPTER_DESC/DXGI_OUTPUT_DESC had a different layout from the exe's, and vkd3d-proton's call to DXVK's
  IDXGIAdapter::GetDesc (the adapter patch below) overflowed its 0x130-byte stack struct by 0x100 bytes and read the PCI ids
  and LUID from the wrong offsets (the earlier smoke test passed by accident). Now WCHAR = char16_t: the Windows layout.
  The SDL3 WSI also reads the monitor's EDID from /sys/class/drm (the connected connector whose 0xfc monitor name ends
  SDL's display name), so HDR metadata, primaries and luminance are the monitor's; a display without one (gamescope's
  virtual output) has none and DXVK reports its blank defaults 0.5/270 nits, the values the shipped game logged here.
- vkd3d-proton-native.patch: native D3D12CreateDevice takes its adapter from native DXGI as the Windows build does (parent
  object, physical device: by LUID, else by PCI ids; NVIDIA's Linux driver reports no LUID, so DXVK numbers adapters
  {1,0}, ... and vkd3d-proton matches 10de/2b85); VKD3D_PROGRAM_NAME names the program (vkd3d-proton applies its
  "Spider-Man2.exe" shader quirk, FORCE_COMPUTE_BARRIER for hash 324071d329f05ccc, and VkApplicationInfo as under Proton).

Vulkan: the D3D12 device is vkd3d-proton's own VkInstance/VkDevice on the same physical device as the engine renderer's
(engine/src/render/vk.cpp), not shared. vkd3d-proton cannot adopt a foreign VkDevice (it picks its own extensions,
features and queues), and nothing in the current session needs one device: MSM2's code draws through D3D12 and presents
through its own DXGI swapchain. When the engine's GTA renderer and MSM2's renderer must compose one frame, the interop is
shared memory between the two devices (VK_KHR_external_memory_fd); not built yet.

## Interface (engine/include/tse/d3d12.h, target tse_d3d12)

- Microsoft's COM interfaces from mingw-w64-headers 14's d3d12.h (ID3D12Device..Device10, GraphicsCommandList..7) and
  DXVK's dxgi1_6.h (IDXGIFactory6/7, IDXGIAdapter4, IDXGIOutput6, IDXGISwapChain4), over DXVK's native Windows shim.
  The ported code calls them as the exe does, e.g. `device->CreateCommittedResource(...)`.
- ABI: Windows x64 data layout (WCHAR 16-bit UTF-16, LONG/BOOL 32-bit, same struct layouts), System V calls.
  WIDL_EXPLICIT_AGGREGATE_RETURNS: methods returning a struct take the result pointer after `this` and return it
  (`D3D12_RESOURCE_DESC d; res->GetDesc(&d);`), the shape MSVC passes them in, so exe and port make the same call.
- `tse::d3d12::Api`: the entry points the exe resolves from d3d12.dll/dxgi.dll (it has no static import of either; it
  takes them by name: D3D12CreateDevice, CreateDXGIFactory/1/2, D3D12SerializeRootSignature,
  D3D12SerializeVersionedRootSignature, D3D12EnableExperimentalFeatures, plus the rest of both DLLs' exports).
  `tse::d3d12::Host()` returns this host's: it loads the libraries by path and sets DXVK_WSI_DRIVER=SDL3,
  DXVK_CONFIG="dxgi.hideNvidiaGpu = False" (DXVK otherwise reports an NVIDIA GPU as AMD), VKD3D_PROGRAM_NAME=Spider-Man2.exe
  and VKD3D_SHADER_CACHE_PATH=$XDG_CACHE_HOME/trevorswing/vkd3d-proton.
- Platform values at this boundary (the port's Win32 services must produce these):
  - HWND = SDL_Window* created with SDL_WINDOW_VULKAN (DXVK's SDL3 WSI). HMONITOR = SDL_DisplayID.
  - HANDLE passed to ID3D12Fence::SetEventOnCompletion / ID3D12Device1::SetEventOnMultipleFenceCompletion = an eventfd
    cast to HANDLE (vkd3d-proton writes 1 to it; wait = read/poll; fd 0 is treated as no event). A Win32 auto-reset event
    maps onto it; a manual-reset event does not (a read clears the eventfd).
  - Strings: LPCWSTR (ID3D12Object::SetName, etc.) are UTF-16 (char16_t), as in the exe's rodata.

## Answers on this machine (host, not recorded)

From d3d12_provider_test (2026-10-05): adapter "NVIDIA GeForce RTX 5090" 10de/2b85, 32607 MB dedicated, 47919 MB shared,
LUID {1,0}; one adapter (the RTX 3060 is not exposed by the Vulkan driver). D3D12 device: raytracing tier 1.2 (0xc),
highest shader model 6.8, wave ops with 32 lanes, resource binding tier 3, resource heap tier 2. Outputs: on the KDE
session (wayland-0) one 2560x1440 output, 28 modes, EDID luminance 9.3e-5..603.7 nits (full frame 276.8), red primary
0.677/0.321; under gamescope --backend headless 1920x1080, 28 modes, no EDID (0.5..270). DXVK logs "monitors not
associated with any adapter, using fallback" (monitors are tied to adapters by LUID; DXVK gives them to adapter 0).
GPU decompression: DirectStorage's GDeflate GPU path rests on device capabilities (shader model 6.0+, wave operations);
the device answers shader model 6.8 and WaveOps with 32 lanes, and whatever NxStorage 2a6b910 queries goes to this
device. The shipped game logged raytracing tier 1.1 under the same vkd3d-proton: the device answers 1.2; which tier the game's
own query asked for is for claude-standalone's oracle of 318adc0 to show.

## Headless

tse_game is headless. NVIDIA's driver cannot present to a VK_EXT_headless_surface (SDL's "offscreen" video driver): the
surface is created but vkGetPhysicalDeviceSurfaceSupportKHR is false, so DXGI swapchain creation fails (E_INVALIDARG). A
swapchain on a hidden window of a live compositor works only without vsync (FIFO blocks: the compositor never releases a
hidden surface's frames). The headless path is the shipped game's: run under `gamescope --backend headless -W 1920 -H 1080
-r 60` (SDL x11 driver on gamescope's Xwayland); presents with vsync work there.

## Recording shim (engine/include/tse/d3d12_recorder.h; targets tse_d3d12_recorder, tse_d3d12_msabi)

`tse::d3d12::Recorder(real, vtables)` sits between a caller and a real implementation (normally `Host()`): every object
it hands out is a recording object (a vtable + the real object) that writes one line per call and forwards to the real
object, with the recording objects among the inputs replaced by the real ones (also inside structs: barriers, copy
locations, pipeline descs, the pipeline state stream). Line format (from d3d12_recorder_test):

    t1 CreateDXGIFactory2(flags=0, riid=IDXGIFactory6) -> factory=IDXGIFactory#1 = 0x00000000
    t1 ID3D12Device#4.CreateConstantBufferView(desc={BufferLocation=ID3D12Resource#12+0,SizeInBytes=256}, descriptor=ID3D12DescriptorHeap#11[1])
    t1 ID3D12Resource#12.Unmap(sub_resource=0, written_range={Begin=16,End=48}, written=x"303336...8a8d")
    t1 ID3D12Fence#8.SetEventOnCompletion(value=1, event=handle#1) = 0x00000000

Thread (first-seen order), object and method or export, arguments in order (structs field by field, enums by name,
floats with 9/17 significant digits, unions by their discriminant), then " -> " outputs and returned objects, " = "
result. Run-independent names: objects "<interface>#n" by first appearance (named by the first interface of their chain:
an ID3D12GraphicsCommandList is "ID3D12CommandList#n"), "handle#n", "hwnd#n", "hmonitor#n", descriptor handles
"<heap>[index]", GPU virtual addresses "<buffer>+offset", mapped memory "mapped(<resource>,sub)"; Unmap writes the bytes
written (the written range, or the whole buffer when the range is null); blobs up to 64 bytes in hex, longer ones as size
+ FNV-1a 64. The same calls give the same lines.

The interface code is generated at build time from the same headers (engine/tools/d3d12/gen_recorder.py, libclang from
the clang package): 119 interfaces in 51 families (a recording object's vtable is its family's most derived interface),
446 methods, 171 struct printers, 120 enums. Pointer arguments are read by rules (counts beside arrays, explicit
METHOD_RULES/FIELD_RULES/UNION_RULES); a method whose arguments are not described stops the process with its name when
called (build/engine/d3d12-recorder/recorder_report.txt lists them): raytracing (CreateStateObject, AddToStateObject,
GetRaytracingAccelerationStructurePrebuildInfo, Build/EmitRaytracingAccelerationStructure*), UpdateTileMappings, meta
commands, WriteToSubresource/ReadFromSubresource, SetPrivateDataInterface, shader cache sessions, pipeline library
Serialize, debug-device parameters, DXGI device residency/offer. Not seen by the recorder: CPU writes into memory that
stays mapped (only Unmap shows writes). Values that depend on timing (GetCompletedValue, GetClockCalibration,
QueryVideoMemoryInfo, frame statistics) differ between runs by nature.

Use in oracles (one Recorder at a time; it must outlive the objects):

    // port side: the ported code takes its tse::d3d12::Api from the recorder
    { tse::d3d12::Recorder r(tse::d3d12::Host(), tse::d3d12::NativeVtables()); RunPort(r.api()); port = r.lines(); }
    // exe side: the oracle's GetProcAddress(d3d12.dll/dxgi.dll, name) boundary returns tse::d3d12::MsAbiExport(name);
    // the exe then calls the recording objects' Microsoft x64 vtables
    { tse::d3d12::Recorder r(tse::d3d12::Host(), tse::d3d12::MsAbiVtables()); RunExe(); exe = r.lines(); }
    // compare exe and port line by line

Both sides run on the same real implementation, so the answers they get are identical and the logs differ only where
the calls do. The exe side needs the same platform values as the port (an SDL_Window* with SDL_WINDOW_VULKAN where the
exe's CreateWindow boundary returns its HWND, eventfds where its CreateEventW boundary returns event handles).
Spider-Man2.exe does not import d3d12.dll/dxgi.dll statically: it resolves D3D12CreateDevice, CreateDXGIFactory/1/2,
D3D12SerializeRootSignature, D3D12SerializeVersionedRootSignature and D3D12EnableExperimentalFeatures by name (the
strings are in the exe; sl.interposer.dll (Streamline) is also named), and exports D3D12SDKVersion/D3D12SDKPath (Agility
SDK). The IIDs it holds include ID3D12Device..Device9, GraphicsCommandList..5, IDXGIFactory6, IDXGIAdapter4,
IDXGIOutput6, IDXGISwapChain4 (data/scratch/claude-d3d/iidscan.py).

## Passthrough (engine/include/tse/d3d12_msabi.h; target tse_d3d12_passthrough) — what the MSM2 program uses

Written by the lead (coordinator 2026-10-06: claude-d3d finished, the Recorder is for oracles only). Microsoft x64
d3d12.dll/dxgi.dll entry points (`tse::d3d12::MsAbiPassthrough(name, events)`: D3D12CreateDevice,
D3D12GetDebugInterface, D3D12GetInterface, D3D12SerializeRootSignature / SerializeVersionedRootSignature (blobs
wrapped), D3D12CreateRootSignatureDeserializer / CreateVersionedRootSignatureDeserializer,
D3D12EnableExperimentalFeatures, CreateDXGIFactory/1/2, DXGIGetDebugInterface1, DXGIDeclareAdapterRemovalSupport)
over `tse::d3d12::Host()`, nothing recorded. Objects are wrappers {vtable, real object, family, magic, references}
with one Microsoft x64 vtable per interface family (laid out as its most derived interface); every method forwards
by slot to the real object, objects among the inputs (arguments, arrays with their count, objects inside input
structs through the recorder's U_ unwrap functions) replaced by the real ones, returned objects wrapped (one wrapper
per real object and family). gen_recorder.py generates the methods and tables from the same headers as the Recorder
(passthrough_gen.cpp, passthrough_report.txt): 446 methods of 51 families, every one forwarded. Handwritten
(src/d3d12/passthrough.cpp): ID3D12Device2::CreatePipelineState (the stream copied, its root signature replaced; the
subobject sizes per type), ID3D12Device5::CreateStateObject / ID3D12Device7::AddToStateObject (global/local root
signatures and existing collections replaced, association subobject pointers into the copy),
ID3D12InfoQueue1::RegisterMessageCallback (a native trampoline to the caller's callback), and the methods that cross
the caller's platform:
- synchronization objects (`tse::d3d12::PlatformEvents`, given by the caller's platform; vkd3d-proton's are eventfds):
  ID3D12Fence::SetEventOnCompletion and ID3D12Device1::SetEventOnMultipleFenceCompletion pass a fresh eventfd whose
  signal sets the caller's event (one-shot, watched on one epoll thread); IDXGISwapChain2::GetFrameLatencyWaitableObject
  returns a caller semaphore (maximum DXGI_MAX_SWAP_CHAIN_BUFFERS, as vkd3d-proton's CreateSemaphoreA on Windows) that
  gets one release per release of the implementation's semaphore eventfd. DXVK native's event methods
  (RegisterOcclusionStatusEvent etc.) do nothing with the handle and pass it through.
- private data holding objects (ID3D12Object / IDXGIObject GetPrivateData, SetPrivateData, SetPrivateDataInterface): a
  passthrough object is stored as its real object and comes back as its wrapper; a caller's own object is stored as a
  native IUnknown forwarding to it (each implementation reference one on the caller's object) and comes back as itself.
The MSM2 platform (engine/src/msm2/win32_modules.cpp) answers GetProcAddress on d3d12.dll/dxgi.dll with the passthrough
and its events/semaphores (Win32Objects); `Msm2Win32::Options::recordD3D12` (set by tse_msm2_program_oracle) selects
the Recorder (MsAbiExport) instead.

## Tests

- d3d12_provider_test (ctest, via tests/gamescope_test.sh inside gamescope headless): factory/adapter/outputs
  checked against Vulkan's physical device (name, PCI ids), D3D12CreateDevice on that adapter (device LUID = adapter LUID),
  feature queries, committed texture upload + read back (byte exact), a heap with a placed texture and a placed buffer
  (uploads read back byte exact), a 3-buffer FLIP_DISCARD swapchain: 6 frames cleared, read back exactly and presented
  with sync interval 1. Pass (1.2 s).
- d3d12_recorder_test (ctest, inside gamescope headless): one session of 84 calls (factory, adapter, output, mode list,
  device, QueryInterface, feature query, queue/allocator/list/fence, SetName, D3D12SerializeRootSignature + blob +
  CreateRootSignature, shader-visible descriptor heap, CBV on a mapped upload buffer's GPU address, heap + placed
  texture filled by CopyTextureRegion, SRV, root signature/CBV/table bindings, swapchain on the window, RTV, clear,
  barriers, ExecuteCommandLists, Present, fence wait on an eventfd, read back, Release of everything) recorded through
  native calls, again, and through the Microsoft x64 entry points (vtable slots and MsAbiExport, as the exe calls):
  all three logs identical line by line, chosen lines as expected. Then the same session through the passthrough's
  exports (readback checked, the fence event through a test PlatformEvents), a FRAME_LATENCY_WAITABLE_OBJECT swapchain
  (the caller semaphore created with maximum 16 and released once for the initial frame latency), and private data
  (a passthrough object back as itself; a caller object's references +1 while stored, +1 for GetPrivateData, back to
  1 when replaced with plain data). Pass.
- mingw: the engine is Linux-only (CMakeLists: `if(NOT CMAKE_CROSSCOMPILING) add_subdirectory(engine)`), so tse_d3d12 is
  not built there; on Windows the provider would be the system's d3d12.dll/dxgi.dll.

## Open

- Raytracing and the other methods above are not recorded yet; each needs its argument rules when MSM2 reaches it
  (the Recorder only; the passthrough forwards all of them).
- Interop between the engine's Vulkan renderer and the D3D12 device (one composed frame): not built.
- mingw: the engine is not built there (above).

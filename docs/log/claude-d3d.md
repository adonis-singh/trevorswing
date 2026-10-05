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
The shipped game logged raytracing tier 1.1 under the same vkd3d-proton: the device answers 1.2; which tier the game's
own query asked for is for claude-standalone's oracle of 318adc0 to show.

## Headless

tse_game is headless. NVIDIA's driver cannot present to a VK_EXT_headless_surface (SDL's "offscreen" video driver): the
surface is created but vkGetPhysicalDeviceSurfaceSupportKHR is false, so DXGI swapchain creation fails (E_INVALIDARG). A
swapchain on a hidden window of a live compositor works only without vsync (FIFO blocks: the compositor never releases a
hidden surface's frames). The headless path is the shipped game's: run under `gamescope --backend headless -W 1920 -H 1080
-r 60` (SDL x11 driver on gamescope's Xwayland); presents with vsync work there.

## Tests

- d3d12_provider_test (ctest, via tests/d3d12_provider_test.sh inside gamescope headless): factory/adapter/outputs
  checked against Vulkan's physical device (name, PCI ids), D3D12CreateDevice on that adapter (device LUID = adapter LUID),
  feature queries, committed texture upload + read back (byte exact), a heap with a placed texture and a placed buffer
  (uploads read back byte exact), a 3-buffer FLIP_DISCARD swapchain: 6 frames cleared, read back exactly and presented
  with sync interval 1. Pass (1.2 s).
- mingw: the engine is Linux-only (CMakeLists: `if(NOT CMAKE_CROSSCOMPILING) add_subdirectory(engine)`), so tse_d3d12 is
  not built there; on Windows the provider would be the system's d3d12.dll/dxgi.dll.

## Next

The recording shim (every call, arguments, results, for the exe-side and port-side oracles).

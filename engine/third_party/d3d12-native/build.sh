#!/usr/bin/env bash
# Builds the native D3D12/DXGI provider under MSM2's ported graphics code (engine target tse_d3d12, docs/log/claude-d3d.md):
# - DXVK's DXGI (the commit GE-Proton11-3 ships), native with the SDL3 WSI, plus dxvk-native-abi.patch: WCHAR is 16-bit
#   (char16_t) as on Windows and in vkd3d-proton, so DXGI_ADAPTER_DESC/DXGI_OUTPUT_DESC have the Windows layout; the SDL3
#   WSI reads the monitor's EDID from DRM (HDR metadata, luminance) instead of reporting none.
# - vkd3d-proton's D3D12 (the commit GE-Proton11-3 ships) with vkd3d-proton-native.patch: the native D3D12CreateDevice takes
#   its adapter from native DXGI as the Windows build does (the device's parent and its physical device; without it the DXGI
#   swapchain's GetAdapter crashes), and VKD3D_PROGRAM_NAME names the program for its app profiles and shader quirks.
# Output: ~/Games/tools/dxvk/install-native and ~/Games/tools/vkd3d-proton-native/install (both prefixes are wiped first).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tools=$HOME/Games/tools
setup() { local dir=$1; shift; if [ -d "$dir" ]; then meson setup --reconfigure "$@" "$dir"; else meson setup "$@" "$dir"; fi; }

if [ ! -d "$tools/dxvk" ]; then git clone https://github.com/doitsujin/dxvk.git "$tools/dxvk"; fi
git -C "$tools/dxvk" checkout -q -f 1a5919b7edd111887648d1e8bf0c32733e2e00d3
git -C "$tools/dxvk" submodule update --init --recursive
git -C "$tools/dxvk" apply "$here/dxvk-native-abi.patch"
( cd "$tools/dxvk" && setup build-native --buildtype release --prefix "$tools/dxvk/install-native" -Dnative_sdl3=enabled \
    -Dnative_sdl2=disabled -Dnative_glfw=disabled -Denable_d3d8=false -Denable_d3d9=false -Denable_d3d10=false -Denable_d3d11=false )
command rm -rf "$tools/dxvk/install-native"
ninja -C "$tools/dxvk/build-native" install

if [ ! -d "$tools/vkd3d-proton-native" ]; then git clone https://github.com/HansKristian-Work/vkd3d-proton.git "$tools/vkd3d-proton-native"; fi
git -C "$tools/vkd3d-proton-native" checkout -q -f 3dfc6f07d0953b1e8b41705275c2c59cc7374fc5
git -C "$tools/vkd3d-proton-native" submodule update --init --recursive
git -C "$tools/vkd3d-proton-native" apply "$here/vkd3d-proton-native.patch"
( cd "$tools/vkd3d-proton-native" && setup build --buildtype release --prefix "$tools/vkd3d-proton-native/install" )
ninja -C "$tools/vkd3d-proton-native/build" || true   # the generated IDL headers race the first d3d12core compile
command rm -rf "$tools/vkd3d-proton-native/install"
ninja -C "$tools/vkd3d-proton-native/build" install

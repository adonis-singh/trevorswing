#!/usr/bin/env bash
# Builds the native D3D12/DXGI provider MSM2's ported graphics code calls through: DXVK's DXGI (native, SDL3 WSI; the
# commit GE-Proton11-3 ships) and vkd3d-proton's D3D12 (the commit GE-Proton11-3 ships) with
# vkd3d-proton-native-adapter.patch, which makes the native D3D12CreateDevice take its adapter from native DXGI as the
# Windows build does (the device's parent and physical device; without it the DXGI swapchain's GetAdapter crashes).
# Output: ~/Games/tools/dxvk/install-native and ~/Games/tools/vkd3d-proton-native/install.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tools=$HOME/Games/tools
if [ ! -d "$tools/dxvk" ]; then git clone https://github.com/doitsujin/dxvk.git "$tools/dxvk"; fi
git -C "$tools/dxvk" checkout -q 1a5919b7edd111887648d1e8bf0c32733e2e00d3
git -C "$tools/dxvk" submodule update --init --recursive
( cd "$tools/dxvk" && [ -d build-native ] || meson setup --buildtype release --prefix "$tools/dxvk/install-native" \
    -Dnative_sdl3=enabled -Dnative_sdl2=disabled -Dnative_glfw=disabled -Denable_d3d8=false -Denable_d3d9=false \
    -Denable_d3d10=false build-native )
ninja -C "$tools/dxvk/build-native" install
if [ ! -d "$tools/vkd3d-proton-native" ]; then git clone https://github.com/HansKristian-Work/vkd3d-proton.git "$tools/vkd3d-proton-native"; fi
git -C "$tools/vkd3d-proton-native" checkout -q -f 3dfc6f07d0953b1e8b41705275c2c59cc7374fc5
git -C "$tools/vkd3d-proton-native" submodule update --init --recursive
git -C "$tools/vkd3d-proton-native" apply "$here/vkd3d-proton-native-adapter.patch"
( cd "$tools/vkd3d-proton-native" && [ -d build ] || meson setup --buildtype release --prefix "$tools/vkd3d-proton-native/install" build )
ninja -C "$tools/vkd3d-proton-native/build"   # twice: the generated IDL headers race the first d3d12core compile
ninja -C "$tools/vkd3d-proton-native/build" install

#!/usr/bin/env bash
# Runs MSM2 under its own headless gamescope on the RTX 5090, with GE-Proton via umu.
# version.dll next to Spider-Man2.exe (the hook proxy) is loaded through the override.
export XDG_RUNTIME_DIR=/run/user/1000
export GAMEID=umu-2651280 PROTONPATH="$HOME/.local/share/Steam/compatibilitytools.d/GE-Proton11-3"
export WINEPREFIX="$HOME/Games/prefixes/msm2" PROTON_LOG=1 PROTON_LOG_DIR="$HOME/Games/logs"
export WINEDLLOVERRIDES="version=n,b"
export DXVK_FILTER_DEVICE_NAME="RTX 5090" VKD3D_FILTER_DEVICE_NAME="RTX 5090"
mkdir -p "$WINEPREFIX" "$HOME/Games/logs"
cd "$HOME/Games/MSM2"
exec gamescope --backend headless --prefer-vk-device 10de:2b85 -W 1920 -H 1080 -r 60 -- \
    umu-run "$HOME/Games/MSM2/Spider-Man2.exe" -nolauncher "$@"

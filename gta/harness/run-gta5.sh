#!/usr/bin/env bash
# GTA V Enhanced under headless gamescope via umu, as ~/Games/run-gta5.sh but without Proton logging
# (PROTON_LOG=1 grew ~/Games/logs/steam-3240220.log to 1.25 GB of exception traces). gta.sh start passes the
# instance's game directory and Wine prefix (gtalock.py paths).
: "${GTA_GAME:?}" "${GTA_PREFIX:?}"
export XDG_RUNTIME_DIR=/run/user/1000
export GAMEID=umu-3240220 PROTONPATH="$HOME/.local/share/Steam/compatibilitytools.d/GE-Proton11-3"
export WINEPREFIX="$GTA_PREFIX"
export WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b;version=n,b"
unset PROTON_LOG PROTON_LOG_DIR
cd "$GTA_GAME"
export DXVK_FILTER_DEVICE_NAME="RTX 5090" VKD3D_FILTER_DEVICE_NAME="RTX 5090"
# Only the 5090 for every Vulkan client in the prefix, and no xalia: Wine's explorer.exe and xalia.exe starting made
# NVRM NO_MEMORY bursts on both GPUs (18:39:27, docs/EFFICIENCY.md H1).
export MESA_VK_DEVICE_SELECT=10de:2b85 MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE=1 PROTON_USE_XALIA=0
exec systemd-run --user --scope --quiet --slice=games.slice gamescope --backend headless --prefer-vk-device 10de:2b85 -W 1920 -H 1080 -r 60 -- umu-run "$GTA_GAME/PlayGTAV.exe" -nobattleye -noBE "$@"

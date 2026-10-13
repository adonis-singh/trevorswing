#!/usr/bin/env bash
# GTA V Enhanced under headless gamescope via umu, as ~/Games/run-gta5.sh but without Proton logging
# (PROTON_LOG=1 grew ~/Games/logs/steam-3240220.log to 1.25 GB of exception traces). gta.sh start passes the
# instance's game directory and Wine prefix (gtalock.py paths).
: "${GTA_GAME:?}" "${GTA_PREFIX:?}"
export XDG_RUNTIME_DIR=/run/user/1000
# Games play into a silent sink: nothing reaches the speakers; harness recordings tap the game's stream itself
# (parecord --monitor-stream, harness/game_audio.py and gta/harness/audio.py).
pactl list short sinks | grep -q trevorswing_games ||
    pactl load-module module-null-sink sink_name=trevorswing_games sink_properties=device.description=trevorswing-games-silent >/dev/null
export PULSE_SINK=trevorswing_games
export GAMEID=umu-3240220 PROTONPATH="$HOME/.local/share/Steam/compatibilitytools.d/GE-Proton11-3"
export WINEPREFIX="$GTA_PREFIX"
export WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b;version=n,b"
unset PROTON_LOG PROTON_LOG_DIR
cd "$GTA_GAME"
export DXVK_FILTER_DEVICE_NAME="RTX 5090" VKD3D_FILTER_DEVICE_NAME="RTX 5090"
exec systemd-run --user --scope --quiet --slice=games.slice gamescope --backend headless --prefer-vk-device 10de:2b85 -W 1920 -H 1080 -r 60 -- umu-run "$GTA_GAME/PlayGTAV.exe" -nobattleye -noBE "$@"

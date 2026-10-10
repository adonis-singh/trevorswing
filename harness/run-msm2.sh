#!/usr/bin/env bash
# Runs MSM2 under its own headless gamescope on the RTX 5090, with GE-Proton via umu.
# version.dll next to Spider-Man2.exe (the hook proxy) is loaded through the override.
# MSM2_INSTANCE (default msm2; the same table as INSTANCES in harness/msm2.py): each instance has its own Wine prefix,
# hook control port and log directory, Proton log directory and vkd3d shader cache; the game files are shared.
# TS_REFRESH (default 60): the gamescope refresh rate; a take above 60 fps also needs the game's VSync off.
# MSM2_GAME_DIR (default ~/Games/MSM2): the install to run, e.g. lsmap's hard-linked copy with its modded toc.
case "${MSM2_INSTANCE:-msm2}" in
msm2) port=27150 hookdir='data\hook' cache="$HOME/Games/MSM2" logs="$HOME/Games/logs" ;;
msm2b) port=27151 hookdir='data\hook\msm2b' cache="$HOME/Games/prefixes/msm2b" logs="$HOME/Games/logs/msm2b" ;;
*) echo "unknown MSM2_INSTANCE $MSM2_INSTANCE" >&2; exit 2 ;;
esac
export XDG_RUNTIME_DIR=/run/user/1000
# Games play into a silent sink: nothing reaches the speakers; harness recordings tap the game's stream itself
# (parecord --monitor-stream, harness/game_audio.py and gta/harness/audio.py).
pactl list short sinks | grep -q trevorswing_games ||
    pactl load-module module-null-sink sink_name=trevorswing_games sink_properties=device.description=trevorswing-games-silent >/dev/null
export PULSE_SINK=trevorswing_games
export GAMEID=umu-2651280 PROTONPATH="$HOME/.local/share/Steam/compatibilitytools.d/GE-Proton11-3"
export WINEPREFIX="$HOME/Games/prefixes/${MSM2_INSTANCE:-msm2}" PROTON_LOG=1 PROTON_LOG_DIR="$logs"
export WINEDLLOVERRIDES="version=n,b" VKD3D_SHADER_CACHE_PATH="$cache"
# Hook DLL settings (harness/hook). TS_SPEC and TS_PAD can be overridden by the caller.
export TS_REPO='Z:\home\adityas\Projects\trevorswing'
export TS_HOOK_DIR="$TS_REPO\\$hookdir"
export TS_SPEC="${TS_SPEC:-Z:\\home\\adityas\\Projects\\trevorswing\\harness\\hook\\specs\\boot.spec}"
export TS_PAD="${TS_PAD:-on}" TS_CTL_PORT=$port
export DXVK_FILTER_DEVICE_NAME="RTX 5090" VKD3D_FILTER_DEVICE_NAME="RTX 5090"
capture_env=()
game_env=()
gamescope_bin=gamescope
if [ -n "${TS_CAPTURE_IDENTITY_LOG:-}" ]; then
    # Capture-only Gamescope 3.16.31 observer; default launcher and installed tools stay untouched.
    gamescope_bin=${TS_CAPTURE_GAMESCOPE:?TS_CAPTURE_GAMESCOPE required for identity capture}
    layer_dir=${TS_CAPTURE_LAYER_DIR:?TS_CAPTURE_LAYER_DIR required for identity capture}
    [ -x "$gamescope_bin" ] && [ -d "$layer_dir" ] || { echo 'capture compositor/layer unavailable' >&2; exit 2; }
    export VK_ADD_IMPLICIT_LAYER_PATH="$layer_dir${VK_ADD_IMPLICIT_LAYER_PATH:+:$VK_ADD_IMPLICIT_LAYER_PATH}"
fi
if [ -n "${TS_CAPTURE_PRODUCER_CLOCK:-}" ]; then
    # Observe the compositor's real SPA sequence/queue clock; preserve the child's original preload.
    capture_env=(env "LD_PRELOAD=${TS_CAPTURE_CLOCK_SO:?TS_CAPTURE_CLOCK_SO required}${LD_PRELOAD:+:$LD_PRELOAD}")
    game_env=(env -u TS_CAPTURE_PRODUCER_CLOCK -u TS_CAPTURE_CLOCK_SO "LD_PRELOAD=${LD_PRELOAD:-}")
fi
mkdir -p "$WINEPREFIX" "$logs" "$HOME/Projects/trevorswing/${hookdir//\\//}"
game="${MSM2_GAME_DIR:-$HOME/Games/MSM2}"
cd "$game"
exec systemd-run --user --scope --quiet --slice=games.slice "${capture_env[@]}" "$gamescope_bin" --backend headless --prefer-vk-device 10de:2b85 -W 1920 -H 1080 -r "${TS_REFRESH:-60}" -- \
    "${game_env[@]}" umu-run "$game/Spider-Man2.exe" -nolauncher "$@"

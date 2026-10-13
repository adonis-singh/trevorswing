#!/usr/bin/env bash
# Play Phase 1 on adipc's own screen with a controller: build the plugin from main's HEAD and install it as boot.py
# does (the 100% story save, TrevorSwing.asi, the trevorswing clip pack), then start GTA V Enhanced on the desktop
# session (Hyprland or KDE Wayland). The in-game settings menu (L3 + R3 or F8, docs/menu.md) keeps its choices in
# TrevorSwing.ini in the game folder, read at start. Holds the gta5 lock while GTA runs, so no harness session starts the game meanwhile.
# Every launch resets the story save to the 100% save; switch to Trevor with the character wheel (hold D-pad down).
set -euo pipefail
ROOT="$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")"
cd "$ROOT"
export GTA_OWNER=play GTA_INSTANCE=gta5
# A previous play.sh keeps the lock until Proton has fully shut its game down (a few seconds after the window closes).
# A play.sh that was killed with its terminal leaves the lock held with no game behind it (2026-10-13): that lock is released here.
while python3 gta/harness/gtalock.py status | grep -q "^held by play"; do
  if ! pgrep -u "$USER" -f 'GTA5_Enhanced\.exe|PlayGTAV\.exe' >/dev/null; then
    python3 gta/harness/gtalock.py unlock
    break
  fi
  echo "waiting for the previous game to close"
  sleep 2
done
# The player goes first: a priority claim keeps every test session from taking the game again, and the launcher waits for the one that has it now to end.
python3 gta/harness/gtalock.py want play
until python3 gta/harness/gtalock.py status | grep -q "^free"; do
  echo "a test session is using the game ($(python3 gta/harness/gtalock.py status)); it ends within about ten minutes, waiting"
  sleep 5
done
python3 gta/harness/gtalock.py lock play
trap 'python3 "$ROOT/gta/harness/gtalock.py" unlock' EXIT
eval "$(python3 gta/harness/gtalock.py paths)"
python3 -c 'import sys; sys.path.insert(0, "gta/harness"); import boot; boot.install()'
# GTA pauses when its window loses focus (settings.xml PauseOnFocusLoss 1, its default): on a desktop with workspaces the game then
# stands still whenever the player looks at another one. Off for play; the harness's headless display never loses focus.
SETTINGS="$GTA_PREFIX/drive_c/users/steamuser/Documents/Rockstar Games/GTAV Enhanced/settings.xml"
[ -f "$SETTINGS" ] && sed -i 's|<PauseOnFocusLoss value="1" />|<PauseOnFocusLoss value="0" />|' "$SETTINGS"
mkdir -p "$GTA_CTL"
: > "$GTA_CTL/in.txt"
: > "$GTA_CTL/out.txt"
export XDG_RUNTIME_DIR=/run/user/1000 DISPLAY=:0
# The desktop's Wayland socket (wayland-0 or wayland-1 by login; the harness's gamescopes are gamescope-N).
WAYLAND_DISPLAY="$(basename "$(ls "$XDG_RUNTIME_DIR"/wayland-[0-9] | head -n1)")"
export WAYLAND_DISPLAY
# Wine draws through the desktop's Xwayland. KWin starts it with an auth file of its own; Hyprland's needs none.
if pgrep -x kwin_wayland >/dev/null; then
  XAUTHORITY="$(ps -C kwin_wayland -o args= | grep -oP -- '--xwayland-xauthority \K\S+')"
  export XAUTHORITY
fi
# The player hears the game: the speakers, not the harness sessions' silent sink (which the sound server may have
# remembered for the game's stream).
PULSE_SINK="${TREVORSWING_PLAY_SINK:-$(pactl get-default-sink)}"  # TREVORSWING_PLAY_SINK=trevorswing_games: a silent check of this script
export PULSE_SINK
export GAMEID=umu-3240220 PROTONPATH="$HOME/.local/share/Steam/compatibilitytools.d/GE-Proton11-3"
export WINEPREFIX="$GTA_PREFIX" WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b;version=n,b"
export DXVK_FILTER_DEVICE_NAME="RTX 5090" VKD3D_FILTER_DEVICE_NAME="RTX 5090"
# TREVORSWING_PLAY: a fatal in the plugin hands Trevor back to GTA and shows the message (main.cpp core_tick).
export TREVORSWING_PLAY=1 TREVORSWING_CTL="$GTA_CTL" TREVORSWING_CORE="$ROOT/gta/plugin/build/TrevorSwingCore.dll" \
  TREVORSWING_MSM2="$HOME/Games/MSM2"
while IFS='=' read -r k v; do export "$k=$ROOT/$v"; done < gta/harness/plugin_data.txt
unset PROTON_LOG PROTON_LOG_DIR
# The 100% save is in first person on foot: once the player is Trevor with control, put him in Legion Square in third
# person (as boot.py does). The mod's map collision (data/engine/cache_host_world) covers the whole map.
python3 -c '
import sys, time
sys.path.insert(0, sys.argv[1])
import gtactl
while True:
    time.sleep(5)
    try:
        st = gtactl.parse(gtactl.send("state"))
    except Exception:
        continue
    if st["char"] == "trevor" and st["control"] == "1" and st["switching"] == "0":
        break
gtactl.send("tp 195.0 -933.0 30.7 150.0", 60)
gtactl.send("native SET_FOLLOW_PED_CAM_VIEW_MODE v i:1")
gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
' "$ROOT/gta/harness" &
cd "$GTA_GAME"
systemd-run --user --scope --quiet --slice=games.slice umu-run "$GTA_GAME/PlayGTAV.exe" -nobattleye -noBE

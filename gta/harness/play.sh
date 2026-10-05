#!/usr/bin/env bash
# Play Phase 1 on adipc's own screen with a controller: build the plugin from main's HEAD and install it as boot.py
# does (the 100% story save, TrevorSwing.asi, the trevorswing clip pack), then start GTA V Enhanced on the desktop
# session (KDE Wayland). Holds the gta5 lock while GTA runs, so no harness session starts the game meanwhile.
# Every launch resets the story save to the 100% save; switch to Trevor with the character wheel (hold D-pad down).
set -euo pipefail
ROOT="$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")"
cd "$ROOT"
export GTA_OWNER=play GTA_INSTANCE=gta5
# A previous play.sh keeps the lock until Proton has fully shut its game down (a few seconds after the window closes).
while python3 gta/harness/gtalock.py status | grep -q "^held by play"; do echo "waiting for the previous game to close"; sleep 2; done
python3 gta/harness/gtalock.py lock play
trap 'python3 "$ROOT/gta/harness/gtalock.py" unlock' EXIT
eval "$(python3 gta/harness/gtalock.py paths)"
python3 -c 'import sys; sys.path.insert(0, "gta/harness"); import boot; boot.install()'
mkdir -p "$GTA_CTL"
: > "$GTA_CTL/in.txt"
: > "$GTA_CTL/out.txt"
export XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0 DISPLAY=:0
# Wine draws through KWin's Xwayland; its auth file is the one kwin_wayland was started with.
XAUTHORITY="$(ps -C kwin_wayland -o args= | grep -oP -- '--xwayland-xauthority \K\S+')"
export XAUTHORITY
export GAMEID=umu-3240220 PROTONPATH="$HOME/.local/share/Steam/compatibilitytools.d/GE-Proton11-3"
export WINEPREFIX="$GTA_PREFIX" WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b;version=n,b"
export DXVK_FILTER_DEVICE_NAME="RTX 5090" VKD3D_FILTER_DEVICE_NAME="RTX 5090"
# TREVORSWING_PLAY: a fatal in the plugin hands Trevor back to GTA and shows the message (main.cpp core_tick).
export TREVORSWING_PLAY=1 TREVORSWING_CTL="$GTA_CTL" TREVORSWING_CORE="$ROOT/gta/plugin/build/TrevorSwingCore.dll" \
  TREVORSWING_VOLUMES="$ROOT/data/gta/volumes/gta_swing_volumes_v1.tsvol" \
  TREVORSWING_TUNING="$ROOT/data/gta/tuning/high_swings.tst" TREVORSWING_ANIMGRAPH="$ROOT/data/anim/graph" \
  TREVORSWING_ENGINE_CACHE="$ROOT/data/engine/cache" TREVORSWING_IPL="$ROOT/data/engine/ipl_active.txt" \
  TREVORSWING_MSM2="$HOME/Games/MSM2"
unset PROTON_LOG PROTON_LOG_DIR
# The 100% save is in first person on foot, and the mod's world collision (data/engine/cache) only covers downtown
# Los Santos: once the player is Trevor with control, put him in Legion Square in third person (as boot.py does).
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
# The recorded Peter save lacks WingsuitDrag (15% more glide drag); the play build plays fully upgraded wings.
gtactl.send("perks save,WingsuitDrag")
gtactl.send("native SET_FOLLOW_PED_CAM_VIEW_MODE v i:1")
gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
' "$ROOT/gta/harness" &
cd "$GTA_GAME"
systemd-run --user --scope --quiet --slice=games.slice umu-run "$GTA_GAME/PlayGTAV.exe" -nobattleye -noBE

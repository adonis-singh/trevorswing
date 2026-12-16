#!/usr/bin/env bash
# GTA V headless harness primitives for the instance GTA_INSTANCE (gta5 or gta5b, gtalock.py; tmux session of
# that name).
# Usage: gta.sh start|stop|status|pid|display|socket|shot <out.png>|key <xdotool keys...>|keydown <k>|keyup <k>
# start requires the instance's lock: gtalock.py lock <workstream> and GTA_OWNER=<workstream>.
# TREVORSWING_PLAY=1 gta.sh start runs the plugin as play.sh does (TrevorSwing.ini in the game folder, a fatal hands
# Trevor back to GTA with a message).
set -euo pipefail
MAIN="$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")"
# A worktree copy may be stale (the quiet wait): the main checkout's copy is the one that runs.
[ "$0" -ef "$MAIN/gta/harness/gta.sh" ] || exec "$MAIN/gta/harness/gta.sh" "$@"

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
eval "$(python3 "$ROOT/gta/harness/gtalock.py" paths)"
SESSION=$GTA_INSTANCE
STATE=$GTA_RUN
PREFIX="$GTA_PREFIX/pfx"
export XDG_RUNTIME_DIR=/run/user/1000
mkdir -p "$STATE"

gs_pid() { cat "$STATE/gamescope.pid"; }

# X display of our gamescope's Xwayland (Xwayland is reparented to init, so match the X11 socket gamescope holds).
gs_display() {
  local pid; pid=$(gs_pid)
  ss -xlpn | awk -v p="pid=$pid," '$0 ~ p && $5 ~ /^\/tmp\/.X11-unix\/X/ {sub(/.*X/, ":", $5); print $5; exit}'
}

# Wayland socket our gamescope listens on (gamescope-N, not the -ei one).
gs_socket() {
  local pid; pid=$(gs_pid)
  ss -xlpn | awk -v p="pid=$pid," '$0 ~ p {print $5}' | grep -oE 'gamescope-[0-9]+$' | head -n1
}

case "${1:-}" in
  start)
    python3 "$ROOT/gta/harness/gtalock.py" require
    tmux has-session -t "=$SESSION" 2>/dev/null && { echo "session $SESSION already exists" >&2; exit 1; }
    # data/locks/quiet is a quiet window for a measured game take (tools/heavy.sh): no game starts while it exists.
    [ -e "$ROOT/data/locks/quiet" ] && echo "gta.sh: data/locks/quiet exists, waiting" >&2
    while [ -e "$ROOT/data/locks/quiet" ]; do sleep 10; done
    mkdir -p "$GTA_CTL"
    : > "$GTA_CTL/in.txt"
    : > "$GTA_CTL/out.txt"
    date +%s.%N > "$STATE/start_time"
    CORE="${TREVORSWING_CORE:-$ROOT/gta/plugin/build/TrevorSwingCore.dll}"
    # The plugin's data files: the list in the tree the core was built in (<tree>/gta/plugin/build/), so a
    # worktree's core gets the data it was written for.
    DATA_ENV=$(while IFS='=' read -r k v; do [ -n "$k" ] && printf "%s='%s' " "$k" "${!k:-$ROOT/$v}"; done < "${CORE%/gta/plugin/build/*}/gta/harness/plugin_data.txt")
    # The tmux server runs in a scope of its own: started inside a caller's unit (session.py under systemd-run) it was that unit's,
    # and the unit's end took the server and the game with it (2026-10-15: a kept boot gone when its unit finished).
    systemd-run --user --scope --quiet --slice=games.slice tmux new-session -d -s "$SESSION" -x 200 -y 50 \
      "GTA_GAME='$GTA_GAME' GTA_PREFIX='$GTA_PREFIX' \
       TREVORSWING_CTL='$GTA_CTL' TREVORSWING_CORE='$CORE' $DATA_ENV \
       TREVORSWING_MSM2='$HOME/Games/MSM2' ${TREVORSWING_PLAY:+TREVORSWING_PLAY=1} \
       '$ROOT/gta/harness/run-gta5.sh' 2>&1 | tee '$STATE/console.log'"
    # The pane runs a pipeline; the gamescope process is the pane shell's child.
    for _ in $(seq 50); do
      pid=$(pgrep -u "$USER" -f '^/usr/bin/gamescope --backend headless' -P "$(tmux display -p -t "=$SESSION:" '#{pane_pid}')" || true)
      [ -n "$pid" ] && break; sleep 0.2
    done
    [ -n "$pid" ] || { echo "gamescope did not start" >&2; exit 1; }
    echo "$pid" > "$STATE/gamescope.pid"
    for _ in $(seq 100); do
      d=$(gs_display || true); s=$(gs_socket || true)
      [ -n "$d" ] && [ -n "$s" ] && break; sleep 0.2
    done
    [ -n "$d" ] && [ -n "$s" ] || { echo "gamescope display/socket not found" >&2; exit 1; }
    echo "$d" > "$STATE/display"; echo "$s" > "$STATE/socket"
    echo "gamescope pid=$pid display=$d socket=$s"
    ;;
  stop)
    pid=$(gs_pid)
    kill "$pid" 2>/dev/null || true
    for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
    WINEPREFIX="$PREFIX" wineserver -k 2>/dev/null || true
    tmux kill-session -t "=$SESSION" 2>/dev/null || true
    rm -f "$STATE/gamescope.pid" "$STATE/display" "$STATE/socket"
    echo stopped
    ;;
  status)
    pid=$(gs_pid); kill -0 "$pid" && echo "running pid=$pid display=$(cat "$STATE/display") socket=$(cat "$STATE/socket")"
    ;;
  reload)
    # reload [TREE]: build the plugin from TREE's HEAD (default: the main checkout's) and hot-swap TrevorSwingCore.dll
    # in the running game, which loads the core from the main checkout's gta/plugin/build.
    TREE="$(realpath "${2:-$ROOT}")"
    "$TREE/gta/plugin/tools/build.sh"
    if [ "$TREE" != "$ROOT" ]; then
      for f in TrevorSwing.asi TrevorSwingCore.dll TrevorSwingExeTls.dll commit; do
        cp "$TREE/gta/plugin/build/$f" "$ROOT/gta/plugin/build/$f.tmp" && mv "$ROOT/gta/plugin/build/$f.tmp" "$ROOT/gta/plugin/build/$f"
      done
    fi
    python3 "$ROOT/gta/harness/gtactl.py" reload
    ;;
  pid) gs_pid ;;
  display) cat "$STATE/display" ;;
  socket) cat "$STATE/socket" ;;
  shot)
    # gamescope resolves the path against its own working directory.
    set -- "$1" "$(realpath -m "$2")"
    rm -f "$2"
    # gamescope writes the PNG asynchronously on a later commit and sometimes drops the request while the
    # game is not presenting; re-request until the file exists and its size is stable.
    for _ in 1 2 3 4 5; do
      GAMESCOPE_WAYLAND_DISPLAY="$(cat "$STATE/socket")" gamescopectl screenshot "$2" >/dev/null
      prev=-1
      for _ in $(seq 40); do
        cur=$(stat -c %s "$2" 2>/dev/null || echo -1)
        [ "$cur" -gt 0 ] && [ "$cur" = "$prev" ] && break 2
        prev=$cur; sleep 0.1
      done
    done
    [ -s "$2" ]
    ;;
  key) shift; DISPLAY="$(cat "$STATE/display")" xdotool key --delay 80 "$@" ;;
  keydown) DISPLAY="$(cat "$STATE/display")" xdotool keydown "$2" ;;
  keyup) DISPLAY="$(cat "$STATE/display")" xdotool keyup "$2" ;;
  *) echo "usage: $0 start|stop|status|pid|display|socket|shot <png>|key <keys>|keydown <k>|keyup <k>" >&2; exit 2 ;;
esac

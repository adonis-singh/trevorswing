#!/usr/bin/env bash
# Restart an existing owner in swarm/roster.json; ten agents total, including lead.
set -u
NAME=${1:?usage: swarm/spawn.sh <name>}
[[ $NAME =~ ^[a-z][a-z0-9-]*$ ]] || { echo "invalid agent name" >&2; exit 2; }
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
[ "$0" -ef "$REPO/swarm/spawn.sh" ] || exec "$REPO/swarm/spawn.sh" "$NAME"
cd "$REPO" || exit 1
python3 - "$REPO/swarm/roster.json" "$NAME" <<'PY' || exit 1
import json, sys
roster = json.load(open(sys.argv[1]))
if sys.argv[2] not in roster["agents"]:
    sys.exit("refused: only the ten owners in swarm/roster.json may run")
if len(roster["agents"]) != 10 or roster["max_agents"] != 10:
    sys.exit("refused: invalid ten-agent roster")
PY
MAX=10
exec 8>"$REPO/.agent/codex-spawn.lock"
flock 8
[ ! -e STOP ] && [ ! -e DONE ] || { echo "refused: swarm is stopped or done"; exit 1; }
D="$REPO/.agent/swarm/$NAME"; SESSION="swarm-$NAME"
[ "$NAME" != lead ] || { D="$REPO/.agent"; SESSION=lead; }
[ ! -e "$D/STOP" ] || { echo "refused: $NAME has its own STOP; preserve its handoff"; exit 1; }
running=$(tmux list-sessions -F '#{session_name}' 2>/dev/null | grep -Ec '^(lead|swarm-.*)$')
if [ "$running" -ge "$MAX" ]; then echo "refused: $running swarm agents already running (max $MAX)"; exit 1; fi
if tmux has-session -t "$SESSION" 2>/dev/null; then echo "already running: $SESSION"; exit 1; fi
tmux new-session -d -s "$SESSION" "$REPO/swarm/run.sh $NAME"
swarm/post.sh "$NAME" "restarted by ${SWARM_SPAWNER:-$(whoami)}; continuing the expanded scope in swarm/roster.json (ten agents total)."
echo "started $SESSION ($((running + 1))/$MAX running)"

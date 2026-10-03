#!/usr/bin/env bash
# Start a swarm agent: swarm/spawn.sh <name>. Any agent may call this when there is parallel work nobody has
# claimed. Refuses above MAX running agents. Names: short, lowercase, unique (e.g. swing-2, engine-light).
set -u
NAME=${1:?usage: swarm/spawn.sh <name>}
[[ $NAME =~ ^[a-z][a-z0-9-]*$ ]] || { echo "invalid agent name" >&2; exit 2; }
MAX=${SWARM_MAX:-20}
REPO=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
[ "$0" -ef "$REPO/swarm/spawn.sh" ] || exec "$REPO/swarm/spawn.sh" "$NAME"
cd "$REPO" || exit 1
[ ! -e STOP ] && [ ! -e DONE ] || { echo "refused: swarm is stopped or done"; exit 1; }
[ ! -e ".agent/swarm/$NAME/STOP" ] || { echo "refused: $NAME has its own STOP; preserve its handoff"; exit 1; }
running=$(tmux ls 2>/dev/null | grep -c '^swarm-')
if [ "$running" -ge "$MAX" ]; then echo "refused: $running swarm agents already running (max $MAX)"; exit 1; fi
if tmux has-session -t "swarm-$NAME" 2>/dev/null; then echo "already running: swarm-$NAME"; exit 1; fi
tmux new-session -d -s "swarm-$NAME" "$REPO/swarm/run.sh $NAME"
swarm/post.sh "$NAME" "spawned by ${SWARM_SPAWNER:-$(whoami)}; reading the board and picking up unclaimed work."
echo "started swarm-$NAME ($((running + 1)) running)"

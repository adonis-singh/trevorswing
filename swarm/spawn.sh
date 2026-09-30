#!/usr/bin/env bash
# Start a swarm agent: swarm/spawn.sh <name>. Any agent may call this when there is parallel work nobody has
# claimed. Refuses above MAX running agents. Names: short, lowercase, unique (e.g. swing-2, engine-light).
set -u
NAME=${1:?usage: swarm/spawn.sh <name>}
MAX=${SWARM_MAX:-20}
cd "$HOME/Projects/trevorswing"
running=$(tmux ls 2>/dev/null | grep -c '^swarm-')
if [ "$running" -ge "$MAX" ]; then echo "refused: $running swarm agents already running (max $MAX)"; exit 1; fi
if tmux has-session -t "swarm-$NAME" 2>/dev/null; then echo "already running: swarm-$NAME"; exit 1; fi
tmux new-session -d -s "swarm-$NAME" "bash -c 'cd ~/Projects/trevorswing && swarm/run.sh $NAME'"
swarm/post.sh "$NAME" "spawned by ${SWARM_SPAWNER:-$(whoami)}; reading the board and picking up unclaimed work."
echo "started swarm-$NAME ($((running + 1)) running)"

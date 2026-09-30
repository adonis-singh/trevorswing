#!/usr/bin/env bash
# Runs tools/headcheck.sh whenever HEAD moves (checked every 5 min) and posts to the board when the result
# changes between PASS and FAIL. Run in tmux: tmux new -d -s lead-headcheck tools/headcheck_loop.sh
set -u
cd "$HOME/Projects/trevorswing"
STATE=data/scratch/headcheck/state
mkdir -p data/scratch/headcheck
last_rev=""
while true; do
  [ -f DONE ] && exit 0
  rev=$(git rev-parse HEAD)
  if [ "$rev" != "$last_rev" ]; then
    out=$(tools/headcheck.sh "$rev")
    now=${out%% *}
    prev=$(cat "$STATE" 2>/dev/null)
    echo "$(date -Is) $out" | head -1 >> data/scratch/headcheck/history.log
    if [ "$now" != "$prev" ]; then
      if [ "$now" = FAIL ]; then
        swarm/post.sh lead "HEAD BUILD BROKEN (tools/headcheck.sh, clean worktree, clang + mingw plugin). Owners of these files please fix first:
$out
Full log: data/scratch/headcheck/build.log"
      else
        swarm/post.sh lead "HEAD builds again: $out"
      fi
      echo "$now" > "$STATE"
    fi
    last_rev=$rev
  fi
  sleep 300
done

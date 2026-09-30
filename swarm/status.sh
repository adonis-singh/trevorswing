#!/usr/bin/env bash
# List swarm agents and whether their process is alive.
cd "$HOME/Projects/trevorswing"
for s in $(tmux ls 2>/dev/null | grep '^swarm-' | cut -d: -f1); do
  n=${s#swarm-}; last=$(tail -1 ".agent/swarm/$n/supervisor.log" 2>/dev/null | cut -c12-19)
  log=$(ls -t ".agent/swarm/$n/logs/" 2>/dev/null | head -1); age=""
  [ -n "$log" ] && age="log $(( ( $(date +%s) - $(stat -c %Y ".agent/swarm/$n/logs/$log") ) / 60 ))m ago"
  printf '%-22s run-since %s  %s\n' "$n" "$last" "$age"
done
echo "posts on board: $(grep -c '^## ' swarm/board.md)"

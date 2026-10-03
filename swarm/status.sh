#!/usr/bin/env bash
# List swarm agents and whether their process is alive.
cd "$HOME/Projects/trevorswing" || exit 1
echo 'Codex swarm: gpt-6.1-sol / xhigh / ChatGPT login'
[ ! -e STOP ] || printf 'ROOT STOP: %s\n' "$(head -1 STOP)"
if tmux has-session -t lead 2>/dev/null; then
  printf 'lead                   session %s\n' "$(cat .agent/codex_session_id 2>/dev/null || echo starting)"
fi
for s in $(tmux ls 2>/dev/null | grep '^swarm-' | cut -d: -f1); do
  n=${s#swarm-}; last=$(tail -1 ".agent/swarm/$n/supervisor.log" 2>/dev/null | cut -c12-19)
  log=$(find ".agent/swarm/$n/logs/" -maxdepth 1 -type f -printf '%T@ %f\n' 2>/dev/null | sort -nr | head -1 | cut -d' ' -f2-); age=""
  [ -n "$log" ] && age="log $(( ( $(date +%s) - $(stat -c %Y ".agent/swarm/$n/logs/$log") ) / 60 ))m ago"
  session=$(cat ".agent/swarm/$n/codex_session_id" 2>/dev/null || echo starting)
  printf '%-22s run-since %s  %s  session %s\n' "$n" "$last" "$age" "$session"
done
echo "posts on board: $(grep -c '^## ' swarm/board.md)"

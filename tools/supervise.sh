#!/usr/bin/env bash
# Keeps the lead agent working until DONE or STOP exists in the repo.
# Each run resumes the same chat; after 3 failed runs in a row it starts a fresh chat, which picks up
# from GOAL.md, PROGRESS.md and PENDING.md.
set -u
cd "$HOME/Projects/trevorswing"
mkdir -p .agent/logs

MODEL=claude-opus-5-5-high

new_chat() { cursor-agent create-chat | tail -1 > .agent/chat_id; }
[ -s .agent/chat_id ] || new_chat

FIRST="Read AGENTS.md and GOAL.md in this repo, then docs/ENVIRONMENT.md. Record the start time in PROGRESS.md, create PENDING.md, and start working toward the goal. Work autonomously; use Opus 5.5 subagents for parallel workstreams."
NEXT="AGENTS.md changed: the project now runs as a swarm of independent cursor-agent processes with a shared board (swarm/board.md). Read AGENTS.md (How to work), then the board. Do not launch new Task subagents; let running ones finish and hand off on the board. Post overall guidance on the board with swarm/post.sh lead, keep PROGRESS.md and PENDING.md honest, and do your own share of the work. Spawn agents with swarm/spawn.sh where parallel work is unclaimed."

run=0; fails=0
while true; do
  [ -f DONE ] && { echo "DONE found"; break; }
  [ -f STOP ] && { echo "STOP found"; break; }
  run=$((run + 1))
  prompt=$NEXT; [ "$run" -eq 1 ] && [ ! -f PROGRESS.md ] && prompt=$FIRST
  log=".agent/logs/run-$(date +%Y%m%d-%H%M%S).jsonl"
  echo "$(date -Is) run $run chat $(cat .agent/chat_id) -> $log"
  cursor-agent -p --force --trust --model "$MODEL" --resume "$(cat .agent/chat_id)" \
       --output-format stream-json "$prompt" > "$log" 2>&1 &
  agent=$!
  # Liveness: a turn that writes nothing for 20 min while running no tool, or nothing for 60 min at all, is dead.
  while kill -0 "$agent" 2>/dev/null; do
    sleep 60
    quiet=$(( $(date +%s) - $(stat -c %Y "$log") ))
    tool=$(pstree -p "$agent" | grep -v '{' | grep -cE '\-(zsh|bash|sh)\(' || true)
    if [ "$quiet" -ge 3600 ] || { [ "$quiet" -ge 1200 ] && [ "$tool" -eq 0 ]; }; then
      echo "$(date -Is) lead run $run killed: no output for ${quiet}s, tool shells $tool"
      kill -TERM "$agent"; sleep 10; kill -KILL "$agent" 2>/dev/null || true
    fi
  done
  if wait "$agent"; then
    fails=0
  else
    fails=$((fails + 1))
    echo "$(date -Is) run $run exited with error ($fails in a row)"
    if [ "$fails" -ge 3 ]; then echo "$(date -Is) starting a fresh chat"; new_chat; fails=0; fi
  fi
  sleep 20
done

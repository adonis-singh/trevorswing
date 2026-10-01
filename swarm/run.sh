#!/usr/bin/env bash
# Keeps one swarm agent alive: swarm/run.sh <name>. Resumes its chat if the process dies; fresh chat after
# 3 failures in a row. Stops on DONE/STOP in the repo root.
set -u
NAME=$1
cd "$HOME/Projects/trevorswing"
D=".agent/swarm/$NAME"; mkdir -p "$D/logs"
MODEL=claude-opus-5-5-high

new_chat() { cursor-agent create-chat | tail -1 > "$D/chat_id"; }
[ -s "$D/chat_id" ] || new_chat

FIRST="You are swarm agent '$NAME', one of several independent agents working on the goal in GOAL.md. Read AGENTS.md (especially the Swarm section), GOAL.md, docs/ENVIRONMENT.md, PENDING.md, then the whole message board swarm/board.md. There is no hierarchy: nobody assigns you work. Decide with the others, through the board, how to split the work; claim what you take by posting; post results with evidence; commit your own files often in your worktree (cd \$(tools/worktree.sh $NAME)) and merge them with tools/merge.sh. Then work until the goal is met."
NEXT="You are swarm agent '$NAME'. Re-read swarm/board.md (new posts since your last one), GOAL.md if the board says it changed, and PENDING.md. Continue your claimed work or claim the next most valuable unclaimed piece, posting on the board first. Work and commit only in your worktree: cd \$(tools/worktree.sh $NAME) at the start of the turn; RESULTs go to main through tools/merge.sh. Keep going."

# Adopting a running agent from a previous supervisor: wait for it to finish first.
if [ -f "$D/adopt_pid" ]; then
  while kill -0 "$(cat "$D/adopt_pid")" 2>/dev/null; do sleep 30; done
  rm -f "$D/adopt_pid"
fi

run=0; fails=0
while true; do
  [ -f DONE ] && exit 0; [ -f STOP ] && exit 0; [ -f "$D/STOP" ] && exit 0
  run=$((run + 1))
  prompt=$NEXT; [ "$run" -eq 1 ] && [ ! -f "$D/started" ] && { prompt=$FIRST; touch "$D/started"; }
  if [ -f "$D/first_prompt" ]; then prompt=$(cat "$D/first_prompt"); rm -f "$D/first_prompt"; touch "$D/started"; fi
  log="$D/logs/run-$(date +%Y%m%d-%H%M%S).jsonl"
  echo "$(date -Is) $NAME run $run chat $(cat "$D/chat_id")" >> "$D/supervisor.log"
  systemd-run --user --quiet --scope --slice=swarm.slice --unit="swarm-$NAME-$run-$$" \
       cursor-agent -p --force --trust --model "$MODEL" --resume "$(cat "$D/chat_id")" --output-format stream-json "$prompt" > "$log" 2>&1 &
  agent=$!
  # Liveness: a turn that writes nothing for 20 min while running no tool, or nothing for 60 min at all, is dead.
  while kill -0 "$agent" 2>/dev/null; do
    sleep 60
    quiet=$(( $(date +%s) - $(stat -c %Y "$log") ))
    tool=$(pstree -p "$agent" | grep -v '{' | grep -cE '\-(zsh|bash|sh)\(' || true)
    if [ "$quiet" -ge 3600 ] || { [ "$quiet" -ge 1200 ] && [ "$tool" -eq 0 ]; }; then
      echo "$(date -Is) $NAME run $run killed: no output for ${quiet}s, tool shells $tool" >> "$D/supervisor.log"
      systemctl --user kill --signal=TERM "swarm-$NAME-$run-$$.scope" 2>/dev/null || kill -TERM "$agent"
      sleep 10; kill -KILL "$agent" 2>/dev/null || true
    fi
  done
  if wait "$agent"; then
    fails=0
  else
    fails=$((fails + 1)); echo "$(date -Is) $NAME run $run exited with error ($fails in a row)" >> "$D/supervisor.log"
    [ "$fails" -ge 3 ] && { new_chat; fails=0; }
  fi
  sleep 20
done
